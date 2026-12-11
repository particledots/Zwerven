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
        }
    }
}

zwerven::LoopSnapshot ZwervenAudioProcessor::savedLoop (bool tSection) const
{
    const juce::SpinLock::ScopedLockType lock (loopLock);
    return incomingPending ? incomingLoop[tSection ? 0 : 1] : publishedLoop[tSection ? 0 : 1];
}

// ------------------------------------------------------------------------------------------------ saved state
// The controls, the zoom, and the locked Deja Vu loops (each value as the 8 hex digits of its float, so it comes back
// exactly).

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
}

void ZwervenAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    state.setProperty ("tLoop", loopToText (savedLoop (true)), nullptr);
    state.setProperty ("xLoop", loopToText (savedLoop (false)), nullptr);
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
            }
            tree.removeProperty ("tLoop", nullptr);
            tree.removeProperty ("xLoop", nullptr);
            apvts.replaceState (tree);
        }
}

juce::AudioProcessorEditor* ZwervenAudioProcessor::createEditor() { return new ZwervenAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ZwervenAudioProcessor(); }
