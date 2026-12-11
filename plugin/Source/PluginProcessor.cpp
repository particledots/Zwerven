#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Parameters.h"

#include <cmath>
#include <cstring>

bool ZwervenDisplay::read (zwerven::Display& o) const
{
    const uint32_t a = seq.load (std::memory_order_acquire);
    if (a & 1u) return false;
    o = d;
    std::atomic_thread_fence (std::memory_order_acquire);
    return seq.load (std::memory_order_acquire) == a;
}

void ZwervenDisplay::write (const zwerven::Display& in)
{
    seq.fetch_add (1, std::memory_order_acq_rel);
    std::atomic_thread_fence (std::memory_order_release);
    d = in;
    std::atomic_thread_fence (std::memory_order_release);
    seq.fetch_add (1, std::memory_order_acq_rel);
}

ZwervenAudioProcessor::ZwervenAudioProcessor()
    : AudioProcessor (BusesProperties()),   // a MIDI effect: no audio buses
      apvts (*this, nullptr, "Zwerven", ZwParams::createLayout())
{
}

bool ZwervenAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet().isDisabled() && layouts.getMainInputChannelSet().isDisabled();
}

// Logic may call these when it stops, resets or rebuilds the plugin. A MIDI effect cannot send MIDI from here, so
// the next block starts by switching off every note the plugin has sent.
void ZwervenAudioProcessor::prepareToPlay (double rate, int)
{
    sampleRate = rate;
    pendingReset = true;
    out.ensureSize (8192);
}
void ZwervenAudioProcessor::releaseResources() { pendingReset = true; }
void ZwervenAudioProcessor::reset()            { pendingReset = true; }

void ZwervenAudioProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)          { process (m, b.getNumSamples(), false); }
void ZwervenAudioProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m)         { process (m, b.getNumSamples(), false); }
void ZwervenAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)  { process (m, b.getNumSamples(), true); }
void ZwervenAudioProcessor::processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) { process (m, b.getNumSamples(), true); }

namespace
{
    struct BufferSink final : zwerven::Sink
    {
        juce::MidiBuffer& buffer;
        int last;
        BufferSink (juce::MidiBuffer& b, int lastSample) : buffer (b), last (lastSample) {}
        void note (int offset, bool on, int channel, int pitch, int velocity) override
        {
            buffer.addEvent (on ? juce::MidiMessage::noteOn (channel, pitch, (juce::uint8) velocity)
                                : juce::MidiMessage::noteOff (channel, pitch, (juce::uint8) juce::jlimit (0, 127, velocity)),
                             juce::jlimit (0, last, offset));
        }
        void cc (int offset, int channel, int number, int value) override
        {
            buffer.addEvent (juce::MidiMessage::controllerEvent (channel, number, value), juce::jlimit (0, last, offset));
        }
    };
}

// The whole MIDI path. Incoming notes go through the engine's note counter (so a note of yours and one of Zwerven's
// on the same channel and pitch never leave a note hanging); every other incoming event passes on unchanged, at its
// own position. All Notes Off / All Sound Off end every note Zwerven has sent, and pass on.
void ZwervenAudioProcessor::process (juce::MidiBuffer& midi, int numSamples, bool bypassed)
{
    out.clear();
    const int last = juce::jmax (0, numSamples - 1);
    BufferSink sink (out, last);

    if (pendingReset.exchange (false))
        engine.reset();

    {   // a loaded project's locked loops
        const juce::SpinLock::ScopedTryLockType lock (loopLock);
        if (lock.isLocked() && incomingPending)
        {
            engine.setCapturedLoop (true, incomingLoop[0]);
            engine.setCapturedLoop (false, incomingLoop[1]);
            incomingPending = false;
        }
        if (lock.isLocked() && incomingLearnedPending)
        {
            engine.cancelLearn();
            for (int i = 0; i < zwerven::kNumLearnedScales; ++i)
                engine.setLearnedScale (i, incomingLearned[i]);
            incomingLearnedPending = false;
        }
    }

    {   // Learn on / off, as the button asks
        const int want = learnWanted.load();
        if (want != engine.learningSlot())
        {
            if (engine.learningSlot() >= 0) engine.stopLearn();
            if (want >= 0) engine.startLearn (want);
        }
    }

    int nIn = 0;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int at = juce::jlimit (0, last, meta.samplePosition);
        if ((m.isNoteOn() || m.isNoteOff()) && nIn < kMaxInNotes)
            inNotes[nIn++] = { at, m.isNoteOn(), m.getChannel(), m.getNoteNumber(), (int) m.getVelocity() };
        else
        {
            if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff (sink, m.getChannel());
            out.addEvent (m, at);
        }
    }

    if (bypassed)
    {
        engine.bypass (inNotes, nIn, sink);
    }
    else
    {
        zwerven::Block block;
        block.numSamples = numSamples;
        block.sampleRate = sampleRate;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                block.playing = pos->getIsPlaying();
                if (auto bpm = pos->getBpm()) lastBpm = *bpm;
                if (auto ppq = pos->getPpqPosition()) { block.ppq = *ppq; block.havePosition = true; }
                if (auto loop = pos->getLoopPoints())
                {
                    block.looping = pos->getIsLooping();
                    block.loopStart = loop->ppqStart;
                    block.loopEnd = loop->ppqEnd;
                }
            }
        block.bpm = lastBpm;
        engine.process (ZwParams::read (apvts), block, inNotes, nIn, sink);
    }
    midi.swapWith (out);

    display.write (engine.display());
    display.bpm10 = juce::roundToInt (juce::jlimit (0.0, 9999.0, lastBpm) * 10.0);
    {
        const juce::SpinLock::ScopedTryLockType lock (loopLock);
        if (lock.isLocked())
        {
            publishedLoop[0] = engine.capturedLoop (true);
            publishedLoop[1] = engine.capturedLoop (false);
            if (! incomingLearnedPending)
                for (int i = 0; i < zwerven::kNumLearnedScales; ++i)
                    publishedLearned[i] = engine.learnedScale (i);
        }
    }
}

zwerven::LoopSnapshot ZwervenAudioProcessor::savedLoop (bool tSection) const
{
    const juce::SpinLock::ScopedLockType lock (loopLock);
    return incomingPending ? incomingLoop[tSection ? 0 : 1] : publishedLoop[tSection ? 0 : 1];
}

zwerven::ScaleData ZwervenAudioProcessor::savedLearned (int slot) const
{
    const juce::SpinLock::ScopedLockType lock (loopLock);
    const int i = juce::jlimit (0, zwerven::kNumLearnedScales - 1, slot);
    return incomingLearnedPending ? incomingLearned[i] : publishedLearned[i];
}

void ZwervenAudioProcessor::setLearning (bool on)
{
    if (! on) { learnWanted = -1; return; }
    if (isLearning()) return;
    auto* scale = apvts.getParameter (ZwParams::scale);
    const int chosen = juce::roundToInt (scale->convertFrom0to1 (scale->getValue()));
    int slot = chosen - zwerven::kFirstLearnedScale;
    if (slot < 0)
    {
        slot = 0;
        for (int i = zwerven::kNumLearnedScales - 1; i >= 0; --i)
            if (savedLearned (i).numDegrees == 0) slot = i;
        scale->beginChangeGesture();
        scale->setValueNotifyingHost (scale->convertTo0to1 ((float) (zwerven::kFirstLearnedScale + slot)));
        scale->endChangeGesture();
    }
    learnWanted = slot;
}

// ------------------------------------------------------------------------------------------------ saved state
// The controls, the zoom, the locked Deja Vu loops (each value as the 8 hex digits of its float, so it comes back
// exactly) and the 4 Learned scales (properties learned1..learned4, empty = not learned).

namespace
{
    juce::String loopToText (const zwerven::LoopSnapshot& s)
    {
        if (! s.valid) return {};
        juce::String t;
        for (const auto& q : s.seq)
        {
            t << juce::String (q.loop_write_head) << ":";
            for (float f : q.loop)
            {
                uint32_t bits;
                std::memcpy (&bits, &f, 4);
                t << juce::String::toHexString ((juce::int64) bits).paddedLeft ('0', 8);
            }
            t << ";";
        }
        return t;
    }

    zwerven::LoopSnapshot loopFromText (const juce::String& t)
    {
        zwerven::LoopSnapshot s;
        juce::StringArray parts;
        parts.addTokens (t, ";", "");
        parts.removeEmptyStrings();
        if (parts.size() != 3) return s;
        for (int i = 0; i < 3; ++i)
        {
            const auto head = parts[i].upToFirstOccurrenceOf (":", false, false);
            const auto hex = parts[i].fromFirstOccurrenceOf (":", false, false);
            if (hex.length() != 8 * 16) return s;
            s.seq[i].loop_write_head = juce::jlimit (0, 15, head.getIntValue());
            for (int k = 0; k < 16; ++k)
            {
                const uint32_t bits = (uint32_t) hex.substring (k * 8, k * 8 + 8).getHexValue64();
                float f;
                std::memcpy (&f, &bits, 4);
                s.seq[i].loop[k] = std::isfinite (f) ? juce::jlimit (0.0f, 2.0f, f) : 0.5f;
            }
        }
        s.valid = true;
        return s;
    }

    juce::String hex8 (float f)
    {
        uint32_t bits;
        std::memcpy (&bits, &f, 4);
        return juce::String::toHexString ((juce::int64) bits).paddedLeft ('0', 8);
    }
    float floatFromHex (const juce::String& s)
    {
        const uint32_t bits = (uint32_t) s.getHexValue64();
        float f;
        std::memcpy (&f, &bits, 4);
        return f;
    }

    // base interval, then for each note its voltage and weight: 8 + n * (8 + 2) hex digits
    juce::String scaleToText (const zwerven::ScaleData& s)
    {
        if (s.numDegrees <= 0) return {};
        juce::String t = hex8 (s.baseInterval);
        for (int i = 0; i < s.numDegrees; ++i)
            t << hex8 (s.voltage[i]) << juce::String::toHexString (s.weight[i]).paddedLeft ('0', 2);
        return t;
    }

    zwerven::ScaleData scaleFromText (const juce::String& t)
    {
        const zwerven::ScaleData empty;
        const int n = (t.length() - 8) / 10;
        if (t.length() < 8 + 2 * 10 || (t.length() - 8) % 10 != 0 || n > zwerven::kMaxScaleDegrees
            || ! t.containsOnly ("0123456789abcdefABCDEF"))
            return empty;
        zwerven::ScaleData s;
        s.baseInterval = floatFromHex (t.substring (0, 8));
        s.numDegrees = n;
        for (int i = 0; i < n; ++i)
        {
            s.voltage[i] = floatFromHex (t.substring (8 + i * 10, 16 + i * 10));
            s.weight[i] = t.substring (16 + i * 10, 18 + i * 10).getHexValue32();
            // as the recorder makes them: one octave, rising
            if (! std::isfinite (s.voltage[i]) || s.voltage[i] < -0.1f || s.voltage[i] > 1.1f
                || (i > 0 && s.voltage[i] < s.voltage[i - 1]))
                return empty;
        }
        if (! (s.baseInterval > 0.5f && s.baseInterval < 2.0f)) return empty;
        return s;
    }
}

void ZwervenAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    state.setProperty ("tLoop", loopToText (savedLoop (true)), nullptr);
    state.setProperty ("xLoop", loopToText (savedLoop (false)), nullptr);
    for (int i = 0; i < zwerven::kNumLearnedScales; ++i)
        state.setProperty ("learned" + juce::String (i + 1), scaleToText (savedLearned (i)), nullptr);
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void ZwervenAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            {
                const juce::SpinLock::ScopedLockType lock (loopLock);
                incomingLoop[0] = loopFromText (tree["tLoop"].toString());
                incomingLoop[1] = loopFromText (tree["xLoop"].toString());
                incomingPending = true;
                for (int i = 0; i < zwerven::kNumLearnedScales; ++i)
                    incomingLearned[i] = scaleFromText (tree["learned" + juce::String (i + 1)].toString());
                incomingLearnedPending = true;
                learnWanted = -1;
            }
            tree.removeProperty ("tLoop", nullptr);
            tree.removeProperty ("xLoop", nullptr);
            for (int i = 0; i < zwerven::kNumLearnedScales; ++i)
                tree.removeProperty ("learned" + juce::String (i + 1), nullptr);
            apvts.replaceState (tree);
        }
}

juce::AudioProcessorEditor* ZwervenAudioProcessor::createEditor() { return new ZwervenAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ZwervenAudioProcessor(); }
