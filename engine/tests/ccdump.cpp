// Writes the engine's real MIDI stream as text, for the mapper test (engine/tests/mapper_test.js).
// Usage: zwerven_ccdump <seconds> <cc channel>
// Lines: "<sample> cc <channel> <number> <value>" or "<sample> note <channel> <pitch> <velocity or 0>", then
// "final <lane> <14-bit value>" for the four lanes (Y, X1, X2, X3).

#include "zwerven/Engine.h"

#include <cstdio>
#include <cstdlib>

using namespace zwerven;

struct PrintSink : Sink
{
    long long base = 0;
    void note (int offset, bool on, int ch, int pitch, int vel) override
    {
        std::printf ("%lld note %d %d %d\n", base + offset, ch, pitch, on ? vel : 0);
    }
    void cc (int offset, int ch, int number, int value) override
    {
        std::printf ("%lld cc %d %d %d\n", base + offset, ch, number, value);
    }
};

int main (int argc, char** argv)
{
    const double seconds = argc > 1 ? std::atof (argv[1]) : 30.0;
    Settings s;
    s.ccChannel = argc > 2 ? std::atoi (argv[2]) : 6;
    s.ccX[0] = s.ccX[1] = s.ccX[2] = true;
    s.voiceOn[1] = true;
    s.xSteps = 0.3f;            // smooth X
    s.yRate = 11;               // fast Y
    Engine e;
    PrintSink sink;
    const long long total = (long long) (seconds * 48000.0);
    for (long long pos = 0; pos < total; pos += 512)
    {
        Block b;
        b.playing = b.havePosition = true;
        b.sampleRate = 48000.0;
        b.bpm = 120.0;
        b.numSamples = 512;
        b.ppq = (double) pos / 24000.0;
        sink.base = pos;
        e.process (s, b, nullptr, 0, sink);
    }
    return 0;
}
