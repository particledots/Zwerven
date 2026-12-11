// Engine tests: notes, timing, transport, repeatability, locked loops, CC, scales, stuck notes, speed.

#include "zwerven/Engine.h"
#include "zwerven/Scales.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <vector>

using namespace zwerven;

static long long checks = 0, failures = 0;
#define CHECK(cond, ...)                                              \
    do { ++checks; if (! (cond)) { ++failures; if (failures < 30) {   \
        std::printf ("FAIL line %d: %s  ", __LINE__, #cond);          \
        std::printf (__VA_ARGS__); std::printf ("\n"); } } } while (0)

struct Ev
{
    long long at;       // absolute host sample
    int kind;           // 0 note off, 1 note on, 2 cc
    int channel, a, b;
    bool operator== (const Ev& o) const { return at == o.at && kind == o.kind && channel == o.channel && a == o.a && b == o.b; }
};

// Collects what the engine sends and plays it into a stand-in instrument that remembers which notes are on.
struct Recorder final : Sink
{
    std::vector<Ev> events;
    long long base = 0;
    int last = 0;
    bool on[16][128] {};
    int doubleOns = 0, badOffsets = 0;
    std::map<int, double> lastCcTime;           // per CC number: seconds
    double sampleRate = 48000.0;
    int ccTooFast = 0, fineWithoutCoarseOrder = 0;
    int lastCoarse[128];
    long long lastCoarseAt[128];
    Recorder() { std::fill (lastCoarse, lastCoarse + 128, -1); std::fill (lastCoarseAt, lastCoarseAt + 128, -1LL); }

    void note (int offset, bool isOn, int channel, int pitch, int velocity) override
    {
        if (offset < 0 || offset > last) ++badOffsets;
        if (isOn)
        {
            if (on[channel - 1][pitch]) ++doubleOns;
            on[channel - 1][pitch] = true;
        }
        else on[channel - 1][pitch] = false;
        events.push_back ({ base + offset, isOn ? 1 : 0, channel, pitch, velocity });
    }
    void cc (int offset, int channel, int number, int value) override
    {
        if (offset < 0 || offset > last) ++badOffsets;
        events.push_back ({ base + offset, 2, channel, number, value });
        const double t = (double) (base + offset) / sampleRate;
        if (number >= 52)
        {
            auto it = lastCcTime.find (number);
            if (it != lastCcTime.end() && t - it->second < 0.006 - 1.0e-6) ++ccTooFast;
            lastCcTime[number] = t;
        }
        else
        {
            lastCoarse[number] = value;
            lastCoarseAt[number] = base + offset;
        }
    }
    int sounding() const
    {
        int n = 0;
        for (auto& c : on) for (bool b : c) n += b ? 1 : 0;
        return n;
    }
    std::vector<Ev> notesOnly() const
    {
        std::vector<Ev> r;
        for (auto& e : events) if (e.kind != 2) r.push_back (e);
        return r;
    }
    std::vector<Ev> noteOns() const
    {
        std::vector<Ev> r;
        for (auto& e : events) if (e.kind == 1) r.push_back (e);
        return r;
    }
};

// Plays the engine from startPpq for `seconds`, in blocks of the given sizes (cycled), at a fixed tempo.
struct Player
{
    Engine engine;
    Recorder rec;
    double sr = 48000.0, bpm = 120.0;
    double ppq = 0.0;
    long long hostSample = 0;
    bool looping = false;
    double loopStart = 0.0, loopEnd = 0.0;

    // Keys pressed at fixed sample times, for the modes that use your notes.
    struct Key { long long at; bool on; int pitch; int channel; };
    std::vector<Key> keys;
    size_t nextKey = 0;
    void press (double seconds, int pitch, double held = 0.1, int channel = 1)
    {
        const long long at = (long long) (seconds * sr + 0.5);
        keys.push_back ({ at, true, pitch, channel });
        keys.push_back ({ at + (long long) (held * sr), false, pitch, channel });
        std::stable_sort (keys.begin(), keys.end(), [] (const Key& a, const Key& b) { return a.at < b.at; });
    }

    void block (const Settings& s, int n, bool playing = true)
    {
        std::vector<InNote> in;
        while (nextKey < keys.size() && keys[nextKey].at < hostSample + n)
        {
            const Key& k = keys[nextKey++];
            in.push_back ({ (int) std::max<long long> (0, k.at - hostSample), k.on, k.channel, k.pitch, k.on ? 90 : 0 });
        }
        Block b;
        b.playing = playing;
        b.havePosition = true;
        b.ppq = ppq;
        b.bpm = bpm;
        b.sampleRate = sr;
        b.numSamples = n;
        b.looping = looping;
        b.loopStart = loopStart;
        b.loopEnd = loopEnd;
        rec.base = hostSample;
        rec.last = n - 1;
        rec.sampleRate = sr;
        engine.process (s, b, in.empty() ? nullptr : in.data(), (int) in.size(), rec);
        hostSample += n;
        if (playing)
        {
            ppq += n * bpm / 60.0 / sr;
            if (looping && ppq >= loopEnd) ppq = loopStart + (ppq - loopEnd);
        }
    }
    void play (const Settings& s, double seconds, const std::vector<int>& sizes, bool playing = true)
    {
        const long long end = hostSample + (long long) (seconds * sr);
        size_t k = 0;
        while (hostSample < end)
        {
            const int n = (int) std::min<long long> (sizes[k++ % sizes.size()], end - hostSample);
            block (s, n, playing);
        }
    }
};

static std::vector<Ev> relative (std::vector<Ev> v, long long from)
{
    for (auto& e : v) e.at -= from;
    return v;
}

// ------------------------------------------------------------------------------------------------ tests

static void testDefaults()
{
    Settings s;
    Player p;
    p.play (s, 16.0, { 512 });          // 8 bars at 120 BPM
    const auto ons = p.rec.noteOns();
    CHECK (ons.size() >= 48, "only %zu notes in 8 bars on first load", ons.size());
    CHECK (! ons.empty() && ons[0].at < 200, "first note at sample %lld", ons.empty() ? -1LL : ons[0].at);
    static const bool major[12] = { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 };
    int outside = 0, wrongChannel = 0, outOfRange = 0, offGrid = 0;
    for (const auto& e : ons)
    {
        if (! major[e.a % 12]) ++outside;
        if (e.channel != 1) ++wrongChannel;
        if (e.a < 60 || e.a > 84) ++outOfRange;
        const double eighth = 0.25 * p.sr;
        const double m = std::fmod ((double) e.at, eighth);
        if (std::min (m, eighth - m) > 0.003 * p.sr) ++offGrid;
        CHECK (e.b == 100, "velocity %d", e.b);
    }
    CHECK (outside == 0, "%d notes outside C major", outside);
    CHECK (wrongChannel == 0, "%d notes not on channel 1", wrongChannel);
    CHECK (outOfRange == 0, "%d notes outside C3..C5", outOfRange);
    CHECK (offGrid == 0, "%d notes more than 3 ms off the 1/8 grid", offGrid);
    // Voices 1 and 3 take turns (coin toss), voice 2 is off: never two notes at the same sample.
    int together = 0;
    for (size_t i = 1; i < ons.size(); ++i) together += ons[i].at == ons[i - 1].at ? 1 : 0;
    CHECK (together == 0, "%d chords in the default one-line melody", together);
    CHECK (p.rec.doubleOns == 0 && p.rec.badOffsets == 0, "double ons %d, bad offsets %d", p.rec.doubleOns, p.rec.badOffsets);
    // CC: Y on channel 6, numbers 20 / 52 only
    int ccY = 0, other = 0;
    for (const auto& e : p.rec.events)
        if (e.kind == 2) { if (e.channel == 6 && (e.a == 20 || e.a == 52)) ++ccY; else ++other; }
    CHECK (ccY > 20 && other == 0, "Y CC %d, other CC %d", ccY, other);
    CHECK (p.rec.ccTooFast == 0, "%d CC sent faster than every 6 ms", p.rec.ccTooFast);
    std::printf ("  defaults: %zu notes in 8 bars, first at sample %lld\n", ons.size(), ons.empty() ? -1LL : ons[0].at);
}

static void testBlockSizesAndRepeatability()
{
    std::mt19937 rng (3);
    for (int run = 0; run < 12; ++run)
    {
        Settings s;
        s.model = run % 7;
        s.clock = run % 3 == 2 ? kClockFree : kClockSync;
        s.jitter = run % 4 == 1 ? 0.6f : 0.0f;
        s.xDejaVu = run % 3;
        s.tDejaVu = (run + 1) % 3;
        s.voiceOn[1] = true;
        s.ccX[0] = s.ccX[2] = true;
        s.seed = 1 + run * 37;
        std::vector<Ev> first;
        const std::vector<std::vector<int>> sizes = { { 512 }, { 64 }, { 1 , 7, 4096, 333, 128 }, { 1024 }, { 17 } };
        for (size_t k = 0; k < sizes.size(); ++k)
        {
            Player p;
            p.ppq = run * 0.5;
            p.play (s, 6.0, sizes[k]);
            p.play (s, 0.5, sizes[k], false);       // stop
            if (k == 0) first = p.rec.events;
            else CHECK (p.rec.events == first, "run %d: block sizes %zu give different MIDI (%zu vs %zu events)", run, k,
                        p.rec.events.size(), first.size());
            CHECK (p.rec.sounding() == 0, "run %d: %d notes left on after stop", run, p.rec.sounding());
        }
        // a different seed plays something else
        Settings s2 = s;
        s2.seed = s.seed + 1;
        Player p2;
        p2.ppq = run * 0.5;
        p2.play (s2, 6.0, { 512 });
        p2.play (s2, 0.5, { 512 }, false);
        CHECK (! (p2.rec.events == first), "run %d: Seed changes nothing", run);
    }
}

static void testSampleRates()
{
    Settings s;
    s.voiceOn[1] = true;
    std::vector<Ev> ref;
    for (double sr : { 48000.0, 44100.0, 88200.0, 96000.0, 192000.0, 32000.0 })
    {
        Player p;
        p.sr = sr;
        p.play (s, 8.0, { 256 });
        auto notes = p.rec.notesOnly();
        if (ref.empty()) { ref = notes; continue; }
        bool same = notes.size() == ref.size();
        double worst = 0.0;
        for (size_t i = 0; same && i < notes.size(); ++i)
        {
            same = notes[i].kind == ref[i].kind && notes[i].a == ref[i].a && notes[i].channel == ref[i].channel;
            worst = std::max (worst, std::fabs ((double) notes[i].at / sr - (double) ref[i].at / 48000.0));
        }
        CHECK (same, "%.0f Hz plays different notes from 48 kHz", sr);
        CHECK (worst < 2.0 / 32000.0 + 2.0 / sr, "%.0f Hz: notes %.1f us away from 48 kHz", sr, worst * 1.0e6);
    }
}

static void testStartStopJumpCycle()
{
    Settings s;
    // Starting at bar 3 twice gives the same; the first note comes at the start.
    std::vector<Ev> a, b;
    for (int k = 0; k < 2; ++k)
    {
        Player p;
        p.ppq = 8.0;
        p.play (s, 4.0, { 480 });
        (k == 0 ? a : b) = p.rec.events;
        const auto ons = p.rec.noteOns();
        CHECK (! ons.empty() && ons[0].at < 200, "first note at %lld after starting at bar 3", ons.empty() ? -1LL : ons[0].at);
    }
    CHECK (a == b, "starting at bar 3 twice differs");

    // Starting between two ticks: the first note waits for the next 1/8.
    {
        Player p;
        p.ppq = 8.1;
        p.play (s, 2.0, { 480 });
        const auto ons = p.rec.noteOns();
        const long long expect = (long long) std::llround ((8.5 - 8.1) * 0.5 * p.sr);
        CHECK (! ons.empty() && std::llabs (ons[0].at - expect) < 100, "first note at %lld, expected about %lld",
               ons.empty() ? -1LL : ons[0].at, expect);
    }

    // Stop ends every note; nothing plays while stopped.
    {
        Player p;
        s.gateLength = 1.0f;
        p.play (s, 1.03, { 300 });
        const size_t before = p.rec.events.size();
        p.play (s, 2.0, { 300 }, false);
        int ons = 0;
        for (size_t i = before; i < p.rec.events.size(); ++i) ons += p.rec.events[i].kind == 1 ? 1 : 0;
        CHECK (ons == 0, "%d notes while stopped", ons);
        CHECK (p.rec.sounding() == 0 && p.engine.soundingCount() == 0, "notes left after stop");
        s.gateLength = 0.5f;
    }

    // A jump: notes end at the jump, the machine starts afresh (same as starting there).
    {
        Player p;
        p.play (s, 3.0, { 512 });
        p.ppq = 20.0;
        const long long jumpAt = p.hostSample;
        p.play (s, 3.0, { 512 });
        Player q;
        q.ppq = 20.0;
        q.play (s, 3.0, { 512 });
        std::vector<Ev> afterJump;
        for (auto& e : p.rec.events) if (e.at >= jumpAt) afterJump.push_back (e);
        auto fresh = relative (afterJump, jumpAt);
        // the notes ended at the jump come first; compare from the first note-on
        while (! fresh.empty() && fresh[0].kind != 1) fresh.erase (fresh.begin());
        auto qOns = q.rec.events;
        while (! qOns.empty() && qOns[0].kind != 1) qOns.erase (qOns.begin());
        CHECK (fresh.size() >= 10 && std::equal (fresh.begin(), fresh.begin() + 10, qOns.begin()),
               "after a jump to 20 the music differs from starting at 20");
    }

    // Cycle (bar 1 to bar 3): Repeat gives every pass the same notes; Evolve does not.
    for (int cycle : { kCycleRepeat, kCycleEvolve })
    {
        Settings c = s;
        c.cycle = cycle;
        Player p;
        p.looping = true;
        p.loopStart = 0.0;
        p.loopEnd = 8.0;
        p.play (c, 16.0, { 441 });           // 4 passes of 4 s
        std::vector<std::vector<int>> passes (4);
        for (const auto& e : p.rec.noteOns())
        {
            const int pass = (int) (e.at / (4 * (long long) p.sr));
            if (pass < 4) passes[(size_t) pass].push_back (e.a);
        }
        const bool same = passes[0] == passes[1] && passes[1] == passes[2] && passes[2] == passes[3];
        if (cycle == kCycleRepeat) CHECK (same && passes[0].size() > 10, "Repeat: passes differ");
        else CHECK (! same, "Evolve: every pass the same");
        CHECK (p.rec.doubleOns == 0, "cycle: note on twice");
        p.play (c, 0.2, { 441 }, false);
        CHECK (p.rec.sounding() == 0, "cycle: notes left after stop");
    }
}

static std::vector<int> pitches (const Recorder& r, int channel)
{
    std::vector<int> v;
    for (const auto& e : r.noteOns()) if (e.channel == channel) v.push_back (e.a);
    return v;
}

static void testLockedLoop()
{
    // X Deja Vu locked, loop 4 steps, X clocked by t2 only and played by voice 2: the pitches repeat every 4 notes,
    // survive stop and play, and a loop saved with the project comes back in a new engine.
    Settings s;
    s.xDejaVu = kDejaVuLocked;
    s.loop = 3;                          // 4 steps
    s.xClock = kXClockT2;
    s.voiceOn[0] = s.voiceOn[2] = false;
    s.voiceOn[1] = true;
    s.channel[1] = 2;
    Player p;
    p.play (s, 4.0, { 256 });
    auto first = pitches (p.rec, 2);
    CHECK (first.size() >= 16, "only %zu notes", first.size());
    bool periodic = true;
    for (size_t i = 4; i < first.size(); ++i) periodic = periodic && first[i] == first[i - 4];
    CHECK (periodic, "locked 4-step loop does not repeat every 4 notes");
    bool varied = false;
    for (size_t i = 1; i < 4 && i < first.size(); ++i) varied = varied || first[i] != first[0];
    CHECK (varied, "locked loop plays one pitch only");

    p.play (s, 0.5, { 256 }, false);
    const size_t mark = p.rec.events.size();
    p.ppq = 0.0;
    p.play (s, 4.0, { 256 });
    Recorder again;
    for (size_t i = mark; i < p.rec.events.size(); ++i) again.events.push_back (p.rec.events[i]);
    auto second = pitches (again, 2);
    CHECK (second.size() >= 8 && std::equal (second.begin(), second.begin() + 8, first.begin()),
           "locked loop changed after stop and play");

    // Save and load into a new engine with another seed: the X loop is the saved one.
    Settings s2 = s;
    s2.seed = 777;
    Player fresh;
    fresh.engine.setCapturedLoop (false, p.engine.capturedLoop (false));
    fresh.play (s2, 4.0, { 256 });
    auto third = pitches (fresh.rec, 2);
    CHECK (third.size() >= 8 && std::equal (third.begin(), third.begin() + 8, first.begin()),
           "saved loop not restored in a new engine");
    // Without the saved loop another seed plays other notes.
    Player other;
    other.play (s2, 4.0, { 256 });
    CHECK (pitches (other.rec, 2) != first, "seed 777 plays the same loop without the saved one");
}

static void testVoicesAndDrums()
{
    Settings s;
    s.plays[0] = s.plays[2] = kPlaysDrum;
    s.channel[0] = 10;
    s.channel[2] = 10;
    s.model = 2;                        // Drums
    Player p;
    p.play (s, 8.0, { 512 });
    int kicks = 0, snares = 0, others = 0;
    for (const auto& e : p.rec.noteOns())
    {
        if (e.channel == 10 && e.a == 36) ++kicks;
        else if (e.channel == 10 && e.a == 38) ++snares;
        else ++others;
    }
    CHECK (kicks >= 4 && snares >= 4 && others == 0, "drums: %d kicks, %d snares, %d others", kicks, snares, others);

    // Switching a voice off while its note sounds ends the note at once.
    Settings g;
    g.gateLength = 1.0f;
    g.voiceOn[1] = true;
    Player q;
    q.play (g, 0.1, { 64 });
    CHECK (q.engine.soundingCount() > 0, "nothing sounding");
    Settings off = g;
    off.voiceOn[0] = off.voiceOn[1] = off.voiceOn[2] = false;
    q.block (off, 64);
    CHECK (q.engine.soundingCount() == 0 && q.rec.sounding() == 0, "voice off left %d notes on", q.rec.sounding());
    // Changing a voice's channel while its note sounds ends it on the old channel.
    Player r;
    r.play (g, 0.1, { 64 });
    Settings moved = g;
    moved.channel[0] = moved.channel[1] = moved.channel[2] = 5;
    r.block (moved, 64);
    for (int ch = 0; ch < 16; ++ch)
        if (ch != 4) for (int n = 0; n < 128; ++n) CHECK (! r.rec.on[ch][n], "channel change left note %d on ch %d", n, ch + 1);
}

static void testCc()
{
    Settings s;
    s.ccX[0] = s.ccX[1] = s.ccX[2] = true;
    s.ccChannel = 3;
    s.yRate = 11;
    s.xSteps = 0.2f;                    // smooth X
    Player p;
    p.play (s, 10.0, { 256 });
    std::map<int, int> perNumber;
    int wrongChannel = 0, forbidden = 0, orderBad = 0;
    for (size_t i = 0; i < p.rec.events.size(); ++i)
    {
        const auto& e = p.rec.events[i];
        if (e.kind != 2) continue;
        ++perNumber[e.a];
        if (e.channel != 3) ++wrongChannel;
        const int n = e.a;
        if (n == 0 || n == 6 || n == 7 || n == 10 || n == 11 || n == 32 || n == 38 || n == 64 || (n >= 98 && n <= 101) || n >= 120)
            ++forbidden;
        // a coarse part is always followed at once by its fine part, at the same sample
        if (n < 32)
            orderBad += (i + 1 < p.rec.events.size() && p.rec.events[i + 1].kind == 2 && p.rec.events[i + 1].a == n + 32
                         && p.rec.events[i + 1].at == e.at) ? 0 : 1;
    }
    CHECK (wrongChannel == 0 && forbidden == 0 && orderBad == 0, "CC: wrong channel %d, forbidden %d, order %d",
           wrongChannel, forbidden, orderBad);
    for (int n : { 52, 53, 54, 55 }) CHECK (perNumber[n] > 30, "CC %d sent %d times in 10 s", n, perNumber[n]);
    CHECK (p.rec.ccTooFast == 0, "CC faster than 6 ms");
    // switched off: nothing on 21..23
    Settings q = s;
    q.ccX[0] = q.ccX[1] = q.ccX[2] = false;
    Player p2;
    p2.play (q, 4.0, { 256 });
    int xcc = 0;
    for (const auto& e : p2.rec.events) xcc += (e.kind == 2 && e.a != 20 && e.a != 52) ? 1 : 0;
    CHECK (xcc == 0, "%d X CC while switched off", xcc);
}

static void testScales()
{
    const int thresholds[7] = { 0, 16, 32, 64, 128, 192, 255 };
    for (int i = 0; i < kFirstLearnedScale; ++i)
    {
        const auto sc = factoryScale (i);
        CHECK (sc.numDegrees >= 7 && sc.numDegrees <= 12, "scale %d has %d degrees", i, sc.numDegrees);
        CHECK (sc.weight[0] == 255, "scale %d: root weight %d", i, sc.weight[0]);
        int previous = 99;
        for (int t = 0; t < 7; ++t)
        {
            int n = 0;
            for (int d = 0; d < sc.numDegrees; ++d) n += sc.weight[d] >= thresholds[t] ? 1 : 0;
            CHECK (n <= previous && n >= 1, "scale %d: %d notes at position %d after %d", i, n, t, previous);
            previous = n;
        }
        CHECK (previous == 1, "scale %d: the last position keeps %d notes", i, previous);
        CHECK (std::strlen (scaleName (i)) > 0, "scale %d has no name", i);
    }
    // The particledots scales keep exactly their notes at the second position (weight >= 16).
    static const int notes28[28][13] = {
        { 0, 2, 4, 5, 7, 9, 11, -1 }, { 0, 2, 3, 5, 7, 9, 10, -1 }, { 0, 1, 3, 5, 7, 8, 10, -1 }, { 0, 2, 4, 6, 7, 9, 11, -1 },
        { 0, 2, 4, 5, 7, 9, 10, -1 }, { 0, 2, 3, 5, 7, 8, 10, -1 }, { 0, 1, 3, 5, 6, 8, 10, -1 }, { 0, 2, 3, 5, 7, 8, 11, -1 },
        { 0, 2, 3, 5, 7, 9, 11, -1 }, { 0, 2, 4, 5, 7, 8, 11, -1 }, { 0, 2, 3, 6, 7, 8, 11, -1 }, { 0, 1, 4, 5, 7, 8, 10, -1 },
        { 0, 1, 4, 5, 7, 8, 11, -1 }, { 0, 1, 3, 5, 7, 8, 11, -1 }, { 0, 1, 3, 5, 7, 9, 11, -1 }, { 0, 1, 4, 6, 8, 10, 11, -1 },
        { 0, 2, 4, 7, 9, -1 }, { 0, 3, 5, 7, 10, -1 }, { 0, 3, 5, 6, 7, 10, -1 }, { 0, 2, 3, 7, 8, -1 }, { 0, 1, 5, 7, 10, -1 },
        { 0, 2, 3, 7, 9, -1 }, { 0, 1, 5, 6, 10, -1 }, { 0, 2, 4, 6, 8, 10, -1 }, { 0, 2, 3, 5, 6, 8, 9, 11, -1 },
        { 0, 1, 3, 4, 6, 7, 9, 10, -1 }, { 0, 2, 4, 6, 9, 10, -1 }, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, -1 },
    };
    for (int k = 0; k < 27; ++k)                  // Chromatic (27) uses the firmware's weights instead
    {
        const auto sc = factoryScale (kNumFirmwareScales + k);
        bool in[12] = {};
        for (int j = 0; notes28[k][j] >= 0; ++j) in[notes28[k][j]] = true;
        for (int d = 0; d < 12; ++d)
            CHECK ((sc.weight[d] >= 16) == in[d], "%s: note %d %s", scaleName (kNumFirmwareScales + k), d,
                   in[d] ? "missing" : "should not be there");
    }
    for (int range = 0; range < 3; ++range)
        for (int k = 0; k <= 100; ++k)
            CHECK (std::strlen (syncRateName ((float) k / 100.0f, range)) > 0, "no name for rate %d range %d", k, range);
}

// ------------------------------------------------------------------------------------------------ your notes

// Note-ons on a channel between two times (seconds).
static std::vector<int> onsBetween (const Recorder& r, double sr, double from, double to, int channel)
{
    std::vector<int> v;
    for (const auto& e : r.noteOns())
        if (e.channel == channel && (double) e.at >= from * sr && (double) e.at < to * sr) v.push_back (e.a);
    return v;
}
static bool allAre (const std::vector<int>& v, int pitch)
{
    return ! v.empty() && std::all_of (v.begin(), v.end(), [pitch] (int x) { return x == pitch; });
}
static Settings threeVoices()
{
    Settings s;
    s.voiceOn[0] = s.voiceOn[1] = s.voiceOn[2] = true;
    s.channel[0] = 1; s.channel[1] = 2; s.channel[2] = 3;
    return s;
}

static void testNotesAsSource()
{
    Settings s = threeVoices();
    s.input = kInputNotes;
    {
        Player p;
        p.press (4.0, 67);
        p.press (8.0, 64);
        p.play (s, 12.0, { 512 });
        for (int ch = 1; ch <= 3; ++ch)
        {
            CHECK (allAre (onsBetween (p.rec, p.sr, 0.0, 4.0, ch), 60), "ch %d: before any note it is not C3", ch);
            CHECK (allAre (onsBetween (p.rec, p.sr, 4.1, 8.0, ch), 67), "ch %d: G3 not followed (or not held)", ch);
            CHECK (allAre (onsBetween (p.rec, p.sr, 8.1, 12.0, ch), 64), "ch %d: E3 not followed", ch);
        }
    }
    // Octave transposes; Bias transposes by up to Spread's reach (one octave at 12 o'clock).
    for (int variant = 0; variant < 3; ++variant)
    {
        Settings v = s;
        int expect = 67;
        if (variant == 0) { v.octave = s.octave + 1; expect = 79; }
        if (variant == 1) { v.xBias = 1.0f; expect = 79; }
        if (variant == 2) { v.xBias = 0.0f; expect = 55; }
        Player p;
        p.press (1.0, 67);
        p.play (v, 5.0, { 512 });
        CHECK (allAre (onsBetween (p.rec, p.sr, 1.5, 5.0, 1), expect), "variant %d: expected %d, got %d", variant, expect,
               onsBetween (p.rec, p.sr, 1.5, 5.0, 1).empty() ? -1 : onsBetween (p.rec, p.sr, 1.5, 5.0, 1)[0]);
    }
    // Default Steps snaps to the Scale; Steps at 12 o'clock keeps the exact note.
    {
        Player p, q;
        p.press (1.0, 66);
        p.play (s, 5.0, { 512 });
        Settings exact = s;
        exact.xSteps = 0.5f;
        q.press (1.0, 66);
        q.play (exact, 5.0, { 512 });
        CHECK (allAre (onsBetween (q.rec, q.sr, 1.5, 5.0, 1), 66), "Steps at 12 o'clock changed F# to another note");
        const auto snapped = onsBetween (p.rec, p.sr, 1.5, 5.0, 1);
        CHECK (! snapped.empty() && (snapped[0] == 65 || snapped[0] == 67), "F# in C major did not snap");
    }
    // A note struck exactly on a beat counts for that beat. Two keys struck together: the highest.
    {
        Settings all = s;
        all.tBias = 0.5f;
        Player p;
        p.press (2.0, 72);
        p.press (2.0, 65);
        p.play (all, 6.0, { 512 });
        int first = -1;
        for (const auto& e : p.rec.noteOns())
            if ((double) e.at >= 2.0 * p.sr - 2.0) { first = e.a; CHECK (e.at - 96000 < 400, "late: sample %lld", e.at); break; }
        CHECK (first == 72, "the note on the beat plays %d", first);
    }
}

// X Clock = Your Notes with X Input = Notes: the firmware's shift register.
static void testShiftRegister()
{
    Settings s = threeVoices();
    s.input = kInputNotes;
    s.xClock = kXClockExternal;
    for (int variant = 0; variant < 2; ++variant)          // also: the first note exactly at play start
    {
        Player p;
        const double first = variant == 0 ? 0.0 : 0.7;
        p.press (first, 62);
        p.press (4.0, 65);
        p.press (6.0, 69);
        p.press (8.0, 72);
        p.play (s, 11.0, { 480 });
        CHECK (allAre (onsBetween (p.rec, p.sr, first + 0.1, 4.0, 1), 62), "voice 1 does not play the first note");
        CHECK (onsBetween (p.rec, p.sr, 0.0, 4.0, 2).empty() && onsBetween (p.rec, p.sr, 0.0, 6.0, 3).empty(),
               "voices 2 and 3 played before the register had a note for them");
        CHECK (allAre (onsBetween (p.rec, p.sr, 4.1, 6.0, 2), 62), "voice 2 is not one note behind");
        CHECK (allAre (onsBetween (p.rec, p.sr, 6.1, 8.0, 1), 69) && allAre (onsBetween (p.rec, p.sr, 6.1, 8.0, 2), 65)
                   && allAre (onsBetween (p.rec, p.sr, 6.1, 8.0, 3), 62), "register after three notes is wrong");
        CHECK (allAre (onsBetween (p.rec, p.sr, 8.1, 11.0, 1), 72) && allAre (onsBetween (p.rec, p.sr, 8.1, 11.0, 2), 69)
                   && allAre (onsBetween (p.rec, p.sr, 8.1, 11.0, 3), 65), "register after four notes is wrong");
        // Voices never play a pitch you did not play.
        for (const auto& e : p.rec.noteOns())
            if ((double) e.at >= (first + 0.01) * p.sr)
            CHECK (e.a == 62 || e.a == 65 || e.a == 69 || e.a == 72, "pitch %d from nowhere", e.a);
    }
}

// X Clock = Your Notes with the module's own random source: X changes when you play, and only then.
static void testYourNotesClock()
{
    Settings s;
    s.xClock = kXClockExternal;
    s.voiceOn[0] = true;
    Player quiet;
    quiet.play (s, 8.0, { 512 });
    auto still = pitches (quiet.rec, 1);
    CHECK (still.size() > 10 && std::all_of (still.begin(), still.end(), [&] (int x) { return x == still[0]; }),
           "X changed although nothing was played");
    Player p;
    for (int k = 1; k < 16; ++k) p.press (k * 0.5 - 0.02, 40 + k % 3, 0.05);
    p.play (s, 8.0, { 512 });
    auto moving = pitches (p.rec, 1);
    std::sort (moving.begin(), moving.end());
    CHECK (std::unique (moving.begin(), moving.end()) - moving.begin() >= 4, "X hardly changes when notes clock it");
}

// The same notes at the same places give the same result whatever the buffer size.
static void testNotesRepeatable()
{
    std::mt19937 rng (21);
    for (int run = 0; run < 12; ++run)
    {
        Settings s = threeVoices();
        s.input = run % 3 == 1 ? kInputRandom : kInputNotes;
        s.xClock = run % 3 == 0 ? kXClockAll + run % 4 : kXClockExternal;
        s.xDejaVu = run % 4 == 3 ? kDejaVuOn : kDejaVuOff;
        s.clock = run % 5 == 4 ? kClockFree : kClockSync;
        s.ccX[0] = s.ccX[1] = s.ccX[2] = true;
        std::vector<std::pair<double, int>> played;
        for (double t = 0.0; t < 7.5; t += 0.03 + (double) (rng() % 100) / 200.0) played.push_back ({ t, 48 + (int) (rng() % 30) });
        std::vector<Ev> first;
        const std::vector<int> sizes[4] = { { 64 }, { 512 }, { 977, 13, 1 }, { 4096 } };
        for (int v = 0; v < 4; ++v)
        {
            Player p;
            for (const auto& n : played) p.press (n.first, n.second, 0.02);
            p.play (s, 8.0, sizes[v]);
            auto notes = p.rec.notesOnly();
            if (v == 0) first = notes;
            else CHECK (notes == first, "run %d: buffer size changes the notes (%zu / %zu)", run, notes.size(), first.size());
            p.play (s, 0.5, sizes[v], false);
            CHECK (p.rec.sounding() == 0, "run %d: notes left on", run);
        }
        CHECK (first.size() > 20, "run %d: only %zu events", run, first.size());
    }
}

static void testPassingOnNotes()
{
    const auto incoming = [] (const Recorder& r) { int n = 0; for (const auto& e : r.events) n += (e.kind != 2 && e.channel == 9) ? 1 : 0; return n; };
    for (int mode = 0; mode < 4; ++mode)
    {
        Settings s;
        if (mode & 1) s.input = kInputNotes;
        if (mode & 2) s.xClock = kXClockExternal;
        Player p;
        p.press (1.0, 30, 0.2, 9);
        p.play (s, 2.0, { 512 });
        CHECK (incoming (p.rec) == (mode == 0 ? 2 : 0), "mode %d while playing: %d of your events passed on", mode, incoming (p.rec));
        Player q;
        q.press (0.5, 30, 0.2, 9);
        q.play (s, 1.0, { 512 }, false);
        CHECK (incoming (q.rec) == 2, "mode %d stopped: %d passed on", mode, incoming (q.rec));
        // pressed while stopped, released while playing: the release must go through
        Player r;
        r.press (0.5, 30, 1.0, 9);
        r.play (s, 1.0, { 512 }, false);
        r.play (s, 1.0, { 512 });
        CHECK (incoming (r.rec) == 2 && r.rec.on[8][30] == false, "mode %d: key held into play stuck", mode);
        // pressed while playing, released after stop
        Player t;
        t.press (0.5, 30, 1.0, 9);
        t.play (s, 1.0, { 512 });
        t.play (s, 1.0, { 512 }, false);
        CHECK (incoming (t.rec) == (mode == 0 ? 2 : 0) && ! t.rec.on[8][30], "mode %d: key held past stop: %d", mode, incoming (t.rec));
    }
}

static void testLearn()
{
    for (int key : { 0, 2 })
    {
        Engine e;
        Player p;
        Settings s = threeVoices();
        s.key = key;
        s.plays[2] = kPlaysDrum;
        p.engine.startLearn (1);
        CHECK (p.engine.learningSlot() == 1, "learn did not start");
        // while playing: root five times, third twice, fifth three times
        const int root = 60 + key;
        int k = 0;
        for (int interval : { 0, 7, 0, 4, 0, 7, 0, 4, 0, 7 }) p.press (0.3 + 0.3 * k++, root + interval, 0.1, 9);
        p.play (s, 4.0, { 512 });
        CHECK (p.engine.display().learnNotes == 10, "counted %d notes", p.engine.display().learnNotes);
        CHECK (onsBetween (p.rec, p.sr, 0.0, 4.0, 1).empty() && onsBetween (p.rec, p.sr, 0.0, 4.0, 2).empty(),
               "pitched voices played during Learn");
        CHECK (! onsBetween (p.rec, p.sr, 0.0, 4.0, 3).empty(), "drum voice stopped during Learn");
        CHECK (onsBetween (p.rec, p.sr, 0.0, 4.0, 9).size() == 10, "you did not hear your notes during Learn");
        CHECK (p.engine.stopLearn(), "nothing learned");
        const auto& sc = p.engine.learnedScale (1);
        CHECK (sc.numDegrees == 3 && sc.weight[0] == 255, "learned %d degrees, root weight %d", sc.numDegrees, sc.weight[0]);
        s.scale = kFirstLearnedScale + 1;
        s.plays[2] = kPlaysPitch;
        s.xSpread = 0.9f;
        s.xSteps = 0.65f;
        p.ppq = 0.0;
        const size_t mark = p.rec.events.size();
        p.play (s, 0.2, { 512 }, false);
        p.play (s, 8.0, { 512 });
        int outside = 0, n = 0;
        for (size_t i = mark; i < p.rec.events.size(); ++i)
        {
            const auto& ev = p.rec.events[i];
            if (ev.kind != 1) continue;
            ++n;
            const int d = (ev.a - key + 120) % 12;
            if (d != 0 && d != 4 && d != 7) ++outside;
        }
        CHECK (n > 20 && outside == 0, "key %d: %d of %d notes outside the learned chord", key, outside, n);
        // Steps right up: only the note you played most. It survives a new seed.
        s.xSteps = 1.0f;
        s.seed = 321;
        const size_t mark2 = p.rec.events.size();
        p.play (s, 8.0, { 512 });
        int notRoot = 0, m = 0;
        for (size_t i = mark2; i < p.rec.events.size(); ++i)
            if (p.rec.events[i].kind == 1) { ++m; notRoot += p.rec.events[i].a % 12 != key ? 1 : 0; }
        CHECK (m > 10 && notRoot <= 1, "Steps at the top: %d of %d notes are not the most played one", notRoot, m);
    }
    // One note only: the slot stays as it was.
    Player p;
    Settings s;
    p.engine.startLearn (0);
    p.press (0.2, 60);
    p.press (0.5, 72);
    p.play (s, 1.0, { 512 }, false);
    CHECK (! p.engine.stopLearn() && p.engine.learnedScale (0).numDegrees == 0, "one note made a scale");
}

// Random settings, transport moves, bypass, resets, All Notes Off and incoming notes. At the end, after stop and
// every key released, the stand-in instrument must have nothing on.
static void testStuckNoteFuzz()
{
    std::mt19937 rng (99);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    long long blocks = 0, modeBlocks[4] = {}, learnBlocks = 0;
    for (int run = 0; run < 240; ++run)
    {
        const int forced = run % 4;      // 0 anything, 1 X Input = Notes, 2 X Clock = Your Notes, 3 both
        Player p;
        p.sr = run % 2 ? 44100.0 : 48000.0;
        Settings s;
        bool held[16][128] {};
        for (int step = 0; step < 900; ++step)
        {
            ++blocks;
            const int r = (int) (rng() % 100);
            if (r < 12)
            {
                switch (rng() % 19)
                {
                    case 0: s.model = (int) (rng() % 7); break;
                    case 1: s.rate = u (rng); break;
                    case 2: s.voiceOn[rng() % 3] = rng() % 2; break;
                    case 3: s.channel[rng() % 3] = 1 + (int) (rng() % 3); break;
                    case 4: s.plays[rng() % 3] = (int) (rng() % 2); break;
                    case 5: s.drumNote[rng() % 3] = 60 + (int) (rng() % 5); break;
                    case 6: s.xDejaVu = (int) (rng() % 3); s.tDejaVu = (int) (rng() % 3); break;
                    case 7: s.gateLength = u (rng); s.gateVary = u (rng); break;
                    case 8: s.clock = (int) (rng() % 2); break;
                    case 9: s.range = (int) (rng() % 3); break;
                    case 10: s.octave = (int) (rng() % kNumOctaves); s.key = (int) (rng() % 12); break;
                    case 11: s.scale = (int) (rng() % kNumScales); s.xSteps = u (rng); break;
                    case 12: s.seed = 1 + (int) (rng() % 50); break;
                    case 13: s.xClock = (int) (rng() % 5); break;
                    case 15: s.input = (int) (rng() % 2); break;
                    case 16: if (p.engine.learningSlot() < 0) p.engine.startLearn ((int) (rng() % 4)); else p.engine.stopLearn(); break;
                    case 17: if (p.engine.learningSlot() >= 0) p.engine.stopLearn(); else s.scale = kFirstLearnedScale + (int) (rng() % 4); break;
                    case 14: s.jitter = u (rng); s.dejaVu = u (rng); s.loop = (int) (rng() % kNumLoopLengths); break;
                    default: s.ccChannel = 1 + (int) (rng() % 16); s.ccX[rng() % 3] = rng() % 2; break;
                }
            }
            if (r == 20) p.ppq = u (rng) * 64.0;                                    // jump
            if (r == 21) { p.looping = ! p.looping; p.loopStart = 4.0; p.loopEnd = 4.0 + 0.5 + u (rng) * 6.0; }
            if (r == 22) p.engine.reset();
            if (r == 23)
            {   // All Notes Off on one channel: the instrument ends that channel's notes, held keys there are gone
                const int ch = 1 + (int) (rng() % 3);
                p.rec.base = p.hostSample; p.rec.last = 0;
                p.engine.allNotesOff (p.rec, ch);
                std::memset (p.rec.on[ch - 1], 0, sizeof (p.rec.on[0]));
                std::memset (held[ch - 1], 0, sizeof (held[0]));
            }
            if (r == 24) p.bpm = 60.0 + u (rng) * 140.0;
            const int n = 1 + (int) (rng() % 700);
            if (forced & 1) s.input = kInputNotes;
            if (forced & 2) s.xClock = kXClockExternal;
            ++modeBlocks[(s.input == kInputNotes ? 1 : 0) + (s.xClock == kXClockExternal ? 2 : 0)];
            if (p.engine.learningSlot() >= 0) ++learnBlocks;
            // incoming notes on channels 1-3, pitches 60-66 (so they meet Zwerven's)
            InNote in[4];
            int nIn = 0;
            if (rng() % 3 == 0)
            {
                const int ch = 1 + (int) (rng() % 3), pitch = 60 + (int) (rng() % 7);
                const bool on = ! held[ch - 1][pitch];
                held[ch - 1][pitch] = on;
                in[nIn++] = { (int) (rng() % (unsigned) n), on, ch, pitch, on ? 90 : 0 };
            }
            Block b;
            b.playing = r < 90 || r > 96;
            b.havePosition = true;
            b.ppq = p.ppq;
            b.bpm = p.bpm;
            b.sampleRate = p.sr;
            b.numSamples = n;
            b.looping = p.looping;
            b.loopStart = p.loopStart;
            b.loopEnd = p.loopEnd;
            p.rec.base = p.hostSample;
            p.rec.last = n - 1;
            if (r >= 97) p.engine.bypass (in, nIn, p.rec);
            else p.engine.process (s, b, in, nIn, p.rec);
            p.hostSample += n;
            if (b.playing && r < 97)
            {
                p.ppq += n * p.bpm / 60.0 / p.sr;
                if (p.looping && p.ppq >= p.loopEnd) p.ppq = p.loopStart + std::fmod (p.ppq - p.loopEnd, p.loopEnd - p.loopStart);
            }
        }
        // stop, release every key
        Block stop;
        stop.playing = false;
        stop.havePosition = true;
        stop.sampleRate = p.sr;
        stop.numSamples = 128;
        InNote releases[16 * 128];
        int nr = 0;
        for (int ch = 0; ch < 16; ++ch) for (int k = 0; k < 128; ++k) if (held[ch][k]) releases[nr++] = { 0, false, ch + 1, k, 0 };
        p.rec.base = p.hostSample;
        p.rec.last = 127;
        p.engine.process (s, stop, releases, nr, p.rec);
        CHECK (p.rec.sounding() == 0, "fuzz run %d: %d notes stuck", run, p.rec.sounding());
        CHECK (p.engine.soundingCount() == 0, "fuzz run %d: engine still has notes", run);
        CHECK (p.rec.doubleOns == 0, "fuzz run %d: %d note-ons on a sounding note", run, p.rec.doubleOns);
        CHECK (p.rec.badOffsets == 0, "fuzz run %d: %d events outside their block", run, p.rec.badOffsets);
    }
    std::printf ("  stuck-note fuzz: 240 runs, %lld blocks with random settings, transport, bypass, resets and incoming notes "
                 "(Notes in %lld, Your Notes clock %lld, both %lld, Learn %lld)\n",
                 blocks, modeBlocks[1], modeBlocks[2], modeBlocks[3], learnBlocks);
    CHECK (modeBlocks[1] > 30000 && modeBlocks[2] > 30000 && modeBlocks[3] > 30000 && learnBlocks > 3000, "a new mode was barely tested");
}

// Speed: 10 minutes at 48 kHz in 64-sample blocks, every voice and CC on, settings moving all the time.
static void testSpeed()
{
    Settings s;
    s.voiceOn[1] = true;
    s.ccX[0] = s.ccX[1] = s.ccX[2] = true;
    s.rate = 0.9f;
    s.range = 2;
    s.jitter = 0.5f;
    s.xDejaVu = kDejaVuOn;
    s.tDejaVu = kDejaVuOn;
    Player p;
    const auto t0 = std::chrono::steady_clock::now();
    const int blocks = (int) (600.0 * p.sr / 64.0);
    for (int i = 0; i < blocks; ++i)
    {
        const float w = (float) i / (float) blocks;
        s.xSpread = 0.5f + 0.5f * std::sin (w * 300.0f);
        s.xBias = 0.5f + 0.5f * std::sin (w * 170.0f);
        s.xSteps = 0.5f + 0.5f * std::sin (w * 230.0f);
        s.tBias = 0.5f + 0.5f * std::sin (w * 410.0f);
        s.dejaVu = 0.5f + 0.5f * std::sin (w * 90.0f);
        // the second half with your notes as source and clock
        s.input = i < blocks / 2 ? kInputRandom : kInputNotes;
        s.xClock = i < blocks / 2 ? kXClockAll : kXClockExternal;
        if (i >= blocks / 2 && i % 90 == 0) p.press ((double) p.hostSample / p.sr, 40 + i % 37, 0.03);
        p.block (s, 64);
        if (p.rec.events.size() > 100000) p.rec.events.clear();
    }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    const double percent = secs / 600.0 * 100.0;
    std::printf ("  speed: 10 minutes of music in %.2f s = %.3f %% of one core (limit 1 %%)\n", secs, percent);
    CHECK (percent < 1.0, "engine uses %.3f %% of one core (limit 1 %%)", percent);
}

int main()
{
    testDefaults();
    testBlockSizesAndRepeatability();
    testSampleRates();
    testStartStopJumpCycle();
    testLockedLoop();
    testVoicesAndDrums();
    testCc();
    testScales();
    testNotesAsSource();
    testShiftRegister();
    testYourNotesClock();
    testNotesRepeatable();
    testPassingOnNotes();
    testLearn();
    testStuckNoteFuzz();
    testSpeed();
    std::printf ("engine tests: %lld checks, %lld failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
