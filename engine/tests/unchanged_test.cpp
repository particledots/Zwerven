// Old sounds are unchanged: the 0.1.0 engine as shipped (frozen-0.1.0/, renamed) and this engine get the same
// settings, transport and incoming MIDI, and must send exactly the same notes and CC at the same samples. Settings
// are every value 0.1.0 could use: X Input = Random, X Clock = t1-t2-t3 or All from t1 / t2 / t3, all 38 scales.

#include "zwerven/Engine.h"
#include "zw010e/Engine.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <tuple>
#include <vector>

using Ev = std::tuple<long long, int, int, int, int>;

template <class Base>
struct Collect final : Base
{
    std::vector<Ev> events;
    long long at = 0;
    void note (int offset, bool on, int ch, int pitch, int velocity) override { events.push_back ({ at + offset, on ? 1 : 0, ch, pitch, velocity }); }
    void cc (int offset, int ch, int number, int value) override { events.push_back ({ at + offset, 2, ch, number, value }); }
};

template <class To, class From>
static void copySettings (To& t, const From& s)
{
    t.clock = s.clock; t.rate = s.rate; t.range = s.range; t.model = s.model; t.tBias = s.tBias; t.jitter = s.jitter;
    t.gateLength = s.gateLength; t.gateVary = s.gateVary; t.dejaVu = s.dejaVu; t.loop = s.loop; t.tDejaVu = s.tDejaVu;
    t.xDejaVu = s.xDejaVu; t.xSpread = s.xSpread; t.xBias = s.xBias; t.xSteps = s.xSteps; t.xMode = s.xMode;
    t.xRange = s.xRange; t.xClock = s.xClock; t.scale = s.scale; t.key = s.key; t.octave = s.octave; t.input = s.input;
    t.yRate = s.yRate; t.ySpread = s.ySpread; t.yBias = s.yBias; t.ySteps = s.ySteps;
    for (int v = 0; v < 3; ++v)
    {
        t.voiceOn[v] = s.voiceOn[v]; t.plays[v] = s.plays[v]; t.drumNote[v] = s.drumNote[v]; t.channel[v] = s.channel[v];
        t.ccX[v] = s.ccX[v];
    }
    t.velocity = s.velocity; t.ccChannel = s.ccChannel; t.ccY = s.ccY; t.seed = s.seed; t.cycle = s.cycle;
}

int main()
{
    std::mt19937 rng (1010);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    long long events = 0, differences = 0;
    const int runs = 120;
    for (int run = 0; run < runs; ++run)
    {
        zwerven::Engine now;
        zw010engine::Engine old;
        Collect<zwerven::Sink> a;
        Collect<zw010engine::Sink> b;
        zwerven::Settings s;
        s.scale = run % 38;
        s.model = run % 7;
        s.xClock = run % 4;
        s.voiceOn[1] = run % 2 != 0;
        const double sr = run % 3 == 0 ? 44100.0 : 48000.0;
        double ppq = (double) (rng() % 32), bpm = 120.0, loopStart = 4.0, loopEnd = 8.0;
        bool looping = false, playing = true, held[16][128] {};
        long long host = 0;
        for (int step = 0; step < 1500; ++step)
        {
            if (rng() % 8 == 0)
                switch (rng() % 18)
                {
                    case 0: s.model = (int) (rng() % 7); break;
                    case 1: s.rate = u (rng); break;
                    case 2: s.voiceOn[rng() % 3] = rng() % 2; break;
                    case 3: s.channel[rng() % 3] = 1 + (int) (rng() % 3); break;
                    case 4: s.plays[rng() % 3] = (int) (rng() % 2); break;
                    case 5: s.tBias = u (rng); s.jitter = u (rng); break;
                    case 6: s.xDejaVu = (int) (rng() % 3); s.tDejaVu = (int) (rng() % 3); break;
                    case 7: s.gateLength = u (rng); s.gateVary = u (rng); break;
                    case 8: s.clock = (int) (rng() % 2); break;
                    case 9: s.range = (int) (rng() % 3); break;
                    case 10: s.octave = (int) (rng() % 8); s.key = (int) (rng() % 12); break;
                    case 11: s.scale = (int) (rng() % 38); s.xSteps = u (rng); break;
                    case 12: s.seed = 1 + (int) (rng() % 9999); break;
                    case 13: s.xClock = (int) (rng() % 4); break;
                    case 14: s.dejaVu = u (rng); s.loop = (int) (rng() % 12); break;
                    case 15: s.xSpread = u (rng); s.xBias = u (rng); s.xMode = (int) (rng() % 3); s.xRange = (int) (rng() % 3); break;
                    case 16: s.ySpread = u (rng); s.yBias = u (rng); s.ySteps = u (rng); s.yRate = (int) (rng() % 12); break;
                    default: s.ccX[rng() % 3] = rng() % 2; s.ccY = rng() % 4 != 0; break;
                }
            const unsigned r = rng() % 200;
            if (r == 0) playing = ! playing;
            if (r == 1) ppq = (double) (rng() % 64);
            if (r == 2) { looping = ! looping; loopEnd = loopStart + 0.5 + u (rng) * 6.0; }
            if (r == 3) { now.reset(); old.reset(); }
            if (r == 4) bpm = 60.0 + u (rng) * 140.0;
            const int n = 1 + (int) (rng() % 1024);
            a.at = b.at = host;
            if (r == 5)
            {
                const int ch = 1 + (int) (rng() % 3);
                now.allNotesOff (a, ch);
                old.allNotesOff (b, ch);
                std::memset (held[ch - 1], 0, sizeof (held[0]));
            }
            zwerven::InNote in[2];
            zw010engine::InNote inOld[2];
            int nIn = 0;
            if (rng() % 3 == 0)
            {
                const int ch = 1 + (int) (rng() % 3), pitch = 58 + (int) (rng() % 12), at = (int) (rng() % (unsigned) n);
                const bool on = ! held[ch - 1][pitch];
                held[ch - 1][pitch] = on;
                in[0] = { at, on, ch, pitch, on ? 80 : 0 };
                inOld[0] = { at, on, ch, pitch, on ? 80 : 0 };
                nIn = 1;
            }
            if (r == 6 || r == 7)
            {
                now.bypass (in, nIn, a);
                old.bypass (inOld, nIn, b);
            }
            else
            {
                zwerven::Block k;
                k.playing = playing; k.havePosition = true; k.looping = looping; k.ppq = ppq; k.bpm = bpm;
                k.sampleRate = sr; k.loopStart = loopStart; k.loopEnd = loopEnd; k.numSamples = n;
                zw010engine::Block ko;
                ko.playing = playing; ko.havePosition = true; ko.looping = looping; ko.ppq = ppq; ko.bpm = bpm;
                ko.sampleRate = sr; ko.loopStart = loopStart; ko.loopEnd = loopEnd; ko.numSamples = n;
                zw010engine::Settings so;
                copySettings (so, s);
                now.process (s, k, in, nIn, a);
                old.process (so, ko, inOld, nIn, b);
                if (playing)
                {
                    ppq += n * bpm / 60.0 / sr;
                    if (looping && ppq >= loopEnd) ppq = loopStart + std::fmod (ppq - loopEnd, loopEnd - loopStart);
                }
            }
            host += n;
            if (a.events != b.events)
            {
                ++differences;
                std::printf ("FAIL: run %d differs at step %d (sample %lld)\n", run, step, host);
                break;
            }
            events += (long long) a.events.size();
            a.events.clear();
            b.events.clear();
        }
    }
    if (events < 50000) { std::printf ("FAIL: only %lld events compared\n", events); ++differences; }
    std::printf ("unchanged since 0.1.0: %d runs, %lld MIDI events compared, %lld differences\n", runs, events, differences);
    return differences == 0 ? 0 : 1;
}
