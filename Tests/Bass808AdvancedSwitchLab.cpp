// The way from the SYNTH tab into ADVANCED: `--advanced-switch-check [folder for the screenshots]` (maintainer
// 2026-12-20: after Auto Draw nothing on ADVANCED did anything: the sound stayed on the Classic engine).
//   1 every Classic factory sound and a drawn sequence play on unchanged after enterAdvanced (difference < -80 dB)
//   2 a hand on any Advanced control of a Classic sound moves it into Advanced; every control changes the sound where
//     what it needs is on
//   3 an LFO gets its target on its own page, and it is heard
//   4 presets, projects and automation never switch the engine by themselves; a project keeps the switched sound
//   5 an Auto Draw into an Advanced sound is heard; a Wave picked by hand takes OSC A back
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

#include "Bass808/Bass808Editor.h"
#include "Bass808/Bass808Processor.h"
#include "Bass808/BassAdvancedParams.h"
#include "Bass808/BassDrawWave.h"
#include "Bass808/BassEngine.h"
#include "Bass808/BassMaster.h"

namespace
{
using namespace bbg;
constexpr double kRate = 48000.0;

// the sound as the plugin plays it, from silence: a note, a slide over it, its release
std::vector<float> play(const BassSettings& s, std::shared_ptr<const BassSample> sample, double seconds = 1.4, int at = 33)
{
    BassEngine engine;
    BassMaster master;
    engine.prepare(kRate, 512);
    master.prepare(kRate);
    engine.setSettings(s);
    engine.setSample(std::move(sample));
    engine.setTempo(140.0);
    const int blocks = static_cast<int>(seconds * kRate / 512.0);
    std::vector<float> out, mono(512), side(512), left(512), right(512);
    out.reserve(static_cast<size_t>(blocks) * 1024);
    for (int b = 0; b < blocks; ++b)
    {
        if (b == 0) engine.noteOn(at, 0.8f);
        if (b == blocks / 2) engine.noteOn(at + 5, 1.0f);
        if (b == blocks * 3 / 5) engine.noteOff(at);
        if (b == blocks * 4 / 5) engine.noteOff(at + 5);
        std::fill(side.begin(), side.end(), 0.0f);
        engine.render(mono.data(), 512, side.data());
        master.process(mono.data(), left.data(), right.data(), 512, s, s.engine == BassSettings::Advanced ? side.data() : nullptr);
        out.insert(out.end(), left.begin(), left.end());
        out.insert(out.end(), right.begin(), right.end());
    }
    return out;
}
std::vector<float> play(const Bass808Processor& p, double seconds = 1.4) { return play(p.currentSettings(), p.getSample(), seconds); }

// how far b is from a, dB under a's level
double differenceDb(const std::vector<float>& a, const std::vector<float>& b)
{
    double level = 1.0e-20, difference = 0.0;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i)
    {
        if (!std::isfinite(b[i])) return 999.0;
        level += static_cast<double>(a[i]) * a[i];
        difference += std::pow(static_cast<double>(a[i]) - b[i], 2.0);
    }
    return 10.0 * std::log10(difference / level + 1.0e-20);
}

void set(Bass808Processor& p, const juce::String& id, float value, bool byHand = false)
{
    auto* parameter = p.apvts.getParameter(id);
    if (byHand) parameter->beginChangeGesture();
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    if (byHand) parameter->endChangeGesture();
}

// another value of this control, far from the one it has
void turn(Bass808Processor& p, const juce::String& id)
{
    auto* parameter = p.apvts.getParameter(id);
    const float now = parameter->getValue();
    float next = now < 0.5f ? 0.8f : 0.2f;
    if (parameter->getNumSteps() < 64) // a choice or a switch: the next one
    {
        const float step = 1.0f / static_cast<float>(std::max(1, parameter->getNumSteps() - 1));
        next = now + step > 1.001f ? 0.0f : now + step;
    }
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost(next);
    parameter->endChangeGesture();
}

std::shared_ptr<const BassDrawWave> drawnSequence()
{
    std::vector<BassDrawWave::Frame> frames;
    for (int f = 0; f < 24; ++f)
    {
        BassDrawWave::Frame frame;
        frame.time = 0.025 * f;
        frame.hz = 55.0 * std::exp2(0.6 * std::exp(-f / 3.0));
        frame.gain = 0.9f;
        for (size_t i = 0; i < frame.points.size(); ++i)
        {
            const double t = 2.0 * 3.14159265358979 * static_cast<double>(i) / static_cast<double>(frame.points.size());
            frame.points[i] = static_cast<float>(0.7 * std::sin(t) + 0.2 * std::sin(2.0 * t + 0.1 * f) + 0.1 * std::sin(5.0 * t));
        }
        frames.push_back(frame);
    }
    return std::make_shared<const BassDrawWave>(std::move(frames), 2.0, 55.0);
}

void draw(Bass808Processor& p) // what Auto Draw leaves
{
    p.setDrawWave(drawnSequence());
    set(p, "oscADraw", 1.0f);
    set(p, "sustain", 1.0f);
    set(p, "punch", 0.0f);
}

juce::Component* named(juce::Component& root, const juce::String& name)
{
    if (root.getName() == name) return &root;
    for (auto* child : root.getChildren())
        if (auto* found = named(*child, name)) return found;
    return nullptr;
}

bool shoot(juce::Component& editor, const juce::File& file)
{
    file.deleteFile();
    juce::FileOutputStream stream(file);
    return stream.openedOk() && juce::PNGImageFormat().writeImageToStream(editor.createComponentSnapshot(editor.getLocalBounds(), true, 1.0f), stream);
}
} // namespace

int checkAdvancedSwitch(const juce::File& shots)
{
    int failures = 0;
    const auto check = [&failures](bool ok, const juce::String& what)
    {
        std::printf("[%s] %s\n", ok ? "ok" : "FAIL", what.toRawUTF8());
        failures += ok ? 0 : 1;
    };
    Bass808Processor p;
    p.setPlayConfigDetails(0, 2, kRate, 512);
    p.prepareToPlay(kRate, 512);
    const auto& programs = Bass808Processor::programs();

    // 1
    {
        double worst = -200.0;
        juce::String which;
        int count = 0;
        for (int i = 0; i < static_cast<int>(programs.size()); ++i)
        {
            if (programs[static_cast<size_t>(i)].settings.engine == BassSettings::Advanced) continue;
            p.applyPreset(i);
            const auto before = play(p, 0.9);
            p.enterAdvanced();
            const double db = p.currentSettings().synthInA() ? differenceDb(before, play(p, 0.9)) : 999.0;
            if (db > -80.0) std::printf("   %s: %.1f dB\n", programs[static_cast<size_t>(i)].name, db);
            if (db > worst) { worst = db; which = programs[static_cast<size_t>(i)].name; }
            ++count;
        }
        check(worst < -80.0, "1 " + juce::String(count) + " Classic sounds play on unchanged in Advanced (furthest: " + which + ", " + juce::String(worst, 1) + " dB)");
        p.newDrawPreset();
        draw(p);
        const auto before = play(p);
        p.enterAdvanced();
        const double db = differenceDb(before, play(p));
        check(db < -80.0, "1 so does an Auto Draw sequence (" + juce::String(db, 1) + " dB)");
    }

    // 2
    std::unique_ptr<juce::AudioProcessorEditor> base(p.createEditor());
    auto* editor = dynamic_cast<Bass808Editor*>(base.get());
    if (editor == nullptr) { check(false, "the editor opens"); return 1; }
    editor->showAdvanced(0);
    juce::StringArray quiet, stayed;
    {
        p.newDrawPreset();
        draw(p);
        int heard = 0;
        for (const auto& a : advancedParams())
        {
            const juce::String id = a.id;
            if (id == "advEngine" || id == "advSynthA") continue;
            p.newDrawPreset();
            draw(p);
            // what this control needs: its oscillator on, something it modulates, an effect's other half
            const auto need = [&p](const char* other, float v) { set(p, other, v); };
            set(p, "advEngine", 1.0f, true); // by hand, as the Engine box does
            if (id.startsWith("advOscB")) { need("advOscBOn", 1.0f); need("advOscBUnison", 3.0f); need("advOscBDetune", 0.3f); need("advOscBWarp", 2.0f); need("advOscBWarpAmt", 0.4f); need("advOscBRandPhase", 0.0f); }
            if (id.startsWith("advOscC")) { need("advOscCOn", 1.0f); need("advOscCUnison", 3.0f); need("advOscCDetune", 0.3f); need("advOscCWarp", 2.0f); need("advOscCWarpAmt", 0.4f); need("advOscCRandPhase", 0.0f); }
            if (id == "advOscBTable" || id == "advOscBWtPos") need("advOscBWave", static_cast<float>(BassSettings::AdvWavetable));
            if (id == "advOscCTable" || id == "advOscCWtPos") need("advOscCWave", static_cast<float>(BassSettings::AdvWavetable));
            if (id == "advOscAWarpAmt") need("advOscAWarp", 2.0f);
            if (id == "advOscAWarp") need("advOscAWarpAmt", 0.5f);
            if (id.startsWith("advOscAPm")) { need("advOscBOn", 1.0f); need("advOscAPm", 0.5f); need("advOscAPmFrom", 1.0f); }
            if (id.startsWith("advOscBPm")) { need("advOscCOn", 1.0f); need("advOscBPm", 0.5f); need("advOscBPmFrom", 2.0f); }
            if (id.startsWith("advOscCPm")) { need("advOscBOn", 1.0f); need("advOscCPm", 0.5f); need("advOscCPmFrom", 1.0f); }
            if (id.startsWith("advLfo") || id.startsWith("advMod"))
            {
                const juce::String n = id.substring(6, 7);
                const bool mod = id.startsWith("advMod") && n.containsOnly("12345678");
                const juce::String slot = "advMod" + (mod ? n : juce::String("1"));
                set(p, slot + "Src", id.startsWith("advLfo") ? static_cast<float>(BassSettings::ModLfo1 + n.getIntValue() - 1)
                                                          : mod ? static_cast<float>(BassSettings::ModLfo1) : static_cast<float>(BassSettings::ModModEnv));
                set(p, slot + "Dst", static_cast<float>(BassSettings::DestPitch));
                set(p, slot + "Amt", 0.4f);
                if (id.startsWith("advLfo") && (id.endsWith("Dot") || id.endsWith("Retrig"))) set(p, "advLfo" + n + "Sync", 4.0f);
                if (id.startsWith("advLfo") && id.endsWith("Peak")) set(p, "advLfo" + n + "Shape", 1.0f); // the triangle's
                if (id.startsWith("advLfo") && id.endsWith("Env")) set(p, "advLfo" + n + "Rate", 8.0f);
                if (mod) set(p, "advLfo2Rate", 5.0f); // the next source and target, as turn() picks them, differ
                if (id.endsWith("Dst")) set(p, slot + "Dst", static_cast<float>(BassSettings::DestOscAPitch));
            }
            if (id.startsWith("advEnvA") || id.startsWith("advFlt") || id.startsWith("advCut") || id.startsWith("advRes") || id.startsWith("advKey") || id.startsWith("advFenv") || id == "advDrive")
            {
                need("advCutA", 400.0f);
                need("advFltBOn", id == "advFltBOn" ? 0.0f : 1.0f);
                need("advCutB", 500.0f);
                if (id.startsWith("advFenv")) need("advEnvA", 0.6f);
            }
            if (id.startsWith("advMenv"))
            {
                set(p, "advMod1Src", static_cast<float>(BassSettings::ModModEnv));
                set(p, "advMod1Dst", static_cast<float>(BassSettings::DestPitch));
                set(p, "advMod1Amt", 0.4f);
            }
            if (id == "advAmpD") need("advAmpS", 0.3f);
            if (id.endsWith("envR")) { need("advAmpR", 400.0f); need("advFenvS", 1.0f); need("advMenvS", 1.0f); }
            if (id == "advWidth") { need("advOscBOn", 1.0f); need("advOscBUnison", 4.0f); need("advOscBDetune", 0.3f); need("advOscBSpread", 1.0f); }
            if (id.startsWith("advSub")) { need("advSubOn", id == "advSubOn" ? 0.0f : 1.0f); if (id == "advSubWarm") need("advSubWave", 0.0f); }
            if (id.startsWith("advFxDrv")) { need("advFxDrvModel", 1.0f); need("advFxDrvMix", 1.0f); need("advFxDrv", 6.0f); }
            if (id.startsWith("advFxShape")) { need("advFxShape", 1.0f); need("advFxShapeMix", 1.0f); need("advFxShapeDrv", 6.0f); }
            if (id.startsWith("advCho")) { need("advChoMix", 0.6f); need("advChoDepth", 0.5f); }
            if (id.startsWith("advMb")) need("advMb", 0.7f);
            if (id == "advMonoHz") need("advChoMix", 0.6f);
            if (id == "advEnvB") need("advFltBOn", 1.0f);
            const auto before = play(p, 0.9);
            turn(p, id);
            if (differenceDb(before, play(p, 0.9)) > -60.0) ++heard; else quiet.add(id);

            // the same control on the untouched Classic sound: it moves into Advanced at once
            p.newDrawPreset();
            draw(p);
            turn(p, id);
            if (!p.currentSettings().synthInA() && id != "advOscAWave" && id != "advOscATable" && id != "advOscAOn" && id != "advDrawA") stayed.add(id);
            if (p.currentSettings().engine != BassSettings::Advanced) stayed.addIfNotAlreadyThere(id);
        }
        // greyed out: OSC A's own wave while it plays the SYNTH tab, OSC C's PM; RETRIG needs a third note
        const juce::StringArray expected { "advOscAUnison", "advOscADetune", "advOscASpread", "advOscAShape", "advOscAPhase", "advOscARandPhase",
                                           "advOscAWtPos", "advOscCPmFrom", "advOscCPm", "advLfo1Retrig", "advLfo2Retrig", "advLfo3Retrig", "advLfo4Retrig" };
        auto unexpected = quiet;
        for (const auto& id : expected) unexpected.removeString(id);
        check(stayed.isEmpty(), "2 a hand on any control moves a Classic sound into Advanced " + stayed.joinIntoString(" "));
        check(unexpected.isEmpty(), "2 " + juce::String(heard) + " controls change the sound, " + juce::String(quiet.size()) + " are greyed out or need more notes "
              + unexpected.joinIntoString(" "));
    }

    // 3
    {
        p.newDrawPreset();
        draw(p);
        const auto before = play(p);
        auto* target = dynamic_cast<juce::ComboBox*>(named(*editor, "LFO target"));
        check(target != nullptr, "3 the LFO page has its target");
        if (target != nullptr)
        {
            target->setSelectedId(BassSettings::DestPitch + 1, juce::sendNotificationSync);
            const auto s = p.currentSettings();
            check(s.synthInA() && s.advMod[0].source == BassSettings::ModLfo1 && s.advMod[0].dest == BassSettings::DestPitch && differenceDb(before, play(p)) > -20.0,
                  "3 a target picked on it is heard at once, from Classic too");
            target->setSelectedId(1, juce::sendNotificationSync);
            check(differenceDb(before, play(p)) < -80.0, "3 Off gives the sound back");
        }
    }

    // 4
    {
        int classic = 0;
        while (programs[static_cast<size_t>(classic)].settings.engine == BassSettings::Advanced) ++classic;
        p.applyPreset(classic);
        set(p, "advOscBLevel", -12.0f);
        check(p.currentSettings().engine == BassSettings::Classic, "4 automation does not switch the engine");
        p.newDrawPreset();
        draw(p);
        turn(p, "advCutA");
        const auto before = play(p);
        juce::MemoryBlock state;
        p.getStateInformation(state);
        Bass808Processor q;
        q.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        check(q.currentSettings().synthInA() && differenceDb(before, play(q)) < -80.0, "4 a project keeps the switched sound");
        int moved = 0;
        for (int i = 0; i < static_cast<int>(programs.size()); ++i)
        {
            p.applyPreset(i);
            moved += p.currentSettings().engine != programs[static_cast<size_t>(i)].settings.engine || p.currentSettings().advSynthA ? 1 : 0;
        }
        check(moved == 0, "4 every preset opens on its own engine with the window open");
    }

    // 5
    {
        int advanced = -1;
        for (int i = 0; i < static_cast<int>(programs.size()) && advanced < 0; ++i)
            if (programs[static_cast<size_t>(i)].settings.engine == BassSettings::Advanced && programs[static_cast<size_t>(i)].settings.advOsc[0].on) advanced = i;
        p.applyPreset(advanced);
        const auto before = play(p);
        draw(p);
        p.playSynthInOscA();
        check(p.currentSettings().synthInA() && differenceDb(before, play(p)) > -20.0, "5 an Auto Draw into an Advanced sound is heard");
        const auto drawn = play(p);
        set(p, "advOscAWave", static_cast<float>(BassSettings::AdvSaw), true);
        check(!p.currentSettings().advSynthA && differenceDb(drawn, play(p)) > -20.0, "5 a Wave picked by hand takes OSC A back");
    }

    if (shots != juce::File())
    {
        shots.createDirectory();
        p.newDrawPreset();
        draw(p);
        bool ok = true;
        for (const int page : { 0, 4, 5 }) // as Classic: the hints
        {
            editor->showAdvanced(page);
            ok = shoot(*editor, shots.getChildFile("classic_" + juce::String(page) + ".png")) && ok;
        }
        turn(p, "advCutA");
        for (const int page : { 0, 2, 3, 4, 5, 6, 9 })
        {
            editor->showAdvanced(page);
            ok = shoot(*editor, shots.getChildFile("advanced_" + juce::String(page) + ".png")) && ok;
        }
        check(ok, "screenshots in " + shots.getFullPathName());
    }
    base.reset();
    std::printf("%s\n", failures == 0 ? "ADVANCED SWITCH: ALL PASS" : "ADVANCED SWITCH: FAILURES");
    return failures == 0 ? 0 : 1;
}
