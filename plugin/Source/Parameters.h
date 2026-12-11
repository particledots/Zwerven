// Every control of Zwerven, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0) and must never
// change. Saved projects and automation refer to them. Anything new is added at the END with ParameterID version 2.
// check/golden/ holds a copy of this list as shipped by every version; the build fails if it changes.
// Input: Notes, X Clock: Your Notes and the Learned scales work since 0.2.0 (in 0.1.0 they were stored but did
// nothing). Their names keep "(M2)" because nothing is renamed; the panel leaves it off.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <zwerven/Engine.h>

namespace ZwParams
{
    inline constexpr const char* clock      = "clock";       // Sync / Free
    inline constexpr const char* rate       = "rate";        // 0..1 knob
    inline constexpr const char* range      = "range";       // 1/4x, 1x, 4x
    inline constexpr const char* model      = "model";       // 7 models
    inline constexpr const char* tBias      = "tBias";
    inline constexpr const char* jitter     = "jitter";
    inline constexpr const char* gateLength = "gateLength";
    inline constexpr const char* gateVary   = "gateVary";
    inline constexpr const char* dejaVu     = "dejaVu";
    inline constexpr const char* loopLength = "loopLength";  // 1..16 steps (12 lengths)
    inline constexpr const char* tDejaVu    = "tDejaVu";     // Off / On / Lock
    inline constexpr const char* xDejaVu    = "xDejaVu";
    inline constexpr const char* xSpread    = "xSpread";
    inline constexpr const char* xBias      = "xBias";
    inline constexpr const char* xSteps     = "xSteps";
    inline constexpr const char* xMode      = "xMode";       // Same / Bump / Tilt
    inline constexpr const char* xRange     = "xRange";      // 2 / 5 / +-5 octaves
    inline constexpr const char* xClock     = "xClock";
    inline constexpr const char* scale      = "scale";       // 38 scales
    inline constexpr const char* key        = "key";
    inline constexpr const char* octave     = "octave";      // C-1 .. C6 (the note at 0 V)
    inline constexpr const char* xInput     = "xInput";      // Random / your notes
    inline constexpr const char* yRate      = "yRate";
    inline constexpr const char* ySpread    = "ySpread";
    inline constexpr const char* yBias      = "yBias";
    inline constexpr const char* ySteps     = "ySteps";
    extern const char* const voiceOnIds[3];                   // voice1On ..
    extern const char* const voicePlaysIds[3];                // voice1Plays .. (Pitch / Drum)
    extern const char* const voiceDrumIds[3];                 // voice1Drum ..
    extern const char* const voiceChannelIds[3];              // voice1Channel ..
    inline constexpr const char* velocity   = "velocity";
    inline constexpr const char* ccChannel  = "ccChannel";
    inline constexpr const char* ccY        = "ccY";
    extern const char* const ccXIds[3];                       // ccX1 ..
    inline constexpr const char* seed       = "seed";
    inline constexpr const char* cycle      = "cycle";        // Evolve / Repeat

    inline constexpr int kNumControls = 46;

    juce::String noteName (int note);                         // Logic's names: 60 = C3
    juce::String percentText (float v01);
    juce::StringArray modelNames();
    juce::StringArray scaleNames();

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    zwerven::Settings read (const juce::AudioProcessorValueTreeState& apvts);
}
