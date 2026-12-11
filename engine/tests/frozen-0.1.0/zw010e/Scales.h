// The 38 scales of the X section's Steps quantizer: the 6 of the firmware, the 28 particledots scales, 4 learned slots.
#pragma once

namespace zw010engine
{
    inline constexpr int kNumFirmwareScales = 6;
    inline constexpr int kNumParticleScales = 28;
    inline constexpr int kNumLearnedScales = 4;
    inline constexpr int kNumScales = kNumFirmwareScales + kNumParticleScales + kNumLearnedScales;   // 38
    inline constexpr int kFirstLearnedScale = kNumFirmwareScales + kNumParticleScales;                 // 34
    inline constexpr int kMaxScaleDegrees = 16;

    // A scale as the firmware stores it: one octave (base interval 1.0 = 1 V) of degrees, each with a voltage and a
    // weight 0..255. Steps keeps the degrees whose weight is at or above 0, 16, 32, 64, 128, 192, 255 (7 positions
    // to the right of 12 o'clock); the heaviest notes stay longest.
    struct ScaleData
    {
        float baseInterval = 1.0f;
        int numDegrees = 0;
        float voltage[kMaxScaleDegrees] {};
        unsigned char weight[kMaxScaleDegrees] {};
    };

    const char* scaleName (int index);          // the menu name
    ScaleData factoryScale (int index);         // 0..33; the learned slots start as a copy of firmware scale 1 (C major)
}
