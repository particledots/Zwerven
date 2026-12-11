#include "Controls.h"
#include <ZwFontData.h>

using namespace ZwStyle;

// ------------------------------------------------------------------------------------------------ fonts

namespace
{
    juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
    struct Faces
    {
        juce::Typeface::Ptr regular = load (ZwFontData::SpaceGroteskRegular_ttf, ZwFontData::SpaceGroteskRegular_ttfSize);
        juce::Typeface::Ptr medium  = load (ZwFontData::SpaceGroteskMedium_ttf, ZwFontData::SpaceGroteskMedium_ttfSize);
        juce::Typeface::Ptr title   = load (ZwFontData::MarcellusRegular_ttf, ZwFontData::MarcellusRegular_ttfSize);
    };
    Faces& faces() { static Faces f; return f; }

    juce::Font make (juce::Typeface::Ptr face, float size, float spacing)
    {
        // If a font could not be read for any reason, fall back to the system font rather than draw nothing.
        juce::FontOptions o = face != nullptr ? juce::FontOptions (face) : juce::FontOptions();
        juce::Font f (o.withPointHeight (size));
        if (spacing > 0.0f)
            f = f.withExtraKerningFactor (spacing / f.getHeight());
        return f;
    }
}

juce::Font ZwStyle::font (float size, bool medium, float spacing)
{
    return make (medium ? faces().medium : faces().regular, size, spacing);
}

juce::Font ZwStyle::titleFont()
{
    return make (faces().title, titleSize, 8.0f);
}

// ------------------------------------------------------------------------------------------------ look

ZwLookAndFeel::ZwLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, menu());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, lampFill());
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    // The closed menu's own label stays invisible: drawComboBox writes the name itself.
    setColour (juce::ComboBox::textColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::backgroundColourId, panel());
    setColour (juce::ComboBox::outlineColourId, gold());
    setColour (juce::ComboBox::arrowColourId, gold());
    setColour (juce::Label::textColourId, text());
    setColour (juce::TextEditor::backgroundColourId, menu());
    setColour (juce::TextEditor::textColourId, text());
    setColour (juce::TextEditor::highlightColourId, lampFill());
    setColour (juce::TextEditor::outlineColourId, gold());
    setColour (juce::TextEditor::focusedOutlineColourId, gold());
}

void ZwLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                      juce::Slider&)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float u = juce::jmin (r.getWidth(), r.getHeight()) / 62.0f;     // one panel unit
    const auto c = r.getCentre();
    auto disc = [&] (float radius, juce::Colour fill, juce::Colour line, float lw)
    {
        g.setColour (fill);
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (line);
        g.drawEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, lw);
    };
    disc (22.0f * u, skirt(), skirtLine(), 1.2f * u);
    disc (16.0f * u, cap(), capLine(), 0.8f * u);

    const float a = start + pos * (end - start);
    const float sx = std::sin (a), sy = -std::cos (a);
    juce::Path p;
    p.startNewSubPath (c.x + 5.0f * u * sx, c.y + 5.0f * u * sy);
    p.lineTo (c.x + 15.0f * u * sx, c.y + 15.0f * u * sy);
    g.setColour (pointer());
    g.strokePath (p, juce::PathStrokeType (2.0f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void ZwLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const LogScope log (box);
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.8f);
    juce::Path chevron;
    const float cx = (float) w - 13.0f, cy = (float) h * 0.5f;
    chevron.startNewSubPath (cx - 4.0f, cy - 2.5f);
    chevron.lineTo (cx, cy + 2.5f);
    chevron.lineTo (cx + 4.0f, cy - 2.5f);
    g.strokePath (chevron, juce::PathStrokeType (0.9f));
    // the chosen name, centred in the room left of the chevron
    textIn (g, box.getText(), comboFont(), (float) (w - 14) * 0.5f, (float) h * 0.5f + 3.6f, text(), juce::Justification::centred);
}

void ZwLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBorderSize (juce::BorderSize<int> (0));
    label.setBounds (0, 0, box.getWidth() - 14, box.getHeight());
    label.setJustificationType (juce::Justification::centred);
    label.setFont (comboFont());
}

void ZwLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    if (over || down)
    {
        g.setColour (down ? lampFill() : skirt());
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    }
    g.setColour (gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.8f);
}

void ZwLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const LogScope log (b);
    textIn (g, b.getButtonText(), buttonFont(), (float) b.getWidth() * 0.5f, (float) b.getHeight() * 0.5f + 3.4f, text(),
            juce::Justification::centred);
}

// ------------------------------------------------------------------------------------------------ knob

ZwKnob::ZwKnob (juce::AudioProcessorValueTreeState& state, const char* paramId)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    setVelocityBasedMode (false);
    setMouseDragSensitivity (180);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *this);
    if (auto* p = state.getParameter (paramId))
        setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));   // double-click: back to default
}

// ------------------------------------------------------------------------------------------------ pill

ZwPill::ZwPill (juce::RangedAudioParameter& p, juce::StringArray l, std::vector<float> w)
    : labels (std::move (l)), widths (std::move (w)),
      attachment (p, [this] (float v) { selected = juce::roundToInt (v); repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

float ZwPill::widthOfChoice (int i) const
{
    return widths.size() == (size_t) labels.size() ? widths[(size_t) i] : (float) getWidth() / (float) labels.size();
}

void ZwPill::paint (juce::Graphics& g)
{
    const LogScope log (*this);
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const auto f = labelFont();
    g.setColour (gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.7f);
    float x = 0.0f;
    for (int i = 0; i < labels.size(); ++i)
    {
        const float cw = widthOfChoice (i);
        if (i > 0)
        {
            g.setColour (gold());
            g.fillRect (x - 0.35f, r.getY() + 0.5f, 0.7f, r.getHeight() - 1.0f);
        }
        const bool on = selected == i;
        const float cx = x + cw * 0.5f + (on ? 4.0f : 0.0f), cy = r.getCentreY();
        textIn (g, labels[i], f, cx, cy + 3.6f, (on ? text() : muted()).withMultipliedAlpha (i == dimmedChoice ? dimAlpha : 1.0f),
                juce::Justification::centred);
        if (on) drawLamp (g, cx - widthOf (labels[i], f) * 0.5f - 7.0f, cy, true, 2.2f);
        x += cw;
    }
}

void ZwPill::mouseDown (const juce::MouseEvent& e)
{
    float x = 0.0f;
    for (int i = 0; i < labels.size(); ++i)
    {
        x += widthOfChoice (i);
        if ((float) e.x < x || i == labels.size() - 1)
        {
            if (i != dimmedChoice && isEnabled()) attachment.setValueAsCompleteGesture ((float) i);
            return;
        }
    }
}

// ------------------------------------------------------------------------------------------------ lamp switch

ZwToggle::ZwToggle (juce::RangedAudioParameter& p, juce::String l)
    : label (std::move (l)), attachment (p, [this] (float v) { on = v > 0.5f; repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

void ZwToggle::paint (juce::Graphics& g)
{
    const LogScope log (*this);
    const float cy = (float) getHeight() * 0.5f;
    drawLamp (g, 8.0f, cy, on, 3.2f);
    if (label.isNotEmpty())
        textIn (g, label, labelFont(), 20.0f, cy + 3.4f, on ? text() : soft(), juce::Justification::centredLeft);
}

void ZwToggle::mouseDown (const juce::MouseEvent&)
{
    if (isEnabled()) attachment.setValueAsCompleteGesture (on ? 0.0f : 1.0f);
}

// ------------------------------------------------------------------------------------------------ seed

ZwSeedBox::ZwSeedBox (juce::RangedAudioParameter& p)
    : attachment (p, [this] (float v) { value = juce::roundToInt (v); repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

void ZwSeedBox::setValue (int v) { attachment.setValueAsCompleteGesture ((float) juce::jlimit (1, 9999, v)); }

void ZwSeedBox::paint (juce::Graphics& g)
{
    const LogScope log (*this);
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.8f);
    if (editor == nullptr)
        textIn (g, juce::String (value), font (10.0f, false, 0.6f), r.getCentreX(), r.getCentreY() + 4.0f, text(), juce::Justification::centred);
}

void ZwSeedBox::mouseDown (const juce::MouseEvent&)
{
    dragStart = value;
    dragging = true;
    attachment.beginGesture();
}

void ZwSeedBox::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging)
        attachment.setValueAsPartOfGesture ((float) juce::jlimit (1, 9999, dragStart - e.getDistanceFromDragStartY()));
}

void ZwSeedBox::mouseUp (const juce::MouseEvent&)
{
    if (dragging) attachment.endGesture();
    dragging = false;
}

void ZwSeedBox::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& d)
{
    wheel += d.deltaY;
    if (std::abs (wheel) < 0.05f) return;
    setValue (value + (wheel > 0.0f ? 1 : -1));
    wheel = 0.0f;
}

void ZwSeedBox::mouseDoubleClick (const juce::MouseEvent&)
{
    editor = std::make_unique<juce::TextEditor>();
    editor->setBounds (getLocalBounds().reduced (6, 1));
    editor->setFont (font (10.0f, false, 0.6f));
    editor->setJustification (juce::Justification::centred);
    editor->setInputRestrictions (4, "0123456789");
    editor->setText (juce::String (value), false);
    editor->onReturnKey = [this] { closeEditor (true); };
    editor->onFocusLost = [this] { closeEditor (true); };
    editor->onEscapeKey = [this] { closeEditor (false); };
    addAndMakeVisible (*editor);
    editor->selectAll();
    editor->grabKeyboardFocus();
    repaint();
}

void ZwSeedBox::closeEditor (bool keep)
{
    if (editor == nullptr) return;
    const int typed = editor->getText().getIntValue();
    // the editor is calling us: delete it after it has finished
    juce::Component::SafePointer<ZwSeedBox> self (this);
    editor->onFocusLost = nullptr;
    editor->setVisible (false);
    juce::MessageManager::callAsync ([self] { if (self != nullptr) { self->editor.reset(); self->repaint(); } });
    if (keep && typed > 0) setValue (typed);
}
