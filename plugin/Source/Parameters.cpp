#include "Parameters.h"
#include <zwerven/Scales.h>

namespace ZwParams
{
const char* const voiceOnIds[3]      = { "voice1On", "voice2On", "voice3On" };
const char* const voicePlaysIds[3]   = { "voice1Plays", "voice2Plays", "voice3Plays" };
const char* const voiceDrumIds[3]    = { "voice1Drum", "voice2Drum", "voice3Drum" };
const char* const voiceChannelIds[3] = { "voice1Channel", "voice2Channel", "voice3Channel" };
const char* const ccXIds[3]          = { "ccX1", "ccX2", "ccX3" };

juce::String noteName (int note)
{
    static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    note = juce::jlimit (0, 127, note);
    return juce::String (names[note % 12]) + juce::String (note / 12 - 2) + " (" + juce::String (note) + ")";
}

juce::String percentText (float v) { return juce::String (juce::roundToInt (juce::jlimit (0.0f, 1.0f, v) * 100.0f)) + " %"; }

juce::StringArray modelNames()
{
    return { "Coin Toss", "Ratios", "Drums", "Two Coins", "Fixed Ratio", "Three States", "Balanced" };
}

juce::StringArray scaleNames()
{
    juce::StringArray s;
    for (int i = 0; i < zwerven::kNumScales; ++i) s.add (zwerven::scaleName (i));
    return s;
}

namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    void addChoice (Layout& l, const char* id, const juce::String& name, const juce::StringArray& items, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    }
    void addInt (Layout& l, const char* id, const juce::String& name, int lo, int hi, int def,
                 juce::AudioParameterIntAttributes a = {})
    {
        l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, lo, hi, def, a));
    }
    void addBool (Layout& l, const char* id, const juce::String& name, bool def)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }
    void addKnob (Layout& l, const char* id, const juce::String& name, float def)
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.0f, 1.0f, 0.0001f), def,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return percentText (v); })
                .withValueFromStringFunction ([] (const juce::String& s) { return juce::jlimit (0.0f, 1.0f, s.getFloatValue() / 100.0f); })));
    }
    juce::AudioParameterIntAttributes noteText()
    {
        return juce::AudioParameterIntAttributes()
            .withStringFromValueFunction ([] (int v, int) { return noteName (v); })
            .withValueFromStringFunction ([] (const juce::String& s) {
                for (int n = 0; n <= 127; ++n)
                    if (noteName (n).startsWithIgnoreCase (s.trim() + " ") || noteName (n) == s.trim()) return n;
                return juce::jlimit (0, 127, s.getIntValue()); });
    }
}

Layout createLayout()
{
    Layout l;
    const zwerven::Settings d;
    addChoice (l, clock, "t Clock", { "Sync", "Free" }, d.clock);
    addKnob (l, rate, "t Rate", d.rate);
    addChoice (l, range, "t Range", { "1/4x", "1x", "4x" }, d.range);
    addChoice (l, model, "t Model", modelNames(), d.model);
    addKnob (l, tBias, "t Bias", d.tBias);
    addKnob (l, jitter, "t Jitter", d.jitter);
    addKnob (l, gateLength, "Gate Length", d.gateLength);
    addKnob (l, gateVary, "Gate Vary", d.gateVary);
    addKnob (l, dejaVu, "Deja Vu", d.dejaVu);
    juce::StringArray lengths;
    for (int n : zwerven::kLoopLengths) lengths.add (juce::String (n));
    addChoice (l, loopLength, "Loop Length", lengths, d.loop);
    addChoice (l, tDejaVu, "t Deja Vu", { "Off", "On", "Lock" }, d.tDejaVu);
    addChoice (l, xDejaVu, "X Deja Vu", { "Off", "On", "Lock" }, d.xDejaVu);
    addKnob (l, xSpread, "X Spread", d.xSpread);
    addKnob (l, xBias, "X Bias", d.xBias);
    addKnob (l, xSteps, "X Steps", d.xSteps);
    addChoice (l, xMode, "X Mode", { "Same", "Bump", "Tilt" }, d.xMode);
    addChoice (l, xRange, "X Range", { "2 Octaves", "5 Octaves", "+-5 Octaves" }, d.xRange);
    addChoice (l, xClock, "X Clock", { juce::String::fromUTF8 ("t1 \xc2\xb7 t2 \xc2\xb7 t3"), "All from t1", "All from t2",
                                       "All from t3", "Your Notes (M2)" }, d.xClock);
    addChoice (l, scale, "Scale", scaleNames(), d.scale);
    addChoice (l, key, "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, d.key);
    juce::StringArray octaves;
    for (int i = 0; i < zwerven::kNumOctaves; ++i) octaves.add ("C" + juce::String (i - 1));
    addChoice (l, octave, "Octave", octaves, d.octave);
    addChoice (l, xInput, "X Input", { "Random", "Notes (M2)" }, d.input);
    addChoice (l, yRate, "Y Rate", { "1/64", "1/48", "1/32", "1/24", "1/16", "1/12", "1/8", "1/6", "1/4", "1/3", "1/2", "1/1" }, d.yRate);
    addKnob (l, ySpread, "Y Spread", d.ySpread);
    addKnob (l, yBias, "Y Bias", d.yBias);
    addKnob (l, ySteps, "Y Steps", d.ySteps);
    for (int v = 0; v < 3; ++v) addBool (l, voiceOnIds[v], "Voice " + juce::String (v + 1) + " On", d.voiceOn[v]);
    for (int v = 0; v < 3; ++v) addChoice (l, voicePlaysIds[v], "Voice " + juce::String (v + 1) + " Plays", { "Pitch", "Drum" }, d.plays[v]);
    for (int v = 0; v < 3; ++v) addInt (l, voiceDrumIds[v], "Voice " + juce::String (v + 1) + " Drum Note", 0, 127, d.drumNote[v], noteText());
    for (int v = 0; v < 3; ++v) addInt (l, voiceChannelIds[v], "Voice " + juce::String (v + 1) + " Channel", 1, 16, d.channel[v]);
    addInt (l, velocity, "Velocity", 1, 127, d.velocity);
    addInt (l, ccChannel, "CC Channel", 1, 16, d.ccChannel);
    addBool (l, ccY, "Y CC", d.ccY);
    for (int c = 0; c < 3; ++c) addBool (l, ccXIds[c], "X" + juce::String (c + 1) + " CC", d.ccX[c]);
    addInt (l, seed, "Seed", 1, 9999, d.seed);
    addChoice (l, cycle, "Cycle", { "Evolve", "Repeat" }, d.cycle);
    return l;
}

zwerven::Settings read (const juce::AudioProcessorValueTreeState& apvts)
{
    auto f = [&] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    auto i = [&] (const char* id) { return juce::roundToInt (apvts.getRawParameterValue (id)->load()); };
    zwerven::Settings s;
    s.clock = i (clock);
    s.rate = f (rate);
    s.range = i (range);
    s.model = i (model);
    s.tBias = f (tBias);
    s.jitter = f (jitter);
    s.gateLength = f (gateLength);
    s.gateVary = f (gateVary);
    s.dejaVu = f (dejaVu);
    s.loop = i (loopLength);
    s.tDejaVu = i (tDejaVu);
    s.xDejaVu = i (xDejaVu);
    s.xSpread = f (xSpread);
    s.xBias = f (xBias);
    s.xSteps = f (xSteps);
    s.xMode = i (xMode);
    s.xRange = i (xRange);
    s.xClock = i (xClock);
    s.scale = i (scale);
    s.key = i (key);
    s.octave = i (octave);
    s.input = i (xInput);
    s.yRate = i (yRate);
    s.ySpread = f (ySpread);
    s.yBias = f (yBias);
    s.ySteps = f (ySteps);
    for (int v = 0; v < 3; ++v)
    {
        s.voiceOn[v] = i (voiceOnIds[v]) != 0;
        s.plays[v] = i (voicePlaysIds[v]);
        s.drumNote[v] = i (voiceDrumIds[v]);
        s.channel[v] = i (voiceChannelIds[v]);
    }
    s.velocity = i (velocity);
    s.ccChannel = i (ccChannel);
    s.ccY = i (ccY) != 0;
    for (int c = 0; c < 3; ++c) s.ccX[c] = i (ccXIds[c]) != 0;
    s.seed = i (seed);
    s.cycle = i (cycle);
    return s;
}
}
