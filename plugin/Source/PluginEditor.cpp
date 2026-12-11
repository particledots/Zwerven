#include "PluginEditor.h"
#include "Parameters.h"
#include <zwerven/Scales.h>

#include <cmath>

using namespace ZwStyle;

namespace
{
    // Rows of the top sections (centre lines) and knob centres, as in the approved draft.
    constexpr int kR1 = 196, kR2 = 222, kR3 = 248, kR4 = 274, kR5 = 300;
    constexpr int kKnobY = 110;
    constexpr float kLaneY[3] = { 368.0f, 400.0f, 432.0f };
    constexpr float kCellX = 130.0f, kCellStep = 19.0f;
    constexpr float kVoiceRowY[3] = { 536.0f, 564.0f, 592.0f };
    constexpr float kCcRowY[4] = { 542.0f, 568.0f, 594.0f, 620.0f };
    constexpr float kDvCentre = 410.5f;

    // frames: x, y, w, h
    constexpr float kTX = 14.5f, kDX = 322.5f, kXX = 510.5f, kAY = 50.5f, kAH = 276.0f;
    constexpr float kLX = 14.5f, kYX = 620.5f, kBY = 338.5f, kBH = 132.0f;
    constexpr float kCY = 482.5f, kCcX = 482.5f, kCH = 172.0f;

    const juce::Font& capsFont()  { static const juce::Font f = font (9.5f, true, 1.4f); return f; }
    const juce::Font& rowFont()   { static const juce::Font f = font (9.0f, true, 1.2f); return f; }
    const juce::Font& valueFont() { static const juce::Font f = font (10.0f); return f; }
    const juce::Font& smallFont() { static const juce::Font f = font (9.0f); return f; }
    const juce::Font& noteFont()  { static const juce::Font f = font (16.0f, true); return f; }

    const juce::String& dot() { static const juce::String s = juce::String::fromUTF8 (" \xc2\xb7 "); return s; }
    const juce::String& arrow() { static const juce::String s = juce::String::fromUTF8 (" \xe2\x86\x92 "); return s; }

    void line (juce::Graphics& g, std::initializer_list<juce::Point<float>> pts)
    {
        std::vector<juce::Point<float>> v (pts);
        juce::Path p;
        p.startNewSubPath (v[0]);
        for (size_t i = 1; i < v.size(); ++i) p.lineTo (v[i]);
        g.setColour (gold());
        g.strokePath (p.createPathWithRoundedCorners (4.0f), juce::PathStrokeType (0.9f));
    }

    void node (juce::Graphics& g, float x, float y)
    {
        g.setColour (panel());
        g.fillEllipse (x - 2.2f, y - 2.2f, 4.4f, 4.4f);
        g.setColour (gold());
        g.drawEllipse (x - 2.2f, y - 2.2f, 4.4f, 4.4f, 0.9f);
    }

    void ring (juce::Graphics& g, float x, float y, float r)
    {
        juce::Path arc;
        arc.addCentredArc (x, y, r, r, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        g.setColour (gold());
        g.strokePath (arc, juce::PathStrokeType (0.9f));
        const float d = r * 0.70710678f;
        g.fillEllipse (x - d - 1.8f, y + d - 1.8f, 3.6f, 3.6f);
        g.fillEllipse (x + d - 1.8f, y + d - 1.8f, 3.6f, 3.6f);
    }

    juce::String shortNote (int note)
    {
        static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        if (note < 0) return juce::String::fromUTF8 ("\xe2\x80\x93");
        return juce::String (names[note % 12]) + juce::String (note / 12 - 2);
    }

    // The knobs: id, centre, ring radius, label.
    struct KnobSpec { const char* id; int x, y, r; const char* label; };
    const KnobSpec kKnobs[] = {
        { ZwParams::rate, 64, kKnobY, 26, "RATE" },     { ZwParams::tBias, 162, kKnobY, 26, "BIAS" },
        { ZwParams::jitter, 260, kKnobY, 26, "JITTER" }, { ZwParams::gateLength, 238, 232, 18, "LENGTH" },
        { ZwParams::gateVary, 286, 232, 18, "VARY" },    { ZwParams::dejaVu, 410, kKnobY, 26, "AMOUNT" },
        { ZwParams::xSpread, 568, kKnobY, 26, "SPREAD" }, { ZwParams::xBias, 685, kKnobY, 26, "BIAS" },
        { ZwParams::xSteps, 802, kKnobY, 26, "STEPS" },  { ZwParams::ySpread, 660, 372, 18, "SPREAD" },
        { ZwParams::yBias, 708, 372, 18, "BIAS" },       { ZwParams::ySteps, 756, 372, 18, "STEPS" },
    };

    struct RowTitle { const char* text; float x, y; };
    const RowTitle kRowTitles[] = {
        { "CLOCK", 28, kR1 }, { "RANGE", 28, kR2 }, { "MODEL", 28, kR3 },
        { "LOOP", 336, kR1 }, { "t", 336, kR2 }, { "X", 336, kR3 },
        { "MODE", 524, kR1 }, { "RANGE", 524, kR2 }, { "SCALE", 524, kR3 }, { "CLOCK", 524, kR4 }, { "INPUT", 524, kR5 },
        { "KEY", 740, kR1 }, { "OCTAVE", 740, kR2 },
        { "VELOCITY", 30, 628 }, { "CHANNEL", 496, 510 }, { "SEED", 694, 510 },
    };
}

// ================================================================================================ layout tables

const std::vector<ZwervenPanel::Frame>& ZwervenPanel::frames()
{
    static const std::vector<Frame> f = {
        { kTX, kAY, 296, kAH, "t  \xc2\xb7  RANDOM GATES" }, { kDX, kAY, 176, kAH, "DEJA VU" },
        { kXX, kAY, 350, kAH, "X  \xc2\xb7  RANDOM VOLTAGES" },
        { kLX, kBY, 594, kBH, "LIVE" }, { kYX, kBY, 240, kBH, "Y  \xc2\xb7  SLOW RANDOM" },
        { 14.5f, kCY, 456, kCH, "NOTES OUT" }, { kCcX, kCY, 186, kCH, "CC OUT  \xc2\xb7  14-BIT" },
        { 680.5f, kCY, 180, kCH, "SEED  \xc2\xb7  CYCLE" },
    };
    return f;
}

juce::Array<juce::Rectangle<int>> ZwervenPanel::liveAreas()
{
    juce::Array<juce::Rectangle<int>> a;
    a.add ({ 100, 356, 500, 88 });           // 0: lamps, the last 16 ticks, notes, lane info
    a.add ({ 330, 266, 162, 44 });           // 1: the Deja Vu loop dots and text
    a.add ({ 20, 158, 290, 12 });            // 2: t values
    a.add ({ 212, 272, 98, 12 });            // 3: gate values
    a.add ({ 330, 158, 162, 12 });           // 4: Deja Vu value
    a.add ({ 516, 158, 340, 12 });           // 5: X values
    a.add ({ 630, 412, 150, 12 });           // 6: Y values
    a.add ({ 632, 430, 222, 28 });           // 7: Y level
    a.add ({ 306, 214, 22, 40 });            // 8: Deja Vu to t / X (gaps)
    a.add ({ 494, 214, 22, 40 });            // 9
    a.add ({ 604, 360, 22, 80 });            // 10: X2's clock to Y
    a.add ({ 638, 466, 18, 22 });            // 11: Y to CC
    a.add ({ 736, kR5 - 12, 114, 24 });      // 12: the lamp on Learn
    return a;
}

// ================================================================================================ panel

ZwervenPanel::ZwervenPanel (ZwervenAudioProcessor& p) : proc (p), apvts (p.getValueTreeState())
{
    setLookAndFeel (&lnf);
    using namespace ZwParams;
    state.s = read (apvts);

    backdrop.setBounds (0, 0, W, H);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    for (int i = 0; i < ZwervenAudioProcessor::kNumZooms; ++i)
        zoomMenu.addItem (juce::String (juce::roundToInt (ZwervenAudioProcessor::kZooms[i] * 100.0f)) + "%", i + 1);
    zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
    zoomMenu.setBounds (786, 16, 74, 18);
    zoomMenu.setComponentID ("zoom");
    zoomMenu.onChange = [this]
    {
        const int z = zoomMenu.getSelectedId() - 1;
        if (z >= 0 && onZoomChosen) onZoomChosen (z);
    };
    addAndMakeVisible (zoomMenu);

    for (const auto& k : kKnobs) knob (k.id, k.x, k.y, k.r);

    // t
    pill (ZwParams::clock, { "SYNC", "FREE" }, { 84, kR1 - 9, 120, 18 });
    pill (range, { juce::String::fromUTF8 ("\xc3\xb7" "4"), juce::String::fromUTF8 ("\xc3\x97" "1"), juce::String::fromUTF8 ("\xc3\x97" "4") },
          { 84, kR2 - 9, 120, 18 });
    menu (modelBox, model, { 84, kR3 - 9, 120, 18 });

    // Deja Vu
    menu (loopBox, loopLength, { 392, kR1 - 9, 92, 18 }, 2);
    pill (tDejaVu, { "OFF", "ON", "LOCK" }, { 352, kR2 - 9, 132, 18 });
    pill (xDejaVu, { "OFF", "ON", "LOCK" }, { 352, kR3 - 9, 132, 18 });

    // X
    pill (xMode, { "SAME", "BUMP", "TILT" }, { 572, kR1 - 9, 156, 18 });
    pill (xRange, { "2 OCT", "5 OCT", juce::String::fromUTF8 ("\xc2\xb1" "5") }, { 572, kR2 - 9, 156, 18 });
    menu (keyBox, key, { 796, kR1 - 9, 50, 18 });
    menu (octaveBox, octave, { 796, kR2 - 9, 50, 18 });
    menu (scaleBox, scale, { 572, kR3 - 9, 274, 18 });
    menu (xClockBox, xClock, { 572, kR4 - 9, 156, 18 });
    pill (xInput, { "RANDOM", "NOTES" }, { 572, kR5 - 9, 156, 18 });
    learn.setBounds (740, kR5 - 9, 106, 18);
    learn.setComponentID ("learn");
    learn.onClick = [this] { proc.setLearning (! proc.isLearning()); timerCallback(); };
    addAndMakeVisible (learn);

    // Y
    menu (yRateBox, yRate, { 786, 371, 60, 18 });

    // Notes out
    for (int v = 0; v < 3; ++v)
    {
        const int y = (int) kVoiceRowY[v];
        toggle (voiceOnIds[v], {}, { 129, y - 9, 18, 18 });
        pill (voicePlaysIds[v], { "PITCH", "DRUM" }, { 164, y - 9, 96, 18 });
        menu (drumBox[v], voiceDrumIds[v], { 274, y - 9, 82, 18 }, 1);
        menu (channelBox[v], voiceChannelIds[v], { 368, y - 9, 82, 18 }, 2);
    }
    menu (velocityBox, velocity, { 110, 619, 70, 18 }, 2);

    // CC out
    menu (ccChannelBox, ccChannel, { 592, 501, 62, 18 }, 2);
    toggle (ccY, "Y", { 496, (int) kCcRowY[0] - 9, 50, 18 });
    for (int c = 0; c < 3; ++c) toggle (ccXIds[c], "X" + juce::String (c + 1), { 496, (int) kCcRowY[c + 1] - 9, 50, 18 });

    // Seed and cycle
    seedBox = std::make_unique<ZwSeedBox> (*apvts.getParameter (ZwParams::seed));
    seedBox->setBounds (750, 501, 96, 18);
    seedBox->setComponentID (ZwParams::seed);
    addAndMakeVisible (*seedBox);
    newSeed.setBounds (694, 531, 152, 18);
    newSeed.setComponentID ("newSeed");
    newSeed.onClick = [this]
    {
        int v = seedBox->getValue();
        while (v == seedBox->getValue()) v = 1 + juce::Random::getSystemRandom().nextInt (9999);
        seedBox->setValue (v);
    };
    addAndMakeVisible (newSeed);
    pill (cycle, { "EVOLVE", "REPEAT" }, { 694, 585, 152, 18 });

    setSize (W, H);
    timerCallback();
    startTimerHz (30);
}

ZwervenPanel::~ZwervenPanel() { stopTimer(); setLookAndFeel (nullptr); }

ZwKnob& ZwervenPanel::knob (const char* id, int cx, int cy, int r)
{
    knobs.push_back (std::make_unique<ZwKnob> (apvts, id));
    auto& k = *knobs.back();
    k.setBounds (cx - r, cy - r, 2 * r, 2 * r);
    k.setComponentID (id);
    addAndMakeVisible (k);
    return k;
}

ZwPill& ZwervenPanel::pill (const char* id, juce::StringArray labels, juce::Rectangle<int> r)
{
    pills.push_back (std::make_unique<ZwPill> (*apvts.getParameter (id), std::move (labels)));
    auto& s = *pills.back();
    s.setBounds (r);
    s.setComponentID (id);
    addAndMakeVisible (s);
    return s;
}

ZwToggle& ZwervenPanel::toggle (const char* id, juce::String label, juce::Rectangle<int> r)
{
    toggles.push_back (std::make_unique<ZwToggle> (*apvts.getParameter (id), std::move (label)));
    auto& t = *toggles.back();
    t.setBounds (r);
    t.setComponentID (id);
    addAndMakeVisible (t);
    return t;
}

// kind: 0 = the parameter's own menu entries, 1 = note names, 2 = numbers
void ZwervenPanel::menu (juce::ComboBox& b, const char* id, juce::Rectangle<int> r, int kind)
{
    auto* p = apvts.getParameter (id);
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p))
    {
        for (int i = 0; i < c->choices.size(); ++i)
        {
            // The list keeps "(M2)" in some names (nothing in it is ever renamed); the panel leaves it off.
            const auto name = c->choices[i].replace (" (M2)", "");
            b.addItem (kind == 2 ? name + (juce::String (id) == ZwParams::loopLength ? " steps" : "") : name, i + 1);
        }
    }
    else
    {
        const auto range = p->getNormalisableRange();
        for (int v = juce::roundToInt (range.start), i = 1; v <= juce::roundToInt (range.end); ++v, ++i)
            b.addItem (kind == 1 ? ZwParams::noteName (v) : juce::String (v), i);
    }
    boxAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, id, b));
    b.setBounds (r);
    b.setComponentID (id);
    addAndMakeVisible (b);
}

juce::Component* ZwervenPanel::byId (const juce::String& id) const
{
    for (auto* c : getChildren())
        if (c->getComponentID() == id) return c;
    return nullptr;
}

// ------------------------------------------------------------------------------------------------ what is shown

juce::String ZwervenPanel::valueText (const char* id) const
{
    using namespace ZwParams;
    const auto& s = state.s;
    const juce::String key (id);
    auto pct = [] (float v) { return percentText (v); };
    if (key == rate)
        return s.clock == zwerven::kClockSync ? juce::String (zwerven::syncRateName (s.rate, s.range))
                                              : juce::String (zwerven::freeRateHz (s.rate, s.range), 2) + " Hz";
    if (key == tBias) return pct (s.tBias);
    if (key == jitter) return pct (s.jitter);
    if (key == gateLength) return juce::String (juce::roundToInt (5.0f + 90.0f * s.gateLength)) + " %";
    if (key == gateVary) return pct (s.gateVary);
    if (key == dejaVu)
    {
        const float d = s.dejaVu;
        if (d >= 0.47f && d <= 0.53f) return "locked";
        const float m = d < 0.47f ? d * 1.06382978723f : 0.5f + (d - 0.53f) * 1.06382978723f;
        const float pr = (2.0f * m - 1.0f) * (2.0f * m - 1.0f);
        return juce::String (juce::roundToInt (pr * 100.0f)) + (d < 0.5f ? " % new" : " % jumps");
    }
    if (s.input == zwerven::kInputNotes && key == xSpread)
    {
        // your notes: Bias transposes them, Spread sets how far it reaches
        const float oct = std::round (20.0f * s.xSpread) / 10.0f;
        if (oct == 0.0f) return "no reach";
        const bool whole = std::abs (oct - std::round (oct)) < 0.01f;
        return juce::String::fromUTF8 ("reach \xc2\xb1") + juce::String (oct, whole ? 0 : 1) + " oct";
    }
    if (s.input == zwerven::kInputNotes && key == xBias)
    {
        const int semis = juce::roundToInt (48.0f * s.xSpread * (s.xBias - 0.5f));
        if (semis == 0) return "no shift";
        if (s.xMode != 0)                                                  // Bump, Tilt: up for some, down for others
            return juce::String::fromUTF8 ("\xc2\xb1") + juce::String (std::abs (semis)) + " semitones";
        return (semis > 0 ? "+" : "") + juce::String (semis) + (std::abs (semis) == 1 ? " semitone" : " semitones");
    }
    if (key == xSpread)
    {
        const float v = s.xSpread;
        if (v < 0.05f) return "constant";
        if (v < 0.45f) return "narrow bell";
        if (v <= 0.55f) return "bell curve";
        if (v < 0.62f) return "wide bell";
        if (v <= 0.72f) return "flat";
        if (v < 0.95f) return "extremes";
        return "min or max";
    }
    if (key == xBias || key == yBias || key == ySpread) return pct (key == xBias ? s.xBias : key == yBias ? s.yBias : s.ySpread);
    if (key == ySteps) return s.ySteps < 0.5f ? "smooth" : "stepped";
    if (key == xSteps)
    {
        const float amount = 2.0f * s.xSteps - 1.0f;
        if (amount <= 0.0f) return s.xSteps < 0.45f ? "smooth" : "free pitch";
        const int level = juce::jlimit (0, 7, (int) std::floor (amount * 7.0f + 0.5f));
        if (level == 0) return "free pitch";
        auto sc = zwerven::factoryScale (s.scale);                          // an empty Learned slot plays C major
        if (s.scale >= zwerven::kFirstLearnedScale)
        {
            const auto learned = proc.savedLearned (s.scale - zwerven::kFirstLearnedScale);
            if (learned.numDegrees > 0) sc = learned;
        }
        int thresholds[7] = { 0, 16, 32, 64, 128, 192, 255 };
        int second = 0;
        for (int d = 0; d < sc.numDegrees; ++d)
            if (sc.weight[d] != 255 && sc.weight[d] >= second) second = sc.weight[d];
        if (second > 192) thresholds[5] = second;
        int n = 0;
        for (int d = 0; d < sc.numDegrees; ++d) n += sc.weight[d] >= thresholds[level - 1] ? 1 : 0;
        return n == 1 ? juce::String ("root only") : juce::String (n) + " notes";
    }
    return apvts.getParameter (id)->getCurrentValueAsText();
}

juce::String ZwervenPanel::laneNote (int v) const { return shortNote (state.d.running ? state.d.note[v] : -1); }

juce::String ZwervenPanel::laneInfo (int v) const
{
    const auto& s = state.s;
    if (! s.voiceOn[v]) return "voice " + juce::String (v + 1) + " off";
    if (s.plays[v] == zwerven::kPlaysDrum) return "drum" + dot() + "ch " + juce::String (s.channel[v]);
    return "voice " + juce::String (v + 1) + dot() + "ch " + juce::String (s.channel[v]);
}

juce::String ZwervenPanel::loopText() const
{
    const auto& s = state.s;
    const int len = zwerven::kLoopLengths[juce::jlimit (0, zwerven::kNumLoopLengths - 1, s.loop)];
    const bool x = s.xDejaVu != zwerven::kDejaVuOff, t = s.tDejaVu != zwerven::kDejaVuOff;
    if (! x && ! t) return "Deja Vu off";
    const int step = x ? state.d.xLoopStep : state.d.tLoopStep;
    if (! state.d.running || step < 0) return juce::String (x ? "X" : "t") + " loop of " + juce::String (len);
    return juce::String (x ? "X" : "t") + " loop step " + juce::String (step % len + 1) + " of " + juce::String (len);
}

juce::String ZwervenPanel::levelText() const
{
    return juce::String (juce::roundToInt ((state.d.yLevel + 1.0f) * 50.0f)) + " %";
}

bool ZwervenPanel::isDimmed (const juce::String& id) const
{
    if (auto* c = byId (id)) return c->getAlpha() < 0.99f;
    return false;
}

// ------------------------------------------------------------------------------------------------ refreshing

void ZwervenPanel::applyDimming()
{
    using namespace ZwParams;
    const auto& s = state.s;
    auto dim = [this] (const juce::String& id, bool off) { if (auto* c = byId (id)) c->setAlpha (off ? dimAlpha : 1.0f); };
    const bool tOff = s.tDejaVu == zwerven::kDejaVuOff, xOff = s.xDejaVu == zwerven::kDejaVuOff;
    const bool bothLocked = s.tDejaVu != zwerven::kDejaVuOn && s.xDejaVu != zwerven::kDejaVuOn;
    dim (dejaVu, bothLocked);                       // the knob only counts for a section that is On
    dim (loopLength, tOff && xOff);
    bool anyPitch = false;
    for (int v = 0; v < 3; ++v)
    {
        dim (voicePlaysIds[v], ! s.voiceOn[v]);
        dim (voiceChannelIds[v], ! s.voiceOn[v]);
        dim (voiceDrumIds[v], ! s.voiceOn[v] || s.plays[v] != zwerven::kPlaysDrum);
        anyPitch = anyPitch || (s.voiceOn[v] && s.plays[v] == zwerven::kPlaysPitch);
    }
    dim (xRange, s.input == zwerven::kInputNotes);      // your notes set the range
    dim (key, ! anyPitch);
    dim (octave, ! anyPitch);
    dim (velocity, ! (s.voiceOn[0] || s.voiceOn[1] || s.voiceOn[2]));
    const bool anyCc = s.ccY || s.ccX[0] || s.ccX[1] || s.ccX[2];
    dim (ccChannel, ! anyCc);
    dim (ySpread, ! s.ccY);
    dim (yBias, ! s.ccY);
    dim (ySteps, ! s.ccY);
    dim (yRate, ! s.ccY);
}

void ZwervenPanel::timerCallback()
{
    if (zoomMenu.getSelectedId() != proc.getZoom() + 1)         // a project was loaded with the window open
    {
        zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
        if (onZoomChosen) onZoomChosen (proc.getZoom());
    }
    const State before = state;
    state.s = ZwParams::read (apvts);
    zwerven::Display now;
    if (proc.getDisplay().read (now)) state.d = now;
    const bool first = ! stateValid;
    stateValid = true;
    state.learning = proc.isLearning();
    for (int i = 0; i < zwerven::kNumLearnedScales; ++i)
        state.learnedNotes[i] = proc.savedLearned (i).numDegrees;
    const juce::String learnText = ! state.learning ? juce::String ("LEARN")
        : juce::String::fromUTF8 ("LEARN \xc2\xb7 ") + juce::String (state.d.learnSlot >= 0 ? state.d.learnNotes : 0);
    if (learn.getButtonText() != learnText) learn.setButtonText (learnText);
    applyDimming();

    const auto areas = liveAreas();
    const auto& a = before.s;
    const auto& b = state.s;
    const auto& da = before.d;
    const auto& db = state.d;
    if (first) { repaint(); return; }
    auto moved = [] (float x, float y) { return std::abs (x - y) > 1.0e-6f; };

    bool lanes = da.running != db.running || std::memcmp (da.history, db.history, sizeof (db.history)) != 0;
    for (int v = 0; v < 3; ++v)
        lanes = lanes || da.lamp[v] != db.lamp[v] || da.note[v] != db.note[v] || a.voiceOn[v] != b.voiceOn[v]
                || a.plays[v] != b.plays[v] || a.channel[v] != b.channel[v];
    if (lanes) repaint (areas[0]);
    if (da.tLoopStep != db.tLoopStep || da.xLoopStep != db.xLoopStep || da.running != db.running || a.loop != b.loop
        || a.tDejaVu != b.tDejaVu || a.xDejaVu != b.xDejaVu)
        repaint (areas[1]);
    if (moved (a.rate, b.rate) || a.clock != b.clock || a.range != b.range || moved (a.tBias, b.tBias) || moved (a.jitter, b.jitter)) repaint (areas[2]);
    if (moved (a.gateLength, b.gateLength) || moved (a.gateVary, b.gateVary)) repaint (areas[3]);
    if (moved (a.dejaVu, b.dejaVu)) repaint (areas[4]);
    if (moved (a.xSpread, b.xSpread) || moved (a.xBias, b.xBias) || moved (a.xSteps, b.xSteps) || a.scale != b.scale
        || a.input != b.input || a.xMode != b.xMode
        || std::memcmp (before.learnedNotes, state.learnedNotes, sizeof (state.learnedNotes)) != 0)
        repaint (areas[5]);
    if (before.learning != state.learning) repaint (areas[12]);
    if (moved (a.ySpread, b.ySpread) || moved (a.yBias, b.yBias) || moved (a.ySteps, b.ySteps)) repaint (areas[6]);
    if (std::abs (da.yLevel - db.yLevel) > 0.002f) repaint (areas[7]);
    if (a.tDejaVu != b.tDejaVu || a.xDejaVu != b.xDejaVu) { repaint (areas[8]); repaint (areas[9]); }
    if (a.xClock != b.xClock) repaint (areas[10]);
    if (a.ccY != b.ccY) repaint (areas[11]);
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void ZwervenPanel::paintBackdrop (juce::Graphics& g)
{
    g.setColour (panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);

    // Header
    textIn (g, "ZWERVEN", titleFont(), titleCentre, titleBaseline, goldText(), juce::Justification::centred);
    g.setColour (gold());
    g.fillRect (262.0f, 24.6f, ornamentLeftEnd - 262.0f, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, 612.0f - ornamentRightStart, 0.8f);
    g.fillEllipse (260.2f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (610.2f, 23.2f, 3.6f, 3.6f);
    textAt (g, "PARTICLEDOTS", 22.0f, 29.0f, muted(), 11.0f, juce::Justification::centredLeft, false, 2.5f);
    textIn (g, "ZOOM", capsFont(), 742.0f, 28.5f, muted(), juce::Justification::centredLeft);

    // Frames, each with its title set into the top line
    for (const auto& f : frames())
    {
        g.setColour (gold());
        g.drawRoundedRectangle (f.x, f.y, f.w, f.h, 10.0f, 0.9f);
        const auto t = juce::String::fromUTF8 (f.title);
        const float tw = widthOf (t, capsFont());
        const float tx = f.x + 18.0f;
        g.setColour (panel());
        g.fillRect (tx - 6.0f, f.y - 5.0f, tw + 12.0f, 10.0f);
        textIn (g, t, capsFont(), tx, f.y + 3.5f, goldText(), juce::Justification::centredLeft);
    }

    // Knob arcs and labels
    for (const auto& k : kKnobs)
    {
        ring (g, (float) k.x, (float) k.y, (float) k.r);
        textIn (g, k.label, capsFont(), (float) k.x, (float) (k.y + k.r + 17), text(), juce::Justification::centred);
    }
    textIn (g, juce::String::fromUTF8 ("GATE  t1 \xc2\xb7 t3"), rowFont(), 262.0f, 196.0f, goldText(), juce::Justification::centred);

    for (const auto& r : kRowTitles)
        textIn (g, r.text, rowFont(), r.x, r.y + 3.4f, goldText(), juce::Justification::centredLeft);

    // LIVE: lane names
    for (int v = 0; v < 3; ++v)
        textIn (g, "t" + juce::String (v + 1) + arrow() + "X" + juce::String (v + 1), capsFont(), 30.0f, kLaneY[v] + 3.4f, text(),
                juce::Justification::centredLeft);
    textIn (g, "the last 16 ticks of t2, newest on the right", smallFont(), kCellX, 460.0f, muted(), juce::Justification::centredLeft);

    // Y
    textIn (g, "RATE", rowFont(), 816.0f, 360.0f, goldText(), juce::Justification::centred);
    textIn (g, "of t2", valueFont(), 816.0f, 402.0f, muted(), juce::Justification::centred);
    textIn (g, "LEVEL", rowFont(), 638.0f, 440.0f, goldText(), juce::Justification::centredLeft);
    g.setColour (gold().withAlpha (0.8f));
    g.drawRoundedRectangle (638.5f, 448.5f, 208.0f, 6.0f, 3.0f, 0.6f);

    // Notes out
    const struct { const char* t; float x; } heads[] = { { "VOICE", 30 }, { "ON", 132 }, { "PLAYS", 164 }, { "DRUM NOTE", 274 }, { "CHANNEL", 368 } };
    for (const auto& h : heads) textIn (g, h.t, font (8.5f, true, 1.2f), h.x, 511.0f, goldText(), juce::Justification::centredLeft);
    for (int v = 0; v < 3; ++v)
        textIn (g, juce::String (v + 1) + "   t" + juce::String (v + 1) + arrow() + "X" + juce::String (v + 1), capsFont(), 30.0f,
                kVoiceRowY[v] + 3.4f, text(), juce::Justification::centredLeft);
    textIn (g, "note names as in Logic: C3 = 60", smallFont(), 450.0f, 631.0f, muted(), juce::Justification::centredRight);

    // CC out
    const int numbers[4] = { zwerven::kCcY, zwerven::kCcX1, zwerven::kCcX2, zwerven::kCcX3 };
    for (int i = 0; i < 4; ++i)
        textIn (g, "CC " + juce::String (numbers[i]) + " / " + juce::String (numbers[i] + 32), valueFont(), 556.0f, kCcRowY[i] + 3.4f,
                muted(), juce::Justification::centredLeft);

    // Seed
    textIn (g, "CYCLE", rowFont(), 694.0f, 574.0f, goldText(), juce::Justification::centredLeft);
    textIn (g, "play start: fresh from Seed", smallFont(), 770.5f, 628.0f, muted(), juce::Justification::centred);
    textIn (g, "a locked loop is kept", smallFont(), 770.5f, 642.0f, muted(), juce::Justification::centred);

    // Flow lines that are always true: the t gates and the X voltages meet in the lanes, the lanes play the notes.
    line (g, { { 112.0f, kAY + kAH }, { 112.0f, kBY } });
    node (g, 112.0f, kAY + kAH); node (g, 112.0f, kBY);
    line (g, { { 540.0f, kAY + kAH }, { 540.0f, 332.0f }, { 470.0f, 332.0f }, { 470.0f, kBY } });
    node (g, 540.0f, kAY + kAH); node (g, 470.0f, kBY);
    line (g, { { 240.0f, kBY + kBH }, { 240.0f, kCY } });
    node (g, 240.0f, kBY + kBH); node (g, 240.0f, kCY);
}

// ------------------------------------------------------------------------------------------------ live drawing

void ZwervenPanel::paintOverChildren (juce::Graphics& g)
{
    const auto clip = g.getClipBounds();
    const auto areas = liveAreas();
    const auto& s = state.s;
    const auto& d = state.d;

    if (clip.intersects (areas[0]))
    {
        for (int v = 0; v < 3; ++v)
        {
            const float y = kLaneY[v];
            drawLamp (g, 112.0f, y, d.running && d.lamp[v], 3.2f);
            const float alpha = s.voiceOn[v] ? 1.0f : 0.55f;
            for (int i = 0; i < zwerven::kHistory; ++i)
            {
                const float x = kCellX + (float) i * kCellStep;
                const bool fired = d.running && (d.history[i] & (1 << v)) != 0;
                if (fired)
                {
                    g.setColour (lampFill().withMultipliedAlpha (alpha));
                    g.fillRoundedRectangle (x, y - 7.0f, 15.0f, 14.0f, 3.0f);
                    g.setColour (lamp().withMultipliedAlpha (alpha));
                    g.drawRoundedRectangle (x, y - 7.0f, 15.0f, 14.0f, 3.0f, i == zwerven::kHistory - 1 ? 1.1f : 0.6f);
                }
                else
                {
                    g.setColour (faint());
                    g.drawRoundedRectangle (x + 0.5f, y - 6.5f, 14.0f, 13.0f, 3.0f, 0.6f);
                }
            }
            textIn (g, laneNote (v), noteFont(), 456.0f, y + 5.5f, s.voiceOn[v] ? text() : soft(), juce::Justification::centredLeft);
            textIn (g, laneInfo (v), valueFont(), 500.0f, y + 3.4f, muted(), juce::Justification::centredLeft);
        }
    }

    if (state.learning && clip.intersects (areas[12]))
    {
        const auto r = learn.getBounds().toFloat();
        g.setColour (lamp());
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.9f);
        drawLamp (g, r.getX() + 11.0f, r.getCentreY(), true, 2.2f);
    }

    if (clip.intersects (areas[1]))
    {
        const int len = zwerven::kLoopLengths[juce::jlimit (0, zwerven::kNumLoopLengths - 1, s.loop)];
        const bool on = s.xDejaVu != zwerven::kDejaVuOff || s.tDejaVu != zwerven::kDejaVuOff;
        const int step = s.xDejaVu != zwerven::kDejaVuOff ? d.xLoopStep : d.tLoopStep;
        for (int i = 0; i < 16; ++i)
        {
            const float cx = kDvCentre - 56.25f + (float) i * 7.5f, cy = (float) kR4 + 2.0f;
            if (on && i < len) drawLamp (g, cx, cy, d.running && step >= 0 && step % len == i, 2.1f);
            else { g.setColour (faint()); g.fillEllipse (cx - 1.0f, cy - 1.0f, 2.0f, 2.0f); }
        }
        textIn (g, loopText(), valueFont(), kDvCentre, (float) kR5 + 3.0f, muted(), juce::Justification::centred);
    }

    for (const auto& k : kKnobs)
    {
        const int area = k.y == kKnobY ? (k.x < 320 ? 2 : k.x < 500 ? 4 : 5) : (k.y == 232 ? 3 : 6);
        if (! clip.intersects (areas[area])) continue;
        auto* c = byId (k.id);
        const float alpha = c != nullptr ? c->getAlpha() : 1.0f;
        textIn (g, valueText (k.id), valueFont(), (float) k.x, (float) (k.y + k.r + 30), muted().withMultipliedAlpha (alpha),
                juce::Justification::centred);
    }

    if (clip.intersects (areas[7]))
    {
        textIn (g, levelText(), valueFont(), 846.0f, 440.0f, muted(), juce::Justification::centredRight);
        const float w = 207.0f * juce::jlimit (0.0f, 1.0f, (d.yLevel + 1.0f) * 0.5f);
        if (w > 0.5f)
        {
            g.setColour (lamp().withMultipliedAlpha (s.ccY ? 1.0f : dimAlpha));
            g.fillRoundedRectangle (639.0f, 449.0f, w, 5.0f, 2.5f);
        }
    }

    // Flow lines that come and go: Deja Vu feeding a section that uses it, X2's clock driving Y, Y going out as CC.
    if (s.tDejaVu != zwerven::kDejaVuOff && clip.intersects (areas[8]))
    {
        line (g, { { kDX, (float) kR2 }, { kTX + 296.0f, (float) kR2 } });
        node (g, kDX, (float) kR2); node (g, kTX + 296.0f, (float) kR2);
    }
    if (s.xDejaVu != zwerven::kDejaVuOff && clip.intersects (areas[9]))
    {
        line (g, { { kDX + 176.0f, (float) kR3 }, { kXX, (float) kR3 } });
        node (g, kDX + 176.0f, (float) kR3); node (g, kXX, (float) kR3);
    }
    if (clip.intersects (areas[10]))
    {
        // Y is clocked by X2's clock: t2, or the t output every X follows
        const int lane = s.xClock == zwerven::kXClockT1 ? 0 : s.xClock == zwerven::kXClockT3 ? 2 : 1;
        const float ly = kLaneY[lane], right = kLX + 594.0f;
        line (g, { { right, ly }, { 614.5f, ly }, { 614.5f, 400.0f }, { kYX, 400.0f } });
        node (g, right, ly); node (g, kYX, 400.0f);
    }
    if (s.ccY && clip.intersects (areas[11]))
    {
        line (g, { { 646.0f, kBY + kBH }, { 646.0f, kCY } });
        node (g, 646.0f, kBY + kBH); node (g, 646.0f, kCY);
    }
}

// ================================================================================================ editor

ZwervenAudioProcessorEditor::ZwervenAudioProcessorEditor (ZwervenAudioProcessor& p)
    : AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void ZwervenAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = ZwervenAudioProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) ZwervenPanel::W * s), juce::roundToInt ((float) ZwervenPanel::H * s));
    resized();
}

void ZwervenAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (ZwStyle::window()); }

void ZwervenAudioProcessorEditor::resized()
{
    const float s = ZwervenAudioProcessor::kZooms[proc.getZoom()];
    panel.setTransform (juce::AffineTransform::scale (s));
    panel.setBounds (0, 0, ZwervenPanel::W, ZwervenPanel::H);
}
