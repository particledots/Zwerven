// ZwervenCheck: runs the plugin layer without a host. The build workflow runs it on every push and fails if any check
// fails.
//
//   1. The control list is exactly what every shipped version had (ids, order, ranges, defaults, menu lists): golden
//      files layout-<version>.txt. Projects saved by each version (state-<version>.xml, every control away from its
//      default) load unchanged.
//   2. It is a MIDI effect: no audio buses, MIDI in and out, no latency, no tail.
//   3. The MIDI path through the real plugin: the default melody on channel 1 and Y on CC 20/52 channel 6, the plugin
//      plays exactly what the engine alone plays, other MIDI passes on unchanged, stop, bypass, reset and All Notes Off
//      end every note.
//   4. Stuck-note fuzz through the real plugin: random controls, transport, block sizes, host calls, incoming notes.
//   5. Saved state: every control, the window size and a locked Deja Vu loop come back.
//   6. The panel: the title fits inside its ornaments at five sizes (measured in the drawn pixels); every text is inside
//      the panel and none touches another or a control; no controls overlap; every control is on the panel; menu and
//      pill texts fit; what the lanes show is what plays; controls that do nothing are dimmed; the fixed artwork is a
//      stored picture and the live update is much lighter than drawing the whole panel.
//      --snapshot <folder> writes pictures of it. --write-golden writes the golden files of this version (once).

#include "PluginEditor.h"
#include "Controls.h"
#include "PluginProcessor.h"
#include "Parameters.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <set>
#include <vector>

static int checks = 0, failures = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            ++failures;                                                    \
            if (failures < 40) {                                           \
                std::printf ("FAIL line %d: %s   ", __LINE__, #cond);      \
                std::printf (__VA_ARGS__);                                 \
                std::printf ("\n");                                        \
            }                                                              \
        }                                                                  \
    } while (0)

using Processor = ZwervenAudioProcessor;

static std::vector<juce::RangedAudioParameter*> allParams (Processor& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base)) v.push_back (p);
    return v;
}
static juce::RangedAudioParameter* param (Processor& proc, const char* id) { return proc.getValueTreeState().getParameter (id); }
static bool isKnob (juce::RangedAudioParameter* p) { return p->getNormalisableRange().interval < 0.5f; }
static int steps (juce::RangedAudioParameter* p)
{
    const auto& r = p->getNormalisableRange();
    return juce::roundToInt ((r.end - r.start) / juce::jmax (1.0f, r.interval)) + 1;
}
static void set (Processor& proc, const char* id, float value)
{
    auto* p = param (proc, id);
    p->setValueNotifyingHost (p->convertTo0to1 (value));
}
static float get (juce::RangedAudioParameter* p) { return p->convertFrom0to1 (p->getValue()); }

struct FakePlayHead final : juce::AudioPlayHead
{
    bool playing = false, looping = false;
    double ppq = 0.0, bpm = 120.0, loopStart = 0.0, loopEnd = 4.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        info.setPpqPosition (ppq);
        info.setBpm (bpm);
        info.setIsLooping (looping);
        info.setLoopPoints (LoopPoints { loopStart, loopEnd });
        info.setTimeSignature (TimeSignature { 4, 4 });
        return info;
    }
};

struct Out { long long sample; int pos; juce::MidiMessage m; };

struct Rig
{
    Processor proc;
    FakePlayHead head;
    double rate = 48000.0;
    long long clock = 0;
    std::map<int, bool> on;        // what a stand-in instrument has on (channel * 128 + note)
    int doubleOns = 0;

    Rig()
    {
        proc.setPlayHead (&head);
        proc.setRateAndBufferSizeDetails (rate, 512);
        proc.prepareToPlay (rate, 512);
    }

    std::vector<Out> run (int numSamples, juce::MidiBuffer midi = {}, bool bypassed = false)
    {
        juce::AudioBuffer<float> audio (0, numSamples);
        if (bypassed) proc.processBlockBypassed (audio, midi);
        else          proc.processBlock (audio, midi);
        std::vector<Out> v;
        for (const auto meta : midi)
        {
            v.push_back ({ clock + meta.samplePosition, meta.samplePosition, meta.getMessage() });
            const auto m = meta.getMessage();
            CHECK (meta.samplePosition >= 0 && meta.samplePosition < juce::jmax (1, numSamples), "position %d of %d", meta.samplePosition, numSamples);
            if (m.isNoteOn())
            {
                bool& b = on[m.getChannel() * 128 + m.getNoteNumber()];
                if (b && getenv ("ZW_DEBUG") && doubleOns < 3)
                {
                    std::printf ("double on at clock %lld pos %d: %s\n", clock, meta.samplePosition, m.getDescription().toRawUTF8());
                    for (const auto mm : midi) std::printf ("   %d %s\n", mm.samplePosition, mm.getMessage().getDescription().toRawUTF8());
                }
                if (b) ++doubleOns;
                b = true;
            }
            else if (m.isNoteOff()) on[m.getChannel() * 128 + m.getNoteNumber()] = false;
            else if (m.isAllNotesOff() || m.isAllSoundOff())
                for (auto& e : on) if (e.first / 128 == m.getChannel()) e.second = false;
        }
        clock += numSamples;
        if (head.playing && ! bypassed)
        {
            const double before = head.ppq;
            head.ppq += numSamples * head.bpm / 60.0 / rate;
            if (head.looping && before < head.loopEnd && head.ppq >= head.loopEnd - 1.0e-9)
                head.ppq = head.loopStart + juce::jmax (0.0, head.ppq - head.loopEnd);
        }
        return v;
    }

    std::vector<Out> play (long long samples, int block = 512)
    {
        std::vector<Out> all;
        head.playing = true;
        while (samples > 0)
        {
            const int n = (int) juce::jmin<long long> (samples, block);
            const auto v = run (n);
            all.insert (all.end(), v.begin(), v.end());
            samples -= n;
        }
        return all;
    }

    int sounding() const { int n = 0; for (auto& e : on) n += e.second ? 1 : 0; return n; }
};

static std::vector<Out> noteOns (const std::vector<Out>& v)
{
    std::vector<Out> r;
    for (auto& o : v) if (o.m.isNoteOn()) r.push_back (o);
    return r;
}

static void sendKey (Rig& rig, int pitch, bool on, int n = 256)
{
    juce::MidiBuffer in;
    if (on) in.addEvent (juce::MidiMessage::noteOn (1, pitch, (juce::uint8) 100), 0);
    else    in.addEvent (juce::MidiMessage::noteOff (1, pitch), 0);
    rig.run (n, in);
}
static void teach (Rig& rig, std::initializer_list<int> notes)
{
    rig.proc.setLearning (true);
    rig.run (256);
    for (int k : notes) { sendKey (rig, k, true); sendKey (rig, k, false); }
    rig.proc.setLearning (false);
    rig.run (256);
}
static const std::initializer_list<int> kChord { 60, 67, 60, 64, 60, 67, 60 };   // C most, then G, then E

// ------------------------------------------------------------------------------------------------ 1. control list

static juce::StringArray dumpLayout (Processor& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 4) << ".." << juce::String (r.end, 4) << " step " << juce::String (r.interval, 4)
             << " | default " << juce::String (p->convertFrom0to1 (p->getDefaultValue()), 4);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        lines.add (line);
    }
    return lines;
}

static const char* const kVersions[] = { "0.1.0", "0.2.0" };    // every version that shipped a golden list and state

// The value every control gets in a golden project: away from its default (and never a milestone-2-only choice).
static float goldenValue (juce::RangedAudioParameter* p, int i)
{
    if (isKnob (p)) return std::fmod (0.137f * (float) (i + 1), 1.0f) * 0.9f + 0.05f;
    const int n = steps (p), start = juce::roundToInt (p->getNormalisableRange().start);
    const int def = juce::roundToInt (p->convertFrom0to1 (p->getDefaultValue())) - start;
    int v = (i * 7 + 3) % n;
    if (v == def) v = (v + 1) % n;
    return (float) (start + v);
}

static bool same (juce::RangedAudioParameter* p, float a, float b)
{
    return std::abs (a - b) <= (isKnob (p) ? 0.0002f : 0.01f);
}

static void testControlList (const juce::File& dir, bool writeGolden)
{
    Processor proc;
    const auto now = dumpLayout (proc);
    const auto params = allParams (proc);
    if (writeGolden)
    {   // writes the golden files of THIS version only, and never overwrites a version that already shipped
        const juce::String version (JucePlugin_VersionString);
        const auto golden = dir.getChildFile ("layout-" + version + ".txt"), state = dir.getChildFile ("state-" + version + ".xml");
        if (golden.existsAsFile() || state.existsAsFile()) { std::printf ("golden files for %s already exist: not touched\n", version.toRawUTF8()); return; }
        dir.createDirectory();
        golden.replaceWithText (now.joinIntoString ("\n") + "\n", false, false, "\n");
        Rig taught;
        teach (taught, kChord);
        auto& proc = taught.proc;
        for (int i = 0; i < (int) params.size(); ++i) set (proc, params[(size_t) i]->paramID.toRawUTF8(), goldenValue (params[(size_t) i], i));
        proc.setZoom (3);
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        const auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        state.replaceWithText (xml->toString(), false, false, "\n");
        std::printf ("wrote %s (%d controls) and %s\n", golden.getFullPathName().toRawUTF8(), now.size(), state.getFullPathName().toRawUTF8());
        return;
    }
    CHECK (now.size() == ZwParams::kNumControls, "%d controls", now.size());
    for (const char* version : kVersions)
    {
        juce::StringArray old;
        old.addLines (dir.getChildFile (juce::String ("layout-") + version + ".txt").loadFileAsString());
        old.removeEmptyStrings();
        CHECK (old.size() > 0, "golden list %s readable", version);
        CHECK (now.size() >= old.size(), "controls removed since %s", version);
        for (int i = 0; i < old.size() && i < now.size(); ++i)
            CHECK (now[i] == old[i], "control %d changed since %s: %s", i, version, now[i].toRawUTF8());

        const auto xml = juce::parseXML (dir.getChildFile (juce::String ("state-") + version + ".xml"));
        CHECK (xml != nullptr, "golden state %s readable", version);
        if (xml == nullptr) continue;
        CHECK (xml->getStringAttribute ("pluginVersion") == version, "golden state is from %s", version);
        Processor fresh;
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (*xml, mb);
        fresh.setStateInformation (mb.getData(), (int) mb.getSize());
        const auto loaded = allParams (fresh);
        int ok = 0;
        for (int i = 0; i < old.size() && i < (int) loaded.size(); ++i)
            ok += same (loaded[(size_t) i], get (loaded[(size_t) i]), goldenValue (loaded[(size_t) i], i)) ? 1 : 0;
        CHECK (ok == old.size(), "project saved by %s: %d of %d controls as saved", version, ok, old.size());
        const auto slot = fresh.savedLearned (0);
        if (juce::String (version) == "0.1.0") CHECK (slot.numDegrees == 0, "0.1.0 has no learned scales");
        else CHECK (slot.numDegrees == 3 && slot.weight[0] == 255, "%s: learned slot 1 has %d notes", version, slot.numDegrees);
        CHECK (fresh.getZoom() == 3, "project saved by %s: window size", version);
    }
}

// ------------------------------------------------------------------------------------------------ 2. flags, 3. MIDI path

static void testFlags()
{
    Processor proc;
    CHECK (proc.isMidiEffect() && proc.acceptsMidi() && proc.producesMidi(), "MIDI effect");
    CHECK (proc.getTotalNumInputChannels() == 0 && proc.getTotalNumOutputChannels() == 0, "no audio buses");
    CHECK (proc.getLatencySamples() == 0 && std::abs (proc.getTailLengthSeconds()) < 1.0e-9, "no latency, no tail");
    CHECK (juce::String (proc.getName()) == "Zwerven", "name");
}

static void testMidiPath()
{
    const long long bar = 96000;
    {   // the defaults, and the same MIDI as the engine alone
        Rig rig;
        const auto all = rig.play (bar * 2);
        const auto ons = noteOns (all);
        CHECK (ons.size() >= 14, "%zu notes in two bars", ons.size());
        for (auto& o : ons) CHECK (o.m.getChannel() == 1, "channel %d", o.m.getChannel());
        int ccs = 0;
        for (auto& o : all)
            if (o.m.isController()) { ++ccs; CHECK (o.m.getChannel() == 6 && (o.m.getControllerNumber() == 20 || o.m.getControllerNumber() == 52), "CC %d on %d", o.m.getControllerNumber(), o.m.getChannel()); }
        CHECK (ccs > 10, "%d CC", ccs);

        struct Count final : zwerven::Sink
        {
            std::vector<std::tuple<long long, int, int, int>> ev;
            long long at = 0;
            void note (int offset, bool on, int ch, int pitch, int) override { ev.push_back ({ at + offset, on ? 1 : 0, ch, pitch }); }
            void cc (int offset, int ch, int n, int v) override { ev.push_back ({ at + offset, 2 + n * 1000 + v, ch, 0 }); }
        } alone;
        zwerven::Engine engine;
        for (long long pos = 0; pos < bar * 2; pos += 512)
        {
            zwerven::Block b;
            b.playing = b.havePosition = true; b.sampleRate = 48000.0; b.bpm = 120.0;
            b.numSamples = (int) juce::jmin<long long> (512, bar * 2 - pos);
            b.ppq = (double) pos / 24000.0;
            alone.at = pos;
            engine.process (zwerven::Settings(), b, nullptr, 0, alone);
        }
        std::vector<std::tuple<long long, int, int, int>> got;
        for (auto& o : all)
        {
            if (o.m.isNoteOn()) got.push_back ({ o.sample, 1, o.m.getChannel(), o.m.getNoteNumber() });
            else if (o.m.isNoteOff()) got.push_back ({ o.sample, 0, o.m.getChannel(), o.m.getNoteNumber() });
            else if (o.m.isController()) got.push_back ({ o.sample, 2 + o.m.getControllerNumber() * 1000 + o.m.getControllerValue(), o.m.getChannel(), 0 });
        }
        CHECK (got == alone.ev, "the plugin sends exactly what the engine sends (%zu, %zu)", got.size(), alone.ev.size());
    }
    {   // everything that is not a note comes out unchanged, at its position, playing or stopped or bypassed;
        // notes come out too (through the note counter)
        for (int mode = 0; mode < 3; ++mode)
        {
            Rig rig;
            rig.head.playing = mode != 1;
            juce::MidiBuffer in;
            in.addEvent (juce::MidiMessage::noteOn (3, 61, (juce::uint8) 77), 5);
            in.addEvent (juce::MidiMessage::controllerEvent (2, 74, 33), 40);
            in.addEvent (juce::MidiMessage::pitchWheel (1, 12000), 40);
            in.addEvent (juce::MidiMessage::programChange (16, 4), 100);
            in.addEvent (juce::MidiMessage::channelPressureChange (5, 99), 120);
            const juce::uint8 sysex[] = { 0x7d, 1, 2, 3 };
            in.addEvent (juce::MidiMessage::createSysExMessage (sysex, 4), 200);
            in.addEvent (juce::MidiMessage::noteOff (3, 61), 300);
            const auto out = rig.run (512, in, mode == 2);
            for (const auto meta : in)
            {
                bool found = false;
                for (auto& o : out)
                {
                    const auto m = meta.getMessage();
                    if (m.isNoteOnOrOff())
                        found = found || (o.pos == meta.samplePosition && o.m.isNoteOn() == m.isNoteOn() && o.m.getNoteNumber() == 61 && o.m.getChannel() == 3);
                    else
                        found = found || (o.pos == meta.samplePosition && o.m.getRawDataSize() == meta.numBytes
                                          && std::memcmp (o.m.getRawData(), meta.data, (size_t) meta.numBytes) == 0);
                }
                CHECK (found, "mode %d: an incoming message at %d is missing or changed", mode, meta.samplePosition);
            }
            if (mode != 0) CHECK ((int) out.size() == in.getNumEvents(), "mode %d: nothing added (%zu)", mode, out.size());
        }
    }
    // stop, bypass, reset, prepare, release, All Notes Off, All Sound Off while notes sound
    for (int way = 0; way < 7; ++way)
    {
        Rig rig;
        set (rig.proc, ZwParams::gateLength, 1.0f);
        set (rig.proc, ZwParams::voiceOnIds[1], 1.0f);
        rig.play (12000 + 100, 100);
        CHECK (rig.sounding() > 0, "something sounding (way %d)", way);
        juce::MidiBuffer in;
        if (way == 0) rig.head.playing = false;
        if (way == 2) rig.proc.reset();
        if (way == 3) rig.proc.prepareToPlay (48000.0, 512);
        if (way == 4) rig.proc.releaseResources();
        if (way == 5) in.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        if (way == 6) in.addEvent (juce::MidiMessage::allSoundOff (1), 0);
        rig.run (64, in, way == 1);
        CHECK (rig.sounding() == 0, "way %d: %d still sounding", way, rig.sounding());
    }
}

// ------------------------------------------------------------------------------------------------ 4. fuzz

static void testFuzz (unsigned seed)
{
    std::mt19937 rng (seed);
    auto pick = [&rng] (int lo, int hi) { return lo + (int) (rng() % (unsigned) (hi - lo + 1)); };
    int blocks = 0, inNotes = 0, yourClock = 0, learning = 0;
    long long notes = 0;
    for (int run = 0; run < 50; ++run)
    {
        Rig rig;
        const auto params = allParams (rig.proc);
        rig.head.playing = true;
        std::set<int> held;
        for (int block = 0; block < 500; ++block, ++blocks)
        {
            if (pick (0, 2) == 0)
                for (int k = pick (1, 6); k > 0; --k)
                    params[(size_t) pick (0, (int) params.size() - 1)]->setValueNotifyingHost ((float) pick (0, 1000) / 1000.0f);
            if (pick (0, 40) == 0) rig.head.playing = ! rig.head.playing;
            if (pick (0, 40) == 0) rig.head.ppq = pick (-16, 200) * 0.25;
            if (pick (0, 40) == 0) rig.head.bpm = pick (20, 400);
            if (pick (0, 40) == 0) { rig.head.looping = ! rig.head.looping; rig.head.loopStart = pick (0, 16) * 0.5; rig.head.loopEnd = rig.head.loopStart + pick (1, 16) * 0.25; }
            if (pick (0, 200) == 0) rig.proc.reset();
            if (pick (0, 60) == 0) rig.proc.setLearning (! rig.proc.isLearning());
            if (run % 3 == 1) set (rig.proc, ZwParams::xInput, 1);
            if (run % 3 == 2 || run % 6 == 1) set (rig.proc, ZwParams::xClock, 4);
            inNotes += juce::roundToInt (get (param (rig.proc, ZwParams::xInput))) == 1 ? 1 : 0;
            yourClock += juce::roundToInt (get (param (rig.proc, ZwParams::xClock))) == 4 ? 1 : 0;
            learning += rig.proc.isLearning() ? 1 : 0;
            const int n = pick (0, 20) == 0 ? pick (0, 2) : pick (1, 4096);
            juce::MidiBuffer in;
            if (pick (0, 100) == 0)
            {
                const int ch = pick (1, 4);
                in.addEvent (juce::MidiMessage::allNotesOff (ch), 0);
                for (auto it = held.begin(); it != held.end();) it = *it / 128 == ch ? held.erase (it) : std::next (it);
            }
            if (n > 0 && pick (0, 3) == 0)
            {
                const int ch = pick (1, 3), note = pick (55, 75), key = ch * 128 + note;
                if (held.count (key)) { in.addEvent (juce::MidiMessage::noteOff (ch, note), pick (0, n - 1)); held.erase (key); }
                else { in.addEvent (juce::MidiMessage::noteOn (ch, note, (juce::uint8) 90), pick (0, n - 1)); held.insert (key); }
            }
            const auto out = rig.run (n, in, pick (0, 60) == 0);
            notes += (long long) noteOns (out).size();
        }
        juce::MidiBuffer releases;
        for (int key : held) releases.addEvent (juce::MidiMessage::noteOff (key / 128, key % 128), 0);
        rig.head.playing = false;
        rig.run (512, releases);
        CHECK (rig.sounding() == 0, "run %d: %d notes stuck", run, rig.sounding());
        CHECK (rig.doubleOns == 0, "run %d: %d note-ons on a sounding note", run, rig.doubleOns);
    }
    CHECK (notes > 5000, "the fuzz played %lld notes", notes);
    CHECK (inNotes > 5000 && yourClock > 5000 && learning > 2000, "new modes barely tested: %d, %d, %d", inNotes, yourClock, learning);
    std::printf ("  blocks with Input Notes %d, Your Notes clock %d, Learn %d\n", inNotes, yourClock, learning);
    std::printf ("stuck-note fuzz (seed %u): %d blocks, %lld notes, none stuck\n", seed, blocks, notes);
}

// ------------------------------------------------------------------------------------------------ 5. state

static std::vector<int> pitchesOn (const std::vector<Out>& v, int channel)
{
    std::vector<int> r;
    for (auto& o : v) if (o.m.isNoteOn() && o.m.getChannel() == channel) r.push_back (o.m.getNoteNumber());
    return r;
}

static void testLearn()
{
    Rig a;
    auto* scale = param (a.proc, ZwParams::scale);
    const auto chosen = [&] { return juce::roundToInt (get (scale)); };
    // From a factory scale: the first empty slot, and Scale moves to it.
    teach (a, kChord);
    CHECK (chosen() == zwerven::kFirstLearnedScale && a.proc.savedLearned (0).numDegrees == 3, "first Learn: scale %d, %d notes",
           chosen(), a.proc.savedLearned (0).numDegrees);
    set (a.proc, ZwParams::scale, 0);
    teach (a, { 62, 65, 69, 62 });
    CHECK (chosen() == zwerven::kFirstLearnedScale + 1 && a.proc.savedLearned (1).numDegrees == 3, "second Learn goes to slot 2");
    // With a Learned slot shown: that one is overwritten.
    teach (a, { 61, 68 });
    CHECK (chosen() == zwerven::kFirstLearnedScale + 1 && a.proc.savedLearned (1).numDegrees == 2, "Learn did not overwrite the shown slot");
    // One note only: the slot stays.
    teach (a, { 70, 70, 82 });
    CHECK (a.proc.savedLearned (1).numDegrees == 2, "one note replaced a scale");
    // All four full: slot 1.
    for (int i = 2; i < 4; ++i) { set (a.proc, ZwParams::scale, (float) (zwerven::kFirstLearnedScale + i)); teach (a, { 60, 66 }); }
    set (a.proc, ZwParams::scale, 3);
    teach (a, { 60, 63, 67, 70, 60 });
    CHECK (chosen() == zwerven::kFirstLearnedScale && a.proc.savedLearned (0).numDegrees == 4, "all full: slot 1 expected");

    // Saved with the project, exactly; the loaded project plays the same.
    set (a.proc, ZwParams::xSteps, 0.7f);
    juce::MemoryBlock mb;
    a.proc.getStateInformation (mb);
    Rig b;
    b.proc.setStateInformation (mb.getData(), (int) mb.getSize());
    Rig c;                                    // the same, but with its slots taught something else first
    teach (c, { 61, 63 });
    c.proc.setStateInformation (mb.getData(), (int) mb.getSize());
    c.head.ppq = 0.0;
    b.run (256); c.run (256);
    for (int i = 0; i < 4; ++i)
        for (Rig* r : { &b, &c })
        {
            const auto x = a.proc.savedLearned (i), y = r->proc.savedLearned (i);
            CHECK (x.numDegrees == y.numDegrees && std::memcmp (x.voltage, y.voltage, sizeof (x.voltage)) == 0
                       && std::memcmp (x.weight, y.weight, sizeof (x.weight)) == 0, "slot %d after reload", i + 1);
        }
    const auto played = pitchesOn (b.play (96000 * 3), 1);
    CHECK (played.size() > 10, "nothing played");
    for (int n : played) CHECK (n % 12 == 0 || n % 12 == 3 || n % 12 == 7 || n % 12 == 10, "note %d is not in the learned scale", n);
    // Loading a project made before Learn existed empties the slots.
    Rig d;
    juce::MemoryBlock fresh;
    Rig e;
    e.proc.getStateInformation (fresh);
    teach (d, kChord);
    d.proc.setStateInformation (fresh.getData(), (int) fresh.getSize());
    d.run (256);
    CHECK (d.proc.savedLearned (0).numDegrees == 0, "slot kept from the old project");
}

static void testState()
{
    {
        Rig a, b;
        const auto params = allParams (a.proc);
        for (int i = 0; i < (int) params.size(); ++i) set (a.proc, params[(size_t) i]->paramID.toRawUTF8(), goldenValue (params[(size_t) i], i + 5));
        set (a.proc, ZwParams::seed, 4321);
        a.proc.setZoom (4);
        juce::MemoryBlock mb;
        a.proc.getStateInformation (mb);
        b.proc.setStateInformation (mb.getData(), (int) mb.getSize());
        const auto other = allParams (b.proc);
        for (int i = 0; i < (int) params.size(); ++i)
            CHECK (same (params[(size_t) i], get (params[(size_t) i]), get (other[(size_t) i])), "%s after reload", params[(size_t) i]->paramID.toRawUTF8());
        CHECK (b.proc.getZoom() == 4 && juce::roundToInt (get (param (b.proc, ZwParams::seed))) == 4321, "seed and size saved");
        const auto x = a.play (96000 * 4), y = b.play (96000 * 4);
        bool equal = x.size() == y.size();
        for (size_t i = 0; equal && i < x.size(); ++i) equal = x[i].sample == y[i].sample && x[i].m.getDescription() == y[i].m.getDescription();
        CHECK (equal && ! x.empty(), "a reloaded project plays the same MIDI (%zu, %zu)", x.size(), y.size());
    }
    {   // a locked X loop comes back with the project, even under another seed
        Rig a;
        set (a.proc, ZwParams::xDejaVu, 2);
        set (a.proc, ZwParams::loopLength, 3);        // 4 steps
        set (a.proc, ZwParams::xClock, 2);            // all from t2
        set (a.proc, ZwParams::voiceOnIds[0], 0);
        set (a.proc, ZwParams::voiceOnIds[2], 0);
        set (a.proc, ZwParams::voiceOnIds[1], 1);
        const auto first = pitchesOn (a.play (96000 * 2), 1);
        CHECK (first.size() >= 16, "locked loop played %zu notes", first.size());
        a.head.playing = false;
        a.run (512);
        juce::MemoryBlock mb;
        a.proc.getStateInformation (mb);
        const auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        CHECK (xml != nullptr && xml->getStringAttribute ("xLoop").length() > 100, "the locked loop is in the saved project");
        Rig b;
        b.proc.setStateInformation (mb.getData(), (int) mb.getSize());
        set (b.proc, ZwParams::seed, 777);
        const auto again = pitchesOn (b.play (96000 * 2), 1);
        CHECK (again.size() >= 8 && first.size() >= 8 && std::equal (again.begin(), again.begin() + 8, first.begin()),
               "the saved locked loop plays the same pitches after loading");
    }
    Processor p;
    for (const char* id : { ZwParams::voiceDrumIds[0], ZwParams::xSpread, ZwParams::rate })
        for (int i = 0; i <= 20; ++i)
        {
            auto* prm = param (p, id);
            const auto shown = prm->getText ((float) i / 20.0f, 32);
            const auto back = prm->getText (prm->getValueForText (shown), 32);
            CHECK (back == shown, "%s: \"%s\" typed back gives \"%s\"", id, shown.toRawUTF8(), back.toRawUTF8());
        }
    CHECK (ZwParams::noteName (36) == "C1 (36)" && ZwParams::noteName (60) == "C3 (60)", "note names");
}

// ------------------------------------------------------------------------------------------------ 6. the panel

struct Shown
{
    Rig rig;
    std::unique_ptr<juce::AudioProcessorEditor> ed;
    ZwervenAudioProcessorEditor* editor = nullptr;
    ZwervenPanel* panel = nullptr;
    void open()
    {
        ed.reset (rig.proc.createEditorAndMakeActive());
        editor = dynamic_cast<ZwervenAudioProcessorEditor*> (ed.get());
        panel = &editor->getPanel();
        panel->refreshNow();
    }
    ~Shown() { if (ed != nullptr) rig.proc.editorBeingDeleted (ed.get()); }
};

static const char* const kScenes[] = { "1-stopped", "2-playing", "3-deja-vu-drums", "4-free-everything-on", "5-extremes",
                                       "6-your-notes", "7-learn", "8-learned-scale" };
static void arrange (Shown& s, int scene)
{
    auto& p = s.rig.proc;
    using namespace ZwParams;
    if (scene == 2)
    {
        set (p, xDejaVu, 1); set (p, tDejaVu, 2); set (p, model, 2); set (p, voicePlaysIds[0], 1); set (p, voicePlaysIds[2], 1);
        set (p, voiceChannelIds[0], 10); set (p, voiceChannelIds[2], 10); set (p, dejaVu, 0.3f);
    }
    if (scene == 3)
    {
        set (p, ZwParams::clock, 1); set (p, voiceOnIds[1], 1); for (int c = 0; c < 3; ++c) set (p, ccXIds[c], 1);
        set (p, xClock, 1); set (p, range, 2); set (p, rate, 0.8f); set (p, xDejaVu, 2); set (p, dejaVu, 0.9f);
    }
    if (scene == 4)
    {
        set (p, scale, 4); set (p, xSteps, 1.0f); set (p, octave, 7); set (p, key, 11); set (p, xRange, 2);
        set (p, loopLength, 11); set (p, yRate, 0); set (p, ccY, 0); set (p, velocity, 127); set (p, seed, 9999);
        for (int v = 0; v < 3; ++v) { set (p, voiceOnIds[v], 1); set (p, voiceChannelIds[v], 16); set (p, voiceDrumIds[v], 127); }
        set (p, cycle, 1); set (p, model, 3); set (p, range, 0); set (p, rate, 0.0f); set (p, xSpread, 1.0f); set (p, ySteps, 1.0f);
    }
    if (scene == 5)
    {
        set (p, xInput, 1); set (p, xClock, 4); set (p, voiceOnIds[1], 1); set (p, xBias, 1.0f); set (p, xSpread, 1.0f);
        set (p, xMode, 0);
    }
    if (scene == 7)
    {
        teach (s.rig, kChord);
        set (p, xInput, 1); set (p, xMode, 1); set (p, xBias, 0.0f); set (p, xSpread, 0.35f); set (p, xSteps, 0.9f);
    }
    if (scene >= 1) s.rig.play (96000 * 2 + 9000);
    if (scene == 5 || scene == 7)
    {
        sendKey (s.rig, 67, true);
        s.rig.play (48000);
        sendKey (s.rig, 67, false);
    }
    if (scene == 6)
    {
        p.setLearning (true);
        s.rig.run (256);
        for (int k = 0; k < 14; ++k) { sendKey (s.rig, 60 + k % 5, true); sendKey (s.rig, 60 + k % 5, false); }
    }
}

static std::vector<ZwStyle::TextBox> collectTexts (ZwervenPanel& panel)
{
    std::vector<ZwStyle::TextBox> texts;
    juce::Image img (juce::Image::ARGB, ZwervenPanel::W, ZwervenPanel::H, true);
    ZwStyle::textLog = &texts;
    {
        juce::Graphics g (img);
        panel.getBackdrop().paint (g);
        for (auto* c : panel.getChildren())
            if (c != &panel.getBackdrop() && c->isVisible())
            {
                juce::Graphics::ScopedSaveState save (g);
                g.setOrigin (c->getPosition());
                c->paint (g);
            }
        panel.paintOverChildren (g);
    }
    ZwStyle::textLog = nullptr;
    return texts;
}

static void testPanel()
{
    using namespace ZwStyle;
    {
        Shown s;
        s.open();
        CHECK (s.ed->getWidth() == ZwervenPanel::W && s.ed->getHeight() == ZwervenPanel::H, "design size %dx%d", s.ed->getWidth(), s.ed->getHeight());
        for (int z = 0; z < Processor::kNumZooms; ++z)
        {
            s.panel->getZoomMenu().setSelectedId (z + 1, juce::sendNotificationSync);
            CHECK (s.ed->getWidth() == juce::roundToInt ((float) ZwervenPanel::W * Processor::kZooms[z]) && s.rig.proc.getZoom() == z, "zoom %d: %d wide", z, s.ed->getWidth());
        }
        s.rig.proc.setZoom (0);
        s.panel->refreshNow();
        CHECK (s.ed->getWidth() == juce::roundToInt ((float) ZwervenPanel::W * 0.75f), "the window follows a loaded size: %d", s.ed->getWidth());
    }

    // ---- the title: measured, and in the drawn pixels at every size
    const float tw = titleWidth();
    CHECK (tw > 100.0f && tw <= titleRight - titleLeft, "title width %.1f fits %.0f", tw, titleRight - titleLeft);
    std::printf ("title \"ZWERVEN\": %.1f of %.0f panel units\n", tw, titleRight - titleLeft);
    for (int z = 0; z < Processor::kNumZooms; ++z)
    {
        Shown s;
        s.rig.proc.setZoom (z);
        s.open();
        const float k = Processor::kZooms[z];
        const auto img = s.ed->createComponentSnapshot (s.ed->getLocalBounds(), true, 1.0f);
        int spill = 0, inside = 0;
        for (int y = (int) (10 * k); y < (int) (40 * k); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * k); x < (int) (titleRight * k); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++inside;
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.5f) * k); x < (int) ((titleLeft - 0.5f) * k); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * k); x < (int) ((ornamentRightStart - 1.5f) * k); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
        }
        CHECK (inside > 60 && spill == 0, "size %.0f%%: title drawn inside its area (%d lit inside, %d outside)", k * 100.0f, inside, spill);
    }

    // ---- no controls overlap; every control is on the panel
    {
        Shown s;
        s.open();
        std::vector<juce::Component*> controls;
        for (auto* c : s.panel->getChildren())
            if (c != &s.panel->getBackdrop()) controls.push_back (c);
        for (size_t i = 0; i < controls.size(); ++i)
        {
            CHECK (juce::Rectangle<int> (0, 0, ZwervenPanel::W, ZwervenPanel::H).contains (controls[i]->getBounds()), "control %s inside the panel",
                   controls[i]->getComponentID().toRawUTF8());
            for (size_t j = i + 1; j < controls.size(); ++j)
                CHECK (! controls[i]->getBounds().intersects (controls[j]->getBounds()), "controls %s and %s overlap",
                       controls[i]->getComponentID().toRawUTF8(), controls[j]->getComponentID().toRawUTF8());
        }
        for (auto* p : allParams (s.rig.proc))
        {
            bool found = false;
            for (auto* c : controls) found = found || c->getComponentID() == p->paramID;
            CHECK (found, "%s has no control on the panel", p->paramID.toRawUTF8());
        }
        CHECK (! s.panel->isDimmed ("learn") && ! s.panel->isDimmed (ZwParams::xRange), "Learn or X Range dimmed");
        // the drum note menus do nothing while the voices play pitches
        CHECK (s.panel->isDimmed (ZwParams::voiceDrumIds[0]) && s.panel->isDimmed (ZwParams::voiceChannelIds[1]), "dimming");
        CHECK (! s.panel->isDimmed (ZwParams::voiceChannelIds[0]) && ! s.panel->isDimmed (ZwParams::scale), "not dimmed");
    }

    // ---- your notes: what changes on the panel
    {
        Shown s;
        arrange (s, 5);
        s.open();
        CHECK (s.panel->isDimmed (ZwParams::xRange), "X Range is not dimmed with your notes as source");
        CHECK (s.panel->valueText (ZwParams::xSpread).endsWith ("2 oct"), "spread: %s", s.panel->valueText (ZwParams::xSpread).toRawUTF8());
        CHECK (s.panel->valueText (ZwParams::xBias) == "+24 semitones", "bias: %s", s.panel->valueText (ZwParams::xBias).toRawUTF8());
        for (auto* c : s.panel->getChildren())
            if (auto* box = dynamic_cast<juce::ComboBox*> (c))
                for (int i = 0; i < box->getNumItems(); ++i)
                    CHECK (! box->getItemText (i).contains ("M2") && box->isItemEnabled (box->getItemId (i)), "menu entry %s",
                           box->getItemText (i).toRawUTF8());
    }
    {
        Shown s;
        arrange (s, 6);
        s.open();
        for (const auto& t : collectTexts (*s.panel))
        {
            CHECK (! t.text.contains ("M2"), "\"%s\" on the panel", t.text.toRawUTF8());
        }
        auto* button = dynamic_cast<juce::TextButton*> (s.panel->findChildWithID ("learn"));
        CHECK (button != nullptr && button->getButtonText() == juce::String::fromUTF8 ("LEARN \xc2\xb7 14"), "learn button: %s",
               button != nullptr ? button->getButtonText().toRawUTF8() : "none");
        button->onClick();
        CHECK (! s.rig.proc.isLearning() && button->getButtonText() == "LEARN", "a second press does not stop Learn");
    }

    // ---- texts, in every scene
    for (int scene = 0; scene < (int) juce::numElementsInArray (kScenes); ++scene)
    {
        Shown s;
        arrange (s, scene);
        s.open();
        const auto texts = collectTexts (*s.panel);
        CHECK (texts.size() > 80, "%s: %zu texts", kScenes[scene], texts.size());
        for (size_t i = 0; i < texts.size(); ++i)
        {
            const auto& a = texts[i];
            CHECK (juce::Rectangle<float> (2.0f, 2.0f, (float) ZwervenPanel::W - 4.0f, (float) ZwervenPanel::H - 4.0f).contains (a.box),
                   "%s: \"%s\" leaves the panel", kScenes[scene], a.text.toRawUTF8());
            for (size_t j = i + 1; j < texts.size(); ++j)
                CHECK (! a.box.reduced (0.0f, 0.4f).intersects (texts[j].box.reduced (0.0f, 0.4f)), "%s: \"%s\" touches \"%s\"",
                       kScenes[scene], a.text.toRawUTF8(), texts[j].text.toRawUTF8());
            if (! a.inControl)
                for (auto* c : s.panel->getChildren())
                    if (c != &s.panel->getBackdrop() && dynamic_cast<juce::Slider*> (c) == nullptr)
                        CHECK (! c->getBounds().toFloat().intersects (a.box), "%s: \"%s\" runs into the control %s",
                               kScenes[scene], a.text.toRawUTF8(), c->getComponentID().toRawUTF8());
            // knob texts stay clear of the knob itself (the cream cap and black skirt, 22 of 31 units of the ring)
            if (! a.inControl)
                for (auto* c : s.panel->getChildren())
                    if (dynamic_cast<juce::Slider*> (c) != nullptr)
                    {
                        const auto b = c->getBounds().toFloat();
                        const float r = b.getWidth() * 0.5f * 22.0f / 31.0f;
                        CHECK (! juce::Rectangle<float> (b.getCentreX() - r, b.getCentreY() - r, 2 * r, 2 * r).intersects (a.box),
                               "%s: \"%s\" runs into the knob %s", kScenes[scene], a.text.toRawUTF8(), c->getComponentID().toRawUTF8());
                    }
        }
        for (auto* c : s.panel->getChildren())
        {
            if (auto* box = dynamic_cast<juce::ComboBox*> (c))
                for (int i = 0; i < box->getNumItems(); ++i)
                    CHECK (widthOf (box->getItemText (i), ZwLookAndFeel::comboFont()) <= ZwLookAndFeel::comboRoom (box->getWidth()),
                           "menu %s entry \"%s\" too wide (%.1f of %.1f)", box->getComponentID().toRawUTF8(), box->getItemText (i).toRawUTF8(),
                           widthOf (box->getItemText (i), ZwLookAndFeel::comboFont()), ZwLookAndFeel::comboRoom (box->getWidth()));
            if (auto* pill = dynamic_cast<ZwPill*> (c))
                for (int i = 0; i < pill->getLabels().size(); ++i)
                    CHECK (widthOf (pill->getLabels()[i], ZwPill::labelFont()) + 12.0f <= pill->widthOfChoice (i),
                           "pill choice \"%s\" too wide", pill->getLabels()[i].toRawUTF8());
            if (auto* b = dynamic_cast<juce::TextButton*> (c))
                CHECK (widthOf (b->getButtonText(), ZwLookAndFeel::buttonFont()) + 16.0f <= (float) b->getWidth(), "button text too wide");
        }
    }

    // ---- the lanes show what plays: the note shown for each voice is the last one it sent
    for (int variant = 0; variant < 3; ++variant)
    {
        Shown s;
        auto& p = s.rig.proc;
        set (p, ZwParams::voiceOnIds[1], 1);
        set (p, ZwParams::model, variant);
        set (p, ZwParams::voiceChannelIds[0], 1);
        set (p, ZwParams::voiceChannelIds[1], 2);
        set (p, ZwParams::voiceChannelIds[2], 3);
        s.open();
        s.rig.head.playing = true;
        int compared = 0, wrong = 0;
        int last[3] = { -1, -1, -1 };
        for (int block = 0; block < 600; ++block)
        {
            const auto out = s.rig.run (256);
            for (auto& o : noteOns (out)) last[o.m.getChannel() - 1] = o.m.getNoteNumber();
            s.panel->refreshNow();
            for (int v = 0; v < 3; ++v)
            {
                if (last[v] < 0) continue;
                static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
                const juce::String want = juce::String (names[last[v] % 12]) + juce::String (last[v] / 12 - 2);
                ++compared;
                wrong += s.panel->laneNote (v) != want ? 1 : 0;
            }
        }
        CHECK (compared > 100 && wrong == 0, "variant %d: %d of %d lane notes differ from what played", variant, wrong, compared);
    }

    // ---- drawing cost: the fixed artwork is a stored picture; only the live areas are redrawn when something changes
    for (float scale : { 1.0f, 2.0f })
    {
        Shown s;
        s.rig.proc.setZoom (scale > 1.5f ? 4 : 1);
        s.rig.play (48000);
        s.open();
        juce::Image img (juce::Image::ARGB, s.ed->getWidth(), s.ed->getHeight(), true);
        auto timeIt = [&] (const std::vector<juce::Rectangle<int>>& areas, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                if (areas.empty())
                {
                    juce::Graphics g (img);
                    s.ed->paintEntireComponent (g, true);
                }
                for (const auto& a : areas)
                {
                    juce::Graphics g (img);
                    g.reduceClipRegion (a.toFloat().transformedBy (juce::AffineTransform::scale (scale)).getSmallestIntegerContainer());
                    s.ed->paintEntireComponent (g, true);
                }
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        const auto live = ZwervenPanel::liveAreas();
        std::vector<juce::Rectangle<int>> everything, usual;
        for (const auto& a : live) everything.push_back (a);
        // the usual update while Logic plays: the lanes, the loop position and the Y level
        usual.push_back (live[0]);
        usual.push_back (live[1]);
        usual.push_back (live[7]);
        auto& backdrop = s.panel->getBackdrop();
        backdrop.setBufferedToImage (false);
        timeIt ({}, 3);
        const double whole = timeIt ({}, 20);
        backdrop.setBufferedToImage (true);
        timeIt (everything, 3);
        const double most = timeIt (everything, 40);
        const double tick = timeIt (usual, 40);
        std::printf ("::notice title=panel drawing::size %.0f%%: usual update %.2f ms, every live part %.2f ms, whole panel %.2f ms\n",
                     scale * 100.0f, tick, most, whole);
        CHECK (tick < 0.35 * whole, "size %.0f%%: the usual update (%.2f ms) is much lighter than the whole panel (%.2f ms)", scale * 100.0f, tick, whole);
        CHECK (most < 0.8 * whole, "size %.0f%%: every live part (%.2f ms) is lighter than the whole panel (%.2f ms)", scale * 100.0f, most, whole);
        CHECK (tick < 8.0, "size %.0f%%: the usual update takes %.2f ms (limit 8 ms)", scale * 100.0f, tick);
    }
}

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto write = [&] (Shown& s, const juce::String& name)
    {
        const auto image = s.ed->createComponentSnapshot (s.ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream os (dir.getChildFile (name));
        os.setPosition (0); os.truncate();
        png.writeImageToStream (image, os);
        std::printf ("wrote %s\n", dir.getChildFile (name).getFullPathName().toRawUTF8());
    };
    for (int scene = 0; scene < (int) juce::numElementsInArray (kScenes); ++scene)
    {
        Shown s;
        arrange (s, scene);
        s.rig.proc.setZoom (4);
        s.open();
        write (s, juce::String ("panel-") + kScenes[scene] + ".png");
    }
    for (int z : { 0, 1 })
    {
        Shown s;
        arrange (s, 1);
        s.rig.proc.setZoom (z);
        s.open();
        write (s, "panel-size-" + juce::String (juce::roundToInt (Processor::kZooms[z] * 100.0f)) + ".png");
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    bool writeGolden = false;
    juce::File goldenDir (ZWERVEN_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--write-golden") writeGolden = true;
        if (juce::String (argv[i]) == "--snapshot" && i + 1 < argc)
        {
            writeSnapshots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[i + 1]));
            return 0;
        }
    }
    testControlList (goldenDir, writeGolden);
    if (writeGolden) return 0;
    testFlags();
    testMidiPath();
    testFuzz (12345);
    testState();
    testLearn();
    testPanel();
    std::printf ("plugin checks: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
