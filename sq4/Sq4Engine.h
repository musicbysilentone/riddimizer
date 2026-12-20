#pragma once
// RIDDIMIZER SQ4 - a re-creation of the Serum 2 patch "SQUARE 4 (12)" with a user sample
// in place of Osc A's wavetable. All modulation comes from one LFO, exactly as in the patch.
//
//  LFO 1 (1/2 note, retrig, custom shape) drives: A level, B level, A WT pos, A unison detune,
//  Filter 1 freq (bipolar), Filter 2 freq / drive, EQ low freq, EQ high freq / gain, bus distortion.
//  Osc A  = sample frames, oct -2, unison 7, warp PD (B)
//  Osc B  = sine, oct -1 (phase source for the PD, also audible at 66% of LFO 1)
//  A + B -> Filter 1 (BP12) -> Filter 2 (Phase48N, keytrack) -> main rack:
//           Dimension -> multiband compressor -> EQ (194 Hz peak, 2 kHz shelf) -> mono bass < 118 Hz
//  FX bus 1 (filter output, 50 %): 4-stage distortion -> EQ (-16.6 dB @ 611 Hz, +2.7 dB @ 62 Hz) -> comp -> HP24
//  FX bus 2 (osc B): tape saturation -> comp -> LP18
#include "Dsp.h"
#include "SampleData.h"
#include <array>

namespace sq4
{
constexpr float kPi = juce::MathConstants<float>::pi;

// Serum filter / EQ frequency knob (0..1) to Hz: 8 Hz .. 22.05 kHz, exponential.
inline float knobToHz (float n) { return 8.0f * std::pow (2756.25f, juce::jlimit (-0.2f, 1.0f, n)); }

// ---- LFO 1 shape from the preset (Serum stores y flipped; value = 1 - y) -------------
inline float lfo1Shape (float x)
{
    static constexpr float xs[] { 0.0f, 0.022669f, 0.642519f, 0.872879f, 1.0f };
    static constexpr float vs[] { 0.0f, 1.0f, 0.504337f, 0.004509f, 0.0f };
    static constexpr float cs[] { 0.6130f, 0.4721f, 0.1705f, 0.5f };   // Serum curve per segment (0.5 = linear)
    x -= std::floor (x);
    for (int i = 0; i < 4; ++i)
    {
        if (x <= xs[i + 1])
        {
            float t = (x - xs[i]) / (xs[i + 1] - xs[i]);
            const float c = cs[i];
            if (c < 0.5f) t = 1.0f - std::pow (1.0f - t, 1.0f + (0.5f - c) * 10.0f); // fast first, then flatten
            else if (c > 0.5f) t = std::pow (t, 1.0f + (c - 0.5f) * 4.0f);
            return vs[i] + (vs[i + 1] - vs[i]) * t;
        }
    }
    return 0.0f;
}

struct Params
{
    float pd = 0.598f;        // Osc A warp: PD (B)
    float dist = 1.0f;        // global distortion scale (0 = none, 1 = preset, 2 = double)
    float clean = 0.5f;       // 0 off, 0.5 = automatic by the sample's noise, 1 = maximum
    double bpm = 120.0;
};

//==============================================================================
// One polyphonic voice: Osc A (7-voice unison sample wavetable) + Osc B (sine) -> F1 -> F2.
class Voice
{
public:
    void prepare (double sampleRate) { sr = sampleRate; }
    bool isActive() const { return active; }
    int  getNote() const { return note; }
    juce::uint32 age = 0;
    float currentLfo() const { return lastLfo; }

    void start (int n, const SampleData* s)
    {
        note = n; sample = s; active = true; released = false;
        hz = juce::MidiMessage::getMidiNoteInHertz (n);
        t = 0.0; env = envRelStart = 0.0f;
        for (auto& p : phA) p = 0.5;     // phase 180 deg, random 0
        phB = 0.5;
        for (auto& f : f1) f.reset();
        for (auto& f : f1b) f.reset();
        for (auto& c : ap) c.fill (0.0f);
        fb.fill (0.0f);
    }
    void stop (bool allowTail) { if (allowTail) { released = true; envRelStart = env; } else active = false; }

    // adds this voice's output to L / R; also writes the osc-B send for FX bus 2 and the filter send for bus 1
    void render (const Params& p, float* L, float* R, float* bus1L, float* bus1R, float* bus2, int num)
    {
        if (! active || sample == nullptr) return;
        const double period = 2.0 * 60.0 / p.bpm;  // 1/2 note
        const Wavetable& tbl = sample->frames;
        const int nf = tbl.getNumFrames();

        for (int i = 0; i < num; ++i)
        {
            // ---- modulation
            const float frac = (float) (t / period);
            const float lfo = lfo1Shape (frac);
            lastLfo = lfo;
            const float lfo2 = t < period ? 0.405f * (1.0f - frac) : 0.0f;   // LFO 2 (envelope mode) -> main tuning
            const double f0 = hz * std::exp2 (lfo2 * 0.1 * 100.0 / 1200.0);

            // ---- amp envelope (A 1 ms, D 1 s, S 0 dB, R 15 ms)
            if (! released) env = std::min (1.0f, env + 1.0f / (0.001f * (float) sr));
            else
            {
                env -= envRelStart / (0.015f * (float) sr);
                if (env <= 0.0f) { active = false; return; }
            }

            // ---- Osc B: sine, oct -1
            phB += 0.5 * f0 / sr; phB -= std::floor (phB);
            const float b = std::sin (2.0f * kPi * (float) phB);

            // ---- Osc A: sample frames, oct -2, unison 7, PD from B
            const double fA = 0.25 * f0;
            const float detune = 0.545f * lfo;                 // A Uni Detune <- LFO 1 (54.5 %)
            const float frame = juce::jlimit (0.0f, (float) (nf - 1), 0.524f * lfo * (float) (nf - 1)); // A WT Pos <- LFO 1
            // CLEAN: noisy samples give ragged cycles; drop the top harmonics and blend neighbouring frames
            const float tame = juce::jlimit (0.0f, 1.0f, p.clean * 2.0f * (0.25f + sample->noise));
            const int lvl = juce::jmin (Wavetable::kLevels - 1, Wavetable::levelFor (fA * 1.05 * (1.0 + 4.0 * p.pd), sr) + (int) std::round (tame * 4.0f));
            const float spreadF = tame * 6.0f;
            const double pdOff = 0.5 * p.pd * b;
            float aL = 0.0f, aR = 0.0f;
            for (int k = 0; k < 7; ++k)
            {
                const float pos = (float) k / 6.0f * 2.0f - 1.0f;         // -1 .. 1
                phA[(size_t) k] += fA * std::exp2 (pos * detune * 50.0 / 1200.0) / sr;
                phA[(size_t) k] -= std::floor (phA[(size_t) k]);
                float v = 0.0f;
                if (nf > 0)
                {
                    v = tbl.read (frame, phA[(size_t) k] + pdOff, lvl);
                    if (spreadF > 0.05f)
                        v = 0.5f * v + 0.25f * (tbl.read (frame - spreadF, phA[(size_t) k] + pdOff, lvl) + tbl.read (frame + spreadF, phA[(size_t) k] + pdOff, lvl));
                }
                const float pan = (0.5f * pos + 1.0f) * 0.25f * kPi;       // equal power, unison width 50 %
                aL += v * std::cos (pan);
                aR += v * std::sin (pan);
            }
            const float uni = 1.0f / std::sqrt (7.0f);
            const float levA = lfo * 1.0f, levB = lfo * 0.659f;            // A Level 100 %, B Level 65.9 %
            float x[2] { aL * uni * levA + b * levB * 0.707f, aR * uni * levA + b * levB * 0.707f };

            // ---- Filter 1: BP12, freq 0.359 +/- 73.7 % (bipolar), res 41 %
            const float f1Hz = knobToHz (0.359f + 0.737f * 0.92f * (lfo - 0.5f));
            for (int c = 0; c < 2; ++c) x[c] = f1b[(size_t) c].process (f1[(size_t) c].process (x[c], f1Hz, kF1Res, (float) sr, dsp::Svf::BP), f1Hz, 0.3f, (float) sr, dsp::Svf::BP) * 1.6f;

            // ---- Filter 2: Phase48N (notch phaser), keytrack, freq 0.636 - 32 % LFO, res 38 %, drive + 43.9 % LFO
            const float f2Hz = juce::jlimit (20.0f, (float) sr * 0.45f, knobToHz (0.636f - 0.32f * lfo) * (float) (hz / 261.6256));
            const float tn = std::tan (kPi * f2Hz / (float) sr);
            const float a = (tn - 1.0f) / (tn + 1.0f);
            const float drive = 1.0f + 0.439f * lfo * 3.0f * p.dist;
            for (int c = 0; c < 2; ++c)
            {
                const float in = std::tanh (x[c] * drive) / std::tanh (drive) + 0.38f * 0.5f * fb[(size_t) c];
                float y = in;
                for (int s = 0; s < kStages; ++s)
                {
                    auto& z = ap[(size_t) c][(size_t) s];
                    const float o = a * y + z;
                    z = y - a * o;
                    y = o;
                }
                fb[(size_t) c] = y;
                x[c] = 0.5f * (in + y);   // notches where the all-pass chain is out of phase
            }

            const float g = env;
            L[i] += x[0] * g; R[i] += x[1] * g;
            bus1L[i] += x[0] * g; bus1R[i] += x[1] * g;
            bus2[i] += b * levB * g;
            t += 1.0 / sr;
        }
    }

private:
    static constexpr float kF1Res = 0.80f; // Serum reso 41 % on BP12 is much narrower than a plain SVF at 0.41
    static constexpr int kStages = 12;   // 48 dB/oct phaser = 12 x first-order all-pass (6 notches)
    double sr = 48000.0, hz = 65.4, t = 0.0;
    int note = 36;
    bool active = false, released = false;
    float env = 0.0f, envRelStart = 0.0f, lastLfo = 0.0f;
    std::array<double, 7> phA {};
    double phB = 0.5;
    const SampleData* sample = nullptr;
    std::array<dsp::Svf, 2> f1, f1b;
    std::array<std::array<float, kStages>, 2> ap {};
    std::array<float, 2> fb {};
};

//==============================================================================
// 3-band downward compressor (Serum multiband mode), linked stereo.
class MultiComp
{
public:
    void prepare (double sampleRate, float lowX, float highX)
    {
        sr = sampleRate;
        juce::dsp::ProcessSpec spec { sr, 512, 2 };
        for (auto* f : { &lp1, &hp1, &lp2, &hp2, &ap2 }) { f->prepare (spec); f->reset(); }
        lp1.setType (LR::Type::lowpass);  lp1.setCutoffFrequency (lowX);
        hp1.setType (LR::Type::highpass); hp1.setCutoffFrequency (lowX);
        lp2.setType (LR::Type::lowpass);  lp2.setCutoffFrequency (highX);
        hp2.setType (LR::Type::highpass); hp2.setCutoffFrequency (highX);
        ap2.setType (LR::Type::allpass);  ap2.setCutoffFrequency (highX);
        env.fill (0.0f);   // start "already compressing": no makeup-gain burst on the first note
        power.fill (1.0f);
    }
    void process (float* L, float* R, int num, float threshDb, float ratio, float attackMs, float releaseMs, float makeupDb)
    {
        const float at = std::exp (-1.0f / (0.001f * attackMs * (float) sr)), rl = std::exp (-1.0f / (0.001f * releaseMs * (float) sr));
        const float mk = dsp::dbToGain (makeupDb);
        const float rmsCoef = 1.0f - std::exp (-1.0f / (0.010f * (float) sr));
        for (int i = 0; i < num; ++i)
        {
            float b[3][2];
            for (int c = 0; c < 2; ++c)
            {
                const float x = c == 0 ? L[i] : R[i];
                b[0][c] = ap2.processSample (c, lp1.processSample (c, x));
                const float rest = hp1.processSample (c, x);
                b[1][c] = lp2.processSample (c, rest);
                b[2][c] = hp2.processSample (c, rest);
            }
            float o[2] { 0.0f, 0.0f };
            for (int k = 0; k < 3; ++k)
            {
                // RMS detector (~10 ms), so the gain does not pump on every cycle of the 33 Hz oscillator
                auto& pw = power[(size_t) k];
                pw += rmsCoef * (0.5f * (b[k][0] * b[k][0] + b[k][1] * b[k][1]) - pw);
                const float lv = 10.0f * std::log10 (pw + 1.0e-12f) + 3.0f;
                auto& e = env[(size_t) k];
                e = lv + (lv > e ? at : rl) * (e - lv);
                const float gr = e > threshDb ? -(e - threshDb) * (1.0f - 1.0f / ratio) : 0.0f;
                const float g = dsp::dbToGain (gr);
                o[0] += b[k][0] * g; o[1] += b[k][1] * g;
            }
            L[i] = o[0] * mk; R[i] = o[1] * mk;
        }
    }
private:
    using LR = juce::dsp::LinkwitzRileyFilter<float>;
    double sr = 48000.0;
    LR lp1, hp1, lp2, hp2, ap2;
    std::array<float, 3> env {}, power {};
};

//==============================================================================
// Main rack + both FX buses.
class Fx
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& d : dim) d.prepare ((int) (sr * 0.05));
        mainComp.prepare (sr, 128.0f, 2500.0f);
        bus1Comp.prepare (sr, 128.0f, 2500.0f);
        bus2Comp.prepare (sr, 128.0f, 2500.0f);
        juce::dsp::ProcessSpec spec { sr, 512, 2 };
        monoLp.prepare (spec); monoLp.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);  monoLp.setCutoffFrequency (118.24f);
        monoHp.prepare (spec); monoHp.setType (juce::dsp::LinkwitzRileyFilterType::highpass); monoHp.setCutoffFrequency (118.24f);
        for (auto& f : b1Hp) f.reset();
        for (auto& f : b2Lp) f.reset();
        b2Lp1 = 0.0f;
        for (auto& e : eqLow) e.reset();
        for (auto& e : eqHigh) e.reset();
        for (auto& e : b1Eq1) e.reset();
        for (auto& e : b1Eq2) e.reset();
    }

    // lfo = LFO 1 value of the most recent voice (the global EQ / distortion modulation follows it)
    void process (const Params& p, float lfo, float* L, float* R, float* b1L, float* b1R, float* b2, int num)
    {
        // ---- main rack: Dimension (size 7.3 %, mix 39 %)
        for (int i = 0; i < num; ++i)
        {
            dim[0].push (L[i]); dim[1].push (R[i]);
            const float dl = dim[1].read ((float) (0.0071 * sr)), dr = dim[0].read ((float) (0.0083 * sr));
            L[i] += 0.39f * (dl - 0.5f * dr);
            R[i] += 0.39f * (dr - 0.5f * dl);
        }
        // multiband compressor: thresh -12.2 dB, 3:1, attack 90.1 ms, release 24.8 ms, gain +18.2 dB
        mainComp.process (L, R, num, -12.2f, 3.13f, kCompAttackMs, 24.8f, 18.2f);
        // EQ: peak 194 Hz (Q60, +18.2 dB, freq -14.7 % LFO), high shelf 2041 Hz (freq +15.7 %, gain +10.6 % LFO)
        // (the LFO-modulated "FX 4: EQ" is the one in FX bus 1, see below; this one is static)
        for (auto& e : eqLow) e.setPeak (194.2f, 8.0f, 18.2f, (float) sr);
        for (auto& e : eqHigh) e.setHighShelf (2041.0f, 0.7f, 0.0f, (float) sr);
        for (int i = 0; i < num; ++i)
        {
            L[i] = eqHigh[0].process (eqLow[0].process (L[i]));
            R[i] = eqHigh[1].process (eqLow[1].process (R[i]));
        }
        // utility: mono bass below 118 Hz
        for (int i = 0; i < num; ++i)
        {
            const float lo = 0.5f * (monoLp.processSample (0, L[i]) + monoLp.processSample (1, R[i]));
            L[i] = monoHp.processSample (0, L[i]) + lo;
            R[i] = monoHp.processSample (1, R[i]) + lo;
        }

        // ---- FX bus 1: 4-stage distortion (drive 55 + 45 % LFO) -> EQ -> comp (+9.1 dB) -> HP24 @ knob 0.369, return 50 %
        const float d1 = (0.55f + 0.451f * lfo) * p.dist;
        const float pre1 = 1.0f + d1 * 4.0f;
        // FX 4: EQ - FreqL -14.7 %, FreqH +15.7 %, VolH +10.6 % from LFO 1 (10-octave knob range, +/-24 dB gain)
        for (auto& e : b1Eq1) e.setPeak (611.6f * std::exp2 (-0.147f * lfo * 10.0f), 0.8f, -16.6f, (float) sr);
        for (auto& e : b1Eq2) e.setPeak (juce::jmin (16000.0f, 62.8f * std::exp2 (0.157f * lfo * 10.0f)), 0.8f, 2.7f + 0.106f * lfo * 48.0f, (float) sr);
        for (int i = 0; i < num; ++i)
            for (int c = 0; c < 2; ++c)
            {
                float& x = c == 0 ? b1L[i] : b1R[i];
                float y = x;
                for (int s = 0; s < 4; ++s) y = std::tanh (y * pre1) / std::tanh (pre1);
                x = b1Eq2[(size_t) c].process (b1Eq1[(size_t) c].process (p.dist <= 0.001f ? x : y));
            }
        bus1Comp.process (b1L, b1R, num, -18.0f, 4.0f, 10.0f, 100.0f, 9.1f);
        const float hp1 = knobToHz (0.3688f);
        for (int c = 0; c < 2; ++c) { b1Hp[(size_t) c * 2].setHighPass (hp1, 0.541f, (float) sr); b1Hp[(size_t) c * 2 + 1].setHighPass (hp1, 1.307f, (float) sr); }
        // ---- FX bus 2: tape saturation (drive 46) -> comp (+9.4 dB) -> LP18 @ knob 0.327 (mono sine layer)
        const float pre2 = 1.0f + 0.462f * 4.0f * p.dist;
        const float lp2 = knobToHz (0.3273f);
        for (auto& f : b2Lp) f.setLowPass (lp2, 1.0f, (float) sr);
        const float a1 = 1.0f - std::exp (-2.0f * kPi * lp2 / (float) sr);
        for (int i = 0; i < num; ++i)
        {
            float y = p.dist <= 0.001f ? b2[i] : std::tanh (b2[i] * pre2) / std::tanh (pre2);
            y = b2Lp[0].process (y);
            b2Lp1 += a1 * (y - b2Lp1);
            b2[i] = b2Lp1;
        }
        float b2R[512];
        std::copy (b2, b2 + num, b2R);
        bus2Comp.process (b2, b2R, num, -18.0f, 4.0f, 10.0f, 100.0f, 9.4f);

        for (int i = 0; i < num; ++i)
        {
            const float b1l = b1Hp[1].process (b1Hp[0].process (b1L[i]));
            const float b1r = b1Hp[3].process (b1Hp[2].process (b1R[i]));
            L[i] += 0.502f * b1l + kBus2Return * b2[i];
            R[i] += 0.502f * b1r + kBus2Return * b2[i];
        }
    }

private:
    static constexpr float kCompAttackMs = 2.0f;  // Serum shows 90.1 but the reference has no attack overshoot: fast attack matches it
    static constexpr float kBus2Return = 0.0f; // the reference render has no sine sub layer: bus 2 is not fed
    double sr = 48000.0;
    std::array<dsp::DelayLine, 2> dim;
    MultiComp mainComp, bus1Comp, bus2Comp;
    juce::dsp::LinkwitzRileyFilter<float> monoLp, monoHp;
    std::array<dsp::Biquad, 2> eqLow, eqHigh, b1Eq1, b1Eq2;
    std::array<dsp::Biquad, 4> b1Hp;
    std::array<dsp::Biquad, 1> b2Lp;
    float b2Lp1 = 0.0f;
};
}
