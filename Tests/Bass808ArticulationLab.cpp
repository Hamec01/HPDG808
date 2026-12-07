// The Preset Articulation Lab's renderer (Neurofunk P2, 2026-12-03): a patch through the whole plugin path (engine,
// master, side, Trio off) over a scripted host session, written as 32-bit float so headroom, clipping, NaN / Inf and
// DC are measured on what the plugin produced, not on a 24-bit file.
//
//   HPDG_Bass808Snapshot --adv-artic <spec.txt> <out folder>
//     spec: one render per line "name | settings | events | rate:block | bpm [| tail cap s]"
//       settings: a preset row ("advEngine=1 ...") or @<preset file>
//       events (beats, at the tempo map of the tempo events before them):
//         n:<note>:<start>:<length>[:<velocity 1..127>]   a note (default velocity 115, the 0.9 of --adv-render)
//         aoff:<beat>        MIDI all notes off (CC 123)          asnd:<beat>   all sound off (CC 120)
//         seek:<beat>:<ppq>  the host's transport jumps to ppq (the play head reports it from that block on)
//         tempo:<beat>:<bpm> the host's tempo from that beat on
//         set:<beat>:<parameter id>=<value>   automation: the parameter set to the value (plain units) at that block
//         sample:<beat>:<file>                a sample loaded into the patch (setSampleDirect) while it plays (spaces as %20)
//       rate 8000..768000 (an 8x offline reference at 44.1 / 48 kHz), block 16..4096
//       tail: after the last event the render goes on until 200 ms in a row stay under -90 dBFS, at most the cap
//       (default 4 s)
//   writes <out>/<name>.wav (float 32, stereo) and <out>/artic.tsv: samples, seconds, nan, inf, peak dBFS, DC of L / R
//   (mean), the tail end (seconds after the last event; -1: cut by the cap), render seconds and the real-time factor.
#include <cmath>
#include <cstdio>
#include "Bass808/Bass808Processor.h"
#include "Bass808/BassSample.h"
#include "Bass808/BassSettingsIO.h"

namespace
{
struct Event
{
    enum Kind { NoteOn, NoteOff, AllNotesOff, AllSoundOff, Seek, Tempo, Set, Sample } kind;
    double beat = 0.0;
    int note = 0, velocity = 115;
    double value = 0.0;
    juce::String text;
};

struct TempoMap
{
    std::vector<std::pair<double, double>> changes; // (beat, bpm), sorted, first at beat 0
    double secondsAt(double beat) const
    {
        double seconds = 0.0;
        for (size_t i = 0; i < changes.size(); ++i)
        {
            const double from = changes[i].first, to = i + 1 < changes.size() ? changes[i + 1].first : 1.0e12;
            if (beat <= from)
                break;
            seconds += (std::min(beat, to) - from) * 60.0 / changes[i].second;
        }
        return seconds;
    }
    double bpmAt(double beat) const
    {
        double bpm = changes.front().second;
        for (const auto& c : changes)
            if (c.first <= beat)
                bpm = c.second;
        return bpm;
    }
};

bbg::BassSettings rowSettings(const juce::String& row)
{
    juce::ValueTree tree("BassSettings");
    for (const auto& pair : juce::StringArray::fromTokens(row, " ", ""))
        if (pair.containsChar('='))
            tree.setProperty(juce::Identifier(pair.upToFirstOccurrenceOf("=", false, false)),
                             pair.fromFirstOccurrenceOf("=", false, false).getDoubleValue(), nullptr);
    return bbg::bassSettingsFromTree(tree);
}

struct Host : juce::AudioPlayHead
{
    double bpm = 174.0, ppq = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm(bpm);
        info.setTimeSignature(TimeSignature { 4, 4 });
        info.setPpqPosition(ppq);
        info.setIsPlaying(true);
        return info;
    }
};
} // namespace

int runArticulationRender(const juce::File& spec, const juce::File& out)
{
    using namespace bbg;
    out.createDirectory();
    juce::StringArray lines;
    lines.addLines(spec.loadFileAsString());
    juce::String table = "name\tsamples\tseconds\tnan\tinf\tpeak_dbfs\tdc_l\tdc_r\ttail_s\trender_s\trt_factor\n";
    int rendered = 0;
    for (const auto& raw : lines)
    {
        const auto line = raw.trim();
        if (line.isEmpty() || line.startsWithChar('#'))
            continue;
        const auto fields = juce::StringArray::fromTokens(line, "|", "");
        if (fields.size() < 5)
        {
            std::fprintf(stderr, "Bad line: %s\n", line.toRawUTF8());
            return 2;
        }
        const auto name = fields[0].trim();
        const auto format = juce::StringArray::fromTokens(fields[3].trim(), ":", "");
        const double rate = format[0].getDoubleValue();
        std::vector<int> blockSizes;
        int block = 0;
        for (const auto& value : juce::StringArray::fromTokens(format.size() > 1 ? format[1] : "512", ",", ""))
        {
            const int size = value.getIntValue();
            if (size < 16 || size > 4096) { std::fprintf(stderr, "Invalid block size\n"); return 2; }
            blockSizes.push_back(size);
            block = std::max(block, size);
        }
        const double bpm0 = fields[4].getDoubleValue();
        const double tailCap = fields.size() > 5 ? fields[5].getDoubleValue() : 4.0;
        if (rate < 8000.0 || rate > 768000.0 || block < 16 || block > 4096 || bpm0 < 20.0 || bpm0 > 400.0 || tailCap <= 0.0)
        {
            std::fprintf(stderr, "Bad format / bpm / tail: %s\n", line.toRawUTF8());
            return 2;
        }

        BassSettings settings;
        std::shared_ptr<const BassSample> patchSample;
        if (fields[1].trim().startsWithChar('@'))
        {
            const auto patch = readBassPreset(juce::File(fields[1].trim().substring(1)));
            if (!patch) { std::fprintf(stderr, "Cannot load patch: %s\n", fields[1].toRawUTF8()); return 1; }
            settings = patch->settings;
            patchSample = patch->sample;
        }
        else
            settings = rowSettings(fields[1]);

        // events; the tempo map first (note times depend on it)
        std::vector<Event> events;
        TempoMap map;
        map.changes.push_back({ 0.0, bpm0 });
        for (const auto& token : juce::StringArray::fromTokens(fields[2], " ", ""))
        {
            const auto p = juce::StringArray::fromTokens(token, ":", "");
            const auto kind = p[0];
            if (kind == "n" && p.size() >= 4)
            {
                Event on { Event::NoteOn, p[2].getDoubleValue() };
                on.note = p[1].getIntValue();
                on.velocity = p.size() > 4 ? juce::jlimit(1, 127, p[4].getIntValue()) : 115;
                Event off { Event::NoteOff, on.beat + p[3].getDoubleValue() };
                off.note = on.note;
                events.push_back(on);
                events.push_back(off);
            }
            else if ((kind == "aoff" || kind == "asnd") && p.size() >= 2)
                events.push_back({ kind == "aoff" ? Event::AllNotesOff : Event::AllSoundOff, p[1].getDoubleValue() });
            else if (kind == "seek" && p.size() >= 3)
            {
                Event e { Event::Seek, p[1].getDoubleValue() };
                e.value = p[2].getDoubleValue();
                events.push_back(e);
            }
            else if (kind == "tempo" && p.size() >= 3)
            {
                Event e { Event::Tempo, p[1].getDoubleValue() };
                e.value = p[2].getDoubleValue();
                events.push_back(e);
                map.changes.push_back({ e.beat, e.value });
            }
            else if (kind == "set" && p.size() >= 3 && p[2].containsChar('='))
            {
                Event e { Event::Set, p[1].getDoubleValue() };
                e.text = p[2].upToFirstOccurrenceOf("=", false, false);
                e.value = p[2].fromFirstOccurrenceOf("=", false, false).getDoubleValue();
                events.push_back(e);
            }
            else if (kind == "sample" && p.size() >= 3)
            {
                Event e { Event::Sample, p[1].getDoubleValue() };
                e.text = token.fromFirstOccurrenceOf(":", false, false).fromFirstOccurrenceOf(":", false, false).replace("%20", " ");
                events.push_back(e);
            }
            else
            {
                std::fprintf(stderr, "Bad event: %s\n", token.toRawUTF8());
                return 2;
            }
        }
        std::sort(map.changes.begin(), map.changes.end());
        // at one sample: note offs before note ons (a repeated note re-attacks), the rest in their written order
        std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b)
                         { return a.beat < b.beat || (a.beat == b.beat && a.kind == Event::NoteOff && b.kind != Event::NoteOff); });
        const auto sampleAt = [&](double beat) { return static_cast<juce::int64>(std::llround(map.secondsAt(beat) * rate)); };
        juce::int64 lastEvent = 0;
        for (const auto& e : events)
            lastEvent = std::max(lastEvent, sampleAt(e.beat));
        const auto cap = lastEvent + static_cast<juce::int64>(tailCap * rate);

        Bass808Processor bass;
        Host host;
        host.bpm = bpm0;
        bass.setPlayHead(&host);
        bass.setPlayConfigDetails(0, 2, rate, block);
        if (patchSample)
            bass.setSampleDirect(patchSample);
        bass.writeSettings(settings);
        bass.prepareToPlay(rate, block);

        std::vector<float> left, right;
        left.reserve(static_cast<size_t>(cap + block));
        right.reserve(left.capacity());
        juce::AudioBuffer<float> buffer(2, block);
        size_t next = 0;
        juce::int64 quietRun = 0, tailEnd = -1;
        const auto quietNeed = static_cast<juce::int64>(0.2 * rate);
        const float quietLevel = std::pow(10.0f, -90.0f / 20.0f);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        size_t blockIndex = 0;
        for (juce::int64 start = 0; start < cap;)
        {
            const int requested = blockSizes[blockIndex++ % blockSizes.size()];
            const int n = static_cast<int>(std::min<juce::int64>(requested, cap - start));
            juce::MidiBuffer midi;
            // block-rate host events (transport, tempo, automation, sample load) take effect from the block holding them
            for (; next < events.size() && sampleAt(events[next].beat) < start + n; ++next)
            {
                const auto& e = events[next];
                const int at = static_cast<int>(juce::jlimit<juce::int64>(0, n - 1, sampleAt(e.beat) - start));
                switch (e.kind)
                {
                    case Event::NoteOn: midi.addEvent(juce::MidiMessage::noteOn(1, e.note, static_cast<juce::uint8>(e.velocity)), at); break;
                    case Event::NoteOff: midi.addEvent(juce::MidiMessage::noteOff(1, e.note), at); break;
                    case Event::AllNotesOff: midi.addEvent(juce::MidiMessage::allNotesOff(1), at); break;
                    case Event::AllSoundOff: midi.addEvent(juce::MidiMessage::allSoundOff(1), at); break;
                    case Event::Seek: host.ppq = e.value; break;
                    case Event::Tempo: host.bpm = e.value; break;
                    case Event::Set:
                    {
                        bool found = false;
                        for (auto* parameter : bass.getParameters())
                            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter); ranged && ranged->getParameterID() == e.text)
                            {
                                ranged->setValueNotifyingHost(ranged->convertTo0to1(static_cast<float>(e.value)));
                                found = true;
                            }
                        if (!found) { std::fprintf(stderr, "No parameter: %s\n", e.text.toRawUTF8()); return 2; }
                        break;
                    }
                    case Event::Sample:
                    {
                        juce::String error;
                        const auto sample = BassSample::fromFile(juce::File(e.text), error);
                        if (!sample) { std::fprintf(stderr, "Cannot load sample %s: %s\n", e.text.toRawUTF8(), error.toRawUTF8()); return 1; }
                        bass.setSampleDirect(sample);
                        break;
                    }
                }
            }
            buffer.setSize(2, n, false, false, true);
            bass.processBlock(buffer, midi);
            // the transport moves on with the block (a seek sets where it is, not where it stays)
            host.ppq += n * host.bpm / (60.0 * rate);
            for (int i = 0; i < n; ++i)
            {
                const float l = buffer.getSample(0, i), r = buffer.getSample(1, i);
                left.push_back(l);
                right.push_back(r);
                const auto at = start + i;
                if (at >= lastEvent)
                {
                    quietRun = (std::abs(l) < quietLevel && std::abs(r) < quietLevel) ? quietRun + 1 : 0;
                    if (quietRun >= quietNeed && tailEnd < 0)
                        tailEnd = at - quietNeed + 1;
                }
            }
            if (tailEnd >= 0)
                break;
            start += n;
        }
        const double seconds = (juce::Time::getMillisecondCounterHiRes() - t0) * 0.001;
        const auto total = static_cast<int>(left.size());

        juce::int64 nans = 0, infs = 0;
        double peak = 0.0, sumL = 0.0, sumR = 0.0;
        for (int i = 0; i < total; ++i)
            for (const float x : { left[static_cast<size_t>(i)], right[static_cast<size_t>(i)] })
            {
                if (std::isnan(x)) ++nans;
                else if (std::isinf(x)) ++infs;
                else peak = std::max(peak, static_cast<double>(std::abs(x)));
            }
        for (int i = 0; i < total; ++i)
        {
            sumL += std::isfinite(left[static_cast<size_t>(i)]) ? left[static_cast<size_t>(i)] : 0.0f;
            sumR += std::isfinite(right[static_cast<size_t>(i)]) ? right[static_cast<size_t>(i)] : 0.0f;
        }
        const double tailSeconds = tailEnd >= 0 ? static_cast<double>(tailEnd - lastEvent) / rate : -1.0;
        table << name << "\t" << total << "\t" << juce::String(total / rate, 4) << "\t" << juce::String(nans) << "\t" << juce::String(infs) << "\t"
              << juce::String(20.0 * std::log10(std::max(1.0e-12, peak)), 3) << "\t" << juce::String(sumL / std::max(1, total), 7) << "\t"
              << juce::String(sumR / std::max(1, total), 7) << "\t" << juce::String(tailSeconds, 4) << "\t" << juce::String(seconds, 4) << "\t"
              << juce::String((total / rate) / std::max(1.0e-6, seconds), 1) << "\n";

        juce::AudioBuffer<float> all(2, total);
        for (int i = 0; i < total; ++i)
        {
            all.setSample(0, i, left[static_cast<size_t>(i)]);
            all.setSample(1, i, right[static_cast<size_t>(i)]);
        }
        const auto file = out.getChildFile(name + ".wav");
        file.deleteFile();
        juce::WavAudioFormat wav;
        if (auto stream = std::unique_ptr<juce::OutputStream>(file.createOutputStream()))
            if (auto writer = std::unique_ptr<juce::AudioFormatWriter>(wav.createWriterFor(stream.get(), rate, 2, 32, {}, 0)))
            {
                stream.release();
                writer->writeFromAudioSampleBuffer(all, 0, total);
            }
        ++rendered;
    }
    out.getChildFile("artic.tsv").replaceWithText(table);
    std::printf("%d renders -> %s\n", rendered, out.getFullPathName().toRawUTF8());
    return rendered > 0 ? 0 : 1;
}
