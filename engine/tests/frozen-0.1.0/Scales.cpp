// The scales. See include/zwerven/Scales.h.
//
// Scales 0-5 are the firmware's own presets, copied from marbles/settings.cc of github.com/pichenettes/eurorack:
//
// Copyright 2015 Emilie Gillet.
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// See http://creativecommons.org/licenses/MIT/ for more information.
//
// Changed for Zwerven by particledots, 2026: the data is unchanged; it is held in Zwerven's own ScaleData type.
//
// Scales 6-33 are the 28 scales of the other particledots plugins (same names, order and notes as Continuo), with
// weights chosen by this rule (approved 2026-12-10): root 255; 5th 192 (if missing: b5 in a scale with a minor 3rd,
// #5 with a major 3rd, else the nearest note); 3rd and 7th 128 (if missing, the nearest scale note stands in;
// b3 / bb7 make the diminished chord of the whole-half octatonic); in a 5-note scale the remaining note(s) 64;
// otherwise the note that gives the scale its colour (a note not in the nearer of major and natural minor; if
// none, the 2nd) 96, a note a semitone above a chord note 24, the rest 48; notes outside the scale 8. Chromatic
// uses the firmware's C major weights. tools/gen/scales.py prints the same table.

#include "zw010e/Scales.h"

namespace zw010engine
{
namespace
{
    struct Preset { float baseInterval; int numDegrees; struct { float v; int w; } d[12]; };

    const Preset kFirmware[kNumFirmwareScales] = {
        // C major
        { 1.0f, 12, { { 0.0000f, 255 }, { 0.0833f, 16 }, { 0.1667f, 96 }, { 0.2500f, 24 }, { 0.3333f, 128 }, { 0.4167f, 64 },
                      { 0.5000f, 8 }, { 0.5833f, 192 }, { 0.6667f, 16 }, { 0.7500f, 96 }, { 0.8333f, 24 }, { 0.9167f, 128 } } },
        // C minor
        { 1.0f, 12, { { 0.0000f, 255 }, { 0.0833f, 16 }, { 0.1667f, 96 }, { 0.2500f, 128 }, { 0.3333f, 8 }, { 0.4167f, 64 },
                      { 0.5000f, 4 }, { 0.5833f, 192 }, { 0.6667f, 96 }, { 0.7500f, 16 }, { 0.8333f, 128 }, { 0.9167f, 16 } } },
        // Pentatonic
        { 1.0f, 12, { { 0.0000f, 255 }, { 0.0833f, 4 }, { 0.1667f, 96 }, { 0.2500f, 4 }, { 0.3333f, 4 }, { 0.4167f, 140 },
                      { 0.5000f, 4 }, { 0.5833f, 192 }, { 0.6667f, 4 }, { 0.7500f, 96 }, { 0.8333f, 4 }, { 0.9167f, 4 } } },
        // Pelog
        { 1.0f, 7, { { 0.0000f, 255 }, { 0.1275f, 128 }, { 0.2625f, 32 }, { 0.4600f, 8 }, { 0.5883f, 192 }, { 0.7067f, 64 },
                     { 0.8817f, 16 } } },
        // Raag Bhairav That
        { 1.0f, 12, { { 0.0000f, 255 }, { 0.0752f, 128 }, { 0.1699f, 4 }, { 0.2630f, 4 }, { 0.3219f, 128 }, { 0.4150f, 64 },
                      { 0.4918f, 4 }, { 0.5850f, 192 }, { 0.6601f, 64 }, { 0.7549f, 4 }, { 0.8479f, 4 }, { 0.9069f, 64 } } },
        // Raag Shri
        { 1.0f, 12, { { 0.0000f, 255 }, { 0.0752f, 4 }, { 0.1699f, 128 }, { 0.2630f, 64 }, { 0.3219f, 4 }, { 0.4150f, 128 },
                      { 0.4918f, 4 }, { 0.5850f, 192 }, { 0.6601f, 4 }, { 0.7549f, 64 }, { 0.8479f, 128 }, { 0.9069f, 4 } } },
    };

    struct Particle { const char* name; struct { int semitone; int w; } d[12]; };

    const Particle kParticle[kNumParticleScales] = {
        { "Major (Ionian)", { { 0, 255 }, { 1, 8 }, { 2, 96 }, { 3, 8 }, { 4, 128 }, { 5, 24 }, { 6, 8 }, { 7, 192 }, { 8, 8 }, { 9, 48 }, { 10, 8 }, { 11, 128 } } },
        { "Dorian", { { 0, 255 }, { 1, 8 }, { 2, 48 }, { 3, 128 }, { 4, 8 }, { 5, 48 }, { 6, 8 }, { 7, 192 }, { 8, 8 }, { 9, 96 }, { 10, 128 }, { 11, 8 } } },
        { "Phrygian", { { 0, 255 }, { 1, 96 }, { 2, 8 }, { 3, 128 }, { 4, 8 }, { 5, 48 }, { 6, 8 }, { 7, 192 }, { 8, 24 }, { 9, 8 }, { 10, 128 }, { 11, 8 } } },
        { "Lydian", { { 0, 255 }, { 1, 8 }, { 2, 48 }, { 3, 8 }, { 4, 128 }, { 5, 8 }, { 6, 96 }, { 7, 192 }, { 8, 8 }, { 9, 48 }, { 10, 8 }, { 11, 128 } } },
        { "Mixolydian", { { 0, 255 }, { 1, 8 }, { 2, 96 }, { 3, 8 }, { 4, 128 }, { 5, 24 }, { 6, 8 }, { 7, 192 }, { 8, 8 }, { 9, 48 }, { 10, 128 }, { 11, 8 } } },
        { "Aeolian (Natural Minor)", { { 0, 255 }, { 1, 8 }, { 2, 96 }, { 3, 128 }, { 4, 8 }, { 5, 48 }, { 6, 8 }, { 7, 192 }, { 8, 24 }, { 9, 8 }, { 10, 128 }, { 11, 8 } } },
        { "Locrian", { { 0, 255 }, { 1, 96 }, { 2, 8 }, { 3, 128 }, { 4, 8 }, { 5, 48 }, { 6, 192 }, { 7, 8 }, { 8, 48 }, { 9, 8 }, { 10, 128 }, { 11, 8 } } },
        { "Harmonic Minor", { { 0, 255 }, { 1, 8 }, { 2, 96 }, { 3, 128 }, { 4, 8 }, { 5, 48 }, { 6, 8 }, { 7, 192 }, { 8, 24 }, { 9, 8 }, { 10, 8 }, { 11, 128 } } },
        { "Melodic Minor", { { 0, 255 }, { 1, 8 }, { 2, 96 }, { 3, 128 }, { 4, 8 }, { 5, 48 }, { 6, 8 }, { 7, 192 }, { 8, 8 }, { 9, 48 }, { 10, 8 }, { 11, 128 } } },
        { "Harmonic Major", { { 0, 255 }, { 1, 8 }, { 2, 48 }, { 3, 8 }, { 4, 128 }, { 5, 24 }, { 6, 8 }, { 7, 192 }, { 8, 96 }, { 9, 8 }, { 10, 8 }, { 11, 128 } } },
        { "Hungarian Minor", { { 0, 255 }, { 1, 8 }, { 2, 48 }, { 3, 128 }, { 4, 8 }, { 5, 8 }, { 6, 96 }, { 7, 192 }, { 8, 24 }, { 9, 8 }, { 10, 8 }, { 11, 128 } } },
        { "Phrygian Dominant", { { 0, 255 }, { 1, 96 }, { 2, 8 }, { 3, 8 }, { 4, 128 }, { 5, 24 }, { 6, 8 }, { 7, 192 }, { 8, 48 }, { 9, 8 }, { 10, 128 }, { 11, 8 } } },
        { "Double Harmonic (Byzantine)", { { 0, 255 }, { 1, 96 }, { 2, 8 }, { 3, 8 }, { 4, 128 }, { 5, 24 }, { 6, 8 }, { 7, 192 }, { 8, 48 }, { 9, 8 }, { 10, 8 }, { 11, 128 } } },
        { "Neapolitan Minor", { { 0, 255 }, { 1, 96 }, { 2, 8 }, { 3, 128 }, { 4, 8 }, { 5, 48 }, { 6, 8 }, { 7, 192 }, { 8, 24 }, { 9, 8 }, { 10, 8 }, { 11, 128 } } },
        { "Neapolitan Major", { { 0, 255 }, { 1, 96 }, { 2, 8 }, { 3, 128 }, { 4, 8 }, { 5, 48 }, { 6, 8 }, { 7, 192 }, { 8, 8 }, { 9, 48 }, { 10, 8 }, { 11, 128 } } },
        { "Enigmatic", { { 0, 255 }, { 1, 96 }, { 2, 8 }, { 3, 8 }, { 4, 128 }, { 5, 8 }, { 6, 48 }, { 7, 8 }, { 8, 192 }, { 9, 8 }, { 10, 128 }, { 11, 24 } } },
        { "Major Pentatonic", { { 0, 255 }, { 1, 8 }, { 2, 64 }, { 3, 8 }, { 4, 128 }, { 5, 8 }, { 6, 8 }, { 7, 192 }, { 8, 8 }, { 9, 128 }, { 10, 8 }, { 11, 8 } } },
        { "Minor Pentatonic", { { 0, 255 }, { 1, 8 }, { 2, 8 }, { 3, 128 }, { 4, 8 }, { 5, 64 }, { 6, 8 }, { 7, 192 }, { 8, 8 }, { 9, 8 }, { 10, 128 }, { 11, 8 } } },
        { "Blues", { { 0, 255 }, { 1, 8 }, { 2, 8 }, { 3, 128 }, { 4, 8 }, { 5, 48 }, { 6, 96 }, { 7, 192 }, { 8, 8 }, { 9, 8 }, { 10, 128 }, { 11, 8 } } },
        { "Hirajoshi", { { 0, 255 }, { 1, 8 }, { 2, 64 }, { 3, 128 }, { 4, 8 }, { 5, 8 }, { 6, 8 }, { 7, 192 }, { 8, 128 }, { 9, 8 }, { 10, 8 }, { 11, 8 } } },
        { "In Sen", { { 0, 255 }, { 1, 64 }, { 2, 8 }, { 3, 8 }, { 4, 8 }, { 5, 128 }, { 6, 8 }, { 7, 192 }, { 8, 8 }, { 9, 8 }, { 10, 128 }, { 11, 8 } } },
        { "Kumoi", { { 0, 255 }, { 1, 8 }, { 2, 64 }, { 3, 128 }, { 4, 8 }, { 5, 8 }, { 6, 8 }, { 7, 192 }, { 8, 8 }, { 9, 128 }, { 10, 8 }, { 11, 8 } } },
        { "Iwato", { { 0, 255 }, { 1, 64 }, { 2, 8 }, { 3, 8 }, { 4, 8 }, { 5, 128 }, { 6, 192 }, { 7, 8 }, { 8, 8 }, { 9, 8 }, { 10, 128 }, { 11, 8 } } },
        { "Whole Tone", { { 0, 255 }, { 1, 8 }, { 2, 48 }, { 3, 8 }, { 4, 128 }, { 5, 8 }, { 6, 96 }, { 7, 8 }, { 8, 192 }, { 9, 8 }, { 10, 128 }, { 11, 8 } } },
        { "Octatonic (Whole-Half)", { { 0, 255 }, { 1, 8 }, { 2, 48 }, { 3, 128 }, { 4, 8 }, { 5, 48 }, { 6, 192 }, { 7, 8 }, { 8, 96 }, { 9, 128 }, { 10, 8 }, { 11, 24 } } },
        { "Octatonic (Half-Whole)", { { 0, 255 }, { 1, 96 }, { 2, 8 }, { 3, 48 }, { 4, 128 }, { 5, 8 }, { 6, 48 }, { 7, 192 }, { 8, 8 }, { 9, 24 }, { 10, 128 }, { 11, 8 } } },
        { "Prometheus", { { 0, 255 }, { 1, 8 }, { 2, 96 }, { 3, 8 }, { 4, 128 }, { 5, 8 }, { 6, 192 }, { 7, 8 }, { 8, 8 }, { 9, 48 }, { 10, 128 }, { 11, 8 } } },
        { "Chromatic", { { 0, 255 }, { 1, 16 }, { 2, 96 }, { 3, 24 }, { 4, 128 }, { 5, 64 }, { 6, 8 }, { 7, 192 }, { 8, 16 }, { 9, 96 }, { 10, 24 }, { 11, 128 } } },
    };

    const char* const kNames[kNumScales] = {
        "C major (firmware 1)", "C minor (firmware 2)", "Pentatonic (firmware 3)", "Pelog (firmware 4)",
        "Raag Bhairav That (firmware 5)", "Raag Shri (firmware 6)",
        "Major (Ionian)", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Aeolian (Natural Minor)", "Locrian",
        "Harmonic Minor", "Melodic Minor", "Harmonic Major", "Hungarian Minor", "Phrygian Dominant",
        "Double Harmonic (Byzantine)", "Neapolitan Minor", "Neapolitan Major", "Enigmatic", "Major Pentatonic",
        "Minor Pentatonic", "Blues", "Hirajoshi", "In Sen", "Kumoi", "Iwato", "Whole Tone", "Octatonic (Whole-Half)",
        "Octatonic (Half-Whole)", "Prometheus", "Chromatic",
        "Learned 1 (M2)", "Learned 2 (M2)", "Learned 3 (M2)", "Learned 4 (M2)",
    };
}

const char* scaleName (int index)
{
    return index >= 0 && index < kNumScales ? kNames[index] : "";
}

ScaleData factoryScale (int index)
{
    ScaleData s;
    if (index >= kFirstLearnedScale || index < 0) index = 0;
    if (index < kNumFirmwareScales)
    {
        const Preset& p = kFirmware[index];
        s.baseInterval = p.baseInterval;
        s.numDegrees = p.numDegrees;
        for (int i = 0; i < p.numDegrees; ++i) { s.voltage[i] = p.d[i].v; s.weight[i] = (unsigned char) p.d[i].w; }
        return s;
    }
    const Particle& p = kParticle[index - kNumFirmwareScales];
    s.baseInterval = 1.0f;
    s.numDegrees = 12;
    for (int i = 0; i < 12; ++i)
    {
        s.voltage[i] = (float) p.d[i].semitone / 12.0f;
        s.weight[i] = (unsigned char) p.d[i].w;
    }
    return s;
}
}
