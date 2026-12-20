#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Sq4Engine.h"

namespace sq4id
{
    inline constexpr const char* pd   = "pd";
    inline constexpr const char* dist = "dist";
    inline constexpr const char* out  = "out";
    inline constexpr const char* clean = "clean";
}

class Sq4Processor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Timer
{
public:
    Sq4Processor();
    ~Sq4Processor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RIDDIMIZER SQ4"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.3; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // sample
    void loadSampleAsync (const juce::File&);
    bool loadSampleSync (const juce::File&);
    void browseSample (int delta);
    std::shared_ptr<const SampleData> getSample() const { return uiSample; }
    bool isAnalysing() const { return analysing; }
    juce::String getLastError() const { return lastError; }

    // result preview: an offline C2 render of the current sample + settings
    static constexpr int kPreviewNote = 48; // C2 (Serum / Ableton naming, middle C = C3)
    juce::AudioBuffer<float> renderNote (int note, double noteSeconds, double tailSeconds) const;
    const juce::AudioBuffer<float>& getResult() const { return result; }
    juce::File resultToWav();
    void updateResultNow();
    void preview (bool down);
    float getPeak() const { return peak.load(); }

private:
    std::array<sq4::Voice, 8> voices;
    sq4::Fx fx;
    double sr = 48000.0;
    juce::uint32 ageCounter = 0;
    juce::AudioBuffer<float> work;     // 0 L, 1 R, 2 bus1 L, 3 bus1 R, 4 bus2
    std::atomic<float> peak { 0.0f };
    std::atomic<int> previewState { 0 }; // 1 = start, 2 = stop
    bool previewHeld = false;

    std::shared_ptr<const SampleData> uiSample, pending, current, retired;
    juce::SpinLock swapLock;
    std::atomic<bool> analysing { false };
    juce::String lastError;
    void pushToAudio (std::shared_ptr<const SampleData>);

    juce::AudioBuffer<float> result;
    double lastHash = -1.0; int stableTicks = 0; bool resultDirty = true;
    void timerCallback() override;

    sq4::Params readParams (double bpm) const;
    void noteOn (int n);
    void noteOff (int n);
    float lastLfo = 0.0f;

    JUCE_DECLARE_WEAK_REFERENCEABLE (Sq4Processor)
};
