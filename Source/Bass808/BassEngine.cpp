#include "BassEngine.h"
#include "BassDrawWave.h"
#include "BassSettingsIO.h"
#include "BassFactoryData.h"

#include <utility>
#include <algorithm>
#include <limits>

#include "Audio/Synth808Voice.h"

namespace bbg
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kC2Hz = Synth808Voice::kC2Hz;
constexpr double kMaxSeconds = 8.0;      // without Sustain a note ends like the 8 s WAVs did
constexpr double kAutoRelease = 0.30;

// Male vowel formants F1-F3, Hz (Peterson & Barney): A, E, I, O, U.
constexpr std::array<std::array<double, 3>, 5> kVowels { {
    { 730.0, 1090.0, 2440.0 },
    { 530.0, 1840.0, 2480.0 },
    { 270.0, 2290.0, 3010.0 },
    { 570.0, 840.0, 2410.0 },
    { 300.0, 870.0, 2240.0 },
} };
constexpr std::array<double, 3> kFormantWeights { 1.0, 0.6, 0.3 };

double dbToGain(double db) { return std::pow(10.0, db / 20.0); }

double polyBlep(double t, double dt) noexcept
{
    if (t < dt)
    {
        t /= dt;
        return t + t - t * t - 1.0;
    }
    if (t > 1.0 - dt)
    {
        t = (t - 1.0) / dt;
        return t * t + t + t + 1.0;
    }
    return 0.0;
}

double saw(double t, double dt) noexcept { return 2.0 * t - 1.0 - polyBlep(t, dt); }

double wrap(double t) noexcept { return t - std::floor(t); }

// Synth layer gain: the peak of the 808 saturation for the oscillator's peak (1 + Sub, raised by Boost), both
// half-waves, put at 0.8 (as the pre-rendered WAVs were normalised).
float synthGainFor(const BassSettings& s)
{
    const double drive = juce::jmax(0.1f, s.drive);
    const double amplitude = (1.0 + juce::jlimit(0.0f, 1.0f, s.sub)) * std::pow(10.0, s.boostDb / 20.0);
    const double offset = std::tanh(drive * s.bias);
    const double up = std::tanh(drive * (amplitude + s.bias)) - offset;
    const double down = offset - std::tanh(drive * (s.bias - amplitude));
    const double peak = (1.0 - s.saturation) * amplitude + s.saturation * std::max(up, down) / std::tanh(drive);
    return static_cast<float>(0.8 / juce::jmax(0.05, peak));
}
} // namespace

// ------------------------------------------------------------------------------------------ presets
BassSettings luxuryBassSettings(int variant)
{
    // Production-engine fit, quality-lab/luxurytrap-2026-11/bass_fit.json.
    // Physical note pitch comes from MIDI/Hz, independently of DAW octave labels.
    BassSettings s;
    s.punchSemitones = 1.5f; s.punchMs = 12.0f; s.attackMs = 1.0f;
    s.clickDb = -60.0f; s.releaseMs = 20.0f; s.glideMs = 65.0f;
    s.mode = BassSettings::Legato;
    if (variant == 1)
    {
        s.drive = 4.45958f; s.bias = 0.067571f; s.saturation = 1.0f;
        s.toneHz = 355.449f; s.holdSeconds = 0.144486f; s.decaySeconds = 0.252716f;
    }
    else
    {
        s.drive = 4.00379f; s.bias = 0.049532f; s.saturation = 0.461339f;
        s.toneHz = 2675.24f; s.holdSeconds = 0.033223f; s.decaySeconds = 0.503637f;
    }
    return s;
}

namespace
{
struct PresetRow { const char* genre; const char* name; const char* settings; int factoryPatch = 0; };

const std::optional<BassPresetFile>& ownerFactoryPatch(int id)
{
    // Built once while constructing the bank, before processing audio. Voices retain these immutable buffers.
    static const auto bank = []
    {
        // ids 1-51: Boom Bap (Factory/BoomBap/BBnn; 49-51: three Dusty basses, 2026-12-22); ids 101-199: Trap (Factory/Trap/TRnn, id = 100 + nn: drawn waves,
        // no samples, 2026-12-20); ids 201-299: Techno (Factory/Techno/TCnn, id = 200 + nn: the Serum-built bank,
        // 2026-12-11, and drawn waves); ids 301-399: DnB (Factory/DnB/DNnn, id = 300 + nn: drawn waves, 2026-12-20)
        std::array<std::optional<BassPresetFile>, 399> result;
        for (int id = 1; id <= static_cast<int>(result.size()); ++id)
        {
            if ((id > 51 && id <= 100) || id == 200 || id == 300)
                continue;
            const auto name = juce::String(id <= 100 ? "BB" : id < 200 ? "TR" : id < 300 ? "TC" : "DN")
                            + juce::String(id <= 100 ? id : id % 100).paddedLeft('0', 2) + "_hpbass";
            int bytes = 0;
            const auto* data = BassFactoryData::getNamedResource(name.toRawUTF8(), bytes);
            if (data != nullptr && bytes > 0) result[static_cast<size_t>(id - 1)] = readBassPresetData(data, static_cast<size_t>(bytes));
        }
        return result;
    }();
    return bank[static_cast<size_t>(juce::jlimit(1, 399, id) - 1)];
}

// Full-chain calibration, not a single envelope for the entire bank. The drive
// and the wavetable already shape each note differently. G1 at 0.9 velocity:
// compare the first 100 ms with 750..850 ms. Level on the first second of G1/C2.
struct DarkContour { const char* name; float dropDb, gainDb; };
constexpr DarkContour darkContours[] {
    { "Dark Trap - Long Dark", 9.0f, 3.7f },
    { "Dark Trap - Long Dark Grit", 20.7f, 9.2f },
    { "Dark Trap - Long Warm Grit", 20.6f, 12.3f },
    { "Dark Trap - Dark", 8.7f, 9.7f },
    { "Dark Trap - Long Dark Clean", 14.0f, 3.5f },
    { "Dark Trap - Long Dark 2", 17.0f, 8.9f },
    { "Dark Trap - Long Warm", 11.0f, 8.7f },
    { "Dark Trap - Warm", 11.6f, 7.4f },
    { "Dark Trap - Karate Chop", 10.7f, 3.8f },
    { "Dark Trap - Day Prayer", 12.9f, 6.6f },
    { "Dark Trap - Night Boom", 6.1f, 4.9f },
    { "Dark Trap - Spun Knock", 9.2f, 4.6f },
    { "Dark Trap - Night Boom 2", 11.7f, 6.8f },
    { "Dark Trap - Spun Sub", 3.0f, 3.3f },
    { "Dark Trap - Spun Distort", 9.2f, 4.8f },
    { "Dark Trap - Rust Distort", 11.2f, 4.9f },
    { "Dark Trap - Rack Distort", 9.5f, 6.4f },
    { "Dark Trap - Subway Low", 14.3f, 4.9f },
    { "Dark Trap - Mad High", 12.9f, 6.3f },
    { "Dark Trap - Subway Low 2", 6.6f, 3.0f },
    { "Dark Trap - Tag Boom", 4.4f, 4.0f },
    { "Dark Trap - Dirty Sub", 13.8f, 4.9f },
    { "Dark Trap - Ringing Stone", 7.9f, 5.0f },
    { "Dark Trap - Heavy Fusion", 9.7f, 2.8f },
    { "Dark Trap - Cold Hold", 12.9f, 4.1f },
    { "Dark Trap - Deep Vault", 13.8f, 4.5f },
};

template <size_t N>
std::vector<BassPreset> readPresets(const PresetRow (&rows)[N])
{
    std::vector<BassPreset> list;
    list.reserve(N);
    for (const auto& row : rows)
    {
        juce::ValueTree tree("BassSettings");
        for (const auto& pair : juce::StringArray::fromTokens(row.settings, " ", ""))
            tree.setProperty(juce::Identifier(pair.upToFirstOccurrenceOf("=", false, false)),
                             pair.fromFirstOccurrenceOf("=", false, false).getDoubleValue(), nullptr);
        if (row.factoryPatch > 0)
        {
            const auto& patch = ownerFactoryPatch(row.factoryPatch);
            jassert(patch); // Boom Bap carries a sample and a Draw Wave; a Trap / Techno / DnB patch has no sample
            if (patch)
            {
                auto content = std::make_shared<BassPresetContent>();
                content->settings = bassSettingsToTree(patch->settings);
                if (patch->sample != nullptr)
                    content->sampleWav = std::make_shared<const juce::MemoryBlock>(patch->sample->toWavMemory());
                list.push_back({ row.genre, row.name, patch->settings, patch->sample, std::move(content) });
                continue;
            }
        }
        list.push_back({ row.genre, row.name, bassSettingsFromTree(tree), {} });
    }
    return list;
}
} // namespace

const std::vector<BassPreset>& bassPresets()
{
    // 205 sounds: the sound-matching fits to 1180 bass one-shots placed by genre and substyle, finished with the
    // master and levelled (tools/bass_presets.py, docs/audit/BASS808_FIT.md), the six MemphisTrap M808s, the eleven
    // DnB Dancefloor Sub / Mid / Stab presets, the owner's
    // two LuxuryTrap fits and four utility subs. The table is generated: change the script, not the .inc.
    static constexpr PresetRow rows[] {
#include "BassFactoryPresets.inc"
    };
    static constexpr PresetRow later[] {
#include "BassFactoryPresetsLater.inc"
    };
    static const auto table = []
    {
        auto list = readPresets(rows);
        for (auto& preset : readPresets(later))
            list.push_back(preset);
        // Shared finishing pass, after both the fitted rows and the drawn-wave patches
        // have been read. HPDG also selects patches by their serialized content.
        for (auto& preset : list)
        {
            if (juce::String(preset.genre) != "Trap") continue;
            const juce::String name(preset.name);
            auto& s = preset.settings;
            if (name.startsWith("Dark Trap - "))
            {
                const auto* curve = std::find_if(std::begin(darkContours), std::end(darkContours),
                    [&](const auto& entry) { return name == entry.name; });
                if (curve == std::end(darkContours)) continue;
                s.dropDb = curve->dropDb;
                s.dropMs = 480.0f;
                s.tailSeconds = 1.2f;
                s.gainDb = std::min(6.0f, curve->gainDb);
                s.masterMakeupDb = curve->gainDb - s.gainDb;
                if (name == "Dark Trap - Dark")
                {
                    s.boostDb = 5.0f;
                    s.decaySeconds = 1.2f;
                }
                s.masterLimit = true;
            }
            else if (name == "Memphis Trap - M808 Tight")
            {
                s.masterWeightDb = 5.0f;
                s.masterMakeupDb = 1.5f;
            }
            else if (name == "Memphis Trap - Tape Square" || name == "Memphis Trap - Straight Dirt")
            {
                s.advSubOn = true;
                s.advSubOctave = 0;
                s.advSubLevelDb = -2.0f;
                s.advOsc[0].levelDb = -10.0f;
                s.masterWeightDb = 1.0f;
                s.masterBodyDb = -3.0f;
                s.masterPresenceDb = -4.0f;
                s.gainDb = name == "Memphis Trap - Tape Square" ? -3.8f : -4.2f;
            }
            else if (name == "Rage Trap - Short Bright" || name == "Rage Trap - Bright Grit Punch")
            {
                s.masterWeightDb = 2.5f;
                s.masterBodyDb = -3.0f;
                s.masterPresenceDb = -4.0f;
                s.masterHarmonics = 0.12f;
            }
            else continue;
            if (preset.content)
            {
                auto content = std::make_shared<BassPresetContent>(*preset.content);
                content->settings = bassSettingsToTree(s);
                preset.content = std::move(content);
            }
        }
        return list;
    }();
    return table;
}

int laterBassPresetCount()
{
    static constexpr PresetRow later[] {
#include "BassFactoryPresetsLater.inc"
    };
    return static_cast<int>(std::size(later));
}

const std::vector<BassPreset>& retiredBassPresets()
{
    static constexpr PresetRow rows[] {
#include "BassRetiredPresets.inc"
    };
    static const auto table = readPresets(rows);
    return table;
}

// --------------------------------------------------------------------------------------- filters
void BassVoice::Biquad::lowPass(double rate, double hz, double q)
{
    const double w0 = 2.0 * kPi * juce::jlimit(10.0, 0.45 * rate, hz) / rate;
    const double alpha = std::sin(w0) / (2.0 * q), cosw = std::cos(w0), a0 = 1.0 + alpha;
    b0 = (1.0 - cosw) * 0.5 / a0;
    b1 = (1.0 - cosw) / a0;
    b2 = b0;
    a1 = -2.0 * cosw / a0;
    a2 = (1.0 - alpha) / a0;
}

void BassVoice::Biquad::highPass(double rate, double hz, double q)
{
    const double w0 = 2.0 * kPi * juce::jlimit(10.0, 0.45 * rate, hz) / rate;
    const double alpha = std::sin(w0) / (2.0 * q), cosw = std::cos(w0), a0 = 1.0 + alpha;
    b0 = (1.0 + cosw) * 0.5 / a0;
    b1 = -(1.0 + cosw) / a0;
    b2 = b0;
    a1 = -2.0 * cosw / a0;
    a2 = (1.0 - alpha) / a0;
}

void BassVoice::Svf::tick(double v0, double g, double k, double& low, double& band, double& high) noexcept
{
    const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
    const double v3 = v0 - ic2;
    const double v1 = a1 * ic1 + a2 * v3;
    const double v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.0 * v1 - ic1;
    ic2 = 2.0 * v2 - ic2;
    low = v2;
    band = v1;
    high = v0 - k * v1 - v2;
}

// ----------------------------------------------------------------------------------------- voice
void BassVoice::prepare(double newSampleRate)
{
    sampleRate = newSampleRate > 1000.0 ? newSampleRate : 48000.0;
    dcCoefficient = std::exp(-2.0 * kPi * 5.0 / sampleRate);
    phantomRelease = std::exp(-1.0 / (0.03 * sampleRate));
    grainLength = 2 * juce::jmax(16, static_cast<int>(0.0225 * sampleRate)); // 45 ms, even
    knobGlide = 1.0 - std::exp(-1.0 / (0.01 * sampleRate));
    drawFadeSamples = std::max(1, static_cast<int>(0.005 * sampleRate));
    advanced.prepare(sampleRate);
    active = false;
}

void BassVoice::setSettings(const BassSettings& newSettings, float newSynthGain)
{
    const DrawSource next { newSettings.drawWaveEnabled ? newSettings.drawnWave : nullptr, newSettings.drawWaveEnabled };
    if (!active)
    {
        drawFrom = {};
        drawTo = next;
        drawFadeRemaining = 0;
    }
    else if (drawFadeRemaining == 0 && (drawTo.enabled != next.enabled || drawTo.wave != next.wave))
    {
        drawFrom = drawTo;
        drawTo = next;
        drawFadeRemaining = drawFadeSamples;
    }
    settings = newSettings;
    synthGain = newSynthGain;
    if (settings.engine == BassSettings::Advanced)
        advanced.setSettings(settings);
    tanhDrive = std::tanh(static_cast<double>(settings.drive));
    tanhBias = std::tanh(static_cast<double>(settings.drive) * settings.bias);
    oscBGainTarget = settings.oscBLevelDb > BassSettings::kOscBOffDb
        ? 0.8 * dbToGain(juce::jlimit(BassSettings::kOscBOffDb, 0.0f, settings.oscBLevelDb)) : 0.0;
    oscBDecay = std::exp(-std::log(2.0) / (0.001 * juce::jlimit(5.0f, 2000.0f, settings.oscBDecayMs) * sampleRate));
    if (!active)
        return;
    ampDecay = std::exp(-std::log(2.0) / (juce::jmax(0.01f, settings.decaySeconds) * sampleRate));
    holdSamples = static_cast<std::int64_t>(juce::jmax(0.0f, settings.holdSeconds) * sampleRate);
    punchDecay = std::exp(-1.0 / (juce::jmax(0.1f, settings.punchMs) * 0.001 * sampleRate));
    filterEnvDecay = std::exp(std::log(0.1) / (juce::jmax(1.0f, settings.filterDecayMs) * 0.001 * sampleRate));
    updateNoteFilters();
    updateRegion();
}

void BassVoice::updateNoteFilters()
{
    const double hz = noteHz();
    toneOpen = settings.toneHz >= 15000.0f;
    if (!toneOpen)
    {
        static constexpr std::array<double, 4> qs { 0.54119610, 1.30656296, 0.54119610, 1.30656296 };
        const double cutoff = settings.toneHz * (hz / kC2Hz);
        for (size_t i = 0; i < tone.size(); ++i)
            tone[i].lowPass(sampleRate, cutoff, qs[i]);
    }
    if (settings.toneFallOct > 0.001f)
    {
        const double fall = std::max(1.5 * hz, 16.0 * hz * std::exp2(-settings.toneFallOct * static_cast<double>(elapsed) / sampleRate));
        fallCoefficient = 1.0 - std::exp(-2.0 * kPi * std::min(fall, 0.45 * sampleRate) / sampleRate);
    }
    if (std::abs(hz - phantomHz) > 0.002 * hz)
    {
        phantomBand.lowPass(sampleRate, 1.5 * hz, 0.707);
        phantomHz = hz;
    }
}

void BassVoice::updateRegion()
{
    if (sample == nullptr)
        return;
    const double n = static_cast<double>(sample->data.size());
    double s0 = juce::jlimit(0.0, 1.0, static_cast<double>(settings.sampleStart)) * n;
    double s1 = juce::jlimit(0.0, 1.0, static_cast<double>(settings.sampleEnd)) * n;
    if (s1 < s0 + 64.0)
    {
        s1 = std::min(n, s0 + 64.0);
        s0 = std::max(0.0, s1 - 64.0);
    }
    regionStart = s0;
    regionEnd = s1;
    // the loop: from the marker to the end, made a whole number of periods of the sample's pitch, so it
    // repeats without a step in the waveform
    const double marker = juce::jlimit(s0, s1 - 32.0, static_cast<double>(settings.sampleLoopStart) * n);
    double length = settings.sampleReverse ? marker - s0 : s1 - marker;
    if (sample->rootHz > 0.0)
    {
        const double period = sample->sampleRate / sample->rootHz;
        if (length > 1.5 * period)
            length = std::max(period, std::round(length / period) * period);
    }
    loopLength = juce::jlimit(2.0, s1 - s0, length);
    loopStart = s1 - loopLength;
    loopFade = juce::jmax(1.0, std::min(0.4 * loopLength, 0.01 * sample->sampleRate));
}

double BassVoice::readRegion(double position) const noexcept
{
    if (sample == nullptr || position < regionStart)
        return 0.0;
    const auto& data = sample->data;
    const int size = static_cast<int>(data.size());
    const auto at = [&](double p)
    {
        if (settings.sampleReverse)
            p = regionStart + regionEnd - 1.0 - p;
        const int i = static_cast<int>(std::floor(p));
        const double f = p - i;
        const auto x = [&](int k) { return static_cast<double>(data[static_cast<size_t>(juce::jlimit(0, size - 1, k))]); };
        const double y0 = x(i - 1), y1 = x(i), y2 = x(i + 1), y3 = x(i + 2);
        const double c1 = 0.5 * (y2 - y0);
        const double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
        const double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    };
    if (settings.sampleLoop && loopLength >= 2.0)
    {
        if (position >= regionEnd)
            position = loopStart + std::fmod(position - loopStart, loopLength);
        const double fadeFrom = regionEnd - loopFade;
        if (position > fadeFrom)
        {
            const double t = (position - fadeFrom) / loopFade;
            return (1.0 - t) * at(position) + t * at(position - loopLength);
        }
        return at(position);
    }
    if (position >= regionEnd - 1.0)
        return 0.0;
    const double endFade = 0.002 * sample->sampleRate, tail = regionEnd - position;
    return tail < endFade ? at(position) * tail / endFade : at(position);
}

void BassVoice::noteOn(double frequencyHz, float newVelocity, const BassSettings& newSettings, std::shared_ptr<const BassSample> newSample)
{
    sample = std::move(newSample);
    active = false;
    setSettings(newSettings, synthGain);
    baseHz = juce::jmax(1.0, frequencyHz);
    semitones = targetSemitones = 0.0;
    glideRemaining = 0;
    velocity = newVelocity;

    // Per attack, after oscillator drive. Slides and the old voice's choke keep their own curve.
    contour = 1.0;
    dropRemaining = settings.dropDb > 0.0f ? std::max(1, static_cast<int>(0.001 * settings.dropMs * sampleRate)) : 0;
    dropStep = dropRemaining > 0 ? dbToGain(-settings.dropDb / static_cast<double>(dropRemaining)) : 1.0;
    tailStep = dropRemaining > 0 ? std::exp(-std::log(2.0) / (settings.tailSeconds * sampleRate)) : 1.0;
    hit = dbToGain(settings.hitDb) - 1.0;
    hitStep = std::exp(-1.0 / (0.032 * sampleRate));

    phase = 0.0; // a zero crossing: no click
    phase2 = 0.25;
    phaseSub = 0.0;
    oscBPhase = 0.0;
    oscBEnvelope = 1.0;
    oscBGain = oscBGainTarget;
    oscBShape = juce::jlimit(0.0f, 1.0f, settings.oscBShape);
    oscBSustain = juce::jlimit(0.0f, 1.0f, settings.oscBSustain);
    amp = 1.0;
    swellGap = settings.swellDb > 0.01f ? 1.0 - dbToGain(-settings.swellDb) : 0.0;
    swellState = 1.0;
    swellDecay = std::exp(-1.0 / (juce::jmax(1.0f, settings.swellMs) * 0.001 * sampleRate));
    sustainNow = juce::jlimit(0.0f, 1.0f, settings.sustain);
    ampDecay = std::exp(-std::log(2.0) / (juce::jmax(0.01f, settings.decaySeconds) * sampleRate));
    holdSamples = static_cast<std::int64_t>(juce::jmax(0.0f, settings.holdSeconds) * sampleRate);
    punch = settings.punchSemitones;
    punchDecay = std::exp(-1.0 / (juce::jmax(0.1f, settings.punchMs) * 0.001 * sampleRate));
    boost = dbToGain(settings.boostDb) - 1.0;
    boostDecay = std::exp(-1.0 / (juce::jmax(20.0f, settings.punchMs) * 1.5e-3 * sampleRate));
    click = settings.clickDb > -59.5f ? dbToGain(settings.clickDb) : 0.0;
    clickDecay = std::exp(-1.0 / (0.004 * sampleRate)); // ~4 ms: a kick's beater, not a tone
    clickBand[0].highPass(sampleRate, 1500.0, 0.707);
    clickBand[1].lowPass(sampleRate, 6000.0, 0.707);
    for (auto& stage : clickBand)
        stage.clear();
    for (auto& stage : tone)
        stage.clear();
    fallState = 0.0;
    dcIn = dcOut = 0.0;

    elapsed = 0;
    attackSamples = juce::jmax(1, static_cast<int>(settings.attackMs * 0.001 * sampleRate));
    maxSamples = static_cast<std::int64_t>(kMaxSeconds * sampleRate);
    if (settings.engine == BassSettings::Advanced && (settings.advDrawA || settings.advSampleOn))
        maxSamples = std::numeric_limits<std::int64_t>::max() / 4; // held MIDI notes end at Note Off, not the legacy one-shot limit
    fadeRemaining = fadeTotal = 0;
    fadeFrom = recoverFrom = 1.0;
    recoverRemaining = recoverTotal = 0;

    filterEnv = 1.0;
    filterEnvDecay = std::exp(std::log(0.1) / (juce::jmax(1.0f, settings.filterDecayMs) * 0.001 * sampleRate));
    for (auto& f : svf)
        f.clear();
    for (auto& f : formant)
        f.clear();
    vowelLow.lowPass(sampleRate, 150.0, 0.707);
    vowelLow.clear();

    phantomEnvelope = phantomDcIn = phantomDcOut = 0.0;
    phantomHold = 0;
    phantomHz = 0.0;
    phantomBand.clear();

    updateRegion();
    contentPosition = regionStart;
    grains[0] = { regionStart, grainLength / 2, true }; // at the top of its window: the attack is not faded
    grains[1] = { regionStart, 0, true };
    sinceGrain = 0;
    nextGrain = 0;
    sampleAge = 0.0;

    updateNoteFilters();
    advancedStarted = advancedReleased = false; // the Advanced voice starts at its first sample (it needs the tempo)
    advancedNote = juce::jlimit(0, 127, static_cast<int>(std::lround(69.0 + 12.0 * std::log2(baseHz / 440.0))));
    advancedVelocity = newVelocity;
    layer = {};
    layerFolded = 0.0;
    active = true;
}

double BassVoice::fadeGain() const noexcept
{
    const auto ease = [](double r) { return r * r * (3.0 - 2.0 * r); };
    if (fadeTotal > 0)
        return fadeFrom * ease(static_cast<double>(fadeRemaining) / fadeTotal);
    if (recoverRemaining > 0)
        return recoverFrom + (1.0 - recoverFrom) * ease(1.0 - static_cast<double>(recoverRemaining) / recoverTotal);
    return 1.0;
}

void BassVoice::glideTo(double frequencyHz, int glideSamples, bool linearRate)
{
    if (!active)
        return;
    targetSemitones = 12.0 * std::log2(juce::jmax(1.0, frequencyHz) / baseHz);
    if (fadeTotal > 0)
    {
        // a continuation cancels the previous note's release: back to full from where it is, over 3 ms
        recoverFrom = fadeGain();
        recoverTotal = recoverRemaining = juce::jmax(1, static_cast<int>(0.003 * sampleRate));
    }
    fadeRemaining = fadeTotal = 0;
    if (glideSamples <= 0)
    {
        semitones = targetSemitones;
        glideRemaining = 0;
        updateNoteFilters();
        return;
    }
    glideRemaining = glideSamples;
    glideStep = (targetSemitones - semitones) / static_cast<double>(glideSamples);
    glideLinearRate = linearRate;
    glideRatio = std::exp2(semitones / 12.0);
    glideRatioStep = (std::exp2(targetSemitones / 12.0) - glideRatio) / static_cast<double>(glideSamples);
}

void BassVoice::noteOff(int fadeSamples)
{
    if (!active || (fadeTotal > 0 && fadeRemaining <= fadeSamples))
        return;
    fadeFrom = fadeGain(); // a shorter fade over a running one (a choke) starts where that one is
    recoverRemaining = 0;
    fadeTotal = fadeRemaining = juce::jmax(1, fadeSamples);
}

double BassVoice::classicOscillator(double dt) noexcept
{
    const double shape = juce::jlimit(0.0f, 1.0f, settings.shape);
    double osc = 0.0;
    switch (settings.wave)
    {
        case BassSettings::Triangle:
        {
            phase = wrap(phase + dt);
            const double w = 0.5 - 0.45 * shape;
            osc = phase < w ? -1.0 + 2.0 * phase / w : 1.0 - 2.0 * (phase - w) / (1.0 - w);
            break;
        }
        case BassSettings::Saw:
        {
            phase = wrap(phase + dt);
            osc = saw(phase, dt);
            if (shape > 0.001)
            {
                const double dt2 = dt * std::exp2(shape * 25.0 / 1200.0);
                phase2 = wrap(phase2 + dt2);
                osc = 0.5 * (osc + saw(phase2, dt2));
            }
            break;
        }
        case BassSettings::Square:
        {
            phase = wrap(phase + dt);
            const double width = 0.5 - 0.42 * shape;
            osc = (phase < width ? 1.0 : -1.0) + polyBlep(phase, dt) - polyBlep(wrap(phase - width + 1.0), dt);
            break;
        }
        case BassSettings::Reese:
        {
            // two saws (4 .. 50 cents apart): their beats are the Reese's movement
            const double half = (4.0 + 46.0 * shape) / 2400.0;
            const double dtA = dt * std::exp2(-half), dtB = dt * std::exp2(half);
            phase = wrap(phase + dtA);
            phase2 = wrap(phase2 + dtB);
            osc = 0.5 * (saw(phase, dtA) + saw(phase2, dtB));
            break;
        }
        default:
            phase = wrap(phase + dt);
            osc = std::sin(2.0 * kPi * phase + 2.5 * shape * std::sin(2.0 * kPi * phase)); // FM 1:1: the growl
            break;
    }
    return osc;
}

double BassVoice::synthSample(double level) noexcept
{
    const double seconds = static_cast<double>(elapsed) / sampleRate;
    const bool sequence = drawTo.enabled && drawTo.wave != nullptr && drawTo.wave->duration() > 0.0;
    const double ratio = sequence ? drawTo.wave->pitchRatio(seconds) : 1.0;
    const double dt = noteHz() * layer.pitch * std::exp2(punch / 12.0) * ratio / sampleRate;
    const bool bent = layer.bends(); // OSC A's Warp / PM on this sound (Advanced only)
    punch *= punchDecay;
    const bool fading = drawFadeRemaining > 0;
    double osc = 0.0;
    if (!drawTo.enabled || (fading && !drawFrom.enabled))
    {
        osc = classicOscillator(dt);
        if (bent)
            osc = adv::bentSynthWave(settings, nullptr, layer, phase, dt, seconds, phase2 - phase, &layerFolded);
    }
    else
        phase = wrap(phase + dt);
    if (sequence && seconds < drawTo.wave->frames().front().time)
        phase = 0.0;

    if (drawTo.enabled || fading)
    {
        const auto read = [&](const DrawSource& source)
        {
            if (!source.enabled)
                return osc;
            if (bent && source.wave != nullptr)
                return adv::bentSynthWave(settings, source.wave.get(), layer, phase, dt, seconds, 0.0, &layerFolded);
            return source.wave != nullptr ? source.wave->read(phase, dt, seconds) : 0.0;
        };
        const double target = read(drawTo);
        if (fading)
        {
            const double from = read(drawFrom);
            const double t = 1.0 - static_cast<double>(drawFadeRemaining) / drawFadeSamples;
            osc = from + (target - from) * (t * t * (3.0 - 2.0 * t));
            if (--drawFadeRemaining == 0)
                drawFrom = {};
        }
        else
            osc = target;
    }
    if (settings.sub > 0.001f)
    {
        phaseSub = wrap(phaseSub + (settings.subOctave == 1 ? dt : 0.5 * dt));
        osc += settings.sub * std::sin(2.0 * kPi * phaseSub);
    }

    const double x = (sequence ? 1.0 : level) * (1.0 + boost) * osc;
    boost *= boostDecay;
    const double drive = settings.drive;
    const double saturated = (std::tanh(drive * (x + settings.bias)) - tanhBias) / tanhDrive;
    double out = (1.0 - settings.saturation) * x + settings.saturation * saturated;
    if (!toneOpen)
        for (auto& stage : tone)
            out = stage.process(out);
    if (settings.toneFallOct > 0.001f)
        out = fallState += fallCoefficient * (out - fallState);
    const double dc = out - dcIn + dcCoefficient * dcOut;
    dcIn = out;
    dcOut = dc;
    return dc * synthGain;
}

double BassVoice::oscBSample(double level) noexcept
{
    constexpr double nyquist = 0.5;
    constexpr double fadeStart = 0.4;
    constexpr std::array<double, 7> soft { 0.72, 0.28, 0.0, 0.0, 0.0, 0.0, 0.0 };
    constexpr std::array<double, 7> hard { 0.08, 0.32, 0.08, 0.24, 0.10, 0.10, 0.08 };

    oscBGain += knobGlide * (oscBGainTarget - oscBGain);
    oscBShape += knobGlide * (juce::jlimit(0.0f, 1.0f, settings.oscBShape) - oscBShape);
    oscBSustain += knobGlide * (juce::jlimit(0.0f, 1.0f, settings.oscBSustain) - oscBSustain);
    const double dt = noteHz() * layer.pitch / sampleRate;
    oscBPhase = wrap(oscBPhase + dt);
    const double theta = 2.0 * kPi * oscBPhase;
    const double twiceCosine = 2.0 * std::cos(theta);
    double previous = 0.0;
    double partial = std::sin(theta);
    double sum = 0.0;
    for (size_t i = 0; i < soft.size(); ++i)
    {
        const double frequency = static_cast<double>(i + 2) * dt;
        if (frequency >= nyquist)
            break;
        const double next = twiceCosine * partial - previous;
        previous = partial;
        partial = next;
        const double fade = std::min(1.0, (nyquist - frequency) / (nyquist - fadeStart));
        const double weight = soft[i] + oscBShape * (hard[i] - soft[i]);
        sum += weight * partial * (fade * fade * (3.0 - 2.0 * fade));
    }

    return sum * oscBGain * level * (oscBSustain + (1.0 - oscBSustain) * oscBEnvelope);
}

double BassVoice::clickSample() noexcept
{
    // the kick-attack layer, added after the filter: a beater is not darkened by the bass's filter
    if (click <= 1.0e-5)
        return 0.0;
    noise = noise * 1664525u + 1013904223u;
    double burst = (static_cast<double>(noise >> 8) / 8388608.0 - 1.0) * click;
    for (auto& stage : clickBand)
        burst = stage.process(burst);
    click *= clickDecay;
    return 4.0 * burst * synthGain; // the band keeps about 1/4 of the noise's level
}

double BassVoice::sampleSample() noexcept
{
    if (sample == nullptr)
        return 0.0;
    const double sourceRatio = sample->sampleRate / sampleRate;
    const double root = sample->rootHz > 0.0 ? sample->rootHz : kC2Hz;
    const double pitch = (settings.sampleFollow ? noteHz() / root : 1.0) * layer.pitch
                         * std::exp2((settings.sampleTune + settings.sampleFine / 100.0) / 12.0) * sourceRatio;
    double value = 0.0;
    if (!settings.sampleLockTime && std::abs(settings.sampleStretch - 1.0f) < 0.001f)
    {
        value = readRegion(contentPosition);
        contentPosition += pitch;
    }
    else
    {
        // time and pitch apart: 45 ms grains read at the pitch, started every 22.5 ms from a position that
        // moves at the speed the length asks for (Hann windows at half overlap add up to 1)
        const double speed = (settings.sampleLockTime ? sourceRatio : pitch) / juce::jlimit(0.25f, 4.0f, settings.sampleStretch);
        if (++sinceGrain >= grainLength / 2)
        {
            sinceGrain = 0;
            double start = contentPosition;
            const auto& playing = grains[static_cast<size_t>(nextGrain ^ 1)];
            if (sample->rootHz > 0.0 && playing.on)
            {
                // start a whole number of the sample's periods away from where the playing grain reads: the two
                // overlap in phase (no beating, no lost cycles) - a known-period WSOLA
                const double period = sample->sampleRate / sample->rootHz;
                start = playing.position + std::round((contentPosition - playing.position) / period) * period;
            }
            grains[static_cast<size_t>(nextGrain)] = { start, 0, true };
            nextGrain ^= 1;
        }
        for (auto& grain : grains)
        {
            if (!grain.on)
                continue;
            const double window = 0.5 - 0.5 * std::cos(2.0 * kPi * grain.age / grainLength);
            value += window * readRegion(grain.position);
            grain.position += pitch;
            if (++grain.age >= grainLength)
                grain.on = false;
        }
        contentPosition += speed;
    }
    // a start inside the waveform does not click (1 ms); nor a file whose first sample is not at zero (many
    // cut 808s: their first sample was a step, Tests/Sub808CrackleLab.cpp), eased in over 0.5 ms
    const double fadeIn = (regionStart > 0.5 ? 0.001 : 0.0005) * sampleRate;
    if (sampleAge < fadeIn)
        value *= 0.5 - 0.5 * std::cos(kPi * sampleAge / fadeIn);
    sampleAge += 1.0;
    return settings.sampleInvert ? -value : value;
}

double BassVoice::filterSample(double x, double lfo) noexcept
{
    const double env = filterEnv;
    filterEnv *= filterEnvDecay;
    const auto type = settings.filterType;
    if (type != BassSettings::Vowel && settings.cutoffHz >= 19999.0f && settings.filterEnvOct == 0.0f && settings.lfoDepth == 0.0f)
        return x;
    double low = 0.0, band = 0.0, high = 0.0;
    if (type == BassSettings::Vowel)
    {
        const double position = juce::jlimit(0.0, 4.0, settings.vowel + settings.filterEnvOct * env + settings.lfoDepth * lfo);
        const int i = std::min(3, static_cast<int>(position));
        const double f = position - i;
        const double k = 1.0 / (5.0 + 15.0 * settings.resonance);
        double y = 0.7 * vowelLow.process(x); // the sub stays under the vowel
        for (size_t n = 0; n < formant.size(); ++n)
        {
            const double hz = kVowels[static_cast<size_t>(i)][n] * (1.0 - f) + kVowels[static_cast<size_t>(i + 1)][n] * f;
            const double g = std::tan(kPi * std::min(hz, 0.45 * sampleRate) / sampleRate);
            formant[n].tick(x, g, k, low, band, high);
            y += 4.0 * kFormantWeights[n] * band * k;
        }
        return y;
    }
    const double cutoff = juce::jlimit(16.0, 0.45 * sampleRate,
                                       settings.cutoffHz * std::exp2(settings.filterKey * std::log2(noteHz() / kC2Hz)
                                                                     + settings.filterEnvOct * env + settings.lfoDepth * lfo));
    const double g = std::tan(kPi * cutoff / sampleRate);
    const double k = 1.41421356 * (1.0 - settings.resonance) + 0.06 * settings.resonance;
    svf[0].tick(x, g, k, low, band, high);
    switch (type)
    {
        case BassSettings::LP24:
        {
            const double first = low;
            svf[1].tick(first, g, 1.41421356, low, band, high);
            return low;
        }
        case BassSettings::HP12: return high;
        case BassSettings::BP: return band * k;
        default: return low;
    }
}

double BassVoice::contourGain() noexcept
{
    const double gain = contour * (1.0 + hit);
    if (dropRemaining > 0)
    {
        contour *= dropStep;
        --dropRemaining;
    }
    else
        contour *= tailStep;
    hit = hit > 1.0e-9 ? hit * hitStep : 0.0;
    return gain;
}

void BassVoice::render(float* out, const float* lfo, int numSamples)
{
    const double synthLevel = settings.synthLevelDb > -59.5f ? dbToGain(settings.synthLevelDb) : 0.0;
    const bool oscBActive = oscBGainTarget > 0.0 || oscBGain > 1.0e-7;
    const double sampleLevel = sample != nullptr && settings.sampleLevelDb > -59.5f ? dbToGain(settings.sampleLevelDb) : 0.0;
    // a sustain turned while the note sounds (the lane's LENGTH) glides there in ~10 ms instead of jumping
    const double sustain = juce::jlimit(0.0f, 1.0f, settings.sustain);
    const double handoff = settings.handoffMs * 0.001 * sampleRate;
    const double handoffFade = juce::jmax(0.005 * sampleRate, 0.5 * handoff);
    for (int i = 0; i < numSamples && active; ++i)
    {
        if (glideRemaining > 0)
        {
            if (--glideRemaining <= 0)
                semitones = targetSemitones;
            else if (glideLinearRate)
                semitones = 12.0 * std::log2(glideRatio += glideRatioStep);
            else
                semitones += glideStep;
            updateNoteFilters();
        }
        if (settings.toneFallOct > 0.001f && (elapsed & 31) == 0 && glideRemaining <= 0)
            updateNoteFilters(); // Tone Fall: its low-pass closes as the note goes on
        sustainNow += knobGlide * (sustain - sustainNow);
        const double level = sustainNow + (1.0 - sustainNow) * amp;
        if (drawTo.enabled && drawTo.wave != nullptr && drawTo.wave->duration() > 0.0
            && elapsed >= static_cast<std::int64_t>(drawTo.wave->duration() * sampleRate) && fadeTotal == 0)
            noteOff(std::max(1, static_cast<int>(0.005 * sampleRate)));
        if (elapsed >= holdSamples)
            amp *= ampDecay;

        double toSample = 1.0, toSynth = 1.0;
        if (handoff > 0.0 && sampleLevel > 0.0)
        {
            const double t = static_cast<double>(elapsed) - handoff;
            const double x = juce::jlimit(0.0, 1.0, t / handoffFade);
            toSample = std::cos(0.5 * kPi * x); // equal power
            toSynth = std::sin(0.5 * kPi * x);
        }
        if (synthLevel <= 0.0 && !oscBActive && sample != nullptr && !settings.sampleLoop)
        {
            // only the sample sounds and it has played out: the note is over (a slide after it starts anew)
            const bool granular = settings.sampleLockTime || std::abs(settings.sampleStretch - 1.0f) >= 0.001f;
            if (contentPosition >= regionEnd + (granular ? static_cast<double>(grainLength) : 0.0))
            {
                active = false;
                break;
            }
        }
        double synth = synthLevel > 0.0 ? synthSample(level) * synthLevel : 0.0;
        if (oscBActive)
            synth += oscBSample(level);
        oscBEnvelope = oscBEnvelope > 1.0e-8 ? oscBEnvelope * oscBDecay : 0.0;
        const double played = sampleLevel > 0.0 ? sampleSample() * level * sampleLevel : 0.0;
        double mix = toSynth * synth + toSample * played;
        if (swellGap > 0.0)
        {
            // after the drive: the level rises, the tone stays (before it, the quieter start was also cleaner and
            // darker, and the attack's spectrum missed more: docs/audit/BASS808_FIT.md, runs D / E)
            mix *= 1.0 - swellGap * swellState;
            swellState *= swellDecay;
        }
        double y = filterSample(mix, lfo[i]);
        if (synthLevel > 0.0)
            y += toSynth * synthLevel * clickSample();

        if (settings.phantom > 0.001f)
        {
            // harmonics 2-5 of what is under 1.5 x the note: T_n(x / E) gives exactly harmonic n of a sine,
            // E (the peak envelope) keeps the level following the note
            const double lowBand = phantomBand.process(mix);
            const double magnitude = std::abs(lowBand);
            if (magnitude > phantomEnvelope)
            {
                phantomEnvelope = magnitude;
                phantomHold = static_cast<int>(1.1 * sampleRate / noteHz()); // a period: x / E stays the sine itself
            }
            else if (phantomHold > 0)
                --phantomHold;
            else
                phantomEnvelope *= phantomRelease;
            if (phantomEnvelope > 1.0e-6)
            {
                const double u = juce::jlimit(-1.0, 1.0, lowBand / phantomEnvelope), u2 = u * u;
                const double t2 = 2.0 * u2 - 1.0, t3 = u * (4.0 * u2 - 3.0);
                const double t4 = 8.0 * u2 * u2 - 8.0 * u2 + 1.0, t5 = u * (16.0 * u2 * u2 - 20.0 * u2 + 5.0);
                const double h = phantomEnvelope * settings.phantom * (0.55 * t2 + 0.45 * t3 + 0.3 * t4 + 0.2 * t5);
                const double dc = h - phantomDcIn + dcCoefficient * phantomDcOut;
                phantomDcIn = h;
                phantomDcOut = dc;
                y += dc;
            }
        }

        if (elapsed < attackSamples)
            y *= 0.5 - 0.5 * std::cos(kPi * static_cast<double>(elapsed) / attackSamples);
        if (sustain <= 0.0)
        {
            if (elapsed == maxSamples - static_cast<std::int64_t>(kAutoRelease * sampleRate))
                noteOff(static_cast<int>(kAutoRelease * sampleRate));
            if (elapsed > holdSamples && amp < 1.0e-5 && fadeTotal == 0)
                active = false;
        }
        ++elapsed;
        if (fadeTotal > 0)
        {
            if (fadeRemaining <= 0)
            {
                active = false;
                break;
            }
            // the release eased in and out (smoothstep): a straight fade began with a corner, which a driven
            // bus (DRIVE up to +24 dB, then its make-up) turned into a click (Tests/Sub808CrackleLab.cpp)
            y *= fadeGain();
            --fadeRemaining;
        }
        else if (recoverRemaining > 0)
        {
            y *= fadeGain();
            --recoverRemaining;
        }
        out[i] += static_cast<float>(inOscA ? y : y * contourGain()) * velocity;
    }
}

void BassVoice::renderAdvanced(float* sub, float* left, float* right, int numSamples, double tempo, const float* lfo)
{
    if (!active)
        return;
    const double synthLevel = settings.synthLevelDb > -59.5f ? dbToGain(settings.synthLevelDb) : 0.0;
    const double sampleLevel = sample != nullptr && settings.sampleLevelDb > -59.5f ? dbToGain(settings.sampleLevelDb) : 0.0;
    const double handoff = settings.handoffMs * 0.001 * sampleRate;
    const double handoffFade = juce::jmax(0.005 * sampleRate, 0.5 * handoff);
    advanced.setTempo(tempo);
    if (!advancedStarted)
    {
        advanced.start(advancedVelocity, advancedNote, tempo);
        advancedStarted = true;
    }
    if (settings.synthInA())
    {
        // OSC A is the whole Classic voice: render() steps the note (glide, envelope, release, its end) a sample at
        // a time; its velocity and release are taken over by the gain, which all oscillators share
        for (int i = 0; i < numSamples && active; ++i)
        {
            if (fadeTotal > 0 && !advancedReleased)
                advanced.release();
            advancedReleased = fadeTotal > 0;
            const double fade = fadeGain();
            layer = advanced.synthLayer(noteHz());
            const float played = std::exchange(velocity, 1.0f);
            float x = 0.0f;
            inOscA = true; // the Punch / Drop contour is every oscillator's: below, once
            render(&x, lfo + i, 1);
            inOscA = false;
            velocity = played;
            if (!active)
                break;
            const double synth = fade > 1.0e-6 ? x / fade : 0.0;
            float s = 0.0f, l = 0.0f, r = 0.0f;
            advanced.tick(noteHz(), played * fade, s, l, r, &synth);
            const float envelope = static_cast<float>(contourGain());
            sub[i] += s * envelope;
            left[i] += l * envelope;
            right[i] += r * envelope;
            if (advanced.finished())
                active = false;
        }
        return;
    }
    layer = {};
    for (int i = 0; i < numSamples && active; ++i)
    {
        if (glideRemaining > 0)
        {
            if (--glideRemaining <= 0)
                semitones = targetSemitones;
            else if (glideLinearRate)
                semitones = 12.0 * std::log2(glideRatio += glideRatioStep);
            else
                semitones += glideStep;
        }
        if (fadeTotal > 0 && !advancedReleased)
        {
            advanced.release();
            advancedReleased = true;
        }
        double gain = velocity;
        if (fadeTotal > 0)
        {
            if (fadeRemaining <= 0)
            {
                active = false;
                break;
            }
            gain *= fadeGain();
            --fadeRemaining;
        }
        else if (recoverRemaining > 0)
        {
            gain *= fadeGain();
            --recoverRemaining;
            advancedReleased = false;
        }
        float s = 0.0f, l = 0.0f, r = 0.0f;
        advanced.tick(noteHz(), gain, s, l, r);
        if (settings.advDrawA || settings.advSampleOn)
        {
            double toSynth = 1.0, toSample = 1.0;
            if (settings.advSampleOn && handoff > 0.0 && sampleLevel > 0.0)
            {
                const double t = juce::jlimit(0.0, 1.0, (static_cast<double>(elapsed) - handoff) / handoffFade);
                toSynth = std::sin(0.5 * kPi * t);
                toSample = std::cos(0.5 * kPi * t);
            }
            const double layerSynthGain = synthLevel * toSynth;
            s *= static_cast<float>(layerSynthGain);
            l *= static_cast<float>(layerSynthGain);
            r *= static_cast<float>(layerSynthGain);
            if (settings.advSampleOn && sample != nullptr && sampleLevel > 0.0)
            {
                const float played = static_cast<float>(sampleSample() * sampleLevel * advanced.layerGain() * toSample);
                l += played;
                r += played;
            }
        }
        const float envelope = static_cast<float>(contourGain());
        sub[i] += s * envelope;
        left[i] += l * envelope;
        right[i] += r * envelope;
        ++elapsed;
        if (advanced.finished() || elapsed >= maxSamples)
            active = false;
    }
}

// ---------------------------------------------------------------------------------------- engine
double BassEngine::noteHz(int note, float tuneSemitones)
{
    return 440.0 * std::pow(2.0, (note + tuneSemitones - 69.0) / 12.0);
}

BassSaturator::Params BassEngine::saturatorParams(const BassSettings& settings) noexcept
{
    BassSaturator::Params p;
    p.model = juce::jlimit(0, 6, settings.satModel);
    p.driveDb = settings.satDriveDb;
    p.harmonics = settings.satHarmonics;
    p.evenOdd = settings.satEvenOdd;
    p.mix = settings.satMix;
    return p;
}

void BassEngine::prepare(double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate > 1000.0 ? newSampleRate : 48000.0;
    chunkSize = juce::jlimit(16, 1024, maxBlockSize);
    for (auto& voice : voices)
        voice.prepare(sampleRate);
    saturator.prepare(sampleRate);
    busGain = dbToGain(settings.gainDb);
    busFade = 0;
    busLastOut = 0.0; // a fresh start: no glide from a previous sound's tail
    lfoBuffer.assign(static_cast<size_t>(chunkSize), 0.0f);
    advSub.assign(static_cast<size_t>(chunkSize), 0.0f);
    advLeft = advRight = advSub;
    advFx.prepare(sampleRate, chunkSize);
    advWasActive = false;
    heldCount = 0;
    sounding = -1;
    lfoPhase = 0.0;
    setSettings(settings);
}

void BassEngine::setSettings(const BassSettings& newSettings)
{
    settings = newSettings;
    const float synthGain = synthGainFor(settings);
    for (auto& voice : voices)
        voice.setSettings(settings, synthGain);
}

void BassEngine::setSample(std::shared_ptr<const BassSample> newSample)
{
    std::atomic_store(&sample, std::move(newSample));
}

std::shared_ptr<const BassSample> BassEngine::getSample() const
{
    return std::atomic_load(&sample);
}

double BassEngine::lfoHz() const noexcept
{
    static constexpr std::array<double, 9> beats { 0.0, 4.0, 2.0, 1.0, 0.5, 0.25, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0 };
    const int sync = juce::jlimit(0, 8, settings.lfoSync);
    return sync == 0 ? static_cast<double>(settings.lfoRateHz) : tempo / 60.0 / beats[static_cast<size_t>(sync)];
}

void BassEngine::startNote(int note, float velocity, bool fromHeldStack)
{
    auto& voice = voices[static_cast<size_t>(currentVoice)];
    const auto hz = noteHz(note, settings.tuneSemitones);
    const int mode = playMode();
    // HPDG's slides also catch a note in its release (its end can fall a sample before the next start),
    // as its old sample player did
    const bool joins = mode != BassSettings::Retrigger && voice.isActive() && (sounding >= 0 || modeOverride >= 0);
    if (joins)
    {
        // Legato / Glide: the note goes on, its pitch moves (an 808 slide)
        const float glide = modeOverride >= 0 ? glideOverrideMs : settings.glideMs;
        voice.glideTo(hz, mode == BassSettings::Glide ? static_cast<int>(glide * 0.001 * sampleRate) : 0, modeOverride >= 0);
    }
    else if (!fromHeldStack)
    {
        voice.noteOff(static_cast<int>(0.003 * sampleRate)); // mono: the previous note chokes, no click
        currentVoice = 1 - currentVoice;
        const float sensitivity = settings.velocity;
        voices[static_cast<size_t>(currentVoice)].noteOn(hz, 1.0f - sensitivity + sensitivity * velocity, settings, getSample());
        if (settings.lfoRetrigger)
            lfoPhase = 0.0;
    }
    else
    {
        return;
    }
    sounding = note;
}

void BassEngine::releaseNote(int note)
{
    int write = 0;
    for (int i = 0; i < heldCount; ++i)
        if (held[static_cast<size_t>(i)] != note)
            held[static_cast<size_t>(write++)] = held[static_cast<size_t>(i)];
    heldCount = write;
    if (note != sounding)
        return;
    if (heldCount > 0 && playMode() != BassSettings::Retrigger)
    {
        startNote(held[static_cast<size_t>(heldCount - 1)], lastVelocity, true); // back to the key still held
        return;
    }
    const float releaseMs = settings.engine == BassSettings::Advanced ? settings.advAmpEnv.releaseMs : settings.releaseMs;
    voices[static_cast<size_t>(currentVoice)].noteOff(juce::jmax(1, static_cast<int>(releaseMs * 0.001 * sampleRate)));
    sounding = -1;
}

void BassEngine::noteOn(int note, float velocity)
{
    noteOn(note, velocity, -1, 0.0f);
}

void BassEngine::noteOn(int note, float velocity, int mode, float glideMs)
{
    if (settings.engine == BassSettings::Advanced && settings.advMultibandFast
        && settings.advMultiband > 0.001f && !isActive())
        advFx.reset(); // the MIDI sample is exact; an idle FX tail can still span the host's previous block
    // A fresh layered patch starts at its saved level. The legacy path retains its exact gain glide.
    if ((settings.advDrawA || settings.advSampleOn) && !isActive())
        busGain = dbToGain(settings.gainDb);
    modeOverride = mode;
    glideOverrideMs = glideMs;
    releaseNote(note); // a repeated key moves to the top of the stack
    if (heldCount == static_cast<int>(held.size()))
    {
        std::move(held.begin() + 1, held.end(), held.begin());
        --heldCount;
    }
    held[static_cast<size_t>(heldCount++)] = note;
    lastVelocity = velocity;
    startNote(note, velocity, false);
}

void BassEngine::noteOff(int note)
{
    releaseNote(note);
}

void BassEngine::allNotesOff()
{
    heldCount = 0;
    sounding = -1;
    for (auto& voice : voices)
        voice.noteOff(static_cast<int>(0.003 * sampleRate));
}

void BassEngine::render(float* mono, int numSamples, float* side)
{
    for (int start = 0; start < numSamples; start += chunkSize)
        renderChunk(mono + start, std::min(chunkSize, numSamples - start), side != nullptr ? side + start : nullptr);
}

void BassEngine::processBusFilter(float* out, int n) noexcept
{
    // 24 dB / octave Butterworth (two state-variable stages: the biquads' response, but a cutoff that moves
    // under a sounding bass does not ring), the cutoff smoothed and set every 32 samples. Switching between
    // low-pass, high-pass and off (the knob through its middle) crossfades the filter heard so far into the
    // new one over 10 ms: a filter started from rest on a sounding bass, or one stopped, clicks.
    static constexpr std::array<double, 2> ks { 1.0 / 0.54119610, 1.0 / 1.30656296 };
    const double target = juce::jlimit(-1.0, 1.0, static_cast<double>(settings.busFilter));
    const double smoothing = std::exp(-32.0 / (0.02 * sampleRate));
    const int fadeLength = juce::jmax(32, static_cast<int>(0.01 * sampleRate));
    const auto run = [](std::array<BassVoice::Svf, 2>& stages, int kind, double g, double x) noexcept
    {
        if (kind == 0)
            return x;
        for (size_t i = 0; i < stages.size(); ++i)
        {
            double low = 0.0, band = 0.0, high = 0.0;
            stages[i].tick(x, g, ks[i], low, band, high);
            x = kind < 0 ? low : high;
        }
        return x;
    };
    for (int start = 0; start < n; start += 32)
    {
        busPosition = target + (busPosition - target) * smoothing;
        int kind = busPosition < 0.0 ? -1 : 1;
        if (std::abs(busPosition) < 1.0e-3 && std::abs(target) < 1.0e-3)
        {
            busPosition = 0.0;
            kind = 0;
        }
        const int end = std::min(n, start + 32);
        if (kind != busKind)
        {
            // from a silent bus there is nothing to fade (a note's start sounds as it always did)
            const bool silent = busLastOut < 1.0e-6;
            busFadeStages = busStages;
            busFadeKind = busKind;
            busFadeG = busG;
            busFade = silent ? 0 : fadeLength;
            for (auto& stage : busStages)
                stage.clear();
            busKind = kind;
        }
        if (busKind == 0 && busFade == 0)
        {
            busLastOut = std::abs(out[end - 1]);
            continue;
        }
        const double amount = std::abs(busPosition);
        const double hz = busKind < 0 ? 20000.0 * std::pow(200.0 / 20000.0, amount) : 20.0 * std::pow(400.0 / 20.0, amount);
        busG = std::tan(kPi * juce::jlimit(10.0, 0.45 * sampleRate, hz) / sampleRate);
        for (int i = start; i < end; ++i)
        {
            const double x = out[i];
            double y = run(busStages, busKind, busG, x);
            if (busFade > 0)
            {
                const double t = static_cast<double>(busFade) / fadeLength; // 1 -> 0
                y = t * run(busFadeStages, busFadeKind, busFadeG, x) + (1.0 - t) * y;
                --busFade;
            }
            out[i] = static_cast<float>(y);
        }
        busLastOut = std::abs(out[end - 1]);
    }
}

void BassEngine::processLowCut(float* out, int n, std::array<BassVoice::Svf, 2>& stages) noexcept
{
    // Off (0 Hz): untouched, so every sound without it renders as before. A preset value, not moved under a note.
    if (settings.lowCutHz <= 0.0f)
    {
        for (auto& stage : stages)
            stage.clear();
        return;
    }
    static constexpr std::array<double, 2> ks { 1.0 / 0.54119610, 1.0 / 1.30656296 }; // 24 dB / octave Butterworth
    const double g = std::tan(kPi * juce::jlimit(10.0, 0.45 * sampleRate, static_cast<double>(settings.lowCutHz)) / sampleRate);
    for (int i = 0; i < n; ++i)
    {
        double x = out[i];
        for (size_t k = 0; k < stages.size(); ++k)
        {
            double low = 0.0, band = 0.0, high = 0.0;
            stages[k].tick(x, g, ks[k], low, band, high);
            x = high;
        }
        out[i] = static_cast<float>(x);
    }
}

void BassEngine::renderChunk(float* out, int n, float* side)
{
    const bool wasActive = isActive() || busLastOut > 1.0e-6;
    std::fill(out, out + n, 0.0f);
    const bool synthInA = settings.synthInA(); // Advanced, its OSC A the Classic sound
    if (settings.engine != BassSettings::Advanced || synthInA)
    {
        const double step = lfoHz() / sampleRate;
        for (int i = 0; i < n; ++i)
        {
            lfoBuffer[static_cast<size_t>(i)] = static_cast<float>(std::sin(2.0 * kPi * lfoPhase));
            lfoPhase = wrap(lfoPhase + step);
        }
    }
    if (settings.engine == BassSettings::Advanced)
    {
        // the voices' sub and mids, the mids' FX (Low Cut among them), then the sum: mono = sub + mid,
        // side = the mids' stereo half
        const bool busy = isActive();
        if (!busy && !advWasActive && !synthInA) // (Classic's bus runs on in silence)
        {
            processBusFilter(out, n);
            return;
        }
        if (busy && !advWasActive && settings.advMultibandFast && settings.advMultiband > 0.001f)
            advFx.reset(); // a fresh Fast Attack after silence must not inherit block-dependent frozen detectors
        advWasActive = true;
        std::fill(advSub.begin(), advSub.begin() + n, 0.0f);
        std::fill(advLeft.begin(), advLeft.begin() + n, 0.0f);
        std::fill(advRight.begin(), advRight.begin() + n, 0.0f);
        for (auto& voice : voices)
            voice.renderAdvanced(advSub.data(), advLeft.data(), advRight.data(), n, tempo, lfoBuffer.data());
        advFx.process(advLeft.data(), advRight.data(), n, settings, !synthInA);
        double tail = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const auto l = advLeft[static_cast<size_t>(i)], r = advRight[static_cast<size_t>(i)];
            out[i] = advSub[static_cast<size_t>(i)] + 0.5f * (l + r);
            tail = std::max(tail, static_cast<double>(std::abs(l) + std::abs(r)));
        }
        if (!busy && tail < 1.0e-6)
            advWasActive = false; // the FX tails have died
        if (synthInA)
        {
            // Classic's own bus, in its order: the saturator, then the Low Cut (the side's is the same filter)
            saturator.process(out, n, saturatorParams(settings));
            processLowCut(out, n, lowCutStages);
            for (int i = 0; i < n; ++i)
                advSub[static_cast<size_t>(i)] = 0.5f * (advLeft[static_cast<size_t>(i)] - advRight[static_cast<size_t>(i)]);
            processLowCut(advSub.data(), n, lowCutSide);
        }
        processBusFilter(out, n);
        const double gain = dbToGain(settings.gainDb);
        if (!wasActive)
            busGain = gain;
        const double glide = 1.0 - std::exp(-1.0 / (0.01 * sampleRate));
        for (int i = 0; i < n; ++i)
        {
            busGain += glide * (gain - busGain);
            out[i] = static_cast<float>(out[i] * busGain);
            if (side != nullptr)
                side[i] += synthInA ? static_cast<float>(advSub[static_cast<size_t>(i)] * busGain)
                    : static_cast<float>(0.5 * (advLeft[static_cast<size_t>(i)] - advRight[static_cast<size_t>(i)]) * busGain);
        }
        return;
    }
    for (auto& voice : voices)
        voice.render(out, lfoBuffer.data(), n);

    saturator.process(out, n, saturatorParams(settings)); // off: the voices pass untouched
    processLowCut(out, n, lowCutStages);
    processBusFilter(out, n);
    // the level (the lane's GAIN, DRIVE's make-up) glides in ~10 ms while the bass sounds; silent, it is set
    const double gain = dbToGain(settings.gainDb);
    if (!wasActive)
        busGain = gain;
    if (busGain == gain)
    {
        const auto g = static_cast<float>(gain);
        for (int i = 0; i < n; ++i)
            out[i] *= g;
        return;
    }
    const double glide = 1.0 - std::exp(-1.0 / (0.01 * sampleRate));
    for (int i = 0; i < n; ++i)
    {
        busGain += glide * (gain - busGain);
        out[i] = static_cast<float>(out[i] * busGain);
    }
    if (std::abs(busGain - gain) < 1.0e-6 * gain)
        busGain = gain;
}

std::vector<float> BassEngine::renderNote(const BassSettings& noteSettings, std::shared_ptr<const BassSample> noteSample, int note,
                                          double seconds, double rate)
{
    BassEngine engine;
    engine.settings = noteSettings;
    engine.prepare(rate, 512);
    engine.setSample(std::move(noteSample));
    engine.noteOn(note, 1.0f);
    const int latency = engine.latencySamples();
    std::vector<float> buffer(static_cast<size_t>(seconds * rate) + static_cast<size_t>(latency), 0.0f);
    engine.render(buffer.data(), static_cast<int>(buffer.size()));
    buffer.erase(buffer.begin(), buffer.begin() + latency);
    return buffer;
}
} // namespace bbg
