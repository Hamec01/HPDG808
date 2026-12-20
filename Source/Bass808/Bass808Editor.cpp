#include "Bass808Editor.h"

#include "Bass808/BassAdvancedParams.h"
#include "Bass808/BassExport.h"
#include "Bass808/BassSettingsIO.h"
#include "BassPresetBrowser.h"

#include <utility>
#include <algorithm>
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

int valueOf(juce::AudioProcessorValueTreeState& state, const juce::String& id)
{
    const auto* raw = state.getRawParameterValue(id);
    return raw != nullptr ? juce::roundToInt(raw->load()) : 0;
}

// OSC A's two sources besides its own waves: the SYNTH tab's whole sound, or only its drawn wave.
class SourceButtons final : public juce::Component
{
public:
    explicit SourceButtons(juce::AudioProcessorValueTreeState& state)
        : synthOn(state, "advSynthA", synth), drawOn(state, "advDrawA", draw)
    {
        synth.setTooltip("OSC A plays the whole sound of the SYNTH tab");
        draw.setTooltip("OSC A plays only the drawn wave, with its own unison");
        for (auto* button : { &synth, &draw })
        {
            button->setClickingTogglesState(true);
            addAndMakeVisible(button);
        }
    }
    void resized() override
    {
        const auto column = getLocalBounds().withSizeKeepingCentre(getWidth() - 10, 60);
        synth.setBounds(column.withHeight(26));
        draw.setBounds(column.withTrimmedTop(34));
    }

private:
    juce::TextButton synth { "SYNTH" }, draw { "DRAW A" };
    juce::AudioProcessorValueTreeState::ButtonAttachment synthOn, drawOn;
};

// Where an LFO goes, on its own page: a target and how deep, kept in the first matrix slot that has the LFO as its
// source. Two of the page's cells: To (row 0) and Depth (row 1).
class LfoRoute final : public juce::Component, private juce::Timer
{
public:
    LfoRoute(juce::AudioProcessorValueTreeState& s, int lfo) : state(s), source(BassSettings::ModLfo1 + lfo)
    {
        for (auto* l : { &toText, &depthText, &value })
        {
            l->setJustificationType(juce::Justification::centred);
            l->setFont(juce::FontOptions(l == &value ? 11.5f : 12.5f));
            addAndMakeVisible(l);
        }
        toText.setText("To", juce::dontSendNotification);
        depthText.setText("Depth", juce::dontSendNotification);
        value.setColour(juce::Label::textColourId, b808::colour::tealBright);
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(state.getParameter("advMod1Dst")))
            to.addItemList(choice->choices, 1);
        to.setName("LFO target");
        to.onChange = [this] { choose(to.getSelectedId() - 1); };
        depth.setPopupTitle("Depth");
        depth.setRange(-1.0, 1.0, 0.001);
        depth.setDoubleClickReturnValue(true, 0.0);
        depth.onDragStart = [this] { gesture(true); };
        depth.onDragEnd = [this] { gesture(false); };
        depth.onValueChange = [this]
        {
            if (dragged > 0)
            {
                if (auto* p = parameter(dragged, "Amt"))
                    p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(depth.getValue())));
            }
            else if (slot() > 0)
                set(slot(), "Amt", static_cast<float>(depth.getValue()));
            showValue();
        };
        addAndMakeVisible(to);
        addAndMakeVisible(depth);
        refresh();
        startTimerHz(8);
    }

    void resized() override
    {
        auto upper = getLocalBounds().removeFromTop(getHeight() / 2);
        auto lower = getLocalBounds().withTrimmedTop(getHeight() / 2);
        toText.setBounds(upper.removeFromTop(15));
        to.setBounds(upper.withSizeKeepingCentre(upper.getWidth() - 4, 26));
        depthText.setBounds(lower.removeFromTop(15));
        value.setBounds(lower.removeFromBottom(15));
        depth.setBounds(lower.withSizeKeepingCentre(54, 54));
    }

    void choose(int target)
    {
        int m = slot();
        if (target <= 0)
        {
            if (m > 0)
                for (const char* what : { "Src", "Dst", "Amt" })
                    set(m, what, 0.0f);
            refresh();
            return;
        }
        const bool fresh = m == 0;
        for (int i = 1; i <= 8 && m == 0; ++i) // a free slot
            if (valueOf(state, "advMod" + juce::String(i) + "Src") == 0 || valueOf(state, "advMod" + juce::String(i) + "Dst") == 0)
                m = i;
        if (m > 0)
        {
            set(m, "Src", static_cast<float>(source));
            set(m, "Dst", static_cast<float>(target));
            if (fresh) // heard at once; a pitch about a semitone, not an octave
                set(m, "Amt", target >= BassSettings::DestPitch && target <= BassSettings::DestOscCPitch ? 0.05f : 0.3f);
        }
        refresh();
    }

private:
    // the matrix slot (1 - 8) this LFO drives, 0 none
    int slot() const
    {
        for (int m = 1; m <= 8; ++m)
            if (valueOf(state, "advMod" + juce::String(m) + "Src") == source && valueOf(state, "advMod" + juce::String(m) + "Dst") > 0)
                return m;
        return 0;
    }
    juce::RangedAudioParameter* parameter(int m, const char* what) const { return state.getParameter("advMod" + juce::String(m) + what); }
    void set(int m, const char* what, float v)
    {
        if (auto* p = parameter(m, what))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(v));
            p->endChangeGesture();
        }
    }
    void gesture(bool start)
    {
        if (start)
            dragged = slot();
        if (auto* p = dragged > 0 ? parameter(dragged, "Amt") : nullptr)
        {
            if (start)
                p->beginChangeGesture();
            else
                p->endChangeGesture();
        }
        if (!start)
            dragged = 0;
    }
    void showValue()
    {
        value.setText(slot() > 0 ? juce::String(juce::roundToInt(depth.getValue() * 100.0)) + " %" : juce::String("-"),
                      juce::dontSendNotification);
    }
    void refresh()
    {
        const int m = slot();
        if (!to.isPopupActive())
            to.setSelectedId(m > 0 ? valueOf(state, "advMod" + juce::String(m) + "Dst") + 1 : 1, juce::dontSendNotification);
        depth.setEnabled(m > 0);
        depth.setAlpha(m > 0 ? 1.0f : 0.35f);
        if (dragged == 0)
            depth.setValue(m > 0 ? static_cast<double>(state.getRawParameterValue("advMod" + juce::String(m) + "Amt")->load()) : 0.0,
                           juce::dontSendNotification);
        showValue();
    }
    void timerCallback() override
    {
        if (isShowing())
            refresh();
    }

    juce::AudioProcessorValueTreeState& state;
    int source, dragged = 0;
    juce::Label toText, depthText, value;
    juce::ComboBox to;
    RotaryKnobSlider depth;
};

// The Advanced engine's controls (Bass Architecture 2.0): its own sub-tabs over the page area. A control the user takes
// while the sound is Classic brings it into Advanced first (Bass808Processor::enterAdvanced), so every knob is heard.
class AdvancedPanel final : public juce::Component, private juce::AudioProcessorParameter::Listener
{
public:
    explicit AdvancedPanel(Bass808Processor& processor) : bass(processor)
    {
        auto& state = bass.apvts;
        const auto osc = [&state](const char* engineGroup, const char* title, const char* p) -> std::unique_ptr<Page>
        {
            // p: the oscillator's id prefix ("advOscA" ...); the ids are BassAdvancedParams' (stable)
            static std::vector<std::unique_ptr<juce::String>> keep; // the Page items hold const char*
            const auto id = [&](const char* suffix)
            {
                keep.push_back(std::make_unique<juce::String>(juce::String(p) + suffix));
                return keep.back()->toRawUTF8();
            };
            std::vector<Item> engine { { Item::Combo, "advEngine", "Engine" } };
            if (juce::String(p) == "advOscA")
                engine.push_back({ Item::Custom, nullptr, "", {}, [&state] { return std::make_unique<SourceButtons>(state); } });
            return std::make_unique<Page>(state, std::vector<Page::Group> {
                { engineGroup, 2, std::move(engine) },
                { title, 2, { { Item::Toggle, id("On"), "ON" }, { Item::Combo, id("Wave"), "Wave" }, { Item::Knob, id("Oct"), "Octave" },
                              { Item::Knob, id("Semi"), "Semi" }, { Item::Knob, id("Fine"), "Fine" }, { Item::Knob, id("Level"), "Level" },
                              { Item::Knob, id("Pan"), "Pan" }, { Item::Knob, id("Shape"), "Shape" },
                              { Item::Knob, id("Unison"), "Unison" }, { Item::Knob, id("Detune"), "Detune" },
                              { Item::Knob, id("Spread"), "Spread" }, { Item::Knob, id("Phase"), "Phase" },
                              { Item::Toggle, id("RandPhase"), "RANDOM" }, { Item::Combo, id("PmFrom"), "PM From" },
                              { Item::Knob, id("Pm"), "PM" }, { Item::Toggle, id("Audible"), "AUDIBLE" },
                              { Item::Combo, id("Table"), "Wavetable" }, { Item::Knob, id("WtPos"), "WT Pos" } } },
                { "WARP", 2, { { Item::Combo, id("Warp"), "Type" }, { Item::Knob, id("WarpAmt"), "Amount" } } },
            });
        };
        pages.push_back(osc("ENGINE", "OSC A", "advOscA"));
        pages.push_back(osc("ENGINE", "OSC B", "advOscB"));
        pages.push_back(osc("ENGINE", "OSC C", "advOscC"));
        pages.push_back(std::make_unique<Page>(state, std::vector<Page::Group> {
            { "SUB", 2, { { Item::Toggle, "advSubOn", "ON" }, { Item::Combo, "advSubWave", "Wave" }, { Item::Knob, "advSubOct", "Octave" },
                          { Item::Knob, "advSubLevel", "Level" }, { Item::Knob, "advSubWarm", "Warm" },
                          { Item::Knob, "advSubH3", "3rd Harm" }, { Item::Knob, "advSubH5", "5th Harm" } } },
            { "EXTRA", 2, { { Item::Knob, "advNoise", "Noise" }, { Item::Toggle, "advSampleOn", "SAMPLE" } } },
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
            {
                if (l == 2) // two to a page: four do not fit the window
                    pages.push_back(std::make_unique<Page>(state, std::exchange(groups, {})));
                groups.push_back({ lfoTitles[l], 2, { { Item::Combo, lfoIds[l][0], "Shape" }, { Item::Knob, lfoIds[l][1], "Rate" },
                                                      { Item::Combo, lfoIds[l][2], "Sync" }, { Item::Toggle, lfoIds[l][3], "RETRIG" },
                                                      { Item::Toggle, lfoIds[l][4], "ENV" }, { Item::Toggle, lfoIds[l][5], "DOT" },
                                                      { Item::Knob, lfoIds[l][6], "Peak" },
                                                      { Item::Tall, nullptr, "", {}, [&state, l] { return std::make_unique<LfoRoute>(state, l); } } } });
            }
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
        static const char* names[] { "OSC A", "OSC B", "OSC C", "SUB / FILTER", "ENVELOPES", "LFO 1-2", "LFO 3-4", "MOD 1-4", "MOD 5-8", "FX" };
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
        for (const auto& p : advancedParams())
            if (auto* parameter = state.getParameter(p.id))
                parameter->addListener(this);
        refresh();
    }
    ~AdvancedPanel() override
    {
        for (const auto& p : advancedParams())
            if (auto* parameter = bass.apvts.getParameter(p.id))
                parameter->removeListener(this);
    }

    // OSC A as the SYNTH tab has one voice and that tab's own wave: those knobs are greyed out
    void refresh()
    {
        const auto s = bass.currentSettings();
        const bool synth = s.advSynthA || s.engine != BassSettings::Advanced;
        for (const char* id : { "advOscAShape", "advOscAUnison", "advOscADetune", "advOscASpread", "advOscAPhase", "advOscARandPhase", "advOscAWtPos" })
            pages[0]->setItemEnabled(id, !synth);
        pages[3]->setItemEnabled("advSampleOn", !synth); // the SYNTH sound has its sample already
        for (const char* id : { "advOscCPmFrom", "advOscCPm" }) // an oscillator takes PM only from a later one: C has none
            pages[2]->setItemEnabled(id, false);
    }
    // what the open page needs before it is heard
    juce::String hint() const
    {
        const auto s = bass.currentSettings();
        if (current >= 3 && s.engine != BassSettings::Advanced)
            return "Turn any knob below: the sound moves into Advanced as it is, and the knob works on it.";
        const auto drives = [&s](int source)
        {
            return std::any_of(s.advMod.begin(), s.advMod.end(), [source](const auto& m) { return m.source == source && m.dest > 0; });
        };
        if (current == 5 || current == 6)
        {
            const int first = current == 5 ? 0 : 2;
            if (!drives(BassSettings::ModLfo1 + first) && !drives(BassSettings::ModLfo1 + first + 1))
                return "LFO " + juce::String(first + 1) + " and LFO " + juce::String(first + 2) + " move nothing yet. Pick a target under To.";
        }
        if (current == 4 && s.advEnvA == 0.0f && !drives(BassSettings::ModFilterEnv) && !drives(BassSettings::ModModEnv))
            return "FILTER ENV needs Env on the SUB / FILTER page. MOD ENV needs to be a Source on a MOD page.";
        return {};
    }

    void select(int index) { buttons[static_cast<size_t>(juce::jlimit(0, static_cast<int>(buttons.size()) - 1, index))]
                                 ->setToggleState(true, juce::sendNotificationSync); }
    void show(int index)
    {
        for (size_t i = 0; i < pages.size(); ++i)
            pages[i]->setVisible(static_cast<int>(i) == index);
        current = index;
        if (onShow)
            onShow();
    }
    // the oscillator whose page is open (its wave is on the screen above), -1 on the other pages
    int oscillator() const noexcept { return current < 3 ? current : -1; }
    std::function<void()> onShow;

    void resized() override
    {
        const int w = (getWidth() - 8 * 4) / static_cast<int>(buttons.size());
        for (size_t i = 0; i < buttons.size(); ++i)
            buttons[i]->setBounds(static_cast<int>(i) * (w + 4), 0, w, 22);
        for (auto& page : pages)
            page->setBounds(0, 28, getWidth(), getHeight() - 28);
    }

private:
    void parameterValueChanged(int, float) override {}
    // only a hand on a control makes a gesture: presets, projects and automation do not switch the engine
    void parameterGestureChanged(int index, bool starting) override
    {
        if (busy || !juce::MessageManager::existsAndIsCurrentThread())
            return;
        const auto* parameter = dynamic_cast<juce::AudioProcessorParameterWithID*>(bass.getParameters()[index]);
        if (parameter == nullptr)
            return;
        const juce::ScopedValueSetter<bool> guard(busy, true);
        const auto& id = parameter->paramID;
        const auto set = [this](const char* name, float v)
        {
            if (auto* p = bass.apvts.getParameter(name))
                p->setValueNotifyingHost(p->convertTo0to1(v));
        };
        if (id == "advEngine")
        {
            // Advanced chosen by hand: never silence where the Classic sound was
            if (!starting && valueOf(bass.apvts, "advEngine") == 1)
                bass.enterAdvanced();
        }
        else if (starting)
        {
            if (valueOf(bass.apvts, "advEngine") == 0)
                bass.enterAdvanced();
        }
        else if (id == "advOscAWave" || id == "advOscATable")
        {
            set("advSynthA", 0.0f); // a wave picked: OSC A plays that one
            set("advDrawA", 0.0f);
            if (id == "advOscATable")
                set("advOscAWave", static_cast<float>(BassSettings::AdvWavetable));
        }
        else if ((id == "advDrawA" || id == "advSynthA") && valueOf(bass.apvts, id) == 1) // one or the other
        {
            set(id == "advDrawA" ? "advSynthA" : "advDrawA", 0.0f);
            set("advOscAOn", 1.0f);
        }
        refresh();
    }

    Bass808Processor& bass;
    bool busy = false;
    std::vector<std::unique_ptr<juce::TextButton>> buttons;
    std::vector<std::unique_ptr<Page>> pages;
    int current = 0;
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
    saveButton.setTooltip("Save this sound as a preset (Documents/HamloProd/Bass808 Presets, shared with HPDG)");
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
        { "PITCH", 2, { { Item::Knob, "punch", "Pitch Drop" }, { Item::Knob, "punchTime", "Pitch Time" } } },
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
                         { Item::Toggle, "smpInvert", "INVERT" }, { Item::Knob, "sub", "Sub" }, { Item::Knob, "phantom", "Phantom" } } },
        { "OSC B", 2, { { Item::Knob, "oscBLevel", "Level" }, { Item::Knob, "oscBShape", "Shape" },
                        { Item::Knob, "oscBDecay", "Decay" }, { Item::Knob, "oscBSustain", "Sustain" } } },
        { "PUNCH / DECAY", 2, { { Item::Knob, "hitDb", "Punch" }, { Item::Knob, "dropDb", "Drop" },
                                  { Item::Knob, "dropMs", "Drop Time" }, { Item::Knob, "tailSec", "Tail -6 dB" } } },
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
        { "SUB / WIDTH", 2, { { Item::Combo, "mSub", "Mode" }, { Item::Knob, "mSubHz", "Sub Freq" }, { Item::Knob, "mLowGain", "Low Gain" },
                              { Item::Knob, "mFreq", "Freq" }, { Item::Knob, "mWidth", "Width" }, { Item::Toggle, "mLimit", "LIMIT" } } },
        { "STEREO HARMONICS", 2, { { Item::Combo, "mHarmType", "Type" }, { Item::Knob, "mHarm", "Amount" },
                                   { Item::Knob, "mHarmSide", "Mid / Side" }, { Item::Knob, "mDampen", "Dampen" } } },
        { "DYNAMICS", 2, { { Item::Knob, "mThresh", "Threshold" }, { Item::Knob, "mRatio", "Ratio" },
                           { Item::Knob, "mAttack", "Attack" }, { Item::Knob, "mRelease", "Release" },
                           { Item::Knob, "mDyn", "Auto Dyn" }, { Item::Knob, "mMakeup", "Makeup" }, { Item::Knob, "mMix", "Mix" } } },
        { "EQ / CLIP", 2, { { Item::Knob, "mWeight", "50 Hz" }, { Item::Knob, "mBody", "220 Hz" },
                            { Item::Knob, "mPresence", "1 kHz" }, { Item::Knob, "mClip", "Clip In" } } },
    });
    for (auto& page : pages)
        addChildComponent(*page);
    auto advanced = std::make_unique<AdvancedPanel>(bass);
    advancedOscillator = [panel = advanced.get()] { return panel->oscillator(); };
    advanced->onShow = [this] { if (advancedPanel->isVisible()) showAdvancedScreen(); };
    refreshAdvanced = [this, panel = advanced.get()]
    {
        panel->refresh();
        screen.setHint(panel->isVisible() ? panel->hint() : juce::String());
    };
    showAdvancedPage = [panel = advanced.get()](int page) { panel->select(page); };
    advancedPanel = std::move(advanced);
    addChildComponent(*advancedPanel);

    sectionStrip = std::make_unique<SectionStrip>(bass);
    addAndMakeVisible(*sectionStrip);
    presetBrowser = std::make_unique<BassPresetBrowser>(bass);
    presetBrowser->onLoaded = [this] { updatePresetName(); sectionStrip->clearSelections(); };
    addChildComponent(*presetBrowser);
    updatePresetName();

    tabs[0].setToggleState(true, juce::dontSendNotification);
    selectTab(0);
    setSize(kWidth, kHeight);
    startTimerHz(10);
}

Bass808Editor::~Bass808Editor()
{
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
    if (refreshAdvanced)
        refreshAdvanced();
    if (index == 5)
        showAdvancedScreen();
    else
        screen.setMode(static_cast<Bass808Screen::Mode>(index));
    if (sectionStrip != nullptr)
    {
        sectionStrip->setSection(index == 5 ? 2 : index);
        sectionStrip->setVisible(index != 5); // the panel's sub-tabs sit there
    }
}

// ADVANCED: the open oscillator's own wave, on the other pages the whole sound (MIX's screen)
void Bass808Editor::showAdvancedScreen()
{
    if (refreshAdvanced)
        refreshAdvanced();
    const int oscillator = advancedOscillator ? advancedOscillator() : -1;
    if (oscillator >= 0)
        screen.setOscillator(oscillator);
    screen.setMode(oscillator >= 0 ? Bass808Screen::Oscillator : Bass808Screen::Mix);
}

void Bass808Editor::showAdvanced(int page)
{
    showTab(5);
    if (showAdvancedPage)
        showAdvancedPage(page);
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
    if (refreshAdvanced)
        refreshAdvanced();
    if (messageTicks > 0 && --messageTicks == 0)
        repaint();
}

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
    g.drawText("BASS INSTRUMENT  /  HAMLOPROD", 19, 38, 200, 14, juce::Justification::centredLeft);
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
