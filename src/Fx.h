#pragma once
#include "Dsp.h"
#include <array>

struct FxParams
{
    bool  fltOn = true, fltKey = true, fltPost = false;
    int   fltType = 3;
    float fltCut = 1800.0f, fltRes = 0.64f;

    bool  drvOn = true; int drvType = 0;
    float drvDb = 18.0f, drvHp = 120.0f;

    bool  flgOn = true, flgTune = false;
    float flgTimeMs = 16.6f, flgFb = -0.72f, flgMix = 0.5f;

    bool  chOn = true; float chDepth = 0.4f, chMix = 0.4f;
    bool  ottOn = true; float ottDepth = 0.6f, ottTime = 0.35f;
    bool  clipOn = true; float clipCeilDb = -0.3f, eqFreq = 2600.0f, eqGainDb = -3.0f;

    float noteHz = 73.4f;
};

// Mono in -> stereo out effect chain:
// [Filter] -> Drive (4x OS) -> post HP -> [Filter] -> Flanger -> Chorus -> OTT -> tame EQ -> soft clip
class FxChain
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    void process (const FxParams& p, const float* monoIn, const float* cutoffMul,
                  float* outL, float* outR, int num);

private:
    double sr = 48000.0;
    int maxBlock = 512;

    // filter
    dsp::Svf svf;
    dsp::DelayLine comb;
    float combLp = 0.0f;
    float filterSample (const FxParams& p, float x, float mul);

    // drive
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    juce::AudioBuffer<float> monoBuf;
    dsp::Biquad postHp;

    // flanger
    std::array<dsp::DelayLine, 2> flg;
    std::array<float, 2> flgFbState {};
    double flgLfo = 0.0;
    dsp::Smoother flgTimeS;

    // chorus
    std::array<dsp::DelayLine, 2> ch;
    std::array<double, 3> chLfo {};

    // OTT
    struct Band
    {
        float env = -120.0f;
        float attCoef = 0.0f, relCoef = 0.0f;
    };
    using LR = juce::dsp::LinkwitzRileyFilter<float>;
    LR lp1, hp1, lp2, hp2, ap2;
    std::array<Band, 3> bands;
    float ottTimeCached = -1.0f;
    void updateOttTimes (float timeParam);

    // EQ
    std::array<dsp::Biquad, 2> tame;
    float eqF = -1.0f, eqG = 1.0f;
};

// Distortion on the whole output (main + sub), 4x oversampled.
class MasterDist
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    // type: 0 soft, 1 hard, 2 crush
    void process (float* L, float* R, int num, int type, float driveDb, float toneHz, float mix);
private:
    double sr = 48000.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    juce::AudioBuffer<float> buf;
    std::array<float, 2> lp {}, hold {};
    int holdCount = 0;
};
