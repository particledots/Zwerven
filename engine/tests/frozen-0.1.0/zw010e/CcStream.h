// Turns slowly moving values into a smooth, thin stream of 14-bit MIDI CC pairs (copied from Tetrad 0.3.0, which
// copied Strange Drift 0.1.1 and Ogdoad).
//
// Rules, per lane:
//   - send only when the 14-bit value has changed;
//   - at most once every kMinIntervalSeconds (6 ms);
//   - and only once it has moved at least kMinStep (32 of 16,384, 0.2 %), or kQuietSeconds (100 ms) have passed;
//   - the coarse part (MSB) is sent only when it changed, always immediately before the fine part (LSB), at the same
//     sample; the fine part is always sent, so a receiver acts when the fine part arrives.
#pragma once

#include <array>
#include <cstddef>

namespace zw010engine
{
    struct CcSink
    {
        virtual ~CcSink() = default;
        virtual void cc (int sampleOffset, int ccNumber, int value) = 0;
    };

    inline constexpr int kMaxCcLanes = 8;
    inline constexpr double kMinIntervalSeconds = 0.006;
    inline constexpr double kQuietSeconds = 0.100;
    inline constexpr int kMinStep = 32;

    // -1..+1 to 0..16383
    inline int toFourteenBit (double v)
    {
        double x = (v + 1.0) * 0.5 * 16383.0 + 0.5;
        if (! (x >= 0.0)) x = 0.0;
        if (x > 16383.0) x = 16383.0;
        return (int) x;
    }

    class CcStream
    {
    public:
        void setLane (int lane, int msbNumber, int lsbNumber);
        void reset();                   // forget what was sent: the next update sends everything
        void resetLane (int lane);      // forget what one lane sent (an output switched back on)
        // Called once per engine block. dtSeconds = time since the previous call for this lane.
        void update (int lane, double value, double dtSeconds, int offset, CcSink& sink);
        int lastSent (int lane) const { return lanes[(std::size_t) lane].last; }

    private:
        struct Lane { int msbCc = -1, lsbCc = -1, last = -1, lastMsb = -1; double sinceSend = 1.0e9; };
        std::array<Lane, kMaxCcLanes> lanes {};
    };
}
