// The Advanced engine's lab (Bass Architecture 2.0, P2 / P3): renders patches written as preset rows
// ("advEngine=1 advOscAOn=1 ...", the BassFactoryPresets.inc syntax) through the whole plugin path (engine, master,
// side) over a phrase, writes stereo WAVs and measures each render, so sounds can be designed and checked without a
// rebuild.
//
//   HPDG_Bass808Snapshot --adv-render <spec.txt> <out folder> [bpm]
//     spec: one patch per line "name | settings | phrase"; phrase "note:start:length ..." in beats (empty: a
//     two-bar DnB line in G). Lines starting with # are skipped.
//   writes <out>/<name>.wav (48 kHz, 24 bit, stereo) and <out>/metrics.tsv:
//     rms / peak dBFS, band shares (sub < 100 Hz, low-mid 100-300, mid 300-2k, high > 2k, of the mono sum), side / mid
//     energy over the whole band and under 120 Hz (a mono sub: ~0), L / R correlation, fundamental error in cents
//     of the first note's sub band (zero crossings), real-time factor of the render.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "Bass808/Bass808Processor.h"
#include "Bass808/BassEngine.h"
#include "Bass808/BassSettingsIO.h"

namespace
{
struct Note
{
    int note;
    double start, length;
};

std::vector<Note> parsePhrase(const juce::String& text)
{
    std::vector<Note> notes;
    for (const auto& token : juce::StringArray::fromTokens(text, " ", ""))
    {
        const auto parts = juce::StringArray::fromTokens(token, ":", "");
        if (parts.size() == 3)
            notes.push_back({ parts[0].getIntValue(), parts[1].getDoubleValue(), parts[2].getDoubleValue() });
    }
    if (notes.empty())
        // a Dancefloor drop line (G minor, 2 bars): long root, a re-attack, a move to Bb and F, back to G
        notes = { { 31, 0.0, 1.75 }, { 31, 1.75, 1.0 }, { 34, 3.0, 1.0 }, { 31, 4.0, 2.5 }, { 29, 6.5, 0.75 }, { 26, 7.25, 0.75 } };
    return notes;
}

bbg::BassSettings settingsFrom(const juce::String& row)
{
    juce::ValueTree tree("BassSettings");
    for (const auto& pair : juce::StringArray::fromTokens(row, " ", ""))
        if (pair.containsChar('='))
            tree.setProperty(juce::Identifier(pair.upToFirstOccurrenceOf("=", false, false)),
                             pair.fromFirstOccurrenceOf("=", false, false).getDoubleValue(), nullptr);
    return bbg::bassSettingsFromTree(tree);
}

// one-pole-pair band energy share helper: RBJ-free, a simple 4th-order SVF low-pass at hz
struct Lp
{
    double a = 0.0, s1 = 0.0, s2 = 0.0, s3 = 0.0, s4 = 0.0;
    void set(double hz, double rate) { a = 1.0 - std::exp(-2.0 * 3.14159265358979 * hz / rate); }
    double run(double x)
    {
        s1 += a * (x - s1);
        s2 += a * (s1 - s2);
        s3 += a * (s2 - s3);
        s4 += a * (s3 - s4);
        return s4;
    }
};
} // namespace

int runAdvancedRender(const juce::File& spec, const juce::File& out, double bpm)
{
    using namespace bbg;
    out.createDirectory();
    juce::StringArray lines;
    lines.addLines(spec.loadFileAsString());
    juce::String table = "name\trms_db\tpeak_db\tsub\tlowmid\tmid\thigh\tside_mid_db\tside_mid_sub_db\tcorr\tpitch_cents\trt_factor\n";
    int rendered = 0;
    for (const auto& raw : lines)
    {
        const auto line = raw.trim();
        if (line.isEmpty() || line.startsWithChar('#'))
            continue;
        const auto fields = juce::StringArray::fromTokens(line, "|", "");
        if (fields.size() < 2)
            continue;
        const auto format = juce::StringArray::fromTokens(fields.size()>4 ? fields[4] : "48000:256", ":", "");
        const double rate = format.size()>0 ? format[0].getDoubleValue() : 48000.0;
        const int block = format.size()>1 ? format[1].getIntValue() : 256;
        if (rate<8000 || rate>192000 || block<16 || block>4096) return 2;
        const auto name = fields[0].trim();
        auto settings = settingsFrom(fields[1]);
        std::optional<BassPresetFile> patch;
        if (fields[1].trim().startsWithChar('@'))
        {
            patch = readBassPreset(juce::File(fields[1].trim().substring(1)));
            if (!patch) { std::fprintf(stderr, "Cannot load patch: %s\n", fields[1].toRawUTF8()); return 1; }
            settings = patch->settings;
        }
        if (fields.size() > 3)
        {
            auto tree = bassSettingsToTree(settings);
            for (const auto& pair : juce::StringArray::fromTokens(fields[3], " ", ""))
                if (pair.containsChar('='))
                    tree.setProperty(juce::Identifier(pair.upToFirstOccurrenceOf("=", false, false)),
                                     pair.fromFirstOccurrenceOf("=", false, false).getDoubleValue(), nullptr);
            settings = bassSettingsFromTree(tree);
        }
        const auto phrase = parsePhrase(fields.size() > 2 ? fields[2].trim() : juce::String());

        Bass808Processor bass;
        // the render's tempo as the host's (2026-12-03, Neurofunk P1): without a play head the processor ran its
        // tempo-synced LFOs at its own default 120 BPM whatever the BPM argument placed the notes at
        struct Host : juce::AudioPlayHead
        {
            double bpm = 120.0;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo info;
                info.setBpm(bpm);
                info.setTimeSignature(TimeSignature { 4, 4 });
                return info;
            }
        } host;
        host.bpm = bpm;
        bass.setPlayHead(&host);
        bass.setPlayConfigDetails(0, 2, rate, block);
        if (patch) bass.setSampleDirect(patch->sample);
        bass.writeSettings(settings);
        bass.prepareToPlay(rate, block);
        double endBeat = 0.0;
        for (const auto& n : phrase)
            endBeat = std::max(endBeat, n.start + n.length);
        const double samplesPerBeat = rate * 60.0 / bpm;
        const int total = static_cast<int>((endBeat + 1.0) * samplesPerBeat);
        juce::AudioBuffer<float> all(2, total);
        all.clear();
        juce::AudioBuffer<float> buffer(2, block);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int start = 0; start < total; start += block)
        {
            const int n = std::min(block, total - start);
            juce::MidiBuffer midi;
            for (const auto& note : phrase)
            {
                const int on = static_cast<int>(note.start * samplesPerBeat), off = static_cast<int>((note.start + note.length) * samplesPerBeat);
                if (off >= start && off < start + n)
                    midi.addEvent(juce::MidiMessage::noteOff(1, note.note), off - start);
                if (on >= start && on < start + n)
                    midi.addEvent(juce::MidiMessage::noteOn(1, note.note, 0.9f), on - start);
            }
            buffer.setSize(2, n, false, false, true);
            bass.processBlock(buffer, midi);
            for (int c = 0; c < 2; ++c)
                all.copyFrom(c, start, buffer, c, 0, n);
        }
        const double seconds = (juce::Time::getMillisecondCounterHiRes() - t0) * 0.001;

        // measurements
        Lp lp100, lp300, lp2k, sideLp;
        lp100.set(100.0, rate);
        lp300.set(300.0, rate);
        lp2k.set(2000.0, rate);
        sideLp.set(120.0, rate);
        Lp midLp;
        midLp.set(120.0, rate);
        double e = 0.0, peak = 0.0, eSub = 0.0, eLowMid = 0.0, eMid = 0.0, eHigh = 0.0, eSide = 0.0, eMidAll = 0.0, eSideSub = 0.0, eMidSub = 0.0;
        double lr = 0.0, ll = 0.0, rr = 0.0;
        for (int i = 0; i < total; ++i)
        {
            const double l = all.getSample(0, i), r = all.getSample(1, i);
            const double m = 0.5 * (l + r), s = 0.5 * (l - r);
            e += 0.5 * (l * l + r * r);
            peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
            const double a = lp100.run(m), b = lp300.run(m), c = lp2k.run(m);
            eSub += a * a;
            eLowMid += (b - a) * (b - a);
            eMid += (c - b) * (c - b);
            eHigh += (m - c) * (m - c);
            eSide += s * s;
            eMidAll += m * m;
            const double ss = sideLp.run(s), ms = midLp.run(m);
            eSideSub += ss * ss;
            eMidSub += ms * ms;
            lr += l * r;
            ll += l * l;
            rr += r * r;
        }
        const double bands = std::max(1.0e-12, eSub + eLowMid + eMid + eHigh);
        const auto db = [](double x) { return x > 1.0e-12 ? 10.0 * std::log10(x) : -120.0; };
        // pitch of the first note: zero crossings of the sub band between 30 % and 90 % of its length
        double cents = 0.0;
        {
            const auto& n0 = phrase.front();
            const int a = static_cast<int>((n0.start + 0.3 * n0.length) * samplesPerBeat);
            const int b = static_cast<int>((n0.start + 0.9 * n0.length) * samplesPerBeat);
            Lp f;
            f.set(1.6 * 440.0 * std::pow(2.0, (n0.note - 69) / 12.0), rate);
            double prev = 0.0, first = -1.0, last = -1.0;
            int crossings = 0;
            for (int i = 0; i < b && i < total; ++i)
            {
                const double x = f.run(0.5 * (all.getSample(0, i) + all.getSample(1, i)));
                if (i > a && prev < 0.0 && x >= 0.0)
                {
                    const double at = i - 1 + (-prev) / (x - prev);
                    if (first < 0.0)
                        first = at;
                    last = at;
                    ++crossings;
                }
                prev = x;
            }
            if (crossings > 2)
            {
                const double hz = (crossings - 1) * rate / (last - first);
                // the lowest sounding octave of the note: compare against the note and its lower octaves
                double best = 1.0e9;
                for (int oct = 0; oct <= 2; ++oct)
                {
                    const double want = 440.0 * std::pow(2.0, (n0.note - 12 * oct - 69) / 12.0);
                    const double c = 1200.0 * std::log2(hz / want);
                    if (std::abs(c) < std::abs(best))
                        best = c;
                }
                cents = best;
            }
        }
        const double corr = lr / std::sqrt(std::max(1.0e-12, ll * rr));
        table << name << "\t" << juce::String(db(e / total), 2) << "\t" << juce::String(20.0 * std::log10(std::max(1.0e-9, peak)), 2) << "\t"
              << juce::String(eSub / bands, 3) << "\t" << juce::String(eLowMid / bands, 3) << "\t" << juce::String(eMid / bands, 3) << "\t"
              << juce::String(eHigh / bands, 3) << "\t" << juce::String(db(eSide) - db(eMidAll), 1) << "\t"
              << juce::String(db(eSideSub) - db(eMidSub), 1) << "\t" << juce::String(corr, 3) << "\t" << juce::String(cents, 1) << "\t"
              << juce::String((total / rate) / std::max(1.0e-6, seconds), 1) << "\n";

        const auto file = out.getChildFile(name + ".wav");
        file.deleteFile();
        juce::WavAudioFormat wav;
        if (auto stream = std::unique_ptr<juce::OutputStream>(file.createOutputStream()))
            if (auto writer = std::unique_ptr<juce::AudioFormatWriter>(wav.createWriterFor(stream.get(), rate, 2, 24, {}, 0)))
            {
                stream.release();
                writer->writeFromAudioSampleBuffer(all, 0, total);
            }
        ++rendered;
    }
    out.getChildFile("metrics.tsv").replaceWithText(table);
    std::printf("%s", table.toRawUTF8());
    std::printf("%d renders -> %s\n", rendered, out.getFullPathName().toRawUTF8());
    return rendered > 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------------------------------------------
// The plugin's own loudness for its 808 family (Bass808Processor::buildPrograms, BassPluginLevels.inc).
//
//   HPDG_Bass808Snapshot --plugin-levels <out.inc> [target dBFS, default -9]
//     per Trap / Rap / Drill / Utility programme: two held notes (G1, C2) at 140 BPM through the whole plugin; the level
//     is the RMS (L / R energy) of the first second of each note. The programme's Gain is raised to the target, but
//     not past a peak of 0 dBFS before the master's soft ceiling (-1 dBFS for a preset without LIMIT), and not past the Gain knob's +6 dB. Writes the
//     raises as rows of the .inc: they apply in this plugin only, HPDG's own bank is not touched.
//   HPDG_Bass808Snapshot --plugin-levels-check [target]
//     the programmes as shipped, measured the same way
namespace
{
struct ProgramLevel
{
    double rmsDb = -120.0, peakDb = -120.0;
};

bool isLevelFamily(const juce::String& genre)
{
    return genre == "Trap" || genre == "Rap" || genre == "Drill" || genre == "Utility" || genre == "Trap / Drill";
}

// the level: G1 and C2 held; the peak: C1 - F2 at full velocity (a preset can peak on another note than it is levelled on)
const std::vector<Note> kLevelPhrase { { 31, 0.0, 3.0 }, { 36, 5.0, 3.0 } };
const std::vector<Note> kPeakPhrase { { 24, 0.0, 1.0 }, { 28, 1.25, 1.0 }, { 31, 2.5, 1.0 }, { 36, 3.75, 1.0 }, { 41, 5.0, 1.0 } };

ProgramLevel measureProgram(const bbg::BassSettings& settings, const std::shared_ptr<const bbg::BassSample>& sample,
                            const std::vector<Note>& phrase, float velocity)
{
    using namespace bbg;
    constexpr double rate = 48000.0, bpm = 140.0;
    constexpr int block = 256;
    struct Host : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm(140.0);
            info.setTimeSignature(TimeSignature { 4, 4 });
            return info;
        }
    } host;
    Bass808Processor bass;
    bass.setPlayHead(&host);
    bass.setPlayConfigDetails(0, 2, rate, block);
    if (sample != nullptr)
        bass.setSampleDirect(sample);
    bass.writeSettings(settings);
    bass.prepareToPlay(rate, block);
    const double samplesPerBeat = rate * 60.0 / bpm;
    const int total = static_cast<int>((phrase.back().start + phrase.back().length + 0.5) * samplesPerBeat);
    juce::AudioBuffer<float> all(2, total);
    all.clear();
    juce::AudioBuffer<float> buffer(2, block);
    for (int start = 0; start < total; start += block)
    {
        const int n = std::min(block, total - start);
        juce::MidiBuffer midi;
        for (const auto& note : phrase)
        {
            const int on = static_cast<int>(note.start * samplesPerBeat), off = static_cast<int>((note.start + note.length) * samplesPerBeat);
            if (off >= start && off < start + n)
                midi.addEvent(juce::MidiMessage::noteOff(1, note.note), off - start);
            if (on >= start && on < start + n)
                midi.addEvent(juce::MidiMessage::noteOn(1, note.note, velocity), on - start);
        }
        buffer.setSize(2, n, false, false, true);
        bass.processBlock(buffer, midi);
        for (int c = 0; c < 2; ++c)
            all.copyFrom(c, start, buffer, c, 0, n);
    }
    double energy = 0.0, peak = 0.0;
    int count = 0;
    for (const auto& note : phrase)
    {
        const int a = static_cast<int>(note.start * samplesPerBeat), b = std::min(total, a + static_cast<int>(rate));
        for (int i = a; i < b; ++i)
        {
            const double l = all.getSample(0, i), r = all.getSample(1, i);
            energy += 0.5 * (l * l + r * r);
            ++count;
        }
    }
    for (int i = 0; i < total; ++i)
        peak = std::max(peak, static_cast<double>(std::max(std::abs(all.getSample(0, i)), std::abs(all.getSample(1, i)))));
    ProgramLevel level;
    level.rmsDb = 10.0 * std::log10(std::max(1.0e-12, energy / std::max(1, count)));
    level.peakDb = 20.0 * std::log10(std::max(1.0e-9, peak));
    return level;
}
} // namespace

int runPluginLevels(const juce::File& outInc, double target)
{
    using namespace bbg;
    constexpr double maxRaise = 9.0;
    const auto raw = Bass808Processor::buildPrograms(false);
    juce::String inc = "// HPDG 808 plugin levels (generated by HPDG_Bass808Snapshot --plugin-levels, target "
                       + juce::String(target, 1) + " dBFS RMS). genre, name, dB added to the programme's Gain in this plugin only.\n";
    juce::StringArray keys;
    std::vector<double> afterRms;
    int rows = 0;
    std::printf("%-13s %-36s %6s %8s %8s %8s %8s %7s\n", "genre", "name", "gain", "rms was", "rms now", "peak now", "pre-peak", "raise");
    for (const auto& program : raw)
    {
        const juce::String genre(program.genre), name(program.name);
        if (!isLevelFamily(genre))
            continue;
        const auto key = genre + "|" + name;
        if (keys.contains(key) || name.containsAnyOf("\"\\"))
        {
            std::fprintf(stderr, "Programme key is not unique or not plain: %s\n", key.toRawUTF8());
            return 1;
        }
        keys.add(key);
        const double base = juce::jlimit(-24.0, 6.0, static_cast<double>(program.settings.gainDb));
        const auto play = [&](double raise)
        {
            auto s = program.settings;
            s.gainDb = static_cast<float>(juce::jlimit(-24.0, 6.0, base + raise));
            return measureProgram(s, program.sample, kLevelPhrase, 0.9f);
        };
        // the Gain comes after everything in the voice that depends on the level: the peak before the ceiling moves with it
        auto open = program.settings;
        open.masterLimit = false;
        const double barePeak = measureProgram(open, program.sample, kPeakPhrase, 1.0f).peakDb;
        const double room = (program.settings.masterLimit ? 0.0 : -1.0) - barePeak;
        const auto was = play(0.0);
        double raise = 0.0;
        for (int pass = 0; pass < 8; ++pass)
        {
            const auto now = play(raise);
            double next = std::min(raise + (target - now.rmsDb), room);
            next = juce::jlimit(0.0, std::min(maxRaise, 6.0 - base), next);
            if (std::abs(next - raise) < 0.05)
            {
                raise = next;
                break;
            }
            raise = next;
        }
        raise = std::floor(raise * 10.0 + 0.001) / 10.0;
        const auto now = play(raise);
        afterRms.push_back(now.rmsDb);
        std::printf("%-13s %-36s %6.1f %8.1f %8.1f %8.1f %8.1f %7.1f\n", genre.toRawUTF8(), name.toRawUTF8(), base, was.rmsDb, now.rmsDb,
                    now.peakDb, barePeak + raise, raise);
        if (raise >= 0.05)
        {
            inc << "{ \"" << genre << "\", \"" << name << "\", " << juce::String(raise, 1) << "f },\n";
            ++rows;
        }
    }
    std::sort(afterRms.begin(), afterRms.end());
    if (!afterRms.empty())
        std::printf("%d programmes, %d raised, rms after: min %.1f median %.1f max %.1f\n", static_cast<int>(afterRms.size()), rows,
                    afterRms.front(), afterRms[afterRms.size() / 2], afterRms.back());
    return outInc.replaceWithText(inc) ? 0 : 1;
}

int checkPluginLevels(double target)
{
    using namespace bbg;
    int failures = 0;
    const auto check = [&](bool ok, const juce::String& what)
    {
        std::printf("[%s] %s\n", ok ? "ok" : "FAIL", what.toRawUTF8());
        if (!ok)
            ++failures;
    };
    const auto& shipped = Bass808Processor::programs();
    const auto raw = Bass808Processor::buildPrograms(false);
    check(shipped.size() == raw.size(), "the level table adds and removes no programme");
    bool names = shipped.size() == raw.size(), outside = true, below = true;
    std::vector<double> rms;
    int worstIndex = -1;
    double worstPeak = -120.0;
    for (size_t i = 0; names && i < shipped.size(); ++i)
    {
        names &= std::string(shipped[i].genre) == raw[i].genre && std::string(shipped[i].name) == raw[i].name;
        if (!isLevelFamily(shipped[i].genre))
            outside &= shipped[i].settings.gainDb == raw[i].settings.gainDb; // nothing outside the 808 family moves
        else
        {
            // as played: the bank holds a few Gains over the knob's +6 dB, which the plugin clamps
            below &= juce::jmin(6.0f, shipped[i].settings.gainDb) >= juce::jmin(6.0f, raw[i].settings.gainDb);
            const auto level = measureProgram(shipped[i].settings, shipped[i].sample, kLevelPhrase, 0.9f);
            const double peak = std::max(level.peakDb, measureProgram(shipped[i].settings, shipped[i].sample, kPeakPhrase, 1.0f).peakDb);
            rms.push_back(level.rmsDb);
            if (peak > worstPeak)
            {
                worstPeak = peak;
                worstIndex = static_cast<int>(i);
            }
        }
    }
    check(names, "programme order and names are the raw list's");
    check(outside, "every programme outside Trap / Rap / Drill / Utility keeps its Gain");
    check(below, "an 808 programme's played Gain only goes up");
    std::sort(rms.begin(), rms.end());
    const double median = rms.empty() ? -120.0 : rms[rms.size() / 2];
    const int near = static_cast<int>(std::count_if(rms.begin(), rms.end(), [&](double r) { return std::abs(r - target) <= 2.0; }));
    std::printf("808 family: %d programmes, rms min %.1f median %.1f max %.1f, within 2 dB of %.1f: %d, loudest peak %.2f (%s)\n",
                static_cast<int>(rms.size()), rms.empty() ? 0.0 : rms.front(), median, rms.empty() ? 0.0 : rms.back(), target, near, worstPeak,
                worstIndex >= 0 ? shipped[static_cast<size_t>(worstIndex)].name : "-");
    check(!rms.empty() && std::abs(median - target) <= 1.0, "the family's median level is the target within 1 dB");
    check(!rms.empty() && near * 10 >= static_cast<int>(rms.size()) * 8, "at least 80 % of the family is within 2 dB of the target");
    check(worstPeak <= -0.1, "no programme peaks over -0.1 dBFS");
    std::printf("%s\n", failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
}
