// The Zwerven panel in the gold "sections" look of Anamnesis 0.3.1 (draft approved 2026-12-10). Laid out at
// 874 x 668 units and scaled to the window by the Zoom menu (75% to 200%).
//
// Drawing is split in two so the panel stays light to draw:
//   - the fixed artwork (frames, titles, labels, knob arcs, the fixed flow lines) is a child component drawn once into
//     a stored picture (again only when the window is opened or zoomed);
//   - 30 times a second only what has changed is redrawn: the gate lamps and the last 16 ticks, the notes, the Deja Vu
//     loop position, the Y level, the values under the knobs and the flow lines that come and go.
// Nothing is drawn while the window is closed (the panel and its timer only exist while it is open).

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"
#include <juce_gui_basics/juce_gui_basics.h>

class ZwervenPanel final : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = ZwStyle::panelW, H = ZwStyle::panelH;
    explicit ZwervenPanel (ZwervenAudioProcessor&);
    ~ZwervenPanel() override;
    void paintOverChildren (juce::Graphics&) override;

    std::function<void (int)> onZoomChosen;
    juce::ComboBox& getZoomMenu() { return zoomMenu; }

    // What the panel shows (also used by the check program).
    juce::String valueText (const char* paramId) const;
    juce::String laneInfo (int voice) const;
    juce::String laneNote (int voice) const;
    juce::String loopText() const;
    juce::String levelText() const;
    bool isDimmed (const juce::String& componentId) const;

    // For the check program.
    juce::Component& getBackdrop() { return backdrop; }
    static juce::Array<juce::Rectangle<int>> liveAreas();
    void refreshNow() { timerCallback(); }
    struct Frame { float x, y, w, h; const char* title; };
    static const std::vector<Frame>& frames();

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (ZwervenPanel& p) : owner (p) {}
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        ZwervenPanel& owner;
    };

    struct State
    {
        zwerven::Settings s;
        zwerven::Display d;
        bool learning = false;
        int learnedNotes[zwerven::kNumLearnedScales] {};      // how many notes each slot holds
    };

    ZwervenAudioProcessor& proc;
    juce::AudioProcessorValueTreeState& apvts;
    ZwLookAndFeel lnf;
    Backdrop backdrop { *this };

    juce::ComboBox zoomMenu, modelBox, loopBox, keyBox, octaveBox, scaleBox, xClockBox, yRateBox, velocityBox, ccChannelBox;
    juce::ComboBox drumBox[3], channelBox[3];
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> boxAttachments;
    std::vector<std::unique_ptr<ZwKnob>> knobs;
    std::vector<std::unique_ptr<ZwPill>> pills;
    std::vector<std::unique_ptr<ZwToggle>> toggles;
    std::unique_ptr<ZwSeedBox> seedBox;
    juce::TextButton newSeed { "NEW SEED" }, learn { "LEARN" };

    State state;
    bool stateValid = false;

    void timerCallback() override;
    void applyDimming();
    void paintBackdrop (juce::Graphics&);
    ZwKnob& knob (const char* id, int cx, int cy, int r);
    ZwPill& pill (const char* id, juce::StringArray labels, juce::Rectangle<int>);
    ZwToggle& toggle (const char* id, juce::String label, juce::Rectangle<int>);
    void menu (juce::ComboBox&, const char* id, juce::Rectangle<int>, int kind = 0);
    juce::Component* byId (const juce::String& id) const;
};

class ZwervenAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit ZwervenAudioProcessorEditor (ZwervenAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    ZwervenPanel& getPanel() { return panel; }
    void applyZoom (int zoomIndex);
private:
    ZwervenAudioProcessor& proc;
    ZwervenPanel panel;
};
