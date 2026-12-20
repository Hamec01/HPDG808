// One Warp per oscillator and the ADVANCED tab's wave window: `--warp-check [folder for the screenshots]`.
//   1 Off at any Amount, and every Warp at 0 %, render the plain oscillator bit for bit
//   2 each Warp at 25 / 60 / 100 % on every wave changes the sound, stays finite, adds no DC (< -30 dB)
//   3 aliasing: a steady warped saw, MIDI 29 .. 53: the energy off the note's harmonics < -45 dB
//   4 FM takes the next oscillator that is on, else its own sine
//   5 a project and a preset keep the Warp; a state from before it opens with Warp off
//   6 the window draws what the engine plays (the harmonics of both within 1.5 dB) and follows its knobs
#include <cmath>
#include <complex>
#include <cstdio>
#include <vector>

#include "Bass808/Bass808Editor.h"
#include "Bass808/Bass808Processor.h"
#include "Bass808/BassAdvanced.h"
#include "Bass808/BassAdvancedParams.h"
#include "Bass808/BassEngine.h"

namespace
{
using namespace bbg;
constexpr double kRate = 48000.0;

BassSettings sound(int wave, int warp, float amount)
{
    BassSettings s;
    s.engine = BassSettings::Advanced;
    auto& o = s.advOsc[0];
    o.on = true;
    o.wave = wave;
    o.table = 4;
    o.wtPos = 0.4f;
    o.levelDb = -6.0f;
    o.randomPhase = false;
    o.warp = warp;
    o.warpAmount = amount;
    s.advAmpEnv = { 1.0f, 300.0f, 1.0f, 50.0f };
    s.advCutoffA = 20000.0f;
    s.mode = BassSettings::Retrigger;
    return s;
}

// level of partial h of f0 over x (Blackman-Harris)
double partial(const float* x, int n, double hz)
{
    std::complex<double> sum, turn = 1.0;
    const auto step = std::polar(1.0, -2.0 * 3.14159265358979 * hz / kRate);
    for (int i = 0; i < n; ++i, turn *= step)
    {
        const double u = 2.0 * 3.14159265358979 * i / (n - 1);
        sum += turn * static_cast<double>(x[i]) * (0.35875 - 0.48829 * std::cos(u) + 0.14128 * std::cos(2.0 * u) - 0.01168 * std::cos(3.0 * u));
    }
    return std::abs(sum);
}

double rms(const float* x, int n)
{
    double sum = 0.0;
    for (int i = 0; i < n; ++i) sum += static_cast<double>(x[i]) * x[i];
    return std::sqrt(sum / n);
}

bool shoot(Bass808Editor& editor, const juce::File& file)
{
    file.deleteFile();
    juce::FileOutputStream stream(file);
    return stream.openedOk() && juce::PNGImageFormat().writeImageToStream(editor.createComponentSnapshot(editor.getLocalBounds(), true, 1.0f), stream);
}

void setValue(Bass808Processor& p, const char* id, float value)
{
    auto* parameter = p.apvts.getParameter(id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}
} // namespace

int checkWarp(const juce::File& shots)
{
    int failures = 0;
    const auto check = [&failures](bool ok, const char* what)
    {
        std::printf("[%s] %s\n", ok ? "ok" : "FAIL", what);
        failures += ok ? 0 : 1;
    };
    const auto render = [](const BassSettings& s, int note, double seconds = 0.6) { return BassEngine::renderNote(s, nullptr, note, seconds, kRate); };
    static const char* names[] { "Off", "FM", "Sync", "Fold", "PWM" };

    // 1
    bool same = true;
    for (int wave = 0; wave < BassSettings::AdvWavetable + 1; ++wave)
    {
        const auto plain = render(sound(wave, 0, 0.0f), 29, 0.2);
        same = same && plain == render(sound(wave, 0, 0.7f), 29, 0.2);
        for (int warp = 1; warp < 5; ++warp)
            same = same && plain == render(sound(wave, warp, 0.0f), 29, 0.2);
    }
    check(same, "1 Warp off or at 0 % is the plain oscillator, bit for bit");

    // 2
    bool sane = true, changed = true;
    double worstDc = -200.0;
    for (int wave = 0; wave < BassSettings::AdvWavetable + 1; ++wave)
    {
        const auto plain = render(sound(wave, 0, 0.0f), 29);
        const double level = rms(plain.data() + 4800, 14400);
        for (int warp = 1; warp < 5; ++warp)
            for (const float amount : { 0.25f, 0.6f, 1.0f })
            {
                const auto x = render(sound(wave, warp, amount), 29);
                const int period = static_cast<int>(std::lround(kRate / 43.6535)), n = 12 * period;
                double mean = 0.0, peak = 0.0, difference = 0.0;
                for (int i = 0; i < n; ++i)
                {
                    const auto v = x[static_cast<size_t>(4800 + i)];
                    sane = sane && std::isfinite(v);
                    mean += v / n;
                    peak = std::max(peak, static_cast<double>(std::abs(v)));
                    difference += std::pow(v - plain[static_cast<size_t>(4800 + i)], 2.0) / n;
                }
                const double db = 20.0 * std::log10(rms(x.data() + 4800, n) / level);
                const double dc = 20.0 * std::log10(std::abs(mean) / level + 1.0e-10);
                worstDc = std::max(worstDc, dc);
                const bool moves = std::sqrt(difference) > 0.03 * level;
                if (!moves || db < -9.0 || db > 6.0 || peak > 1.6 || dc > -30.0)
                    std::printf("   wave %d %s %.0f %%: level %+.1f dB, peak %.2f, difference %.3f, DC %.1f dB\n", wave, names[warp], amount * 100.0f, db, peak, std::sqrt(difference) / level, dc);
                changed = changed && moves;
                sane = sane && db > -9.0 && db < 6.0 && peak < 1.6;
            }
    }
    std::printf("   most DC %.1f dB\n", worstDc);
    check(changed, "2 every Warp changes every wave");
    check(sane && worstDc < -30.0, "2 and keeps its level, with no DC");

    // 3
    double worst = -200.0;
    for (int warp = 1; warp < 5; ++warp)
        for (const int note : { 29, 41, 53 })
            for (const float amount : { 0.3f, 0.8f })
            {
                const auto x = render(sound(BassSettings::AdvSaw, warp, amount), note, 1.2);
                const int n = 32768;
                const double f0 = 440.0 * std::exp2((note - 69) / 12.0);
                // the energy halfway between the partials over the whole band, against the partials
                double on = 0.0, off = 0.0;
                for (double h = 1.0; h * f0 < 20000.0; h += 1.0)
                {
                    on += std::pow(partial(x.data() + 9600, n, h * f0), 2.0);
                    off += std::pow(partial(x.data() + 9600, n, (h + 0.5) * f0), 2.0);
                    off += std::pow(partial(x.data() + 9600, n, (h + 0.27) * f0), 2.0);
                }
                const double db = 10.0 * std::log10((off + 1.0e-30) / on);
                worst = std::max(worst, db);
                if (db > -45.0)
                    std::printf("   %s %.0f %% note %d: %.1f dB between the partials\n", names[warp], amount * 100.0f, note, db);
            }
    std::printf("   most between the partials %.1f dB\n", worst);
    check(worst < -45.0, "3 no audible aliasing on bass notes");

    // 4
    auto fm = sound(BassSettings::AdvSine, BassSettings::WarpFm, 0.5f);
    const auto own = render(fm, 29);
    check(adv::fmSource(fm, 0) == -1, "4 FM alone uses its own sine");
    fm.advOsc[2].on = true;
    fm.advOsc[2].audible = false;
    fm.advOsc[2].octave = 1;
    fm.advOsc[2].randomPhase = false;
    check(adv::fmSource(fm, 0) == 2 && adv::fmSource(fm, 1) == 2 && adv::fmSource(fm, 2) == -1 && render(fm, 29) != own,
          "4 FM uses the next oscillator that is on");

    // 5
    {
        auto s = sound(BassSettings::AdvSaw, BassSettings::WarpSync, 0.37f);
        s.advOsc[2].warp = BassSettings::WarpPwm;
        juce::ValueTree tree("BassSettings"), old("BassSettings");
        writeAdvancedSettings(tree, s);
        BassSettings back;
        readAdvancedSettings(tree, back);
        writeAdvancedSettings(old, sound(BassSettings::AdvSaw, 0, 0.0f));
        check(back.advOsc[0].warp == BassSettings::WarpSync && std::abs(back.advOsc[0].warpAmount - 0.37f) < 1.0e-4f
                  && back.advOsc[2].warp == BassSettings::WarpPwm && !old.hasProperty("advOscAWarp") && !old.hasProperty("advOscAWarpAmt"),
              "5 a preset keeps the Warp and writes nothing without one");

        Bass808Processor a, b;
        setValue(a, "advEngine", 1.0f);
        setValue(a, "advOscBWarp", static_cast<float>(BassSettings::WarpFold));
        setValue(a, "advOscBWarpAmt", 0.62f);
        juce::MemoryBlock state;
        a.getStateInformation(state);
        b.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        const auto kept = b.currentSettings().advOsc[1];
        // the same project without the new parameters, as an older version wrote it
        auto before = a.apvts.copyState();
        for (int i = before.getNumChildren(); --i >= 0;)
            if (before.getChild(i).getProperty("id").toString().contains("Warp"))
                before.removeChild(i, nullptr);
        Bass808Processor c;
        setValue(c, "advOscBWarp", static_cast<float>(BassSettings::WarpPwm));
        juce::MemoryBlock oldState;
        juce::AudioProcessor::copyXmlToBinary(*before.createXml(), oldState);
        c.setStateInformation(oldState.getData(), static_cast<int>(oldState.getSize()));
        check(kept.warp == BassSettings::WarpFold && std::abs(kept.warpAmount - 0.62f) < 0.002f, "5 a project keeps the Warp");
        check(c.currentSettings().advOsc[1].warp == 0 && c.currentSettings().advOsc[1].warpAmount == 0.0f, "5 an older project opens with Warp off");
    }

    // 6
    {
        bool matches = true;
        const double f0 = 440.0 * std::exp2((29 - 69) / 12.0);
        for (int warp = 0; warp < 5; ++warp)
        {
            const auto s = sound(BassSettings::AdvSaw, warp, 0.45f);
            const auto x = render(s, 29, 1.2);
            std::vector<float> cycle(2048);
            adv::oscillatorCycle(s, 0, f0, 0.3, true, cycle.data(), static_cast<int>(cycle.size()));
            double worstDb = 0.0, drawn1 = 0.0, played1 = 0.0;
            for (int h = 1; h <= 16; ++h)
            {
                std::complex<double> sum;
                for (size_t i = 0; i < cycle.size(); ++i)
                    sum += static_cast<double>(cycle[i]) * std::polar(1.0, -2.0 * 3.14159265358979 * h * static_cast<double>(i) / static_cast<double>(cycle.size()));
                const double drawn = std::abs(sum), played = partial(x.data() + 9600, 32768, h * f0);
                if (h == 1) { drawn1 = drawn; played1 = played; }
                const double a = 20.0 * std::log10(drawn / drawn1 + 1.0e-9), b = 20.0 * std::log10(played / played1 + 1.0e-9);
                if (std::max(a, b) > -30.0)
                    worstDb = std::max(worstDb, std::abs(a - b));
            }
            std::printf("   %s: the drawn harmonics within %.2f dB of the played ones\n", names[warp], worstDb);
            matches = matches && worstDb < 1.5;
        }
        check(matches, "6 the window draws what the engine plays");
    }
    if (shots != juce::File())
    {
        shots.createDirectory();
        Bass808Processor p;
        p.prepareToPlay(kRate, 512);
        std::unique_ptr<Bass808Editor> editor(dynamic_cast<Bass808Editor*>(p.createEditor()));
        setValue(p, "advOscAOn", 1.0f);
        setValue(p, "advOscAWave", 2.0f);
        editor->showAdvanced(0);
        bool shot = shoot(*editor, shots.getChildFile("osc-a-classic.png"));
        setValue(p, "advEngine", 1.0f);
        for (int warp = 1; warp < 5; ++warp)
        {
            setValue(p, "advOscAWarp", static_cast<float>(warp));
            setValue(p, "advOscAWarpAmt", 0.45f);
            editor->showAdvanced(1);
            editor->showAdvanced(0);
            shot = shoot(*editor, shots.getChildFile("osc-a-" + juce::String(names[warp]).toLowerCase() + ".png")) && shot;
        }
        editor->showAdvanced(1);
        shot = shoot(*editor, shots.getChildFile("osc-b-off.png")) && shot;
        editor->showAdvanced(3);
        shot = shoot(*editor, shots.getChildFile("sub-filter.png")) && shot;
        check(shot, "6 the screenshots");
    }
    std::printf("%s\n", failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
}
