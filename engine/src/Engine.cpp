// See include/zwerven/Engine.h.

#include "zwerven/Engine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace zwerven
{
namespace
{
    constexpr double kJumpTolerance = 0.02;     // quarter notes: a bigger surprise in the song position is a jump
    constexpr float kSmoothing = 0.01f;         // the firmware's knob filter (pot_lp), per block of 5 ticks
    constexpr float kMaxRamp = 0.9999f;         // the firmware's kMaxRampValue

    struct ChannelCcSink final : CcSink
    {
        Sink& out;
        int channel;
        ChannelCcSink (Sink& o, int ch) : out (o), channel (ch) {}
        void cc (int offset, int number, int value) override { out.cc (offset, channel, number, value); }
    };

    int clampInt (int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
    float clampF (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

    // The firmware's ratio table for the t clock when it follows a clock (TGenerator::input_divider_ratios).
    const int kRatioP[9] = { 1, 1, 1, 2, 1, 3, 2, 3, 4 };
    const int kRatioQ[9] = { 4, 3, 2, 3, 1, 2, 1, 1, 1 };
}

float rateSemitones (float knob) { return clampF (knob, 0.0f, 1.0f) * 120.0f - 60.0f; }
float tBiasFromKnob (float knob) { return clampF (clampF (knob, 0.0f, 1.0f) * 1.05f - 0.025f, 0.0f, 1.0f); }

float freeRateHz (float rateKnob, int range)
{
    const float base = range == 0 ? 0.5f : (range == 2 ? 8.0f : 2.0f);
    return base * std::pow (2.0f, rateSemitones (rateKnob) / 12.0f);
}

const char* syncRateName (float rateKnob, int range)
{
    // Without hysteresis: the band the knob is in (the engine's lookup adds a little hysteresis at the edges).
    const float v = clampF (1.05f * rateSemitones (rateKnob) / 96.0f + 0.5f, 0.0f, 1.0f);
    const int i = clampInt ((int) std::lround (v * 8.0f), 0, 8);
    int p = kRatioP[i], q = kRatioQ[i];
    if (range == 0) q *= 4;
    else if (range == 2) p *= 4;
    // period of t2 in quarter notes = q / p
    struct Name { int p, q; const char* name; };
    static const Name names[] = {
        { 1, 16, "4 whole notes" }, { 1, 12, "3 whole notes" }, { 1, 8, "2 whole notes" }, { 1, 6, "6 beats" },
        { 1, 4, "whole note" }, { 1, 3, "dotted half" }, { 3, 8, "whole triplet" }, { 1, 2, "half note" },
        { 2, 3, "dotted 1/4" }, { 3, 4, "half triplet" }, { 1, 1, "1/4 note" }, { 4, 3, "dotted 1/8" },
        { 3, 2, "1/4 triplet" }, { 2, 1, "1/8 note" }, { 8, 3, "dotted 1/16" }, { 3, 1, "1/8 triplet" },
        { 4, 1, "1/16 note" }, { 6, 1, "1/16 triplet" }, { 8, 1, "1/32 note" }, { 12, 1, "1/32 triplet" },
        { 16, 1, "1/64 note" },
    };
    for (const auto& n : names)
        if (n.p * q == n.q * p) return n.name;
    return "";
}

Engine::Engine()
{
    ccStream.setLane (0, kCcY, kCcY + 32);
    ccStream.setLane (1, kCcX1, kCcX1 + 32);
    ccStream.setLane (2, kCcX2, kCcX2 + 32);
    ccStream.setLane (3, kCcX3, kCcX3 + 32);
    recorder.Init();
    machine.init (1);
}

long long Engine::sampleOfTick (long long tick) const
{
    return originSample + (long long) std::llround ((double) tick * sampleRate / (double) kTickRate);
}

double Engine::ppqOfTick (long long tick) const
{
    return anchorPpq + (double) (tick - anchorTick) * anchorBpm / 60.0 / (double) kTickRate;
}

float Engine::syncRampAt (long long tick, const zwmarbles::Ratio& r) const
{
    const double q = (double) std::max (1, r.q);
    double tp = std::fmod (ppqOfTick (tick), q);
    if (tp < 0.0) tp += q;
    if (tp >= q) tp = 0.0;
    double v = tp * ((double) r.p / q) * (double) kMaxRamp;
    v -= std::floor (v);
    return (float) v;
}

bool Engine::locked (const Settings& s, bool tSection) const
{
    const int state = tSection ? s.tDejaVu : s.xDejaVu;
    if (state == kDejaVuLocked) return true;
    return state == kDejaVuOn && s.dejaVu >= 0.47f && s.dejaVu <= 0.53f;    // the notch at 12 o'clock
}

int Engine::soundingCount() const
{
    int n = 0;
    for (const auto& v : voices) n += v.active ? 1 : 0;
    return n;
}

// ------------------------------------------------------------------------------------------------ notes

void Engine::noteOn (int offset, int channel, int pitch, int velocity, Sink& out)
{
    uint8_t& c = counts[channel - 1][pitch];
    if (c > 0) out.note (offset, false, channel, pitch, 0);     // struck again: end the sounding one first
    out.note (offset, true, channel, pitch, velocity);
    if (c < 255) ++c;
}

void Engine::noteOff (int offset, int channel, int pitch, Sink& out)
{
    uint8_t& c = counts[channel - 1][pitch];
    if (c == 0) return;
    if (--c == 0) out.note (offset, false, channel, pitch, 0);
}

void Engine::forgetKeys()
{
    std::memset (held, 0, sizeof (held));
    heldTotal = 0;
    inputNote = -1;
    inputNoteAt = -1;
    clockPending = false;
}

void Engine::passIncoming (const InNote& n, Sink& out)
{
    const int ch = clampInt (n.channel, 1, 16), p = clampInt (n.pitch, 0, 127);
    if (n.on && n.velocity > 0)
    {
        if (held[p] < 255) { ++held[p]; ++heldTotal; }
        if (learnSlot >= 0)
        {
            // The firmware's recorder: gate up with this voltage, gate down. 1 V per octave, 0 V = the Key's note.
            recorder.NewNote ((float) (p - 60 - inputKey) / 12.0f);
            recorder.AcceptNote();
            if (learnNotes < 9999) ++learnNotes;
        }
        else
        {
            const long long at = hostSample + n.offset;
            inputNote = at == inputNoteAt ? std::max (inputNote, p) : p;     // struck together: the highest
            inputNoteAt = at;
            clockPending = true;
        }
        if (consumeNotes)
        {
            if (consumed[ch - 1][p] < 255) ++consumed[ch - 1][p];
            return;
        }
        noteOn (n.offset, ch, p, clampInt (n.velocity, 1, 127), out);
        return;
    }
    if (held[p] > 0) { --held[p]; --heldTotal; }
    if (consumed[ch - 1][p] > 0)
    {
        --consumed[ch - 1][p];
        return;
    }
    if (counts[ch - 1][p] == 0)
    {
        out.note (n.offset, false, ch, p, n.velocity);          // not one we counted: pass it on as it is
        return;
    }
    noteOff (n.offset, ch, p, out);
}

void Engine::endVoice (int v, int offset, Sink& out)
{
    auto& voice = voices[v];
    if (! voice.active) return;
    voice.active = false;
    noteOff (offset, voice.channel, voice.pitch, out);
}

void Engine::endAllVoices (int offset, Sink& out)
{
    for (int v = 0; v < kNumVoices; ++v) endVoice (v, offset, out);
}

void Engine::allNotesOff (Sink& out, int channel)
{
    endAllVoices (0, out);
    // The All Notes Off itself passes on to the instrument: on its channel nothing is sounding any more.
    if (channel >= 1 && channel <= 16)
    {
        std::memset (counts[channel - 1], 0, sizeof (counts[0]));
        std::memset (consumed[channel - 1], 0, sizeof (consumed[0]));
    }
    else
    {
        std::memset (counts, 0, sizeof (counts));
        std::memset (consumed, 0, sizeof (consumed));
    }
    std::memset (held, 0, sizeof (held));
    heldTotal = 0;
}

// ------------------------------------------------------------------------------------------------ Learn

void Engine::startLearn (int slot)
{
    learnSlot = clampInt (slot, 0, kNumLearnedScales - 1);
    learnNotes = 0;
    recorder.Clear();
    shown.learnSlot = learnSlot;
    shown.learnNotes = 0;
}

bool Engine::stopLearn()
{
    if (learnSlot < 0) return false;
    const int slot = learnSlot;
    cancelLearn();
    zwmarbles::Scale scale {};
    if (! recorder.ExtractScale (&scale)) return false;
    ScaleData s;
    s.baseInterval = scale.base_interval;
    s.numDegrees = clampInt (scale.num_degrees, 0, kMaxScaleDegrees);
    for (int i = 0; i < s.numDegrees; ++i)
    {
        s.voltage[i] = scale.degree[i].voltage;
        s.weight[i] = scale.degree[i].weight;
    }
    setLearnedScale (slot, s);
    return true;
}

void Engine::setLearnedScale (int slot, const ScaleData& s)
{
    if (slot < 0 || slot >= kNumLearnedScales) return;
    learned[slot] = s;
    machine.loadScale (kFirstLearnedScale + slot, s.numDegrees > 0 ? s : factoryScale (0));
}

void Engine::loadLearned()
{
    for (int i = 0; i < kNumLearnedScales; ++i)
        if (learned[i].numDegrees > 0) machine.loadScale (kFirstLearnedScale + i, learned[i]);
}

int Engine::pitchFor (const Settings& s, int voice) const
{
    if (s.plays[voice] == kPlaysDrum) return clampInt (s.drumNote[voice], 0, 127);
    const int semis = (int) std::lround ((double) mo.picked[voice] * 12.0);
    int note = 12 * (clampInt (s.octave, 0, kNumOctaves - 1) + 1) + clampInt (s.key, 0, 11) + semis;
    while (note < 0) note += 12;
    while (note > 127) note -= 12;
    return note;
}

void Engine::applyVoiceChanges (const Settings& s, Sink& out)
{
    for (int v = 0; v < kNumVoices; ++v)
    {
        if (voices[v].active && (! s.voiceOn[v] || s.plays[v] != lastPlays[v] || s.channel[v] != lastChannel[v]))
            endVoice (v, 0, out);
        lastVoiceOn[v] = s.voiceOn[v];
        lastPlays[v] = s.plays[v];
        lastChannel[v] = s.channel[v];
    }
    const bool on[4] = { s.ccY, s.ccX[0], s.ccX[1], s.ccX[2] };
    for (int l = 0; l < 4; ++l)
    {
        if (on[l] && ! lastCcOn[l]) ccStream.resetLane (l);
        lastCcOn[l] = on[l];
    }
    if (s.ccChannel != lastCcChannel)
    {
        ccStream.reset();
        lastCcChannel = s.ccChannel;
    }
}

// ------------------------------------------------------------------------------------------------ the machine

void Engine::fillParams (const Settings& s, bool snap)
{
    const float target[12] = { s.rate, s.tBias, s.jitter, s.gateLength, s.gateVary, s.dejaVu,
                               s.xSpread, s.xBias, s.xSteps, s.ySpread, s.yBias, s.ySteps };
    for (int i = 0; i < 12; ++i)
    {
        const float t = clampF (target[i], 0.0f, 1.0f);
        if (snap || ! smoothedValid) smooth[i] = t;
        else smooth[i] += kSmoothing * (t - smooth[i]);
    }
    smoothedValid = true;

    params.sync = s.clock == kClockSync;
    params.tModel = clampInt (s.model, 0, 6);
    params.tRange = clampInt (s.range, 0, 2);
    params.tRate = rateSemitones (smooth[0]);
    params.tBias = tBiasFromKnob (smooth[1]);
    params.tJitter = smooth[2];
    params.pwMean = smooth[3];
    params.pwStd = smooth[4];
    params.dejaVu = smooth[5];
    params.tDejaVu = clampInt (s.tDejaVu, 0, 2);
    params.xDejaVu = clampInt (s.xDejaVu, 0, 2);
    params.length = kLoopLengths[clampInt (s.loop, 0, kNumLoopLengths - 1)];
    params.xSpread = smooth[6];
    params.xBias = smooth[7];
    params.xSteps = smooth[8];
    params.xMode = clampInt (s.xMode, 0, 2);
    params.xRange = clampInt (s.xRange, 0, 2);
    params.scale = clampInt (s.scale, 0, kNumScales - 1);
    params.xClock = clampInt (s.xClock, 0, kXClockExternal);
    params.registerMode = s.input == kInputNotes;
    // The voltage on the SPREAD CV input: your note at 1 V per octave from the Key's note at C3; 0 V before any note.
    const float volts = inputNote < 0 ? 0.0f : (float) (inputNote - 60 - clampInt (s.key, 0, 11)) / 12.0f;
    params.registerValue = clampF (volts * 0.1f + 0.5f, 0.0f, 1.0f);
    params.ySpread = smooth[9];
    params.yBias = smooth[10];
    params.ySteps = smooth[11];
    params.yDivider = clampInt (s.yRate, 0, kNumYRates - 1);
}

void Engine::runMachineBlock (const Settings& s)
{
    fillParams (s, false);
    float ramp[kBlockTicks];
    if (params.sync)
    {
        const auto r = machine.syncRatio (params);
        for (int i = 0; i < kBlockTicks; ++i) ramp[i] = syncRampAt (tickNext + i, r);
    }
    zwstmlib::GateFlags xFlags[kBlockTicks];
    xClockBlock (xFlags);
    machine.process (params, params.sync ? ramp : nullptr, false, xFlags, mo);

    LoopSnapshot t, x;
    if (locked (s, true) || locked (s, false))
    {
        machine.saveLoops (t, x);
        if (locked (s, true)) capturedT = t;
        if (locked (s, false)) capturedX = x;
    }
}

// The X clock input for one block: high while a key is down; a new key makes a new rising edge.
void Engine::xClockBlock (zwstmlib::GateFlags* flags)
{
    for (int i = 0; i < kBlockTicks; ++i)
    {
        bool high = heldTotal > 0;
        if (clockPending)
        {
            if (clockHigh) high = i != 0;       // already up: down for one tick, then up again
            else if (i == 0) high = true;       // up, even if the key is already released
        }
        clockFlags = zwstmlib::ExtractGateFlags (clockFlags, high);
        flags[i] = clockFlags;
    }
    // A pulse that was only just raised stays up long enough to be seen as one.
    clockHigh = (flags[kBlockTicks - 1] & zwstmlib::GATE_FLAG_HIGH) != 0;
    clockPending = false;
}

// Starting the machine: one hidden block in which the t clock ramp stands at its end (0.9999), with the firmware's
// reset. This is what the module sees when its clock restarts: the next ramp starting at 0 moves the master clock
// past its tick at once, so t2 (and the first t1 / t3 decision) comes at the start of play, not one period later.
void Engine::primeMachine (const Settings& s)
{
    fillParams (s, true);
    MachineParams pre = params;
    pre.sync = true;
    const float end[kBlockTicks] = { kMaxRamp, kMaxRamp, kMaxRamp, kMaxRamp, kMaxRamp };
    const zwstmlib::GateFlags low[kBlockTicks] = { zwstmlib::GATE_FLAG_LOW, zwstmlib::GATE_FLAG_LOW,
                                                   zwstmlib::GATE_FLAG_LOW, zwstmlib::GATE_FLAG_LOW, zwstmlib::GATE_FLAG_LOW };
    machine.process (pre, end, true, low, mo);
    if (params.xClock == kXClockExternal) machine.warmUpXClock();
    moUsed = kBlockTicks;
    std::memset (delayRing, 0, sizeof (delayRing));
}

void Engine::restart (const Settings& s, long long atSample, double atPpq, double bpm, Sink& out)
{
    endAllVoices ((int) std::max (0LL, atSample - hostSample), out);
    machine.init ((unsigned int) clampInt (s.seed, 1, 9999));
    loadLearned();
    appliedSeed = s.seed;
    // The input starts from nothing (so a bounce repeats), unless you are holding the key.
    if (inputNote >= 0 && held[inputNote] == 0) { inputNote = -1; inputNoteAt = -1; }
    clockPending = false;
    clockHigh = heldTotal > 0;
    clockFlags = clockHigh ? zwstmlib::GATE_FLAG_HIGH : zwstmlib::GATE_FLAG_LOW;
    if (locked (s, true)) machine.restoreLoop (true, capturedT);
    if (locked (s, false)) machine.restoreLoop (false, capturedX);

    originSample = atSample;
    tickNext = 0;
    startTick = 0;
    anchorTick = 0;
    anchorPpq = atPpq;
    anchorBpm = bpm;
    started = s.clock == kClockFree;        // Sync waits for the first tick of its own rate
    moUsed = kBlockTicks;
    lastRamp = -1.0f;
    smoothedValid = false;
    std::memset (delayRing, 0, sizeof (delayRing));
    if (started) primeMachine (s);
    std::memset (prevGate, 0, sizeof (prevGate));
    std::memset (shown.history, 0, sizeof (shown.history));
    pendingColumn = 0;
    for (int v = 0; v < kNumVoices; ++v) shown.note[v] = -1;
    ccStream.reset();
}

void Engine::handleTick (const Settings& s, int i, int offset, Sink& out)
{
    bool g[kNumVoices];
    const unsigned int delay = (unsigned int) (kGateDelayTicks + (useNotes ? kNotesDelayTicks : 0));
    for (int c = 0; c < kNumVoices; ++c)
    {
        g[c] = delayRing[(delayPos - delay) % kDelayRing][c];
        delayRing[delayPos % kDelayRing][c] = mo.gate[i][c];
    }
    ++delayPos;

    // Gates that fall end their notes first, then rising gates start notes (at the same sample).
    for (int c = 0; c < kNumVoices; ++c)
        if (! g[c] && prevGate[c]) endVoice (c, offset, out);

    if (g[1] && ! prevGate[1])
    {
        std::memmove (shown.history, shown.history + 1, kHistory - 1);
        shown.history[kHistory - 1] = pendingColumn;
        pendingColumn = 0;
    }
    for (int c = 0; c < kNumVoices; ++c)
    {
        if (! g[c] || prevGate[c]) continue;
        pendingColumn |= (uint8_t) (1 << c);
        if (! s.voiceOn[c]) continue;
        if (s.plays[c] == kPlaysPitch && (learnMute || ! mo.ready[c])) continue;
        const int pitch = pitchFor (s, c);
        const int channel = clampInt (s.channel[c], 1, 16);
        if (voices[c].active) endVoice (c, offset, out);
        noteOn (offset, channel, pitch, clampInt (s.velocity, 1, 127), out);
        voices[c].active = true;
        voices[c].channel = channel;
        voices[c].pitch = pitch;
        shown.note[c] = pitch;
    }
    for (int c = 0; c < kNumVoices; ++c) prevGate[c] = g[c];

    if (i == kBlockTicks - 1)
    {
        ChannelCcSink ccOut (out, clampInt (s.ccChannel, 1, 16));
        const double dt = (double) kBlockTicks / (double) kTickRate;
        const float* v = mo.voltage[kBlockTicks - 1];
        if (s.ccY) ccStream.update (0, v[3] / 5.0, dt, offset, ccOut);
        for (int c = 0; c < 3; ++c)
        {
            if (! s.ccX[c]) continue;
            double x = v[c] / 5.0;                                  // -5..+5 V
            if (params.registerMode) {}                             // your notes: the whole -5..+5 V
            else if (params.xRange == 0) x = v[c] - 1.0;            // 0..2 V
            else if (params.xRange == 1) x = v[c] / 2.5 - 1.0;      // 0..5 V
            ccStream.update (1 + c, x, dt, offset, ccOut);
        }
        shown.yLevel = clampF (v[3] / 5.0f, -1.0f, 1.0f);
        shown.tLoopStep = mo.tLoopStep;
        shown.xLoopStep = mo.xLoopStep;
    }
}

void Engine::consumeUntil (const Settings& s, long long limitSample, Sink& out)
{
    for (int guard = 0; guard < 4000000; ++guard)
    {
        const long long at = sampleOfTick (tickNext);
        if (at >= limitSample) return;
        const int offset = (int) std::max (0LL, at - hostSample);
        while (inIndex < inCount && inNotes[inIndex].offset <= offset) passIncoming (inNotes[inIndex++], out);

        if (! started)
        {
            fillParams (s, true);
            const auto r = machine.syncRatio (params);
            const float ramp = syncRampAt (tickNext, r);
            const bool startHere = (lastRamp < 0.0f && ramp < 0.002f) || ramp < lastRamp;
            lastRamp = ramp;
            if (! startHere)
            {
                ++tickNext;
                continue;
            }
            started = true;
            startTick = tickNext;
            primeMachine (s);
        }
        if (moUsed >= kBlockTicks)
        {
            runMachineBlock (s);
            moUsed = 0;
        }
        handleTick (s, moUsed, offset, out);
        ++moUsed;
        ++tickNext;
    }
}

void Engine::bypass (const InNote* in, int n, Sink& out)
{
    endAllVoices (0, out);
    wasRunning = false;
    started = false;
    overshoot = -1.0;
    consumeNotes = false;
    for (int i = 0; i < n; ++i) passIncoming (in[i], out);
    shown.running = false;
    shown.learnNotes = learnNotes;
}

void Engine::process (const Settings& s, const Block& b, const InNote* in, int n, Sink& out)
{
    if (b.numSamples <= 0) return;                  // nowhere to put a note: wait for a real block
    inNotes = in;
    inCount = in != nullptr ? n : 0;
    inIndex = 0;
    if (b.sampleRate > 1000.0 && b.sampleRate < 1.0e6 && b.sampleRate != sampleRate)
    {
        sampleRate = b.sampleRate;
        fresh = true;
    }
    if (allOffPending)
    {
        endAllVoices (0, out);
        allOffPending = false;
    }
    applyVoiceChanges (s, out);
    inputKey = clampInt (s.key, 0, 11);
    useNotes = s.input == kInputNotes || s.xClock == kXClockExternal;
    if (learnSlot >= 0 && ! learnMute)
        for (int v = 0; v < kNumVoices; ++v)
            if (s.plays[v] == kPlaysPitch) endVoice (v, 0, out);
    learnMute = learnSlot >= 0;

    const bool run = b.playing && b.havePosition && std::isfinite (b.ppq) && std::fabs (b.ppq) < 1.0e9;
    const long long blockEnd = hostSample + b.numSamples;
    consumeNotes = run && useNotes && learnSlot < 0;
    if (! run)
    {
        endAllVoices (0, out);
        wasRunning = false;
        started = false;
        overshoot = -1.0;
        while (inIndex < inCount) passIncoming (inNotes[inIndex++], out);
        shown.running = false;
        shown.learnNotes = learnNotes;
        shown.tLoopStep = shown.xLoopStep = -1;
        for (bool& l : shown.lamp) l = false;
        hostSample = blockEnd;
        return;
    }

    const double bpm = std::isfinite (b.bpm) && b.bpm > 0.0 ? std::min (b.bpm, 1000.0) : 120.0;
    const double qps = bpm / 60.0 / sampleRate;
    const double p0 = b.ppq, p1 = p0 + b.numSamples * qps;
    const bool loop = b.looping && std::isfinite (b.loopStart) && std::isfinite (b.loopEnd)
                      && b.loopEnd > b.loopStart + kJumpTolerance;

    if (! wasRunning || fresh)
    {
        restart (s, hostSample, p0, bpm, out);
    }
    else if (std::fabs (p0 - expected) > kJumpTolerance + std::fabs (qps - previousQps) * previousSamples)
    {
        if (loop && overshoot >= 0.0 && p0 >= b.loopStart - kJumpTolerance && p0 <= b.loopStart + overshoot + kJumpTolerance)
        {
            // The last block already played past the cycle end into the start: carry on.
        }
        else if (loop && std::fabs (p0 - b.loopStart) <= kJumpTolerance && expected >= b.loopEnd - kJumpTolerance)
        {
            // The cycle came round between two blocks.
            endAllVoices (0, out);
            if (s.cycle == kCycleRepeat) restart (s, hostSample, p0, bpm, out);
            else
            {
                anchorPpq = p0 + (double) (sampleOfTick (tickNext) - hostSample) * qps;
                anchorTick = tickNext;
                anchorBpm = bpm;
            }
        }
        else
        {
            restart (s, hostSample, p0, bpm, out);              // a jump
        }
    }
    wasRunning = true;
    fresh = false;
    previousQps = qps;
    previousSamples = b.numSamples;

    if (bpm != anchorBpm)                                        // tempo change: re-anchor at the next tick
    {
        anchorPpq = p0 + (double) (sampleOfTick (tickNext) - hostSample) * qps;
        anchorTick = tickNext;
        anchorBpm = bpm;
    }
    if (started && s.seed != appliedSeed)
    {
        machine.reseed ((unsigned int) clampInt (s.seed, 1, 9999));
        appliedSeed = s.seed;
    }

    double gFrom = p0, gTo = p1;
    long long segStart = hostSample;
    bool wrapped = false;
    // A block that runs over the cycle end continues from the cycle start (several times for a tiny cycle).
    for (int turns = 0; loop && turns < 64 && gFrom < b.loopEnd - 1.0e-9 && gTo > b.loopEnd + 1.0e-9; ++turns)
    {
        const double over = gTo - b.loopEnd;
        long long wrapSample = segStart + (long long) std::llround ((b.loopEnd - gFrom) / qps);
        wrapSample = std::max (segStart, std::min (blockEnd - 1, wrapSample));
        consumeUntil (s, wrapSample, out);
        const int at = (int) (wrapSample - hostSample);
        while (inIndex < inCount && inNotes[inIndex].offset < at) passIncoming (inNotes[inIndex++], out);
        endAllVoices (at, out);
        if (s.cycle == kCycleRepeat) restart (s, wrapSample, b.loopStart, bpm, out);
        else
        {
            anchorPpq = b.loopStart + (double) (sampleOfTick (tickNext) - wrapSample) * qps;
            anchorTick = tickNext;
            anchorBpm = bpm;
        }
        gFrom = b.loopStart;
        gTo = b.loopStart + over;
        segStart = wrapSample;
        wrapped = true;
    }
    consumeUntil (s, blockEnd, out);
    while (inIndex < inCount) passIncoming (inNotes[inIndex++], out);
    expected = gTo;
    overshoot = wrapped ? gTo - b.loopStart : -1.0;
    hostSample = blockEnd;

    shown.running = started;
    shown.learnNotes = learnNotes;
    for (int c = 0; c < kNumVoices; ++c) shown.lamp[c] = prevGate[c];
    if (! started) shown.tLoopStep = shown.xLoopStep = -1;
}
}
