#include "Fx.h"

namespace
{
    constexpr float kTd[3]     { -24.0f, -22.0f, -26.0f };   // downward thresholds
    constexpr float kWindow[3] { 7.0f, 11.6f, 5.3f };        // gap to the upward threshold (OTT preset)
    constexpr float kMakeup[3] { 9.0f, 7.0f, 9.0f };
    constexpr float kAttMs[3]  { 47.8f, 22.4f, 13.5f };
    constexpr float kRelMs[3]  { 282.0f, 282.0f, 133.0f };
}

void FxChain::prepare (double sampleRate, int block)
{
    sr = sampleRate;
    maxBlock = block;

    comb.prepare ((int) (sr / 20.0) + 8);
    os = std::make_unique<juce::dsp::Oversampling<float>> (1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
    os->initProcessing ((size_t) block);
    monoBuf.setSize (1, block);

    for (auto& d : flg) d.prepare ((int) (sr * 0.05));
    for (auto& d : ch)  d.prepare ((int) (sr * 0.05));
    flgTimeS.prepare ((float) sr, 30.0f);

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) block, 2 };
    for (auto* f : { &lp1, &hp1, &lp2, &hp2, &ap2 }) f->prepare (spec);
    lp1.setType (LR::Type::lowpass);  lp1.setCutoffFrequency (88.3f);
    hp1.setType (LR::Type::highpass); hp1.setCutoffFrequency (88.3f);
    lp2.setType (LR::Type::lowpass);  lp2.setCutoffFrequency (2500.0f);
    hp2.setType (LR::Type::highpass); hp2.setCutoffFrequency (2500.0f);
    ap2.setType (LR::Type::allpass);  ap2.setCutoffFrequency (2500.0f);
    ottTimeCached = -1.0f;
    eqF = -1.0f;
    reset();
}

void FxChain::reset()
{
    svf.reset(); comb.reset(); combLp = 0.0f;
    if (os) os->reset();
    postHp.reset();
    for (auto& d : flg) d.reset();
    for (auto& d : ch) d.reset();
    flgFbState.fill (0.0f);
    for (auto* f : { &lp1, &hp1, &lp2, &hp2, &ap2 }) f->reset();
    for (auto& b : bands) b.env = -120.0f;
    for (auto& t : tame) t.reset();
}

void FxChain::updateOttTimes (float t)
{
    if (std::abs (t - ottTimeCached) < 1.0e-4f) return;
    ottTimeCached = t;
    const float scale = 0.2f + 1.8f * t;
    for (int b = 0; b < 3; ++b)
    {
        bands[(size_t) b].attCoef = std::exp (-1.0f / (0.001f * kAttMs[b] * scale * (float) sr));
        bands[(size_t) b].relCoef = std::exp (-1.0f / (0.001f * kRelMs[b] * scale * (float) sr));
    }
}

float FxChain::filterSample (const FxParams& p, float x, float mul)
{
    if (p.fltType < 3)
        return svf.process (x, p.fltCut * mul, p.fltRes, (float) sr, (dsp::Svf::Mode) p.fltType);

    float fc = p.fltKey ? p.noteHz * juce::jlimit (0.25f, 16.0f, p.fltCut / 440.0f) : p.fltCut;
    fc = juce::jlimit (20.0f, (float) sr * 0.25f, fc * mul);
    const float g = juce::jlimit (0.0f, 0.95f, p.fltRes * 0.95f);
    const float delayed = comb.read ((float) sr / fc);
    combLp += 0.6f * (delayed - combLp);
    const float v = x + g * combLp;
    comb.push (v);
    return v * (1.0f - g * 0.6f);
}

void FxChain::process (const FxParams& p, const float* in, const float* cutoffMul, float* outL, float* outR, int num)
{
    jassert (num <= maxBlock);
    float* m = monoBuf.getWritePointer (0);

    // ---- filter (pre)
    for (int i = 0; i < num; ++i)
        m[i] = (p.fltOn && ! p.fltPost) ? filterSample (p, in[i], cutoffMul[i]) : in[i];

    // ---- drive, 4x oversampled
    if (p.drvOn)
    {
        const float pre = dsp::dbToGain (p.drvDb), comp = dsp::dbToGain (-p.drvDb * 0.6f);
        juce::dsp::AudioBlock<float> blk (monoBuf);
        auto sub = blk.getSubBlock (0, (size_t) num);
        auto up = os->processSamplesUp (sub);
        float* u = up.getChannelPointer (0);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            const float x = u[i] * pre;
            float y;
            switch (p.drvType)
            {
                case 0:  y = std::tanh (x + 0.15f * x * x * (x > 0 ? 1.0f : 0.5f)); break;               // tube
                case 1:  y = (x >= 0 ? 1.0f : -1.0f) * (1.0f - std::exp (-std::abs (x) * 1.5f)); break; // diode
                default: y = std::sin (0.5f * dsp::kPi * juce::jlimit (-8.0f, 8.0f, x)); break;       // fold
            }
            u[i] = y * comp;
        }
        os->processSamplesDown (sub);
        postHp.setHighPass (p.drvHp, 0.707f, (float) sr);
        for (int i = 0; i < num; ++i) m[i] = postHp.process (m[i]);
    }

    // ---- filter (post)
    if (p.fltOn && p.fltPost)
        for (int i = 0; i < num; ++i) m[i] = filterSample (p, m[i], cutoffMul[i]);

    // ---- flanger (mono -> stereo)
    const float flgTarget = p.flgTune ? juce::jlimit (0.5f, 20.0f, 1000.0f / juce::jmax (20.0f, p.noteHz)) : p.flgTimeMs;
    const double lfoInc = 0.25 / sr;
    for (int i = 0; i < num; ++i)
    {
        const float x = m[i];
        float l = x, r = x;
        const float tms = flgTimeS.next (flgTarget);
        if (p.flgOn)
        {
            flgLfo += lfoInc; flgLfo -= std::floor (flgLfo);
            for (int c = 0; c < 2; ++c)
            {
                const float lfo = std::sin (2.0f * dsp::kPi * (float) flgLfo + (float) c * 0.5f * dsp::kPi);
                const float d = tms * 0.001f * (float) sr * (1.0f + 0.1f * lfo);
                const float delayed = flg[(size_t) c].read (d);
                flg[(size_t) c].push (x + p.flgFb * std::tanh (delayed));
                const float o = x * (1.0f - p.flgMix) + p.flgMix * 0.5f * (x + delayed);
                (c == 0 ? l : r) = o;
            }
        }
        outL[i] = l; outR[i] = r;
    }

    // ---- chorus
    if (p.chOn && p.chMix > 0.001f)
    {
        static constexpr float base[3] { 8.0f, 12.0f, 16.0f };
        static constexpr double rates[3] { 0.31, 0.47, 0.73 };
        for (int i = 0; i < num; ++i)
        {
            for (int v = 0; v < 3; ++v) { chLfo[(size_t) v] += rates[v] / sr; chLfo[(size_t) v] -= std::floor (chLfo[(size_t) v]); }
            for (int c = 0; c < 2; ++c)
            {
                float& s = c == 0 ? outL[i] : outR[i];
                ch[(size_t) c].push (s);
                float wet = 0.0f;
                for (int v = 0; v < 3; ++v)
                {
                    const float ph = 2.0f * dsp::kPi * (float) chLfo[(size_t) v] + (float) c * 0.5f * dsp::kPi + (float) v * 2.094f;
                    wet += ch[(size_t) c].read ((base[v] + p.chDepth * 4.0f * std::sin (ph)) * 0.001f * (float) sr);
                }
                s = s * (1.0f - 0.5f * p.chMix) + wet * (1.0f / 3.0f) * p.chMix;
            }
        }
    }

    // ---- OTT
    if (p.ottOn && p.ottDepth > 0.001f)
    {
        updateOttTimes (p.ottTime);
        for (int i = 0; i < num; ++i)
        {
            float bl[3][2];
            for (int c = 0; c < 2; ++c)
            {
                const float x = c == 0 ? outL[i] : outR[i];
                const float lo = ap2.processSample (c, lp1.processSample (c, x));
                const float rest = hp1.processSample (c, x);
                bl[0][c] = lo;
                bl[1][c] = lp2.processSample (c, rest);
                bl[2][c] = hp2.processSample (c, rest);
            }
            float wet[2] { 0.0f, 0.0f }, dry[2] { 0.0f, 0.0f };
            for (int b = 0; b < 3; ++b)
            {
                auto& bd = bands[(size_t) b];
                const float lv = dsp::gainToDb (std::max (std::abs (bl[b][0]), std::abs (bl[b][1])));
                bd.env = lv + (lv > bd.env ? bd.attCoef : bd.relCoef) * (bd.env - lv);
                const float td = kTd[b], tu = td - kWindow[b];
                float g = 0.0f;
                if (bd.env > td) g -= (bd.env - td) * (1.0f - 1.0f / 40.0f);
                else if (bd.env < tu && bd.env > -60.0f) g += std::min ((tu - bd.env) * 0.75f, 24.0f);
                const float lin = dsp::dbToGain (g + kMakeup[b]);
                for (int c = 0; c < 2; ++c) { wet[c] += bl[b][c] * lin; dry[c] += bl[b][c]; }
            }
            outL[i] = dry[0] + p.ottDepth * (wet[0] - dry[0]);
            outR[i] = dry[1] + p.ottDepth * (wet[1] - dry[1]);
        }
    }

    // ---- tame EQ + clip
    if (std::abs (p.eqFreq - eqF) > 0.5f || std::abs (p.eqGainDb - eqG) > 0.01f)
    {
        eqF = p.eqFreq; eqG = p.eqGainDb;
        for (auto& t : tame) t.setPeak (eqF, 1.4f, eqG, (float) sr);
    }
    const float ceil = dsp::dbToGain (p.clipCeilDb);
    for (int i = 0; i < num; ++i)
    {
        float l = tame[0].process (outL[i]), r = tame[1].process (outR[i]);
        if (p.clipOn) { l = ceil * std::tanh (l / ceil); r = ceil * std::tanh (r / ceil); }
        outL[i] = l; outR[i] = r;
    }
}

//==============================================================================
void MasterDist::prepare (double sampleRate, int maxBlock)
{
    sr = sampleRate;
    os = std::make_unique<juce::dsp::Oversampling<float>> (2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
    os->initProcessing ((size_t) maxBlock);
    buf.setSize (2, maxBlock);
    reset();
}

void MasterDist::reset()
{
    if (os) os->reset();
    lp.fill (0.0f); hold.fill (0.0f); holdCount = 0;
}

void MasterDist::process (float* L, float* R, int num, int type, float driveDb, float toneHz, float mix)
{
    buf.copyFrom (0, 0, L, num);
    buf.copyFrom (1, 0, R, num);
    const float pre = dsp::dbToGain (driveDb), comp = dsp::dbToGain (-driveDb * 0.55f);

    if (type == 2)
    {
        // bit / sample-rate crush at the base rate
        const float amt = juce::jlimit (0.0f, 1.0f, driveDb / 36.0f);
        const float levels = std::pow (2.0f, 14.0f - 11.0f * amt);
        const int step = 1 + (int) (amt * 15.0f);
        for (int i = 0; i < num; ++i)
        {
            if (holdCount <= 0)
            {
                for (int c = 0; c < 2; ++c)
                {
                    const float x = juce::jlimit (-1.0f, 1.0f, buf.getSample (c, i) * (1.0f + amt * 2.0f));
                    hold[(size_t) c] = std::round (x * levels) / levels;
                }
                holdCount = step;
            }
            --holdCount;
            buf.setSample (0, i, hold[0]);
            buf.setSample (1, i, hold[1]);
        }
    }
    else
    {
        juce::dsp::AudioBlock<float> blk (buf);
        auto sub = blk.getSubBlock (0, (size_t) num);
        auto up = os->processSamplesUp (sub);
        for (size_t c = 0; c < up.getNumChannels(); ++c)
        {
            float* u = up.getChannelPointer (c);
            for (size_t i = 0; i < up.getNumSamples(); ++i)
            {
                const float x = u[i] * pre;
                u[i] = (type == 0 ? std::tanh (x) : juce::jlimit (-1.0f, 1.0f, x)) * comp;
            }
        }
        os->processSamplesDown (sub);
    }

    // tone (1-pole low-pass) + dry/wet
    const float a = 1.0f - std::exp (-2.0f * dsp::kPi * juce::jlimit (200.0f, (float) sr * 0.45f, toneHz) / (float) sr);
    const bool toneOn = toneHz < 19500.0f;
    for (int i = 0; i < num; ++i)
    {
        for (int c = 0; c < 2; ++c)
        {
            float w = buf.getSample (c, i);
            if (toneOn) { lp[(size_t) c] += a * (w - lp[(size_t) c]); w = lp[(size_t) c]; }
            float& d = c == 0 ? L[i] : R[i];
            d = d + mix * (w - d);
        }
    }
}
