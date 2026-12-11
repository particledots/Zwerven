// Machine: the module's random section (t generator, X/Y generator, Deja Vu loops, random numbers), driven exactly
// as the firmware's main loop drives it (Process() in marbles/marbles.cc of github.com/pichenettes/eurorack), one
// block of 5 ticks at a time, at the firmware's own rate of 32,000 ticks a second.
//
// What is not here: reading knobs and CV (Zwerven's controls arrive already smoothed, and incoming notes stand in for
// the SPREAD CV and the X clock input), the LEDs and buttons, calibration, and the clock follower for the t section's
// clock input (in Sync the ramp is supplied from Logic's song position instead). The firmware's scale recorder is
// driven by the Engine.

#pragma once

#include "zw/marbles/random/random_generator.h"
#include "zw/marbles/random/random_stream.h"
#include "zw/marbles/random/t_generator.h"
#include "zw/marbles/random/x_y_generator.h"
#include "zwerven/Scales.h"

namespace zwerven
{
    inline constexpr int kTickRate = 32000;     // the firmware's sample rate
    inline constexpr int kBlockTicks = 5;       // the firmware's block size
    inline constexpr int kGateDelayTicks = 2;   // the firmware delays its gate outputs by 2 ticks after the voltages
    inline constexpr int kXWarmUpBlocks = 656;  // 0.1 s of silence on the X clock input

    enum { kDejaVuOff = 0, kDejaVuOn = 1, kDejaVuLocked = 2 };
    enum { kXClockAll = 0, kXClockT1 = 1, kXClockT2 = 2, kXClockT3 = 3, kXClockExternal = 4 };

    // Firmware-shaped values, after the knobs are scaled and smoothed.
    struct MachineParams
    {
        int tModel = 0;             // 0..6 (6 = the "Markov" model left out of the hardware's menu: Balanced)
        int tRange = 1;             // 0 = x1/4, 1 = x1, 2 = x4
        float tRate = 0.0f;         // semitones, -60..+60 (the firmware's RATE pot)
        float tBias = 0.5f, tJitter = 0.0f;
        float pwMean = 0.5f, pwStd = 0.0f;      // gate length and its randomness, 0..1
        int tDejaVu = kDejaVuOff, xDejaVu = kDejaVuOff;
        float dejaVu = 0.0f;        // the knob, 0..1, before the notch at 12 o'clock
        int length = 8;             // Deja Vu loop length
        bool sync = false;          // t clock from a supplied ramp (Logic's song position)

        float xSpread = 0.5f, xBias = 0.5f, xSteps = 0.5f;
        int xMode = 0;              // 0 identical, 1 bump, 2 tilt
        int xRange = 2;             // 0 = 0..2 V, 1 = 0..5 V, 2 = -5..+5 V
        int scale = 0;              // 0..kNumScales-1
        int xClock = kXClockAll;
        bool registerMode = false;  // external processing: your notes are the X source
        float registerValue = 0.5f;

        float ySpread = 0.5f, yBias = 0.5f, ySteps = 0.0f;
        int yDivider = 6;           // index into 1/64 .. 1 (of X2's clock)
    };

    struct MachineOutput
    {
        bool gate[kBlockTicks][3] {};           // t1, t2, t3 (not yet delayed)
        float voltage[kBlockTicks][4] {};       // X1, X2, X3, Y, in volts
        float picked[3] {};                     // X1..X3: the (quantized) voltage picked at their last clock
        bool ready[3] { true, true, true };     // false: a shift register output that has no note yet
        int tLoopStep = 0, xLoopStep = 0;       // Deja Vu loop positions (0-based) at the end of the block
    };

    struct LoopSnapshot
    {
        bool valid = false;
        zwmarbles::RandomSequence::LoopState seq[3] {};    // t uses [0]; X uses [0..2]
    };

    class Machine
    {
    public:
        // Power-on with this seed: the firmware's own start-up order (t generator, then X/Y generator, then scales).
        void init (unsigned int seed);
        // New random numbers from now on, everything else kept (the Seed changed while playing).
        void reseed (unsigned int seed) { generator.Init (seed); }
        void loadScale (int index, const ScaleData& s);

        // One block of kBlockTicks. syncRamp: kBlockTicks values of the supplied t clock ramp (used when p.sync).
        // reset: the firmware's reset (start of play), as the clock follower flags it when a clock restarts.
        void process (const MachineParams& p, const float* syncRamp, bool reset, const zwstmlib::GateFlags* xClock,
                      MachineOutput& out);

        // The X clock input has been connected for a while and nothing has arrived: what the module sees before the
        // first pulse. Without this the first note at play start would not register. Deja Vu loops start at step 1.
        void warmUpXClock();

        // The firmware's ratio for the t clock in Sync (from Rate and Range), for filling the supplied ramp.
        zwmarbles::Ratio syncRatio (const MachineParams& p);

        void saveLoops (LoopSnapshot& t, LoopSnapshot& x) const;
        void restoreLoop (bool tSection, const LoopSnapshot& s);
        int tLoopLength() { return t.mutable_sequence()->length(); }

    private:
        zwmarbles::RandomGenerator generator;
        zwmarbles::RandomStream stream;
        zwmarbles::TGenerator t;
        zwmarbles::XYGenerator xy;
        zwmarbles::GroupSettings x, y;

        float rampBuffer[kBlockTicks * 4] {};
        bool gates[kBlockTicks * 2] {};
        float voltages[kBlockTicks * 4] {};
    };
}
