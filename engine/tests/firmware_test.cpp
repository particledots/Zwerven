// The module's own firmware, run next to Zwerven's engine.
//
// firmware/ holds the UNCHANGED files of github.com/pichenettes/eurorack (commit f4cfa76, folder marbles: random/,
// ramp/, resources) and of its stmlib submodule (commit e3bd7c9), Copyright 2012-2017 Emilie Gillet, MIT licence.
// The reference below drives them the way Process() in marbles/marbles.cc does. Zwerven's Machine (engine/src)
// drives its renamed copies (engine/fw) the same way. Both get the same settings, the same seeds and the same
// changes of settings while running; every gate and every voltage of every tick must be exactly equal.
//
// Built twice: zwerven_firmware_test with the firmware's real clock follower (ramp_extractor), and
// zwerven_firmware_sync_test with stub_sync/marbles/ramp/ramp_extractor.h in front, a stand-in that hands the
// t generator the same song-position ramp Zwerven computes in Sync. In the first build the Sync runs check the
// real clock follower against Zwerven's ramp for timing only (a few ticks; it predicts, Zwerven reads the position).

#include <cmath>
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "marbles/random/random_generator.h"
#include "marbles/random/random_stream.h"
#include "marbles/random/t_generator.h"
#include "marbles/random/x_y_generator.h"
#include "marbles/scale_recorder.h"

#include "zwerven/Engine.h"
#include "zwerven/Machine.h"
#include "zwerven/Scales.h"

#ifdef ZWERVEN_STUB_SYNC
namespace marbles { const float* g_stubRamp = nullptr; }
#endif

static long long checks = 0, failures = 0;
static int readPastTable = 0;
#define CHECK(cond, ...)                                              \
    do { ++checks; if (! (cond)) { ++failures; if (failures < 20) {   \
        std::printf ("FAIL line %d: %s  ", __LINE__, #cond);          \
        std::printf (__VA_ARGS__); std::printf ("\n"); } } } while (0)

using zwerven::MachineParams;
using zwerven::kBlockTicks;

// ------------------------------------------------------------------------------------------------ the reference
// The glue of marbles.cc Process(), with the firmware's classes. Knob reading, LEDs and scale recording left out.
struct Reference
{
    marbles::RandomGenerator generator;
    marbles::RandomStream stream;
    marbles::TGenerator t;
    marbles::XYGenerator xy;
    marbles::GroupSettings x, y;
    float rampBuffer[kBlockTicks * 4] {};
    bool gates[kBlockTicks * 2] {};
    float voltages[kBlockTicks * 4] {};
    int slotOfScale = 0;            // the firmware has 6 scale slots: scales from 6 on are loaded into slot 0
    float phaseSeen[kBlockTicks][4] {};     // the clock phase each output's lag curve was given

    void init (unsigned seed, int scale)
    {
        generator.Init (seed);
        stream.Init (&generator);
        t.Init (&stream, 32000.0f);
        xy.Init (&stream, 32000.0f);
        for (int i = 0; i < 6; ++i) load (i, i);
        slotOfScale = scale;
        if (scale >= 6) { load (0, scale); slotOfScale = 0; }
    }
    void load (int slot, int scale) { load (slot, zwerven::factoryScale (scale)); }
    void load (int slot, const zwerven::ScaleData& d)
    {
        marbles::Scale s {};
        s.base_interval = d.baseInterval;
        s.num_degrees = d.numDegrees;
        for (int i = 0; i < marbles::kMaxDegrees; ++i) { s.degree[i].voltage = d.voltage[i]; s.degree[i].weight = d.weight[i]; }
        xy.LoadScale (slot, s);
    }

    // The X clock input plugged in and silent, as Machine::warmUpXClock does it.
    void warmUpXClock()
    {
        using namespace marbles;
        using namespace stmlib;
        Ramps ramps;
        ramps.master = &rampBuffer[0];
        ramps.external = &rampBuffer[kBlockTicks];
        ramps.slave[0] = &rampBuffer[kBlockTicks * 2];
        ramps.slave[1] = &rampBuffer[kBlockTicks * 3];
        GateFlags low[kBlockTicks] = { GATE_FLAG_LOW, GATE_FLAG_LOW, GATE_FLAG_LOW, GATE_FLAG_LOW, GATE_FLAG_LOW };
        for (int i = 0; i < zwerven::kXWarmUpBlocks; ++i)
        {
            bool reset = i == zwerven::kXWarmUpBlocks - 1;
            xy.Process (CLOCK_SOURCE_EXTERNAL, x, y, &reset, low, ramps, voltages, kBlockTicks);
        }
    }

    // gate flags for the t clock input (real clock follower) and the X clock input, or nullptr
    void process (const MachineParams& p, bool reset, const stmlib::GateFlags* tClock, const float* stubRamp,
                  bool gateOut[kBlockTicks][3], float vOut[kBlockTicks][4], float picked[3],
                  const stmlib::GateFlags* xClock = nullptr)
    {
        using namespace marbles;
        using namespace stmlib;
        static const Ratio y_divider_ratios[] = {
            { 1, 64 }, { 1, 48 }, { 1, 32 }, { 1, 24 }, { 1, 16 }, { 1, 12 },
            { 1, 8 }, { 1, 6 }, { 1, 4 }, { 1, 3 }, { 1, 2 }, { 1, 1 },
        };
        float deja_vu = p.dejaVu;
        if (deja_vu < 0.47f) {
            deja_vu *= 1.06382978723f;
        } else if (deja_vu > 0.53f) {
            deja_vu = 0.5f + (deja_vu - 0.53f) * 1.06382978723f;
        } else {
            deja_vu = 0.5f;
        }
        Ramps ramps;
        ramps.master = &rampBuffer[0];
        ramps.external = &rampBuffer[kBlockTicks];
        ramps.slave[0] = &rampBuffer[kBlockTicks * 2];
        ramps.slave[1] = &rampBuffer[kBlockTicks * 3];
#ifdef ZWERVEN_STUB_SYNC
        g_stubRamp = stubRamp;
#else
        (void) stubRamp;
#endif
        GateFlags low[kBlockTicks] = { GATE_FLAG_LOW, GATE_FLAG_LOW, GATE_FLAG_LOW, GATE_FLAG_LOW, GATE_FLAG_LOW };
        bool t_section_reset = reset;
        t.set_model (TGeneratorModel (p.tModel));
        t.set_range (TGeneratorRange (p.tRange));
        t.set_rate (p.tRate);
        t.set_bias (p.tBias);
        t.set_jitter (p.tJitter);
        t.set_deja_vu (p.tDejaVu == 2 ? 0.5f : (p.tDejaVu == 1 ? deja_vu : 0.0f));
        t.set_length (p.length);
        t.set_pulse_width_mean (p.pwMean);
        t.set_pulse_width_std (p.pwStd);
        t.Process (p.sync, &t_section_reset, tClock != nullptr ? tClock : low, ramps, gates, kBlockTicks);

        x.control_mode = ControlMode (p.xMode);
        x.voltage_range = VoltageRange (p.xRange % 3);
        x.register_mode = p.registerMode;
        x.register_value = p.registerValue;
        x.spread = p.xSpread;
        x.bias = p.xBias;
        x.steps = p.xSteps;
        x.deja_vu = p.xDejaVu == 2 ? 0.5f : (p.xDejaVu == 1 ? deja_vu : 0.0f);
        x.length = p.length;
        x.ratio.p = 1;
        x.ratio.q = 1;
        y.control_mode = CONTROL_MODE_IDENTICAL;
        y.voltage_range = VOLTAGE_RANGE_FULL;
        y.register_mode = false;
        y.register_value = 0.0f;
        y.spread = p.ySpread;
        y.bias = p.yBias;
        y.steps = p.ySteps;
        y.deja_vu = 0.0f;
        y.length = 1;
        y.ratio = y_divider_ratios[p.yDivider];
        y.scale_index = x.scale_index = slotOfScale;
        const ClockSource source = p.xClock == 1 ? CLOCK_SOURCE_INTERNAL_T1 : p.xClock == 2 ? CLOCK_SOURCE_INTERNAL_T2
                                 : p.xClock == 3 ? CLOCK_SOURCE_INTERNAL_T3
                                 : (p.xClock == 4 && xClock != nullptr) ? CLOCK_SOURCE_EXTERNAL : CLOCK_SOURCE_INTERNAL_T1_T2_T3;
        bool x_section_reset = false;
        if (source != CLOCK_SOURCE_EXTERNAL)
            x_section_reset |= t_section_reset;
        xy.Process (source, x, y, &x_section_reset, source == CLOCK_SOURCE_EXTERNAL ? xClock : low, ramps, voltages,
                    kBlockTicks);

        const float* v = voltages;
        const bool* g = gates;
        for (int i = 0; i < kBlockTicks; ++i)
        {
            const float m = ramps.master[i], s0 = ramps.slave[0][i], s1 = ramps.slave[1][i];
            phaseSeen[i][0] = p.xClock == 0 || p.xClock == 1 ? s0 : p.xClock == 2 ? m : s1;
            phaseSeen[i][1] = p.xClock == 0 || p.xClock == 2 ? m : p.xClock == 1 ? s0 : s1;
            phaseSeen[i][2] = p.xClock == 0 || p.xClock == 3 ? s1 : p.xClock == 1 ? s0 : m;
            if (p.xClock == 4)
                phaseSeen[i][0] = phaseSeen[i][1] = phaseSeen[i][2] = s0;
            phaseSeen[i][3] = ramps.external[i];        // Y's divided clock
            for (int c = 0; c < 4; ++c) vOut[i][c] = *v++;
            gateOut[i][0] = *g++;
            gateOut[i][1] = ramps.master[i] < 0.5f;
            gateOut[i][2] = *g++;
        }
        (void) picked;
    }
};

// ------------------------------------------------------------------------------------------------ random settings
static MachineParams randomParams (std::mt19937& rng, bool allowSync)
{
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    auto pick = [&] (int n) { return (int) (rng() % (unsigned) n); };
    MachineParams p;
    p.tModel = pick (7);
    p.tRange = pick (3);
    p.tRate = u (rng) * 100.0f - 50.0f;
    p.tBias = u (rng);
    p.tJitter = pick (3) == 0 ? 0.0f : u (rng);
    p.pwMean = u (rng);
    p.pwStd = pick (2) == 0 ? 0.0f : u (rng);
    p.tDejaVu = pick (3);
    p.xDejaVu = pick (3);
    p.dejaVu = pick (4) == 0 ? 0.5f : u (rng);
    static const int lengths[12] = { 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16 };
    p.length = lengths[pick (12)];
    p.sync = allowSync && pick (2) == 0;
    p.xSpread = u (rng);
    p.xBias = u (rng);
    p.xSteps = u (rng);
    p.xMode = pick (3);
    p.xRange = pick (3);
    p.xClock = pick (4);
    p.ySpread = u (rng);
    p.yBias = u (rng);
    // Y's quantizer has a single degree of weight 0; from the second position of Steps on, the firmware reads past
    // the end of an array there (garbage on the module; Zwerven keeps whole volts). Compared up to the first position.
    p.ySteps = u (rng) * 0.6f;
    p.yDivider = pick (12);
    // faster clocks so the runs are short but busy
    if (! p.sync) p.tRate = 10.0f + u (rng) * 40.0f;
    return p;
}

// Nudges a few continuous settings (as automation would), sometimes switches a menu.
static void wiggle (MachineParams& p, std::mt19937& rng)
{
    std::uniform_real_distribution<float> d (-0.02f, 0.02f);
    auto c01 = [] (float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); };
    p.tBias = c01 (p.tBias + d (rng));
    p.tJitter = c01 (p.tJitter + d (rng));
    p.xSpread = c01 (p.xSpread + d (rng));
    p.xBias = c01 (p.xBias + d (rng));
    p.xSteps = c01 (p.xSteps + d (rng));
    p.dejaVu = c01 (p.dejaVu + d (rng));
    p.ySpread = c01 (p.ySpread + d (rng));
    p.ySteps = std::min (0.6f, c01 (p.ySteps + d (rng)));
    if (rng() % 50 == 0) p.tModel = (int) (rng() % 7);
    if (rng() % 50 == 0) p.xMode = (int) (rng() % 3);
    if (rng() % 80 == 0) p.tDejaVu = (int) (rng() % 3);
    if (rng() % 80 == 0) p.xDejaVu = (int) (rng() % 3);
    if (rng() % 80 == 0) p.xClock = (int) (rng() % 4);
}

// The song-position ramp, the way Zwerven computes it (Engine::syncRampAt), at a fixed tempo from beat 0.
static float songRamp (long long tick, double bpm, const zwmarbles::Ratio& r)
{
    const double ppq = (double) tick * bpm / 60.0 / 32000.0;
    const double q = r.q;
    double tp = std::fmod (ppq, q);
    double v = tp * ((double) r.p / q) * 0.9999;
    v -= std::floor (v);
    return (float) v;
}

// A keyboard: keys of random length and spacing (some much shorter than a block, some pauses of several seconds).
struct Keys
{
    long long next = 40, release = -1;
    bool down = false;
    float volts = 0.5f;
    stmlib::GateFlags flags = stmlib::GATE_FLAG_LOW;
    void block (std::mt19937& rng, long long tick, stmlib::GateFlags* out)
    {
        for (int i = 0; i < kBlockTicks; ++i)
        {
            const long long t = tick + i;
            if (! down && t >= next)
            {
                down = true;
                volts = (float) ((int) (rng() % 61) - 30) / 120.0f + 0.5f;     // a semitone grid, +-2.5 V
                release = t + 1 + (long long) (rng() % (rng() % 4 == 0 ? 20u : 3000u));
            }
            else if (down && t >= release)
            {
                down = false;
                next = t + 1 + (long long) (rng() % (rng() % 30 == 0 ? 150000u : (rng() % 5 == 0 ? 40u : 5000u)));
            }
            flags = stmlib::ExtractGateFlags (flags, down);
            out[i] = flags;
        }
    }
};

static int inputRuns[3] = {};       // runs with external processing, with the X clock input, with both

// mode: bit 0 = external processing (your notes are the X source), bit 1 = the X clock input
static int runCompare (int run, std::mt19937& rng, int scale, int mode = 0, const zwerven::ScaleData* learned = nullptr)
{
    const unsigned seed = 1 + (unsigned) (rng() % 9999);
#ifdef ZWERVEN_STUB_SYNC
    MachineParams p = randomParams (rng, true);
    p.sync = true;
#else
    MachineParams p = randomParams (rng, false);
#endif
    p.scale = scale;
    p.registerMode = (mode & 1) != 0;
    if (mode & 2) p.xClock = 4;
    Reference ref;
    ref.init (seed, scale);
    zwerven::Machine eng;
    eng.init (seed);
    if (learned != nullptr)
    {
        ref.load (0, *learned);
        eng.loadScale (scale, *learned);
    }
    Keys keys;
    if (mode != 0) ++inputRuns[mode - 1];
    const double bpm = 60.0 + (double) (rng() % 120);

    const int blocks = 4000 + (int) (rng() % 4000);
    long long tick = 0;
    int mismatches = 0;
    for (int b = 0; b < blocks; ++b)
    {
        if (b % 97 == 96)
        {
            wiggle (p, rng);
            if (mode != 0)
            {   // plugging and unplugging the X clock input, switching external processing
                if (rng() % 40 == 0) p.registerMode = ! p.registerMode;
                if ((mode & 2) != 0) p.xClock = rng() % 6 == 0 ? (int) (rng() % 4) : 4;
            }
        }
        stmlib::GateFlags xFlags[kBlockTicks];
        keys.block (rng, tick, xFlags);
        if (p.registerMode) p.registerValue = keys.volts;
        float ramp[kBlockTicks] {};
        if (p.sync)
        {
            const auto r = eng.syncRatio (p);
            for (int i = 0; i < kBlockTicks; ++i) ramp[i] = songRamp (tick + i, bpm, r);
        }
        bool rg[kBlockTicks][3];
        float rv[kBlockTicks][4];
        float rp[3];
        ref.process (p, b == 0, nullptr, ramp, rg, rv, rp, xFlags);
        zwerven::MachineOutput o;
        eng.process (p, ramp, b == 0, xFlags, o);
        if (b == 0 && (mode & 2) != 0)
        {
            ref.warmUpXClock();
            eng.warmUpXClock();
        }
        int firstKind = -1;
        bool pastTable = false;
        float refValue = 0.0f, engValue = 0.0f;
        for (int i = 0; i < kBlockTicks; ++i)
        {
            for (int c = 0; c < 3; ++c)
                if (rg[i][c] != o.gate[i][c]) { if (firstKind < 0) firstKind = c; ++mismatches; }
            for (int c = 0; c < 4; ++c)
                if (std::memcmp (&rv[i][c], &o.voltage[i][c], sizeof (float)) != 0)
                {
                    if (firstKind < 0)
                    {
                        if (getenv ("ZW_DEBUG"))
                            for (int k = 0; k < kBlockTicks; ++k)
                                std::printf ("  tick %d: phases %.9g %.9g %.9g %.9g  out %g / %g\n", k, ref.phaseSeen[k][0], ref.phaseSeen[k][1],
                                             ref.phaseSeen[k][2], ref.phaseSeen[k][3], rv[k][c], o.voltage[k][c]);
                        firstKind = 10 + c;
                        refValue = rv[i][c];
                        engValue = o.voltage[i][c];
                        // Out of every possible range (or not a number): the firmware read past one of its tables
                        const bool wide = p.registerMode;
                        const float lo = wide ? -9.0f : (c < 3 && p.xRange != 2 ? -1.0f : -6.0f);
                        const float hi = wide ? 9.0f : (c < 3 && p.xRange == 0 ? 3.0f : 6.0f);
                        pastTable = ref.phaseSeen[i][c] >= 1.0f || ! std::isfinite (rv[i][c]) || rv[i][c] < lo || rv[i][c] > hi;
                    }
                    ++mismatches;
                }
        }
        if (mismatches != 0 && pastTable)
        {
            // The firmware reads one entry past the end of a table in two rare cases: its lag curve when the clock
            // phase reaches 1.0, and its inverse-cdf tables when a random value is exactly 1.0. The unchanged
            // firmware's result then depends on what the compiler put after the array (in the Linux build: the next
            // table, which Zwerven reads explicitly; in the Mac build: something else). Such a run is compared up to
            // that tick and reported.
            ++readPastTable;
            if (readPastTable <= 3)
                std::printf ("  note: run %d (seed %u, model %d): the firmware read past its lag table at tick %lld "
                             "(it got %g, Zwerven %g); compared up to there\n", run, seed, p.tModel, tick, refValue, engValue);
            return 0;
        }
        CHECK (mismatches == 0, "run %d (seed %u, scale %d, model %d, sync %d) differs at tick %lld: %s %d, firmware %.9g, Zwerven %.9g",
               run, seed, scale, p.tModel, (int) p.sync, tick, firstKind < 0 ? "-" : firstKind < 10 ? "gate" : "voltage",
               firstKind % 10, refValue, engValue);
        if (mismatches != 0) return 1;
        tick += kBlockTicks;
    }
    return 0;
}

#ifndef ZWERVEN_STUB_SYNC
// The real clock follower, fed quarter-note pulses at a steady tempo, against Zwerven's song-position ramp: the t2
// ticks must land within a few milliseconds once the follower has locked (8 beats).
static void testClockFollowerTiming()
{
    std::mt19937 rng (77);
    for (int run = 0; run < 40; ++run)
    {
        MachineParams p;
        p.sync = true;
        p.tJitter = 0.0f;
        p.tRange = (int) (rng() % 3);
        p.tRate = ((float) (rng() % 9) / 8.0f - 0.5f) * 96.0f / 1.05f;     // the middle of one of the 9 ratio bands
        const double bpm = 80.0 + (double) (rng() % 80);
        Reference ref;
        ref.init (5, 0);
        zwerven::Machine eng;
        eng.init (5);
        const double ticksPerBeat = 32000.0 * 60.0 / bpm;
        std::vector<long long> refTicks, engTicks;
        bool rPrev = false, ePrev = false;
        const long long total = (long long) (ticksPerBeat * 40);
        for (long long tick = 0; tick < total; tick += kBlockTicks)
        {
            stmlib::GateFlags flags[kBlockTicks];
            for (int i = 0; i < kBlockTicks; ++i)
            {
                const auto t0 = tick + i;
                const bool high = std::fmod ((double) t0, ticksPerBeat) < ticksPerBeat * 0.5;
                const bool was = std::fmod ((double) (t0 - 1), ticksPerBeat) < ticksPerBeat * 0.5 && t0 > 0;
                flags[i] = stmlib::ExtractGateFlags (was ? stmlib::GATE_FLAG_HIGH : stmlib::GATE_FLAG_LOW, high);
            }
            float ramp[kBlockTicks];
            const auto r = eng.syncRatio (p);
            for (int i = 0; i < kBlockTicks; ++i) ramp[i] = songRamp (tick + i, bpm, r);
            bool rg[kBlockTicks][3];
            float rv[kBlockTicks][4];
            float rp[3];
            ref.process (p, false, flags, nullptr, rg, rv, rp);
            zwerven::MachineOutput o;
            eng.process (p, ramp, false, nullptr, o);
            for (int i = 0; i < kBlockTicks; ++i)
            {
                if (rg[i][1] && ! rPrev && (double) (tick + i) > ticksPerBeat * 8) refTicks.push_back (tick + i);
                if (o.gate[i][1] && ! ePrev && (double) (tick + i) > ticksPerBeat * 8) engTicks.push_back (tick + i);
                rPrev = rg[i][1];
                ePrev = o.gate[i][1];
            }
        }
        // Every t2 tick of Zwerven (away from the ends of the window) has one of the clock follower's within 3 ms.
        long long worst = 0;
        int compared = 0;
        const double period = ticksPerBeat * (double) eng.syncRatio (p).q / (double) eng.syncRatio (p).p;
        for (const long long e : engTicks)
        {
            if ((double) e < ticksPerBeat * 8 + period || (double) e > (double) total - period) continue;
            long long best = 1LL << 40;
            for (const long long r : refTicks) best = std::min (best, std::llabs (r - e));
            worst = std::max (worst, best);
            ++compared;
        }
        CHECK (worst <= 96, "run %d (bpm %.0f, range %d): clock follower and song position %lld ticks apart", run, bpm,
               p.tRange, worst);
        CHECK (compared > 0 || period > ticksPerBeat * 8, "run %d compared nothing", run);
    }
}
#endif

// The scale recorder: the unchanged firmware class, fed as marbles.cc feeds it (gate up, held, gate down), against
// the scale Zwerven's engine learns from the same notes sent as MIDI.
struct NoSink final : zwerven::Sink
{
    void note (int, bool, int, int, int) override {}
    void cc (int, int, int, int) override {}
};

static std::vector<zwerven::ScaleData> testScaleRecorder (std::mt19937& rng)
{
    std::vector<zwerven::ScaleData> made;
    int refused = 0;
    for (int run = 0; run < 400; ++run)
    {
        zwerven::Engine engine;
        zwerven::Settings s;
        s.key = (int) (rng() % 12);
        zwerven::Block b;
        b.numSamples = 64;
        NoSink sink;
        marbles::ScaleRecorder ref;
        ref.Init();
        const int slot = (int) (rng() % 4);
        engine.startLearn (slot);
        const int notes = (int) (rng() % (run % 10 == 0 ? 3u : 120u));
        const int spread = run % 7 == 0 ? 1 : 1 + (int) (rng() % 40);
        const int base = (int) (rng() % 90);
        for (int k = 0; k < notes; ++k)
        {
            const int pitch = std::min (127, base + (int) (rng() % (unsigned) spread));
            zwerven::InNote in[2] = { { 0, true, 1, pitch, 90 }, { 32, false, 1, pitch, 0 } };
            engine.process (s, b, in, 2, sink);
            const float v = (float) (pitch - 60 - s.key) / 12.0f;
            ref.NewNote (v);
            const int held = (int) (rng() % 200);
            for (int i = 0; i < held; ++i) ref.UpdateVoltage (v);
            ref.AcceptNote();
        }
        const bool engineOk = engine.stopLearn();
        marbles::Scale expect {};
        const bool refOk = ref.ExtractScale (&expect);
        CHECK (engineOk == refOk, "recorder run %d: firmware %d, Zwerven %d", run, (int) refOk, (int) engineOk);
        const auto& got = engine.learnedScale (slot);
        if (! refOk) { ++refused; CHECK (got.numDegrees == 0, "recorder run %d: a refused scale was stored", run); continue; }
        CHECK (got.numDegrees == expect.num_degrees && got.baseInterval == expect.base_interval, "recorder run %d: %d notes, firmware %d",
               run, got.numDegrees, expect.num_degrees);
        for (int i = 0; i < expect.num_degrees && i < got.numDegrees; ++i)
            CHECK (std::memcmp (&got.voltage[i], &expect.degree[i].voltage, sizeof (float)) == 0 && got.weight[i] == expect.degree[i].weight,
                   "recorder run %d degree %d: %g/%d, firmware %g/%d", run, i, got.voltage[i], got.weight[i], expect.degree[i].voltage,
                   expect.degree[i].weight);
        if (made.size() < 40) made.push_back (got);
    }
    CHECK (refused > 10 && made.size() == 40, "recorder: %d refused, %zu kept", refused, made.size());
    return made;
}

int main()
{
    std::mt19937 rng (20261210);
    int runs = 0;
#ifdef ZWERVEN_STUB_SYNC
    const int perScale = 12;
#else
    const int perScale = 24;
#endif
    for (int scale = 0; scale < zwerven::kFirstLearnedScale; ++scale)
        for (int k = 0; k < perScale; ++k)
        {
            runCompare (runs, rng, scale);
            ++runs;
        }
    // External processing (the shift register) and, with the real clock follower, the X clock input.
#ifdef ZWERVEN_STUB_SYNC
    for (int k = 0; k < 150; ++k, ++runs) runCompare (runs, rng, k % zwerven::kFirstLearnedScale, 1);
#else
    for (int mode = 1; mode <= 3; ++mode)
        for (int k = 0; k < 200; ++k, ++runs) runCompare (runs, rng, k % zwerven::kFirstLearnedScale, mode);
    // The scale recorder, then Steps on scales it recorded (in the Learned slots).
    const auto learned = testScaleRecorder (rng);
    for (int k = 0; k < (int) learned.size() * 3; ++k, ++runs)
        runCompare (runs, rng, zwerven::kFirstLearnedScale + k % 4, k % 3 == 0 ? 0 : (k % 3 == 1 ? 1 : 3), &learned[(size_t) k % learned.size()]);
#endif
    std::printf ("  new modes: %d runs with external processing, %d with the X clock input, %d with both\n", inputRuns[0],
                 inputRuns[1], inputRuns[2]);
#ifndef ZWERVEN_STUB_SYNC
    testClockFollowerTiming();
    std::printf ("firmware tests: %lld checks, %lld failures (%d runs against the unchanged firmware, free clock; "
                 "clock follower timing, scale recorder; %d runs ended early where the firmware read past its table)\n", checks, failures,
                 runs, readPastTable);
#else
    std::printf ("firmware sync tests: %lld checks, %lld failures (%d runs against the unchanged firmware, song-position "
                 "clock; %d runs ended early where the firmware read past its table)\n", checks, failures, runs, readPastTable);
#endif
    return failures == 0 ? 0 : 1;
}
