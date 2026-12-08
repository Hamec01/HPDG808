#include "Bass808Editor.h"

#include "Bass808/BassExport.h"
#include "Bass808/BassSettingsIO.h"
#include "BassPresetBrowser.h"

#include "UI/SketchTheme.h"

namespace bbg
{
namespace
{
using namespace b808;
using Item = Page::Item;

constexpr int kWidth = Bass808Editor::defaultWidth, kHeight = Bass808Editor::defaultHeight;
constexpr int kHeaderHeight = 64, kTabTop = 70, kTabHeight = 28, kScreenTop = 104, kScreenHeight = 262, kPageTop = 410;

bool isAudioFile(const juce::String& path)
{
    return juce::File(path).hasFileExtension("wav;aif;aiff;flac;mp3;ogg");
}

// The Advanced engine's controls (Bass Architecture 2.0): its own sub-tabs over the page area; ENGINE switches a sound
// between Classic and Advanced (every Advanced knob is silent while it is Classic).
class AdvancedPanel final : public juce::Component
{
public:
    explicit AdvancedPanel(juce::AudioProcessorValueTreeState& state)
    {
        const auto osc = [&state](const char* engineGroup, const char* title, const char* p) -> std::unique_ptr<Page>
        {
            // p: the oscillator's id prefix ("advOscA" ...); the ids are BassAdvancedParams' (stable)
            static std::vector<std::unique_ptr<juce::String>> keep; // the Page items hold const char*
            const auto id = [&](const char* suffix)
            {
                keep.push_back(std::make_unique<juce::String>(juce::String(p) + suffix));
                return keep.back()->toRawUTF8();
            };
            return std::make_unique<Page>(state, std::vector<Page::Group> {
                { engineGroup, 1, { { Item::Combo, "advEngine", "Engine" },
                                   { Item::Toggle, "advDrawA", "DRAW A" }, { Item::Toggle, "advSampleOn", "SAMPLE" } } },
                { title, 2, { { Item::Toggle, id("On"), "ON" }, { Item::Combo, id("Wave"), "Wave" }, { Item::Knob, id("Oct"), "Octave" },
                              { Item::Knob, id("Semi"), "Semi" }, { Item::Knob, id("Fine"), "Fine" }, { Item::Knob, id("Level"), "Level" },
                              { Item::Knob, id("Pan"), "Pan" }, { Item::Knob, id("Shape"), "Shape" },
                              { Item::Knob, id("Unison"), "Unison" }, { Item::Knob, id("Detune"), "Detune" },
                              { Item::Knob, id("Spread"), "Spread" }, { Item::Knob, id("Phase"), "Phase" },
                              { Item::Toggle, id("RandPhase"), "RANDOM" }, { Item::Combo, id("PmFrom"), "PM From" },
                              { Item::Knob, id("Pm"), "PM" }, { Item::Toggle, id("Audible"), "AUDIBLE" },
                              { Item::Combo, id("Table"), "Wavetable" }, { Item::Knob, id("WtPos"), "WT Pos" } } },
            });
        };
        pages.push_back(osc("ENGINE", "OSC A", "advOscA"));
        pages.push_back(osc("ENGINE", "OSC B", "advOscB"));
        pages.push_back(osc("ENGINE", "OSC C", "advOscC"));
        pages.push_back(std::make_unique<Page>(state, std::vector<Page::Group> {
            { "SUB", 2, { { Item::Toggle, "advSubOn", "ON" }, { Item::Combo, "advSubWave", "Wave" }, { Item::Knob, "advSubOct", "Octave" },
                          { Item::Knob, "advSubLevel", "Level" }, { Item::Knob, "advSubWarm", "Warm" },
                          { Item::Knob, "advSubH3", "3rd Harm" }, { Item::Knob, "advSubH5", "5th Harm" } } },
            { "NOISE", 1, { { Item::Knob, "advNoise", "Level" } } },
            { "FILTER A", 2, { { Item::Combo, "advFltAType", "Type" }, { Item::Knob, "advCutA", "Cutoff" }, { Item::Knob, "advResA", "Resonance" },
                               { Item::Knob, "advKeyA", "Key" }, { Item::Knob, "advEnvA", "Env" }, { Item::Knob, "advDrive", "Drive" } } },
            { "FILTER B", 2, { { Item::Toggle, "advFltBOn", "ON" }, { Item::Combo, "advFltBType", "Type" }, { Item::Knob, "advCutB", "Cutoff" },
                               { Item::Knob, "advResB", "Resonance" }, { Item::Toggle, "advFltPar", "PARALLEL" } } },
        }));
        pages.push_back(std::make_unique<Page>(state, std::vector<Page::Group> {
            { "AMP ENV", 2, { { Item::Knob, "advAmpA", "Attack" }, { Item::Knob, "advAmpD", "Decay" }, { Item::Knob, "advAmpS", "Sustain" },
                              { Item::Knob, "advAmpR", "Release" } } },
            { "FILTER ENV", 2, { { Item::Knob, "advFenvA", "Attack" }, { Item::Knob, "advFenvD", "Decay" }, { Item::Knob, "advFenvS", "Sustain" },
                                 { Item::Knob, "advFenvR", "Release" } } },
            { "MOD ENV", 2, { { Item::Knob, "advMenvA", "Attack" }, { Item::Knob, "advMenvD", "Decay" }, { Item::Knob, "advMenvS", "Sustain" },
                              { Item::Knob, "advMenvR", "Release" } } },
        }));
        {
            std::vector<Page::Group> groups;
            static const char* lfoIds[4][7] {
                { "advLfo1Shape", "advLfo1Rate", "advLfo1Sync", "advLfo1Retrig", "advLfo1Env", "advLfo1Dot", "advLfo1Peak" },
                { "advLfo2Shape", "advLfo2Rate", "advLfo2Sync", "advLfo2Retrig", "advLfo2Env", "advLfo2Dot", "advLfo2Peak" },
                { "advLfo3Shape", "advLfo3Rate", "advLfo3Sync", "advLfo3Retrig", "advLfo3Env", "advLfo3Dot", "advLfo3Peak" },
                { "advLfo4Shape", "advLfo4Rate", "advLfo4Sync", "advLfo4Retrig", "advLfo4Env", "advLfo4Dot", "advLfo4Peak" } };
            static const char* lfoTitles[4] { "LFO 1", "LFO 2", "LFO 3", "LFO 4" };
            for (int l = 0; l < 4; ++l)
                groups.push_back({ lfoTitles[l], 2, { { Item::Combo, lfoIds[l][0], "Shape" }, { Item::Knob, lfoIds[l][1], "Rate" },
                                                      { Item::Combo, lfoIds[l][2], "Sync" }, { Item::Toggle, lfoIds[l][3], "RETRIG" },
                                                      { Item::Toggle, lfoIds[l][4], "ENV" }, { Item::Toggle, lfoIds[l][5], "DOT" },
                                                      { Item::Knob, lfoIds[l][6], "Peak" } } });
            pages.push_back(std::make_unique<Page>(state, std::move(groups)));
        }
        static const char* modIds[8][3] { { "advMod1Src", "advMod1Dst", "advMod1Amt" }, { "advMod2Src", "advMod2Dst", "advMod2Amt" },
                                          { "advMod3Src", "advMod3Dst", "advMod3Amt" }, { "advMod4Src", "advMod4Dst", "advMod4Amt" },
                                          { "advMod5Src", "advMod5Dst", "advMod5Amt" }, { "advMod6Src", "advMod6Dst", "advMod6Amt" },
                                          { "advMod7Src", "advMod7Dst", "advMod7Amt" }, { "advMod8Src", "advMod8Dst", "advMod8Amt" } };
        static const char* modTitles[8] { "MOD 1", "MOD 2", "MOD 3", "MOD 4", "MOD 5", "MOD 6", "MOD 7", "MOD 8" };
        for (int half = 0; half < 2; ++half)
        {
            std::vector<Page::Group> groups;
            for (int m = half * 4; m < half * 4 + 4; ++m)
                groups.push_back({ modTitles[m], 2, { { Item::Combo, modIds[m][0], "Source" }, { Item::Combo, modIds[m][1], "Target" },
                                                      { Item::Knob, modIds[m][2], "Amount" } } });
            pages.push_back(std::make_unique<Page>(state, std::move(groups)));
        }
        pages.push_back(std::make_unique<Page>(state, std::vector<Page::Group> {
            { "DRIVE (HAMLOMAG)", 2, { { Item::Combo, "advFxDrvModel", "Model" }, { Item::Knob, "advFxDrv", "Drive" },
                                       { Item::Knob, "advFxDrvMix", "Mix" } } },
            { "SHAPER", 2, { { Item::Combo, "advFxShape", "Type" }, { Item::Knob, "advFxShapeDrv", "Drive" },
                             { Item::Knob, "advFxShapeMix", "Mix" } } },
            { "MULTIBAND", 2, { { Item::Knob, "advMb", "Amount" }, { Item::Knob, "advMbTime", "Time" }, { Item::Toggle, "advMbFast", "FAST" } } },
            { "CHORUS", 2, { { Item::Knob, "advChoMix", "Mix" }, { Item::Knob, "advChoRate", "Rate" }, { Item::Knob, "advChoDepth", "Depth" } } },
            { "MIDS", 2, { { Item::Knob, "advWidth", "Width" }, { Item::Knob, "advMonoHz", "Mono Below" }, { Item::Knob, "advMidLevel", "Level" },
                           { Item::Knob, "lowCut", "Low Cut" }, { Item::Knob, "advFxOut", "FX Out" }, { Item::Toggle, "mLimit", "LIMIT" } } },
        }));
        static const char* names[] { "OSC A", "OSC B", "OSC C", "SUB / FILTER", "ENVELOPES", "LFO", "MOD 1-4", "MOD 5-8", "FX" };
        for (size_t i = 0; i < pages.size(); ++i)
        {
            auto button = std::make_unique<juce::TextButton>(names[i]);
            button->setRadioGroupId(8082);
            button->setClickingTogglesState(true);
            button->onClick = [this, i] { show(static_cast<int>(i)); };
            addAndMakeVisible(*button);
            buttons.push_back(std::move(button));
            addChildComponent(*pages[i]);
        }
        buttons[0]->setToggleState(true, juce::dontSendNotification);
        show(0);
    }

    void show(int index)
    {
        for (size_t i = 0; i < pages.size(); ++i)
            pages[i]->setVisible(static_cast<int>(i) == index);
    }

    void resized() override
    {
        const int w = (getWidth() - 8 * 4) / static_cast<int>(buttons.size());
        for (size_t i = 0; i < buttons.size(); ++i)
            buttons[i]->setBounds(static_cast<int>(i) * (w + 4), 0, w, 22);
        for (auto& page : pages)
            page->setBounds(0, 28, getWidth(), getHeight() - 28);
    }

private:
    std::vector<std::unique_ptr<juce::TextButton>> buttons;
    std::vector<std::unique_ptr<Page>> pages;
};

} // namespace

// One quiet strip above the controls, with independent selections for all five modules.
class Bass808Editor::SectionStrip final : public juce::Component
{
public:
    explicit SectionStrip(Bass808Processor& processor) : bass(processor)
    {
        box.setName("Module preset");
        box.setTextWhenNothingSelected("Current settings");
        box.onChange = [this]
        {
            const int index = box.getSelectedId() - 1;
            const auto& factory = bassSectionPresets(section);
            if (juce::isPositiveAndBelow(index, static_cast<int>(factory.size())))
                bass.applySectionPreset(section, factory[static_cast<size_t>(index)].settings);
            else
            {
                const int user = index - static_cast<int>(factory.size());
                if (!juce::isPositiveAndBelow(user, files.size())) return;
                const auto preset = readBassPreset(files[user]);
                if (!preset) { box.setText("Could not read preset", juce::dontSendNotification); return; }
                bass.applySectionPreset(section, preset->settings);
            }
            remember(box.getText());
        };
        save.onClick = [this]
        {
            if (!naming)
            {
                naming = true;
                const auto label = labels[static_cast<size_t>(section)];
                name.setText(label.startsWith("User / ") ? label.substring(7)
                             : (label.isNotEmpty() ? label : "My " + juce::String(bassSectionName(section))), false);
                name.setBounds(box.getBounds()); box.setVisible(false); name.setVisible(true); save.setButtonText("OK");
                if (getPeer() != nullptr) { name.grabKeyboardFocus(); name.selectAll(); }
                return;
            }
            saveCurrent();
        };
        reset.onClick = [this]
        {
            endNaming();
            bass.applySectionPreset(section, bassSectionPresets(section).front().settings);
            remember(bassSectionPresets(section).front().name);
            box.setSelectedId(1, juce::dontSendNotification);
        };
        reset.setTooltip("Reset only this module to its first factory preset");
        save.setTooltip("Save only this module's settings as a reusable preset");
        name.setTextToShowWhenEmpty("Module preset name", b808::colour::textMuted);
        name.onReturnKey = [this] { saveCurrent(); };
        name.onEscapeKey = [this] { endNaming(); };
        for (auto* component : std::array<juce::Component*, 3> { &box, &save, &reset }) addAndMakeVisible(component);
        addChildComponent(name);
        setSection(0);
    }

    void setSection(int index)
    {
        endNaming(); section = index;
        refill(); repaint();
    }
    void clearSelections()
    {
        labels.fill({});
        for (auto& snapshot : snapshots) snapshot.clear();
        synthWave.reset();
        box.setSelectedId(0, juce::dontSendNotification);
        box.setText("Current settings", juce::dontSendNotification);
    }
    void sync()
    {
        const auto i = static_cast<size_t>(section);
        if (labels[i].isEmpty() || naming) return;
        if (snapshots[i] != values() || (section == 0 && synthWave != bass.getDrawWave()))
        {
            labels[i] = {}; snapshots[i].clear();
            box.setSelectedId(0, juce::dontSendNotification);
            box.setText("Custom settings", juce::dontSendNotification);
        }
    }
    void paint(juce::Graphics& g) override
    {
        using namespace b808;
        g.setColour(colour::textMuted);
        g.setFont(juce::FontOptions(11, juce::Font::bold));
        g.drawText(juce::String(bassSectionName(section)).toUpperCase() + " PRESET", 0, 0, 126, getHeight(), juce::Justification::centredLeft);
        g.setFont(juce::FontOptions(11.5f));
        g.drawText("Only this module", 566, 0, getWidth() - 566, getHeight(), juce::Justification::centredRight);
    }
    void resized() override
    {
        box.setBounds(130, 0, 270, getHeight()); name.setBounds(box.getBounds());
        save.setBounds(408, 0, 68, getHeight()); reset.setBounds(484, 0, 68, getHeight());
    }

private:
    juce::File folder() const { return bassUserPresetFolder().getChildFile("Modules").getChildFile(bassSectionName(section)); }
    std::vector<float> values() const
    {
        std::vector<float> result;
        for (const auto& id : bassSectionParameterIds(section))
            if (auto* parameter = bass.apvts.getParameter(id)) result.push_back(parameter->getValue());
        return result;
    }
    void remember(const juce::String& label)
    {
        labels[static_cast<size_t>(section)] = label;
        snapshots[static_cast<size_t>(section)] = values();
        if (section == 0) synthWave = bass.getDrawWave();
    }
    void refill()
    {
        box.clear(juce::dontSendNotification);
        box.addSectionHeading("Factory / " + juce::String(bassSectionName(section)));
        int id = 1;
        for (const auto& preset : bassSectionPresets(section)) box.addItem(preset.name, id++);
        files = folder().findChildFiles(juce::File::findFiles, false, "*.hpbass");
        std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.getFileName().compareNatural(b.getFileName()) < 0; });
        if (!files.isEmpty()) box.addSectionHeading("My module presets");
        for (const auto& file : files) box.addItem("User / " + file.getFileNameWithoutExtension(), id++);
        const auto label = labels[static_cast<size_t>(section)];
        box.setText(label.isEmpty() ? "Current settings" : label, juce::dontSendNotification);
    }
    void endNaming()
    {
        naming = false; name.setVisible(false); box.setVisible(true); save.setButtonText("SAVE AS");
    }
    void saveCurrent()
    {
        const auto typed = juce::File::createLegalFileName(name.getText().trim());
        if (typed.isEmpty()) { endNaming(); return; }
        const auto file = folder().getNonexistentChildFile(typed, ".hpbass");
        BassPresetFile preset;
        preset.name = file.getFileNameWithoutExtension(); preset.settings = bass.currentSettings();
        if (!writeBassPreset(file, preset)) { save.setButtonText("RETRY"); return; }
        remember("User / " + preset.name); endNaming(); refill();
    }
    Bass808Processor& bass;
    int section = 0;
    bool naming = false;
    juce::ComboBox box;
    juce::TextButton save { "SAVE AS" }, reset { "RESET" };
    juce::TextEditor name;
    juce::Array<juce::File> files;
    std::array<juce::String, 5> labels;
    std::array<std::vector<float>, 5> snapshots;
    std::shared_ptr<const BassDrawWave> synthWave;
};

// Holds a note while pressed: hear the sound without a MIDI keyboard (the last played note, C2 at first).
class Bass808Editor::PlayButton final : public juce::TextButton, private juce::Timer
{
public:
    PlayButton(Bass808Processor& processor, Bass808Screen& view) : juce::TextButton("PLAY"), bass(processor), screen(view)
    {
        setClickingTogglesState(true);
        setTooltip("Play/stop a repeating preview of the current sound");
        onClick = [this]
        {
            if (!getToggleState()) { stop(); return; }
            setButtonText("STOP");
            if (screen.usesSynthTimeline())
            {
                screen.startPreview();
                return;
            }
            trigger();
            startTimer(650);
        };
    }
    ~PlayButton() override { stop(); }
    void stop()
    {
        stopTimer();
        screen.stopPreview();
        if (held) bass.keyboardState.noteOff(1, note, 0.0f);
        held = false;
        setToggleState(false, juce::dontSendNotification);
        setButtonText("PLAY");
    }

private:
    void trigger() { note = bass.lastNote(); held = true; bass.keyboardState.noteOn(1, note, 0.9f); }
    void timerCallback() override
    {
        if (held) { bass.keyboardState.noteOff(1, note, 0.0f); held = false; startTimer(350); }
        else { trigger(); startTimer(650); }
    }
    Bass808Processor& bass;
    Bass808Screen& screen;
    int note = 36;
    bool held = false;
};

// Drag it onto a DAW track or a sampler: the sound is rendered to a WAV (Documents/HamloProd/Bass808 Exports)
// as the drag starts, and that file is what drops.
class Bass808Editor::DragButton final : public juce::TextButton
{
public:
    explicit DragButton(Bass808Editor& owner) : juce::TextButton("DRAG"), editor(owner)
    {
        setTooltip("Drag the finished bass sample (the last played note, with the master) onto a track or a sampler");
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (dragging || event.getDistanceFromDragStart() < 6)
            return;
        const auto file = editor.renderToFile(BassExport::exportFolder());
        if (!file.existsAsFile())
            return;
        dragging = true;
        juce::Component::SafePointer<DragButton> self(this);
        juce::DragAndDropContainer::performExternalDragDropOfFiles({ file.getFullPathName() }, false, this, [self]
        {
            if (self != nullptr)
                self->dragging = false;
        });
    }

    void mouseUp(const juce::MouseEvent& event) override
    {
        dragging = false;
        juce::TextButton::mouseUp(event);
    }

private:
    Bass808Editor& editor;
    bool dragging = false;
};

void Bass808Editor::stopAudition() { if (play != nullptr) play->stop(); }

Bass808Editor::Bass808Editor(Bass808Processor& processor)
    : juce::AudioProcessorEditor(processor), bass(processor), screen(processor)
{
#if !HPDG_BASS808_EMBEDDED // inside HPDG the skin stays HPDG's own
    sketch::setActiveSkin(sketch::Skin::Dark); // HPDG's knobs take the Dark skin's colours
#endif
    setLookAndFeel(&look);

    presetButton.setName("Browse presets");
    presetButton.onClick = [this] { endNaming(); presetBrowser->open(); };
    previousPreset.onClick = [this] { stepPreset(-1); };
    nextPreset.onClick = [this] { stepPreset(1); };
#if defined(HPDG808_SERUM_IMPORT)
    saveButton.setTooltip("Save this sound as a preset in " + bassUserPresetFolder().getFullPathName());
#else
    saveButton.setTooltip("Save this sound as a preset (Documents/HamloProd/Bass808 Presets, shared with HPDG)");
#endif
    saveButton.onClick = [this] { savePreset(); };
    addAndMakeVisible(presetButton);
    addAndMakeVisible(previousPreset);
    addAndMakeVisible(nextPreset);
    addAndMakeVisible(saveButton);
    nameEditor.setTextToShowWhenEmpty("preset name", juce::Colours::grey);
    nameEditor.onReturnKey = [this] { writePreset(nameEditor.getText()); };
    nameEditor.onEscapeKey = [this] { endNaming(); };
    addChildComponent(nameEditor);

    mode = std::make_unique<ParamCombo>(bass.apvts, "mode", "Mode");
    addAndMakeVisible(*mode);
    play = std::make_unique<PlayButton>(bass, screen);
    addAndMakeVisible(*play);
    exportButton.setTooltip("Save the finished bass sample (the last played note, with the master) as a WAV");
    exportButton.onClick = [this] { exportWav(); };
    addAndMakeVisible(exportButton);
#if !HPDG_BASS808_EMBEDDED // HPDG plays its bass lanes itself
    trioButton.setTooltip("Trio: MIDI channel 1 plays this sound, channel 2 a Mid and channel 3 a Stab preset "
                          "(HPDG's DnB Dancefloor exports its Sub / Mid Bass A / Mid Bass B lanes on channels 1-3)");
    trioButton.onClick = [this] { showTrioMenu(); };
    addAndMakeVisible(trioButton);
#endif
    dragButton = std::make_unique<DragButton>(*this);
    addAndMakeVisible(*dragButton);
    for (const auto& [id, text] : { std::pair { "glide", "Glide" }, { "velocity", "Velocity" }, { "tune", "Tune" }, { "gain", "Gain" } })
    {
        headerKnobs.push_back(std::make_unique<ParamKnob>(bass.apvts, id, text, 34));
        addAndMakeVisible(*headerKnobs.back());
    }

    static const char* tabNames[] { "SYNTH", "SAMPLE", "MIX", "FILTER  /  FX", "MASTER", "ADVANCED" };
    for (size_t i = 0; i < static_cast<size_t>(tabCount); ++i)
    {
        tabs[i].setButtonText(tabNames[i]);
        tabs[i].setRadioGroupId(808);
        tabs[i].setClickingTogglesState(true);
        tabs[i].onClick = [this, i] { selectTab(static_cast<int>(i)); };
        addAndMakeVisible(tabs[i]);
    }
    addAndMakeVisible(screen);
    screen.onLoadReference = [this] { chooseReference(); };
    screen.onNewPreset = [this]
    {
        endNaming();
        stopAudition();
        bass.newDrawPreset();
        updatePresetName();
        sectionStrip->clearSelections();
    };

    auto& state = bass.apvts;
    pages[0] = std::make_unique<Page>(state, std::vector<Page::Group> {
        // the synth's Level is on MIX (LAYERS): the Envelope's seven knobs need the room here
        { "OSCILLATOR", 2, { { Item::Combo, "wave", "Wave" }, { Item::Knob, "shape", "Shape" },
                             { Item::Combo, "subOct", "Sub Octave" }, { Item::Knob, "sub", "Sub" } } },
        { "PITCH", 2, { { Item::Knob, "punch", "Punch" }, { Item::Knob, "punchTime", "Punch Time" } } },
        { "808 TONE", 2, { { Item::Knob, "drive", "Drive" }, { Item::Knob, "even", "Even" }, { Item::Knob, "saturation", "Saturation" },
                           { Item::Knob, "tone", "Tone" }, { Item::Knob, "toneFall", "Tone Fall" },
                           { Item::Knob, "click", "Click" }, { Item::Knob, "boost", "Boost" } } },
        { "ENVELOPE", 2, { { Item::Knob, "attack", "Attack" }, { Item::Knob, "swell", "Swell" }, { Item::Knob, "swellTime", "Swell Time" },
                           { Item::Knob, "hold", "Hold" }, { Item::Knob, "decay", "Decay" },
                           { Item::Knob, "sustain", "Sustain" }, { Item::Knob, "release", "Release" } } },
    });
    pages[1] = std::make_unique<Page>(state, std::vector<Page::Group> {
        { "SAMPLE", 2, { { Item::Knob, "smpLevel", "Level" }, { Item::Knob, "smpTune", "Tune" }, { Item::Knob, "smpFine", "Fine" },
                         { Item::Knob, "smpStretch", "Stretch" }, { Item::Knob, "smpStart", "Start" }, { Item::Knob, "smpEnd", "End" },
                         { Item::Knob, "smpLoopStart", "Loop Start" } } },
        { "FILE", 2, { { Item::Action, nullptr, "LOAD", [this] { chooseSample(); } }, { Item::Action, nullptr, "CLEAR", [this] { bass.clearSample(); } } } },
        { "PLAYBACK", 2, { { Item::Toggle, "smpLoop", "LOOP" }, { Item::Toggle, "smpFollow", "FOLLOW KEY" }, { Item::Toggle, "smpLock", "LOCK TIME" },
                           { Item::Toggle, "smpReverse", "REVERSE" }, { Item::Toggle, "smpInvert", "INVERT" } } },
    });
    constexpr auto synthLevelLabel = "OSC A";
    pages[2] = std::make_unique<Page>(state, std::vector<Page::Group> {
        { "LAYERS", 2, { { Item::Knob, "synthLevel", synthLevelLabel }, { Item::Knob, "smpLevel", "Sample" }, { Item::Knob, "handoff", "Handoff" },
                         { Item::Toggle, "smpInvert", "INVERT" } } },
        { "OSC B", 2, { { Item::Knob, "oscBLevel", "Level" }, { Item::Knob, "oscBShape", "Shape" },
                        { Item::Knob, "oscBDecay", "Decay" }, { Item::Knob, "oscBSustain", "Sustain" } } },
        { "WEIGHT", 2, { { Item::Knob, "sub", "Sub" }, { Item::Knob, "phantom", "Phantom" } } },
        { "ENVELOPE", 2, { { Item::Knob, "attack", "Attack" }, { Item::Knob, "swell", "Swell" }, { Item::Knob, "swellTime", "Swell Time" },
                           { Item::Knob, "hold", "Hold" }, { Item::Knob, "decay", "Decay" },
                           { Item::Knob, "sustain", "Sustain" }, { Item::Knob, "release", "Release" } } },
    });
    pages[3] = std::make_unique<Page>(state, std::vector<Page::Group> {
        { "FILTER", 2, { { Item::Combo, "fltType", "Type" }, { Item::Knob, "cutoff", "Cutoff" }, { Item::Knob, "reso", "Resonance" },
                         { Item::Knob, "fltKey", "Key" }, { Item::Knob, "fltEnv", "Env" }, { Item::Knob, "fltDecay", "Env Decay" },
                         { Item::Knob, "vowel", "Vowel" } } },
        { "LFO", 2, { { Item::Knob, "lfoRate", "Rate" }, { Item::Combo, "lfoSync", "Sync" }, { Item::Knob, "lfoDepth", "Depth" },
                      { Item::Toggle, "lfoRetrig", "RETRIG" } } },
        { "HAMLOMAG SATURATOR", 2, { { Item::Combo, "satModel", "Model" }, { Item::Knob, "satDrive", "Drive" }, { Item::Knob, "satHarm", "Harmonics" },
                                     { Item::Knob, "satEvenOdd", "Even/Odd" }, { Item::Knob, "satMix", "Mix" }, { Item::Knob, "phantom", "Phantom" } } },
        // after the saturator: keeps a mid bass out of a separate sub's band (DnB Dancefloor's Mid / Stab presets: 110 Hz)
        { "LOW CUT", 1, { { Item::Knob, "lowCut", "Low Cut" } } },
    });
    // the master (BassMaster): the bass made ready for a mix, mono sub and stereo above it
    pages[4] = std::make_unique<Page>(state, std::vector<Page::Group> {
        { "SUB FILTER", 2, { { Item::Combo, "mSub", "Mode" }, { Item::Knob, "mSubHz", "Sub Freq" } } },
        { "BAND  /  WIDTH", 2, { { Item::Knob, "mFreq", "Freq" }, { Item::Knob, "mWidth", "Width" }, { Item::Knob, "mLowGain", "Low Gain" } } },
        { "STEREO HARMONICS", 2, { { Item::Combo, "mHarmType", "Type" }, { Item::Knob, "mHarm", "Amount" },
                                   { Item::Knob, "mHarmSide", "Mid / Side" }, { Item::Knob, "mDampen", "Dampen" } } },
        { "DYNAMICS", 2, { { Item::Knob, "mThresh", "Threshold" }, { Item::Knob, "mDyn", "Amount" },
                           { Item::Knob, "mRelease", "Release" }, { Item::Toggle, "mLimit", "LIMIT" } } },
    });
    for (auto& page : pages)
        addChildComponent(*page);
    advancedPanel = std::make_unique<AdvancedPanel>(state);
    addChildComponent(*advancedPanel);

    sectionStrip = std::make_unique<SectionStrip>(bass);
    addAndMakeVisible(*sectionStrip);
    presetBrowser = std::make_unique<BassPresetBrowser>(bass);
    presetBrowser->onLoaded = [this] { updatePresetName(); sectionStrip->clearSelections(); };
#if defined(HPDG808_SERUM_IMPORT)
    presetBrowser->onSerumImport = [this](bool folder) { chooseSerumPresets(folder); };
#endif
    addChildComponent(*presetBrowser);
    updatePresetName();

    tabs[0].setToggleState(true, juce::dontSendNotification);
    selectTab(0);
    setSize(kWidth, kHeight);
    startTimerHz(10);
}

Bass808Editor::~Bass808Editor()
{
#if defined(HPDG808_SERUM_IMPORT)
    if (serumImportProcess != nullptr && serumImportProcess->isRunning())
        serumImportProcess->kill();
#endif
    play.reset(); // PlayButton stops the screen's transport before the screen is destroyed.
    setLookAndFeel(nullptr);
}

void Bass808Editor::showTab(int index)
{
    index = juce::jlimit(0, tabCount - 1, index);
    tabs[static_cast<size_t>(index)].setToggleState(true, juce::dontSendNotification);
    selectTab(index);
}

void Bass808Editor::selectTab(int index)
{
    const bool changedPreview = bass.apvts.getParameter("oscADraw") != nullptr
        && screen.usesSynthTimeline() != (index == Bass808Screen::Synth);
    if (changedPreview)
        stopAudition();
    for (size_t i = 0; i < pages.size(); ++i)
        pages[i]->setVisible(static_cast<int>(i) == index);
    if (advancedPanel != nullptr)
        advancedPanel->setVisible(index == 5);
    // ADVANCED shows the sound on MIX's screen and strip
    screen.setMode(static_cast<Bass808Screen::Mode>(index == 5 ? static_cast<int>(Bass808Screen::Mix) : index));
    if (sectionStrip != nullptr)
    {
        sectionStrip->setSection(index == 5 ? 2 : index);
        sectionStrip->setVisible(index != 5); // the panel's sub-tabs sit there
    }
}

void Bass808Editor::updatePresetName()
{
    presetButton.setButtonText(bass.presetName() + "  ...");
    presetButton.setTooltip(bass.presetName() + " — browse, search and filter presets");
}

void Bass808Editor::savePreset()
{
    // the name is typed in place of the preset list (no popup window: inside a host one can open
    // behind the plugin and the save never happens)
    if (!naming)
    {
        naming = true;
        nameEditor.setText(bass.presetName(), juce::dontSendNotification);
        nameEditor.setBounds(presetButton.getBounds());
        presetButton.setVisible(false);
        nameEditor.setVisible(true);
        saveButton.setButtonText("OK");
        nameEditor.grabKeyboardFocus();
        nameEditor.selectAll();
        return;
    }
    writePreset(nameEditor.getText());
}

void Bass808Editor::endNaming()
{
    naming = false;
    nameEditor.setVisible(false);
    presetButton.setVisible(true);
    saveButton.setButtonText("SAVE");
}

void Bass808Editor::writePreset(const juce::String& typed)
{
    const auto name = juce::File::createLegalFileName(typed.trim());
    endNaming();
    if (name.isEmpty())
        return;
    BassPresetFile preset;
    preset.name = name;
    preset.settings = bass.currentSettings();
    if (preset.settings.sampleLevelDb > -59.5f)
        preset.sample = bass.getSample();
    const auto file = bassUserPresetFolder().getChildFile(name + ".hpbass");
    if (writeBassPreset(file, preset))
    {
        bass.setUserPresetName(name);
        presetBrowser->refresh();
        updatePresetName();
        message = "Saved: " + name;
    }
    else
    {
        message = "Could not write " + file.getFullPathName();
    }
    messageTicks = 40;
    repaint();
}

juce::File Bass808Editor::renderToFile(const juce::File& folder)
{
    const int note = bass.lastNote();
    const auto buffer = BassExport::render(bass.currentSettings(), bass.getSample(), note, bass.hostTempo());
    const auto file = folder.getChildFile(BassExport::fileName(bass.presetName(), note));
    if (!BassExport::writeWav(file, buffer))
    {
        message = "Could not write " + file.getFullPathName();
        messageTicks = 40;
        repaint();
        return {};
    }
    message = file.getFileName() + "  " + juce::String(buffer.getNumSamples() / BassExport::kRate, 2) + " s";
    messageTicks = 40;
    repaint();
    return file;
}

void Bass808Editor::exportWav()
{
    const auto suggested = BassExport::exportFolder().getChildFile(BassExport::fileName(bass.presetName(), bass.lastNote()));
    BassExport::exportFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser>("Export the bass sample", suggested, "*.wav");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                             | juce::FileBrowserComponent::warnAboutOverwriting,
                         [this](const juce::FileChooser& fc)
                         {
                             auto file = fc.getResult();
                             if (file == juce::File())
                                 return;
                             file = file.withFileExtension("wav");
                             const auto written = renderToFile(file.getParentDirectory());
                             // renderToFile names the file after the preset; keep the name typed in the dialog
                             if (written.existsAsFile() && written != file)
                             {
                                 file.deleteFile();
                                 written.moveFileTo(file);
                                 message = file.getFileName() + "  saved";
                             }
                         });
}

void Bass808Editor::stepPreset(int delta)
{
    presetBrowser->step(delta);
}

juce::String Bass808Editor::trioText() const
{
    const bool on = bass.apvts.getRawParameterValue("trio")->load() >= 0.5f;
    return on ? "TRIO ON" : "TRIO";
}

void Bass808Editor::showTrioMenu()
{
    const auto set = [this](const char* id, float value)
    {
        if (auto* parameter = bass.apvts.getParameter(id))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
            parameter->endChangeGesture();
        }
    };
    const bool on = bass.apvts.getRawParameterValue("trio")->load() >= 0.5f;
    juce::PopupMenu menu;
    menu.addItem(1, "Trio (MIDI channels 1 / 2 / 3)", true, on);
    for (int lane = 0; lane < 2; ++lane)
    {
        const char* id = lane == 0 ? "trioMid" : "trioStab";
        auto* choice = dynamic_cast<juce::AudioParameterChoice*>(bass.apvts.getParameter(id));
        if (choice == nullptr)
            continue;
        juce::PopupMenu sub;
        for (int i = 0; i < choice->choices.size(); ++i)
            sub.addItem(100 * (lane + 1) + i, choice->choices[i], true, choice->getIndex() == i);
        menu.addSubMenu(lane == 0 ? "Channel 2 - Mid" : "Channel 3 - Stab", sub);
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(trioButton), [this, set, on](int result)
    {
        if (result == 1)
            set("trio", on ? 0.0f : 1.0f);
        else if (result >= 100 && result < 200)
            set("trioMid", static_cast<float>(result - 100));
        else if (result >= 200)
            set("trioStab", static_cast<float>(result - 200));
        trioButton.setButtonText(trioText());
    });
}

void Bass808Editor::timerCallback()
{
    if (trioButton.getButtonText() != trioText())
        trioButton.setButtonText(trioText());
    if (presetButton.getButtonText() != bass.presetName() + "  ...")
    {
        updatePresetName();
        sectionStrip->clearSelections();
    }
    sectionStrip->sync();
#if defined(HPDG808_SERUM_IMPORT)
    updateSerumImport();
#endif
    if (messageTicks > 0 && --messageTicks == 0)
        repaint();
}

#if defined(HPDG808_SERUM_IMPORT)
void Bass808Editor::chooseSerumPresets(bool folder)
{
    if (serumImportProcess != nullptr)
        return;

    chooser = std::make_unique<juce::FileChooser>(folder ? "Choose a Serum preset folder" : "Choose Serum presets",
                                                  juce::File(), folder ? "*" : "*.fxp;*.SerumPreset", true, false, this);
    const auto browseFlags = juce::FileBrowserComponent::openMode
        | (folder ? juce::FileBrowserComponent::canSelectDirectories
                  : juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems);
    const juce::Component::SafePointer<Bass808Editor> editor(this);
    chooser->launchAsync(browseFlags, [editor](const juce::FileChooser& result)
    {
        if (editor != nullptr && !result.getResults().isEmpty())
            editor->startSerumImport(result.getResults());
    });
}

void Bass808Editor::startSerumImport(const juce::Array<juce::File>& files)
{
    const auto app = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    const auto worker = app.getSiblingFile("serum-import").getChildFile("serum-import.exe");
    if (!worker.existsAsFile())
    {
        showSerumImportResult("The bundled converter is missing. Keep the serum-import folder beside this app.", true);
        return;
    }

    const auto library = bassUserPresetFolder();
    const auto reports = library.getChildFile("Reports");
    const auto folderResult = reports.createDirectory();
    if (folderResult.failed())
    {
        showSerumImportResult("Could not create the import reports folder. " + folderResult.getErrorMessage(), true);
        return;
    }

    juce::Array<juce::var> paths;
    for (const auto& file : files)
        paths.add(file.getFullPathName());
    auto manifest = std::make_unique<juce::TemporaryFile>(".json");
    if (!manifest->getFile().replaceWithText(juce::JSON::toString(juce::var(paths))))
    {
        showSerumImportResult("Could not prepare the selected files for import.", true);
        return;
    }

    const auto report = reports.getChildFile("Serum import " + juce::Uuid().toString() + ".json");
    auto process = std::make_unique<juce::ChildProcess>();
    if (!process->start({ worker.getFullPathName(), "--input-list", manifest->getFile().getFullPathName(),
                          "--flatten", "--out", library.getFullPathName(), "--report", report.getFullPathName() }, 0))
    {
        showSerumImportResult("Could not start the bundled Serum converter.", true);
        return;
    }

    serumImportReport = report;
    serumImportInputs = std::move(manifest);
    serumImportProcess = std::move(process);
    presetBrowser->setSerumImportActive(true);
}

void Bass808Editor::updateSerumImport()
{
    if (serumImportProcess == nullptr || serumImportProcess->isRunning())
        return;

    const auto exitCode = serumImportProcess->getExitCode();
    serumImportProcess.reset();
    serumImportInputs.reset();
    presetBrowser->setSerumImportActive(false);

    const auto report = juce::JSON::parse(serumImportReport);
    const auto records = report.getProperty("presets", {});
    const auto* rows = records.getArray();
    if (rows == nullptr)
    {
        showSerumImportResult("Import stopped before producing a report (exit " + juce::String(exitCode) + ").", true);
        return;
    }

    int imported = 0, approximated = 0, skipped = 0;
    juce::String firstError;
    for (const auto& row : *rows)
    {
        const auto status = row.getProperty("status", {}).toString();
        if (status == "error")
        {
            ++skipped;
            if (firstError.isEmpty())
                firstError = row.getProperty("error", {}).toString();
        }
        else
        {
            ++imported;
            approximated += status == "approximate" ? 1 : 0;
        }
    }

    if (imported > 0)
        presetBrowser->showImportedPresets();

    juce::String summary = rows->isEmpty() ? juce::String("No Serum presets were found.")
        : "Imported " + juce::String(imported) + " to My presets. " + juce::String(approximated)
            + " with conversion notes, " + juce::String(skipped) + " skipped.";
    if (firstError.isNotEmpty())
        summary << "\n\n" << firstError.substring(0, 360);
    showSerumImportResult(summary, imported == 0 || skipped > 0, serumImportReport);
}

void Bass808Editor::showSerumImportResult(const juce::String& summary, bool warning, const juce::File& report)
{
    if (report == juce::File())
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Serum Import", summary, "OK", this);
        return;
    }

    juce::AlertWindow::showOkCancelBox(warning ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::InfoIcon,
                                       "Serum Import", summary, "Show report", "Close", this,
                                       juce::ModalCallbackFunction::create([report](int showReport)
                                       {
                                           if (showReport != 0)
                                               report.revealToUser();
                                       }));
}
#endif

void Bass808Editor::chooseSample()
{
    chooser = std::make_unique<juce::FileChooser>("Load a sample into HPDG 808", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [this](const juce::FileChooser& fc)
                         {
                             if (fc.getResult().existsAsFile())
                                 loadSample(fc.getResult());
                         });
}

void Bass808Editor::loadSample(const juce::File& file)
{
    juce::String error;
    if (bass.loadSample(file, error))
    {
        message = "Loaded " + file.getFileName();
        tabs[1].setToggleState(true, juce::dontSendNotification);
        selectTab(1);
    }
    else
    {
        message = error;
    }
    messageTicks = 40;
    repaint();
}

void Bass808Editor::chooseReference()
{
    chooser = std::make_unique<juce::FileChooser>("Load a waveform reference", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    juce::Component::SafePointer<Bass808Editor> editor(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [editor](const juce::FileChooser& fc)
                         {
                             if (editor != nullptr && fc.getResult().existsAsFile())
                                 editor->loadReference(fc.getResult());
                         });
}

void Bass808Editor::loadReference(const juce::File& file)
{
    message = screen.loadReference(file) ? "Reference loaded: " + file.getFileName()
                                         : "Could not read reference: " + file.getFileName();
    messageTicks = 40;
    repaint();
}

bool Bass808Editor::isInterestedInFileDrag(const juce::StringArray& files)
{
    return files.size() == 1 && isAudioFile(files[0]);
}

void Bass808Editor::fileDragEnter(const juce::StringArray&, int, int)
{
    dragOver = true;
    repaint();
}

void Bass808Editor::fileDragExit(const juce::StringArray&)
{
    dragOver = false;
    repaint();
}

void Bass808Editor::filesDropped(const juce::StringArray& files, int x, int y)
{
    dragOver = false;
    if (!files.isEmpty())
    {
        if (screen.usesSynthTimeline() && screen.getBounds().contains(x, y))
            loadReference(juce::File(files[0]));
        else
            loadSample(juce::File(files[0]));
    }
}

void Bass808Editor::paint(juce::Graphics& g)
{
    g.fillAll(colour::background);
    // header strip
    auto header = getLocalBounds().removeFromTop(kHeaderHeight).toFloat();
    juce::ColourGradient band(colour::panel, 0.0f, 0.0f, colour::background, 0.0f, header.getBottom(), false);
    g.setGradientFill(band);
    g.fillRect(header);
    g.setColour(colour::panelEdge);
    g.drawHorizontalLine(kHeaderHeight - 1, 0.0f, static_cast<float>(getWidth()));

    g.setColour(colour::accentGlow);
    g.setFont(juce::FontOptions(26.0f, juce::Font::bold));
    g.drawText("HPDG 808", 18, 10, 150, 30, juce::Justification::centredLeft);
    g.setColour(colour::textMuted);
    g.setFont(juce::FontOptions(11.0f));
#if defined(HPDG808_SERUM_IMPORT)
    g.drawText("SERUM IMPORT  /  HAMLOPROD", 19, 38, 200, 14, juce::Justification::centredLeft);
#else
    g.drawText("BASS INSTRUMENT  /  HAMLOPROD", 19, 38, 200, 14, juce::Justification::centredLeft);
#endif
    g.setFont(juce::FontOptions(11.5f));
    g.drawText("PRESET", 196, 8, 60, 14, juce::Justification::centredLeft);

    if (messageTicks > 0)
    {
        g.setColour(colour::tealBright);
        g.setFont(juce::FontOptions(12.0f));
        g.drawText(message, 400, kHeight - 30, kWidth - 412, 22, juce::Justification::centredRight);
    }
}

void Bass808Editor::paintOverChildren(juce::Graphics& g)
{
    if (!dragOver)
        return;
    g.setColour(colour::accent.withAlpha(0.18f));
    g.fillRect(getLocalBounds());
    g.setColour(colour::accentGlow);
    g.drawRect(getLocalBounds(), 3);
    g.setFont(juce::FontOptions(22.0f, juce::Font::bold));
    g.drawText("DROP TO LOAD INTO THE SAMPLE LAYER", getLocalBounds(), juce::Justification::centred);
}

void Bass808Editor::resized()
{
    presetButton.setBounds(196, 24, 206, 28);
    previousPreset.setBounds(406, 24, 26, 28);
    nextPreset.setBounds(434, 24, 26, 28);
    saveButton.setBounds(464, 24, 50, 28);
    mode->setBounds(522, 6, 108, 50);
    play->setBounds(642, 24, 64, 28);
    int x = kWidth - 12 - static_cast<int>(headerKnobs.size()) * 66;
    for (auto& knob : headerKnobs)
    {
        knob->setBounds(x, 2, 66, 60);
        x += 66;
    }
    for (size_t i = 0; i < static_cast<size_t>(tabCount); ++i)
        tabs[i].setBounds(12 + static_cast<int>(i) * 112, kTabTop, 106, kTabHeight);
    dragButton->setBounds(kWidth - 12 - 70, kTabTop, 70, kTabHeight);
    exportButton.setBounds(kWidth - 12 - 70 - 6 - 104, kTabTop, 104, kTabHeight);
    trioButton.setBounds(kWidth - 12 - 70 - 6 - 104 - 6 - 90, kTabTop, 90, kTabHeight);
    screen.setBounds(12, kScreenTop, kWidth - 24, kScreenHeight);
    sectionStrip->setBounds(12, 374, kWidth - 24, 28);
    for (auto& page : pages)
        page->setBounds(12, kPageTop, kWidth - 24, kHeight - kPageTop - 8);
    if (advancedPanel != nullptr)
        advancedPanel->setBounds(12, kPageTop - 34, kWidth - 24, kHeight - kPageTop + 26);
    presetBrowser->setBounds(getLocalBounds());
}
} // namespace bbg
