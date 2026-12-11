// The Zwerven plugin: an AU MIDI effect (type aumi) for Logic's MIDI FX slot. No audio.
// The wrapper hands the engine the song position, the control values and the incoming notes; the engine hands notes
// and CC back. Everything else arriving on the MIDI input is passed on unchanged.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <zwerven/Engine.h>
#include <atomic>

// What the panel shows (written by the audio thread, read by the panel).
struct ZwervenDisplay
{
    std::atomic<uint32_t> seq { 0 };        // odd while being written
    zwerven::Display d;                     // guarded by seq
    std::atomic<int> bpm10 { 1200 };

    bool read (zwerven::Display& out) const;   // false if it was being written (try again next frame)
    void write (const zwerven::Display& in);
};

class ZwervenAudioProcessor final : public juce::AudioProcessor
{
public:
    ZwervenAudioProcessor();
    ~ZwervenAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Zwerven"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }
    const ZwervenDisplay& getDisplay() const { return display; }

    // The panel's zoom (saved with the project). Index into kZooms.
    static constexpr int kNumZooms = 5;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
    static constexpr int kDefaultZoom = 1;
    int getZoom() const { return zoom.load(); }
    void setZoom (int z) { zoom = juce::jlimit (0, kNumZooms - 1, z); }

    // Learn (message thread). Start fills the Learned slot shown in Scale; otherwise it first moves Scale to the first
    // empty slot (Learned 1 if all four are full). The slot is fixed until Learn stops.
    void setLearning (bool on);
    bool isLearning() const { return learnWanted.load() >= 0; }
    // A learned slot as last published by the audio thread (numDegrees 0 = empty).
    zwerven::ScaleData savedLearned (int slot) const;

    // For the check program: the locked Deja Vu loops as last published by the audio thread.
    zwerven::LoopSnapshot savedLoop (bool tSection) const;

private:
    juce::AudioProcessorValueTreeState apvts;
    zwerven::Engine engine;                 // used by the audio thread only
    juce::MidiBuffer out;
    std::atomic<bool> pendingReset { false };
    std::atomic<int> zoom { kDefaultZoom };
    double sampleRate = 48000.0;
    double lastBpm = 120.0;
    ZwervenDisplay display;

    // Locked loops: the audio thread publishes them; a loaded project hands them over. Guarded by loopLock.
    juce::SpinLock loopLock;
    zwerven::LoopSnapshot publishedLoop[2];         // [0] t, [1] X
    zwerven::LoopSnapshot incomingLoop[2];
    bool incomingPending = false;

    // Learned scales, the same way. Guarded by loopLock.
    zwerven::ScaleData publishedLearned[zwerven::kNumLearnedScales];
    zwerven::ScaleData incomingLearned[zwerven::kNumLearnedScales];
    bool incomingLearnedPending = false;
    std::atomic<int> learnWanted { -1 };            // the slot being learned, -1 off

    static constexpr int kMaxInNotes = 512;
    zwerven::InNote inNotes[kMaxInNotes];

    void process (juce::MidiBuffer& midi, int numSamples, bool bypassed);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZwervenAudioProcessor)
};
