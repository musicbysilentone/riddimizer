#pragma once
#include "Dsp.h"
#include "Params.h"
#include "SampleData.h"
#include <array>
#include <atomic>

// Per-block parameter snapshot (plain values, read once per block).
struct EngineParams
{
    int   mode = 1, copies = 4, rate = 2, length = 12, shape = 0, target = 0, subOct = -1;
    float scan = 0.38f, spread = 22.0f, detune = 6.0f, grainMs = 40.0f, fm = 0.35f, ratio = 2.0f, fold = 0.2f;
    float subLevelDb = -4.0f, subShape = 0.0f;
    bool  subFollow = true, retrig = true;
    float swing = 0.54f, gate = 0.82f, depth = 0.6f, amtCut = 0.3f, amtFm = 0.15f;
    std::array<bool,  kMaxSteps> stepOn {};
    std::array<float, kMaxSteps> stepVal {};
    float wub = 0.5f, flow = 0.5f;
};

struct HostTime
{
    double bpm = 140.0, ppq = 0.0;
    bool playing = false;
};

// Fill IDs (MIDI notes 24..27 or GUI buttons).
enum Fill { FillGunshot = 0, FillStop, FillReverse, FillBend, kNumFills };
inline constexpr int kFillBaseNote = 24;

// Mono riddim voice: sample engines + sub + rhythm sequencer + fills.
// Writes the main signal, the sub signal and a per-sample cutoff multiplier.
class Engine
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    void setSample (const SampleData* s) noexcept { sample = s; }

    void noteOn (int note, float velocity);
    void noteOff (int note);
    void pitchBend (int value14bit);
    void allNotesOff();
    void setFill (int fill, bool down);

    void render (const EngineParams& p, const HostTime& host, int hostOffset,
                 float* main, float* sub, float* cutoffMul, int start, int num);

    // For the GUI
    int   currentStep() const noexcept       { return uiStep.load(); }
    float currentScan() const noexcept       { return uiScan.load(); }
    float currentNoteHz() const noexcept     { return (float) noteHz; }
    bool  isStopped() const noexcept         { return fillDown[FillStop]; }

private:
    double sr = 48000.0;
    const SampleData* sample = nullptr;

    // notes (mono, last-note priority)
    std::vector<int> held;
    int    note = 38;
    double noteHz = 73.42;
    float  bendSemis = 0.0f, wheelRange = 12.0f;
    bool   gateHeld = false;
    double beatsSinceNote = 0.0;

    // fills
    std::array<bool, kNumFills> fillDown {};
    double gunT = 10.0;   // seconds since gunshot trigger
    double bendT = 0.0;   // seconds the bend fill has been held
    float  fillBend = 0.0f;

    // oscillator state
    static constexpr int kMaxCopies = 8;
    std::array<double, kMaxCopies> phase {};
    double modPhase = 0.0;
    struct Grain { double pos = 0.0; int age = 0, len = 1; bool active = false; };
    std::array<std::array<Grain, 2>, kMaxCopies> grains {};
    juce::Random rng { 1234 };

    // envelopes
    float amp = 0.0f, subAmp = 0.0f, stopGain = 1.0f;
    dsp::Smoother scanS, fmS, foldS;
    double subPhase = 0.0;

    std::atomic<int>   uiStep { 0 };
    std::atomic<float> uiScan { 0.0f };

    void restartNote();
    float renderGrain (const EngineParams& p, double freq, float scan, float fmAmt, int copies, int dir);
};
