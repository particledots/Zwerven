// The panel's own controls: knobs, pill switches, the seed box, and the look of menus, buttons and pop-ups.
// Copied from TrigMatrix 0.1.0 (the look and the knob are the ones of Anamnesis 0.3.1 / Continuo). New here: the
// lamp switch (ZwToggle), smaller pill and menu text to fit the approved draft, and dimming of single pill choices.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Style.h"

class ZwLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ZwLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return comboFont(); }
    juce::Font getPopupMenuFont() override { return ZwStyle::font (13.0f); }

    // The closed menu's text: its font, and the room it has inside a menu of this width (panel units).
    static juce::Font comboFont() { return ZwStyle::font (10.0f, false, 0.6f); }
    static float comboRoom (int boxWidth) { return (float) boxWidth - 14.0f - 6.0f; }
    static juce::Font buttonFont() { return ZwStyle::font (9.5f, false, 1.2f); }
};

// A knob bound to one parameter: a black skirt with a cream cap and a dark pointer line. Its gold range arc is part of
// the panel's fixed artwork. The bounds are the arc's square, so the whole ring can be grabbed.
class ZwKnob : public juce::Slider
{
public:
    ZwKnob (juce::AudioProcessorValueTreeState&, const char* paramId);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A row of choices in a gold pill, bound to one parameter; the chosen one is lit by a blue lamp.
class ZwPill : public juce::Component
{
public:
    ZwPill (juce::RangedAudioParameter&, juce::StringArray labels, std::vector<float> widths = {});
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    const juce::StringArray& getLabels() const { return labels; }
    float widthOfChoice (int i) const;
    static juce::Font labelFont() { return ZwStyle::font (9.5f, false, 0.6f); }
    // A choice that does nothing yet (milestone 2) is drawn dimmed and cannot be clicked.
    void setChoiceDimmed (int i, bool dimmed) { dimmedChoice = dimmed ? i : -1; repaint(); }

private:
    juce::StringArray labels;
    int dimmedChoice = -1;
    std::vector<float> widths;
    int selected = 0;
    juce::ParameterAttachment attachment;
};

// A lamp switch bound to an on/off parameter, with an optional label to its right.
class ZwToggle : public juce::Component
{
public:
    ZwToggle (juce::RangedAudioParameter&, juce::String label);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool isOn() const { return on; }
    static juce::Font labelFont() { return ZwStyle::font (9.5f, true, 1.4f); }

private:
    juce::String label;
    bool on = false;
    juce::ParameterAttachment attachment;
};

// The Seed: drag up or down, turn the mouse wheel, or double-click and type a number.
class ZwSeedBox : public juce::Component
{
public:
    explicit ZwSeedBox (juce::RangedAudioParameter&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    int getValue() const { return value; }
    void setValue (int v);          // one complete change, as a click makes it

private:
    int value = 1, dragStart = 1;
    bool dragging = false;
    float wheel = 0.0f;
    std::unique_ptr<juce::TextEditor> editor;
    juce::ParameterAttachment attachment;
    void closeEditor (bool keep);
};
