// Zwerven engine: Logic's transport and the controls in, notes and 14-bit CC out. Plain C++17, no JUCE, no allocation.
//
// Rules (also in the README):
//   - The module's random section (Machine) runs at its own 32,000 ticks a second whatever Logic's sample rate is.
//     Tick k after the start of play is placed at host sample round(k x sample rate / 32,000).
//   - Play start, a jump, and the cycle wrap with Cycle = Repeat start the machine afresh from Seed (as the module
//     does when its clock restarts). A locked Deja Vu loop is put back. With Clock = Sync the machine starts at the
//     first tick of its own rate at or after the play position, and its clock ramp comes from the song position.
//     With Cycle = Evolve the machine carries on at the wrap; only the clock lines up with the cycle start again.
//   - The t outputs are delayed by 2 ticks after the voltages, as in the firmware. A rising gate starts a note, its
//     falling edge ends it. Each note-off comes from the record of what was sent, never from the current settings.
//   - Notes on one channel and pitch are counted (Zwerven's and those arriving on the MIDI input): a second note-on
//     ends the sounding one first (struck again), and the note-off is sent when the last of them ends.
//   - Stop, a jump, the cycle wrap, bypass, a reset and All Notes Off end every note Zwerven has sent.
//   - Your notes: with X Input = Notes the last note pressed is the voltage on the module's SPREAD CV input; with
//     X Clock = Your Notes the held keys are the X clock input (a new key re-triggers it). In either, while Logic
//     plays, your notes are used up and not passed on, and the t outputs (and so the notes) come 2 ms later, so a
//     note played on the beat counts for that beat (the module's own 2 ms of settling).
//   - Learn drives the firmware's scale recorder with your notes; pitched voices are silent meanwhile.
//   - Every continuous control is smoothed (the firmware's own knob filter, 0.01 per block of 5 ticks).

#pragma once

#include "zwerven/CcStream.h"
#include "zwerven/Machine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "zw/marbles/scale_recorder.h"

namespace zwerven
{
    inline constexpr int kNumVoices = 3;
    inline constexpr int kNumLoopLengths = 12;
    inline constexpr int kLoopLengths[kNumLoopLengths] = { 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16 };
    inline constexpr int kNumOctaves = 8;           // C-1 .. C6 (Logic's names), the note at 0 V
    inline constexpr int kNumYRates = 12;
    inline constexpr int kHistory = 16;
    inline constexpr int kNotesDelayTicks = 64;     // 2 ms: the extra gate delay while your notes are in use
    inline constexpr int kDelayRing = 128;
    inline constexpr int kCcY = 20, kCcX1 = 21, kCcX2 = 22, kCcX3 = 23;     // coarse; fine = coarse + 32

    enum { kClockSync = 0, kClockFree = 1 };
    enum { kCycleEvolve = 0, kCycleRepeat = 1 };
    enum { kPlaysPitch = 0, kPlaysDrum = 1 };
    enum { kInputRandom = 0, kInputNotes = 1 };

    struct Settings
    {
        int clock = kClockSync;
        float rate = 0.6905f;           // knob 0..1 (Free: -60..+60 semitones around 2 Hz; Sync: the firmware's ratios)
        int range = 1;                  // /4, x1, x4
        int model = 0;                  // 0..6
        float tBias = 0.5f, jitter = 0.0f, gateLength = 0.5f, gateVary = 0.0f;
        float dejaVu = 0.25f;
        int loop = 7;                   // index into kLoopLengths (8 steps)
        int tDejaVu = kDejaVuOff, xDejaVu = kDejaVuOff;
        float xSpread = 0.5f, xBias = 0.5f, xSteps = 0.714f;
        int xMode = 0, xRange = 0, xClock = kXClockAll, scale = 0, key = 0, octave = 4, input = kInputRandom;
        int yRate = 6;
        float ySpread = 0.5f, yBias = 0.5f, ySteps = 0.0f;
        bool voiceOn[kNumVoices] = { true, false, true };
        int plays[kNumVoices] = { kPlaysPitch, kPlaysPitch, kPlaysPitch };
        int drumNote[kNumVoices] = { 36, 42, 38 };
        int channel[kNumVoices] = { 1, 1, 1 };
        int velocity = 100;
        int ccChannel = 6;
        bool ccY = true;
        bool ccX[3] = { false, false, false };
        int seed = 1;
        int cycle = kCycleEvolve;
    };

    // What the host says at the start of an audio block.
    struct Block
    {
        bool playing = false;
        bool havePosition = false;
        bool looping = false;
        double ppq = 0.0;               // quarter notes; bar 1 beat 1 = 0
        double bpm = 120.0;
        double sampleRate = 48000.0;
        double loopStart = 0.0, loopEnd = 0.0;
        int numSamples = 0;
    };

    struct Sink
    {
        virtual ~Sink() = default;
        virtual void note (int offset, bool on, int channel, int pitch, int velocity) = 0;
        virtual void cc (int offset, int channel, int number, int value) = 0;
    };

    // A note arriving on the MIDI input (it is passed on through the note counter, at its own position).
    struct InNote { int offset; bool on; int channel, pitch, velocity; };

    struct Display
    {
        bool running = false;
        bool lamp[kNumVoices] {};           // t1, t2, t3 (as delayed)
        int note[kNumVoices] = { -1, -1, -1 };  // the last note each voice played (-1 none)
        uint8_t history[kHistory] {};       // per t2 period, oldest first: bit 0 t1, 1 t2, 2 t3 fired
        float yLevel = 0.0f;                // -1..+1
        int tLoopStep = -1, xLoopStep = -1; // 0-based, -1 = not running
        int learnSlot = -1;                 // Learn is on for this slot (0..3)
        int learnNotes = 0;                 // notes played since Learn started
    };

    // The text the panel shows under Rate (Sync: the note value of t2; Free: Hz).
    const char* syncRateName (float rateKnob, int range);
    float freeRateHz (float rateKnob, int range);
    // The firmware's knob scalings.
    float rateSemitones (float knob);
    float tBiasFromKnob (float knob);

    class Engine
    {
    public:
        Engine();

        // inNotes: the block's incoming notes in time order (passed on through the counter).
        void process (const Settings& s, const Block& block, const InNote* inNotes, int numInNotes, Sink& out);
        void reset() { allOffPending = true; fresh = true; forgetKeys(); }
        void bypass (const InNote* inNotes, int numInNotes, Sink& out);
        // All Notes Off / All Sound Off arrived (channel 1..16, or 0 for all): end Zwerven's notes, forget that channel's.
        void allNotesOff (Sink& out, int channel = 0);

        // A locked loop, kept with the project. The processor reads and writes these between blocks.
        const LoopSnapshot& capturedLoop (bool tSection) const { return tSection ? capturedT : capturedX; }
        void setCapturedLoop (bool tSection, const LoopSnapshot& s) { (tSection ? capturedT : capturedX) = s; }

        // Learn: the firmware's scale recorder. stopLearn returns true if the slot was filled (it needs at least two
        // different notes, otherwise it stays as it was).
        void startLearn (int slot);
        bool stopLearn();
        void cancelLearn() { learnSlot = -1; shown.learnSlot = -1; shown.learnNotes = 0; }
        int learningSlot() const { return learnSlot; }

        // The 4 learned scales, kept with the project. numDegrees 0 = empty (it plays as C major, firmware scale 1).
        const ScaleData& learnedScale (int slot) const { return learned[slot & 3]; }
        void setLearnedScale (int slot, const ScaleData& s);

        const Display& display() const { return shown; }
        bool running() const { return wasRunning; }
        int soundingCount() const;                  // notes Zwerven has on (for the checks)
        long long ticksSinceStart() const { return started ? tickNext - startTick : -1; }

    private:
        struct Voice { bool active = false; int channel = 0, pitch = 0; };

        Machine machine;
        MachineParams params;
        MachineOutput mo;
        int moUsed = kBlockTicks;                   // ticks of mo already consumed
        CcStream ccStream;
        Voice voices[kNumVoices];
        uint8_t counts[16][128] {};

        bool wasRunning = false, allOffPending = false, fresh = true;
        bool started = false;                       // the machine is running (Sync: the first grid tick has come)
        bool prevGate[kNumVoices] {};
        bool delayRing[kDelayRing][kNumVoices] {};
        unsigned int delayPos = 0;

        // Your notes
        uint8_t held[128] {};                       // keys down, per pitch
        int heldTotal = 0;
        uint8_t consumed[16][128] {};               // note-ons used up (their note-offs are used up too)
        int inputNote = -1;                         // the note on the "SPREAD CV", -1 none yet
        long long inputNoteAt = -1;
        bool clockPending = false, clockHigh = false;
        zwstmlib::GateFlags clockFlags = zwstmlib::GATE_FLAG_LOW;
        bool useNotes = false, consumeNotes = false, learnMute = false;
        int inputKey = 0;

        // Learn
        zwmarbles::ScaleRecorder recorder;
        int learnSlot = -1, learnNotes = 0;
        ScaleData learned[kNumLearnedScales];
        double sampleRate = 48000.0;
        long long hostSample = 0;                   // host samples since the engine began (start of this block)
        long long originSample = 0;                 // host sample of tick 0 of the current timeline
        long long tickNext = 0, startTick = 0;
        long long anchorTick = 0;
        double anchorPpq = 0.0, anchorBpm = 120.0;
        double expected = 0.0, overshoot = -1.0, previousQps = 0.0;
        int previousSamples = 0;
        float lastRamp = 0.0f;
        int appliedSeed = 1;
        bool lastVoiceOn[kNumVoices] {};
        int lastPlays[kNumVoices] {}, lastChannel[kNumVoices] {};
        bool lastCcOn[4] {};
        int lastCcChannel = 6;
        LoopSnapshot capturedT, capturedX;
        bool smoothedValid = false;
        float smooth[12] {};
        uint8_t pendingColumn = 0;
        Display shown;
        const InNote* inNotes = nullptr;
        int inCount = 0, inIndex = 0;

        long long sampleOfTick (long long tick) const;
        double ppqOfTick (long long tick) const;
        void restart (const Settings& s, long long atSample, double atPpq, double bpm, Sink& out);
        void consumeUntil (const Settings& s, long long limitSample, Sink& out);
        void runMachineBlock (const Settings& s);
        void primeMachine (const Settings& s);
        void handleTick (const Settings& s, int i, int offset, Sink& out);
        void noteOn (int offset, int channel, int pitch, int velocity, Sink& out);
        void noteOff (int offset, int channel, int pitch, Sink& out);
        void endVoice (int v, int offset, Sink& out);
        void endAllVoices (int offset, Sink& out);
        void passIncoming (const InNote& n, Sink& out);
        void forgetKeys();
        void loadLearned();
        void xClockBlock (zwstmlib::GateFlags* flags);
        void applyVoiceChanges (const Settings& s, Sink& out);
        void fillParams (const Settings& s, bool snap);
        float syncRampAt (long long tick, const zwmarbles::Ratio& r) const;
        bool locked (const Settings& s, bool tSection) const;
        int pitchFor (const Settings& s, int voice) const;
    };
} // namespace zwerven
