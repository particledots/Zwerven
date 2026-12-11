// See include/zwerven/Machine.h.
//
// process() follows Process() of marbles/marbles.cc (github.com/pichenettes/eurorack, Copyright 2015 Emilie Gillet,
// MIT licence; the full notice is in LICENSE and in every file under engine/fw/), changed for Zwerven by
// particledots, 2026: the knob and CV reading, LEDs, scale recording and the clock-source detection are replaced
// by MachineParams; in Sync the t clock ramp is supplied.

#include "zwerven/Machine.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace zwerven
{
using namespace zwmarbles;
using namespace zwstmlib;

namespace
{
    const Ratio kYDividerRatios[12] = {
        { 1, 64 }, { 1, 48 }, { 1, 32 }, { 1, 24 }, { 1, 16 }, { 1, 12 },
        { 1, 8 }, { 1, 6 }, { 1, 4 }, { 1, 3 }, { 1, 2 }, { 1, 1 },
    };

    Scale toFirmware (const ScaleData& s)
    {
        Scale f {};
        f.base_interval = s.baseInterval;
        f.num_degrees = s.numDegrees;
        for (int i = 0; i < kMaxDegrees; ++i)
        {
            f.degree[i].voltage = s.voltage[i];
            f.degree[i].weight = s.weight[i];
        }
        return f;
    }
}

void Machine::init (unsigned int seed)
{
    generator.Init (seed);
    stream.Init (&generator);
    t.Init (&stream, (float) kTickRate);
    xy.Init (&stream, (float) kTickRate);
    for (int i = 0; i < kNumScales; ++i)
        loadScale (i, factoryScale (i));
    std::fill (std::begin (rampBuffer), std::end (rampBuffer), 0.0f);
    std::fill (std::begin (gates), std::end (gates), false);
    std::fill (std::begin (voltages), std::end (voltages), 0.0f);
}

void Machine::loadScale (int index, const ScaleData& s)
{
    if (index < 0 || index >= kNumScales || s.numDegrees < 1) return;
    xy.LoadScale (index, toFirmware (s));
}

Ratio Machine::syncRatio (const MachineParams& p)
{
    t.set_range (TGeneratorRange (p.tRange));
    t.set_rate (p.tRate);
    return t.ExternalRatio();
}

void Machine::process (const MachineParams& p, const float* syncRamp, bool reset, const GateFlags* xClock,
                       MachineOutput& out)
{
    const size_t size = kBlockTicks;

    float deja_vu = p.dejaVu;
    // Deadband near 12 o'clock for the deja vu parameter (firmware: marbles.cc).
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
    if (p.sync && syncRamp != nullptr)
        std::copy (syncRamp, syncRamp + kBlockTicks, ramps.external);

    bool t_section_reset = reset;
    t.set_model (TGeneratorModel (p.tModel));
    t.set_range (TGeneratorRange (p.tRange));
    t.set_rate (p.tRate);
    t.set_bias (p.tBias);
    t.set_jitter (p.tJitter);
    t.set_deja_vu (p.tDejaVu == kDejaVuLocked ? 0.5f : (p.tDejaVu == kDejaVuOn ? deja_vu : 0.0f));
    t.set_length (p.length);
    t.set_pulse_width_mean (p.pwMean);
    t.set_pulse_width_std (p.pwStd);
    t.set_external_ramp_supplied (p.sync);
    GateFlags noClock[kBlockTicks] = { GATE_FLAG_LOW, GATE_FLAG_LOW, GATE_FLAG_LOW, GATE_FLAG_LOW, GATE_FLAG_LOW };
    t.Process (p.sync, &t_section_reset, noClock, ramps, gates, size);

    x.control_mode = ControlMode (p.xMode);
    x.voltage_range = VoltageRange (p.xRange % 3);
    x.register_mode = p.registerMode;
    x.register_value = p.registerValue;
    x.spread = p.xSpread;
    x.bias = p.xBias;
    x.steps = p.xSteps;
    x.deja_vu = p.xDejaVu == kDejaVuLocked ? 0.5f : (p.xDejaVu == kDejaVuOn ? deja_vu : 0.0f);
    x.length = p.length;
    x.ratio.p = 1;
    x.ratio.q = 1;

    y.control_mode = CONTROL_MODE_IDENTICAL;
    y.voltage_range = VOLTAGE_RANGE_FULL;     // the firmware's y_range is always 2 (no control for it)
    y.register_mode = false;
    y.register_value = 0.0f;
    y.spread = p.ySpread;
    y.bias = p.yBias;
    y.steps = p.ySteps;
    y.deja_vu = 0.0f;
    y.length = 1;
    y.ratio = kYDividerRatios[std::max (0, std::min (11, p.yDivider))];

    y.scale_index = x.scale_index = std::max (0, std::min (kNumScales - 1, p.scale));

    const ClockSource source = p.xClock == kXClockT1 ? CLOCK_SOURCE_INTERNAL_T1
                             : p.xClock == kXClockT2 ? CLOCK_SOURCE_INTERNAL_T2
                             : p.xClock == kXClockT3 ? CLOCK_SOURCE_INTERNAL_T3
                             : (p.xClock == kXClockExternal && xClock != nullptr) ? CLOCK_SOURCE_EXTERNAL
                             : CLOCK_SOURCE_INTERNAL_T1_T2_T3;
    bool x_section_reset = false;
    if (source != CLOCK_SOURCE_EXTERNAL)
        x_section_reset |= t_section_reset;
    xy.Process (source, x, y, &x_section_reset, source == CLOCK_SOURCE_EXTERNAL ? xClock : noClock, ramps, voltages,
                size);

    const float* v = voltages;
    const bool* g = gates;
    for (size_t i = 0; i < size; ++i)
    {
        out.voltage[i][0] = *v++;
        out.voltage[i][1] = *v++;
        out.voltage[i][2] = *v++;
        out.voltage[i][3] = *v++;
        out.gate[i][0] = *g++;
        out.gate[i][1] = ramps.master[i] < 0.5f;
        out.gate[i][2] = *g++;
    }
    for (int c = 0; c < 3; ++c)
    {
        out.picked[c] = xy.channel (c).picked_quantized_voltage();
        // How far back in the shift register this output reads (x_y_generator.cc).
        const int shift = p.xMode == 0 ? c : (p.xMode == 1 ? (c == 2 ? 1 : 0) : 0);
        out.ready[c] = ! (p.registerMode && source != CLOCK_SOURCE_INTERNAL_T1_T2_T3 && shift > 0
                          && ! xy.mutable_sequence (0)->HasHistory (shift));
    }
    out.tLoopStep = t.mutable_sequence()->step();
    out.xLoopStep = xy.mutable_sequence (0)->step();
}

void Machine::warmUpXClock()
{
    Ramps ramps;
    ramps.master = &rampBuffer[0];
    ramps.external = &rampBuffer[kBlockTicks];
    ramps.slave[0] = &rampBuffer[kBlockTicks * 2];
    ramps.slave[1] = &rampBuffer[kBlockTicks * 3];
    const GateFlags low[kBlockTicks] = { GATE_FLAG_LOW, GATE_FLAG_LOW, GATE_FLAG_LOW, GATE_FLAG_LOW, GATE_FLAG_LOW };
    for (int i = 0; i < kXWarmUpBlocks; ++i)
    {
        bool reset = i == kXWarmUpBlocks - 1;       // the firmware's X reset: the loops start at step 1
        xy.Process (CLOCK_SOURCE_EXTERNAL, x, y, &reset, low, ramps, voltages, kBlockTicks);
    }
}

void Machine::saveLoops (LoopSnapshot& ts, LoopSnapshot& xs) const
{
    auto& self = const_cast<Machine&> (*this);
    self.t.mutable_sequence()->SaveLoop (&ts.seq[0]);
    ts.valid = true;
    for (int i = 0; i < 3; ++i)
        self.xy.mutable_sequence (i)->SaveLoop (&xs.seq[i]);
    xs.valid = true;
}

void Machine::restoreLoop (bool tSection, const LoopSnapshot& s)
{
    if (! s.valid) return;
    if (tSection)
    {
        t.mutable_sequence()->RestoreLoop (s.seq[0]);
        return;
    }
    for (int i = 0; i < 3; ++i)
        xy.mutable_sequence (i)->RestoreLoop (s.seq[i]);
}
}
