#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"
#include "Engine.h"
#include "Fx.h"
#include "Riddimize.h"
#include "Updater.h"

class RiddimProcessor : public juce::AudioProcessor,
                        public juce::ChangeBroadcaster,
                        private juce::Timer
{
public:
    RiddimProcessor();
    ~RiddimProcessor() override;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RIDDIMIZER"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    Updater updater;

    // ---- sample
    void loadSampleAsync (const juce::File& f);
    bool loadSampleSync (const juce::File& f);         // used by tests
    std::shared_ptr<const SampleData> getSample() const { return uiSample; }
    void browseSample (int delta);                     // next / previous file in the same folder
    juce::String getFolderPosition() const;            // e.g. "3/12"

    // ---- offline render for drag & drop (0..3 = fills, 4 = one pattern loop)
    juce::File renderToWav (int what);
    juce::AudioBuffer<float> renderOffline (int what, bool applyOutputGain);
    void updateLevelMatchNow();   // renders one pattern silently and sets the level
    static juce::String renderName (int what);
    juce::String getLastError() const { return lastError; }
    bool isAnalysing() const { return analysing; }

    // ---- RIDDIMIZE + history + A/B
    void riddimizeNow();
    void historyStep (int delta);
    juce::String getPatchName() const;
    juce::uint32 getSeed() const { return seed; }
    RiddimLocks locks;
    void selectAB (int slot);
    int  getABSlot() const { return abSlot; }

    // ---- GUI helpers
    void setGuiFill (int fill, bool down);
    int   getCurrentStep() const { return engine.currentStep(); }
    float getCurrentScan() const { return engine.currentScan(); }
    float getPeak (int ch) const { return peak[(size_t) ch].load(); }
    float getLevelMatchDb() const { return learnedDb.load(); }
    bool  isLearningLevel() const { return learning.load(); }
    void  relearnLevel() { relearn.store (true); }

private:
    Engine engine;
    FxChain fx;
    juce::dsp::LinkwitzRileyFilter<float> mainHp;
    MasterDist mdist;
    float mainHpFreq = -1.0f;

    static constexpr int kChunk = 256;
    juce::AudioBuffer<float> work;   // 0 main, 1 sub, 2 cutoffMul, 3 L, 4 R
    double sr = 48000.0;

    // sample hand-off (message thread -> audio thread)
    std::shared_ptr<const SampleData> uiSample, pending, current, retired;
    juce::SpinLock swapLock;
    void pushToAudio (std::shared_ptr<const SampleData> s);
    void timerCallback() override;
    std::atomic<bool> analysing { false };
    juce::String lastError;

    // GUI fills
    std::atomic<int> guiFills { 0 };
    int appliedGuiFills = 0;

    // level match: learn the loudness of a new patch while notes play, then freeze it
    std::atomic<bool> relearn { true }, learning { false };
    std::atomic<float> learnedDb { 0.0f };
    double lastParamHash = 0.0; int paramsStableTicks = 0;
    double soundParamHash() const;
    float appliedLevelDb = 0.0f;
    std::atomic<double> lastBpm { 140.0 };
    std::array<std::atomic<float>, 2> peak { 0.0f, 0.0f };

    // patch identity
    juce::uint32 seed = 427;
    std::vector<juce::ValueTree> history;
    int historyPos = -1;
    std::array<juce::ValueTree, 2> abSlots;
    int abSlot = 0;

    struct OutParams
    {
        float xover = 120.0f, outDb = 0.0f;
        bool autoLvl = true, mainOn = true, subOn = true;
        bool mdOn = false; int mdType = 0; float mdDrive = 12.0f, mdTone = 20000.0f, mdMix = 1.0f;
    };
    void readParams (EngineParams&, FxParams&, OutParams&) const;
    float pf (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    float pf (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }

    JUCE_DECLARE_WEAK_REFERENCEABLE (RiddimProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RiddimProcessor)
};
