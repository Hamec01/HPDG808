// Offline preparation uses HPDG808's own cycle extraction, resynthesis and preset format.
#include <cmath>
#include <algorithm>
#include <cstdio>
#include "Bass808/Bass808Preview.h"
#include "Bass808/Bass808Processor.h"
#include "Bass808/BassSettingsIO.h"
#include "Bass808/BassMaster.h"

using namespace bbg;

int checkOwnerBassEngine()
{
    constexpr double pi = 3.14159265358979323846;
    auto sample = std::make_shared<BassSample>();
    sample->rootHz = 440.0 * std::pow(2.0, (36.0 - 69.0) / 12.0);
    sample->sampleRate = 48000.0;
    sample->data.resize(12000);
    for (size_t i = 0; i < sample->data.size(); ++i)
        sample->data[i] = static_cast<float>(std::sin(2*pi*sample->rootHz*i/sample->sampleRate));
    BassDrawWave::Points points {};
    for (size_t i = 0; i < points.size(); ++i)
        points[i] = static_cast<float>(0.6*std::sin(2*pi*i/points.size()) + 0.18*std::sin(6*pi*i/points.size()));
    BassSettings settings;
    settings.engine = BassSettings::Advanced;
    settings.mode = BassSettings::Retrigger;
    settings.advAmpEnv = { 1, 200, 1, 30 };
    settings.advOsc[0].on = settings.advOsc[0].audible = true;
    settings.advOsc[0].levelDb = 0;
    settings.sampleLevelDb = -12;
    settings.sampleLoop = true;
    settings.sampleLoopStart = .2f;
    settings.handoffMs = 0;
    settings.drawWaveEnabled = true;
    settings.drawnWave = std::make_shared<const BassDrawWave>(points);
    const auto render = [&](const BassSettings& s, int note, double rate, int block, bool hasSample)
    {
        Bass808Processor processor;
        processor.setPlayConfigDetails(0, 2, rate, block);
        processor.setSampleDirect(hasSample ? sample : nullptr);
        processor.writeSettings(s);
        processor.prepareToPlay(rate, block);
        std::vector<float> result(static_cast<size_t>(rate));
        juce::AudioBuffer<float> audio(2, block);
        for (int at = 0; at < static_cast<int>(result.size()); at += block)
        {
            const int count = std::min(block, static_cast<int>(result.size()) - at);
            audio.setSize(2, count, false, false, true);
            juce::MidiBuffer midi;
            if (at == 0) midi.addEvent(juce::MidiMessage::noteOn(1, note, .8f), 0);
            const int off = static_cast<int>(.7 * rate);
            if (at <= off && at + count > off) midi.addEvent(juce::MidiMessage::noteOff(1, note), off - at);
            processor.processBlock(audio, midi);
            for (int i = 0; i < count; ++i) result[static_cast<size_t>(at+i)] = .5f*(audio.getSample(0,i)+audio.getSample(1,i));
        }
        return result;
    };
    const auto legacy = render(settings,36,48000,256,true);
    auto plain = settings;
    plain.drawnWave = nullptr;
    const auto noSample = render(plain,36,48000,256,false);
    if (legacy != noSample) { std::puts("FAIL legacy Advanced path changed"); return 1; }
    auto quiet = settings;
    quiet.advDrawA = quiet.advSampleOn = true;
    quiet.gainDb = -12.0f;
    const auto lower = render(quiet,36,48000,256,true);
    quiet.gainDb = -6.0f;
    const auto higher = render(quiet,36,48000,256,true);
    double gainError = 0.0;
    for (size_t i = 0; i < lower.size(); ++i)
        gainError = std::max(gainError, std::abs(higher[i] - lower[i]*std::pow(10.0,6.0/20.0)));
    if (gainError > 1e-6) { std::printf("FAIL initial gain linearity %.8f\n",gainError); return 6; }
    if (bassSettingsToTree(settings).hasProperty("advDrawA") || bassSettingsToTree(settings).hasProperty("advSampleOn"))
        return 2;
    int checked = 0;
    for (const bool sampleOnly : { false, true })
        for (const double rate : { 44100.0, 48000.0 })
            for (const int block : { 64, 256, 1024 })
                for (const int note : { 24, 36, 48 })
                {
                    auto s = settings;
                    s.advDrawA = true;
                    s.advSampleOn = sampleOnly;
                    s.synthLevelDb = sampleOnly ? -60.0f : -6.0f;
                    const auto audio = render(s,note,rate,block,true);
                    double first=-1,last=-1,energy=0,tail=0; int crossings=0;
                    for (size_t i=1;i<audio.size();++i)
                    {
                        if (!std::isfinite(audio[i])) return 3;
                        if (i > static_cast<size_t>(.9*rate)) tail=std::max(tail,static_cast<double>(std::abs(audio[i])));
                        if (i < static_cast<size_t>(.25*rate) || i > static_cast<size_t>(.6*rate)) continue;
                        energy += audio[i]*audio[i];
                        if (audio[i-1]<0 && audio[i]>=0)
                        {
                            const double at=i-1-audio[i-1]/static_cast<double>(audio[i]-audio[i-1]);
                            if (first<0) first=at;
                            last=at; ++crossings;
                        }
                    }
                    const double hz=(crossings-1)*rate/(last-first), expected=440*std::pow(2.0,(note-69.0)/12.0);
                    const double cents=1200*std::log2(hz/expected);
                    if (energy<1e-4 || tail>1e-5 || crossings<4 || !std::isfinite(cents) || std::abs(cents)>5)
                    { std::printf("FAIL layer %d sr %.0f block %d note %d: energy %.6f tail %.6f cents %.3f\n",sampleOnly,rate,block,note,energy,tail,cents); return 4; }
                    ++checked;
                }
    const BassDrawWave held({ { 0.0, sample->rootHz, 1.0f, points }, { .1, sample->rootHz, 1.0f, points } },.2,sample->rootHz);
    if (held.read(.2,.001,.3)!=0.0 || std::abs(held.readHeld(.2,.001,.3))<.01) return 5;
    Bass808Reference harmonicReference;
    harmonicReference.rate = 48000;
    harmonicReference.points.resize(31200);
    for (size_t i=0;i<harmonicReference.points.size();++i)
    {
        const double phase=2*pi*sample->rootHz*i/harmonicReference.rate;
        harmonicReference.points[i]=static_cast<float>(.1*std::sin(phase)+.5*std::sin(2*phase));
    }
    const auto harmonicWave=harmonicReference.resynthesize(sample->rootHz);
    if (!harmonicWave || harmonicWave->frames().size()<2) return 9;
    // Measure a complete body cycle, before the finite reference's possibly partial final period.
    const auto bodyFrame=std::find_if(harmonicWave->frames().begin(),harmonicWave->frames().end(),
                                    [](const auto& frame) { return frame.time>=.25; });
    if (bodyFrame==harmonicWave->frames().end()) return 9;
    const auto& cycle=bodyFrame->points;
    double fundamentalSin=0,fundamentalCos=0,secondSin=0,secondCos=0;
    for (size_t i=0;i<cycle.size();++i)
    {
        fundamentalSin+=cycle[i]*std::sin(2*pi*i/cycle.size());
        fundamentalCos+=cycle[i]*std::cos(2*pi*i/cycle.size());
        secondSin+=cycle[i]*std::sin(4*pi*i/cycle.size());
        secondCos+=cycle[i]*std::cos(4*pi*i/cycle.size());
    }
    if (std::hypot(secondSin,secondCos)<3*std::hypot(fundamentalSin,fundamentalCos))
    { std::puts("FAIL known-root resynthesis lost the source's dominant second harmonic"); return 10; }
    auto sustained = settings;
    sustained.advDrawA = sustained.advSampleOn = true;
    BassEngine engine;
    engine.prepare(48000,512);
    engine.setSettings(sustained);
    engine.setSample(sample);
    engine.noteOn(36,.8f);
    std::vector<float> longNote(9*48000);
    engine.render(longNote.data(),static_cast<int>(longNote.size()));
    double heldEnergy = 0;
    for (size_t i=8*48000;i<longNote.size();++i) heldEnergy+=longNote[i]*longNote[i];
    if (!engine.isActive() || heldEnergy<1e-3) return 7;
    engine.noteOff(36);
    std::vector<float> release(48000/4);
    engine.render(release.data(),static_cast<int>(release.size()));
    if (engine.isActive()) return 8;
    std::printf("PASS owner engine: %d layer/rate/buffer/note cases; legacy exact; finite reference / held frame isolated\n",checked);
    return 0;
}

int checkOwnerBassFactory()
{
    const auto& programs = Bass808Processor::programs();
    int other = -1, count = 0;
    for (size_t i = 0; i < programs.size(); ++i)
        if (juce::String(programs[i].genre) != "Boom Bap") { other = static_cast<int>(i); break; }
    if (other < 0) return 1;
    Bass808Processor processor;
    for (size_t i = 0; i < programs.size(); ++i)
    {
        const auto& preset = programs[i];
        if (juce::String(preset.genre) != "Boom Bap") continue;
        if (count < 48 && i != static_cast<size_t>(count)) return 2; // released slots 0–47 stay in place; later ones follow
        if (!preset.sample || !preset.settings.drawnWave || !preset.settings.advDrawA || !preset.settings.advSampleOn) return 3;
        processor.applyPreset(static_cast<int>(i));
        if (processor.getSample() != preset.sample) return 4;
        juce::MemoryBlock state;
        processor.getStateInformation(state);
        Bass808Processor restored;
        restored.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
        if (!restored.getSample() || restored.getSample()->rootHz != preset.sample->rootHz) return 5;
        restored.applyPreset(other);
        if (restored.getSample() != nullptr || restored.currentSettings().advSampleOn) return 6;
        processor.applyPreset(other);
        if (processor.getSample() != nullptr) return 7;
        ++count;
    }
    if (count != 51) return 8; // 48 of 2026-12-02 and the three Dusty basses of 2026-12-22
    processor.applyPreset(0);
    const auto explicitSample = processor.getSample();
    processor.setSampleDirect(explicitSample); // an explicitly chosen user sample keeps the established policy
    processor.applyPreset(other);
    if (processor.getSample() != explicitSample || processor.currentSettings().sampleLevelDb <= -59.5f) return 9;
    std::printf("PASS owner factory: %d original program slots, embedded waves/samples, exact roots, state and cross-genre sample ownership\n",count);
    return 0;
}

int makeOwnerBassPatches(const juce::File& manifest, const juce::File& out)
{
    const auto json = juce::JSON::parse(manifest.loadFileAsString());
    const auto* rows = json.getArray();
    if (rows == nullptr) return 1;
    out.createDirectory();
    for (const auto& row : *rows)
    {
        const auto source = juce::File(row["source"].toString());
        const auto reference = Bass808Reference::load(source);
        if (reference == nullptr) return 2;
        const double rootHz = static_cast<double>(row["rootHz"]);
        if (rootHz < 25.0 || rootHz > 200.0) return 3;
        Bass808Reference::Cycle cycle;
        if (!reference->findCycle(0.10, juce::jmin(0.23, reference->duration() - 0.10), cycle, rootHz))
        { std::fprintf(stderr,"No stable cycle: %s\n",source.getFullPathName().toRawUTF8()); return 4; }

        // Keep the real attack. After it, hold a phase-aligned loop extracted from the SAME sample.
        // The tail is played at the declared C root, so a later recorded note cannot enter the preset.
        const double rate = reference->rate;
        auto sample = std::make_shared<BassSample>();
        sample->sampleRate = rate;
        sample->rootHz = rootHz;
        sample->name = row["sampleName"].toString();
        sample->data.resize(static_cast<size_t>(0.65 * rate));
        double mean = 0.0, peak = 0.0;
        const auto begin = static_cast<size_t>(cycle.start * rate);
        const auto end = std::min(reference->points.size(), static_cast<size_t>((cycle.start + cycle.seconds) * rate));
        for (auto k = begin; k < end; ++k) mean += reference->points[k];
        mean /= static_cast<double>(std::max<size_t>(1, end - begin));
        for (auto k = begin; k < end; ++k) peak = std::max(peak, std::abs(reference->points[k] - mean));
        for (size_t i = 0; i < sample->data.size(); ++i)
        {
            const double seconds = static_cast<double>(i) / rate;
            double phase = (seconds - cycle.start) * rootHz;
            phase -= std::floor(phase);
            const double at = phase * BassDrawWave::kSize;
            const auto a = static_cast<size_t>(at) % BassDrawWave::kSize, b = (a + 1) % BassDrawWave::kSize;
            const double body = (cycle.points[a] + (at - std::floor(at)) * (cycle.points[b] - cycle.points[a])) * peak / 0.9;
            const double attack = i < reference->points.size() ? reference->points[i] : body;
            double fade = juce::jlimit(0.0, 1.0, (seconds - 0.12) / 0.08);
            fade = fade * fade * (3.0 - 2.0 * fade);
            sample->data[i] = static_cast<float>((1.0 - fade) * attack + fade * body);
        }
        float samplePeak = 0.0f;
        for (const auto x : sample->data) samplePeak = std::max(samplePeak, std::abs(x));
        if (samplePeak < 1.0e-6f) return 5;
        for (auto& x : sample->data) x /= samplePeak;
        // A very loud first transient must not force a quiet held bass. Use this instrument's own
        // clean gain-envelope compressor before baking the sample and its resynthesis, only when needed.
        const double bodyRatio = peak / samplePeak;
        if (bodyRatio < std::pow(10.0, -12.0 / 20.0))
        {
            BassSettings dynamics;
            dynamics.masterDynamics = -1.0f;
            dynamics.masterThresholdDb = static_cast<float>(std::max(-42.0, 20.0 * std::log10(std::max(1.0e-6, bodyRatio)) + 2.0));
            dynamics.masterReleaseMs = 65.0f;
            BassMaster master;
            master.prepare(rate);
            std::vector<float> left(sample->data.size()), right(sample->data.size());
            master.process(sample->data.data(), left.data(), right.data(), static_cast<int>(sample->data.size()), dynamics);
            samplePeak = 0.0f;
            for (size_t i = 0; i < sample->data.size(); ++i)
            {
                sample->data[i] = 0.5f * (left[i] + right[i]);
                samplePeak = std::max(samplePeak, std::abs(sample->data[i]));
            }
            for (auto& x : sample->data) x /= std::max(samplePeak, 1.0e-6f);
        }

        Bass808Reference prepared;
        prepared.points = sample->data;
        prepared.rate = rate;
        prepared.name = sample->name;
        const auto rebuilt = prepared.resynthesize(rootHz);
        if (rebuilt == nullptr) return 6;
        auto frames = rebuilt->frames();
        for (auto& frame : frames) frame.hz = rootHz;
        frames.front().time = 0.0;
        const auto lastAttack = std::find_if(frames.begin(), frames.end(), [](const auto& f) { return f.time >= 0.23; });
        if (lastAttack != frames.end()) frames.erase(lastAttack + 1, frames.end());
        const auto wave = std::make_shared<const BassDrawWave>(std::move(frames), prepared.duration(), rootHz);

        BassSettings settings;
        settings.engine = BassSettings::Advanced;
        settings.advDrawA = settings.advSampleOn = settings.drawWaveEnabled = true;
        settings.advOsc[0].on = true;
        settings.advOsc[0].audible = true;
        settings.advOsc[0].levelDb = 0.0f;
        settings.advOsc[0].octave = 0;
        settings.advAmpEnv = { 1.0f, 250.0f, 1.0f, 70.0f };
        settings.synthLevelDb = -3.0f;
        settings.sampleLevelDb = -12.0f;
        settings.sampleFollow = settings.sampleLoop = true;
        settings.sampleLoopStart = 0.5f;
        settings.handoffMs = 0.0f;
        settings.mode = BassSettings::Retrigger;
        settings.velocity = 0.3f;
        settings.gainDb = -12.0f;
        settings.masterSub = 1;
        settings.masterSubHz = 18.0f;
        settings.masterLimit = true;
        auto tree = bassSettingsToTree(settings);
        for (const auto& pair : juce::StringArray::fromTokens(row["settings"].toString(), " ", ""))
            if (pair.containsChar('='))
                tree.setProperty(juce::Identifier(pair.upToFirstOccurrenceOf("=", false, false)),
                                 pair.fromFirstOccurrenceOf("=", false, false).getDoubleValue(), nullptr);
        settings = bassSettingsFromTree(tree);
        settings.drawnWave = wave;
        const BassPresetFile preset { row["name"].toString(), settings, sample };
        const auto target = out.getChildFile(row["id"].toString() + ".hpbass");
        if (!writeBassPreset(target, preset)) return 7;
        std::printf("%s | %s | root %.6f Hz | %zu frames | %s\n", row["id"].toString().toRawUTF8(),
                    preset.name.toRawUTF8(), rootHz, wave->frames().size(), target.getFileName().toRawUTF8());
    }
    return 0;
}
