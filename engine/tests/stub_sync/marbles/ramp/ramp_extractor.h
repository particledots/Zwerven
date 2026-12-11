// Test stand-in for the firmware's clock follower (marbles/ramp/ramp_extractor.h), used only by
// zwerven_firmware_sync_test. Instead of extracting a ramp from clock pulses it copies the song-position ramp that
// the test hands it (marbles::g_stubRamp), so the unchanged t generator can be compared with Zwerven's Sync mode.
// The include guard is the real file's, so this file replaces it.

#ifndef MARBLES_RAMP_RAMP_EXTRACTOR_H_
#define MARBLES_RAMP_RAMP_EXTRACTOR_H_

#include "stmlib/stmlib.h"
#include "stmlib/utils/gate_flags.h"

#include "marbles/ramp/ramp_divider.h"

namespace marbles {

extern const float* g_stubRamp;

class RampExtractor {
 public:
  void Init(float) { }
  void Reset() { }
  void Process(Ratio, bool, bool*, const stmlib::GateFlags*, float* ramp, size_t size) {
    for (size_t i = 0; i < size; ++i) ramp[i] = g_stubRamp ? g_stubRamp[i] : 0.0f;
  }
  void Process(Ratio r, bool a, const stmlib::GateFlags* g, float* ramp, size_t size) {
    bool reset = false;
    Process(r, a, &reset, g, ramp, size);
  }
};

}  // namespace marbles

#endif  // MARBLES_RAMP_RAMP_EXTRACTOR_H_
