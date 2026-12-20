#pragma once
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <cmath>

namespace dsp
{
constexpr float kPi = juce::MathConstants<float>::pi;

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

// Fractional delay line with linear interpolation.
class DelayLine
{
public:
    void prepare (int maxSamples)
    {
        int n = 1;
        while (n < maxSamples + 4) n <<= 1;
        buf.assign ((size_t) n, 0.0f);
        mask = n - 1;
        w = 0;
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); }
    void push (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }
    // delay in samples, >= 1
    float read (float d) const noexcept
    {
        d = juce::jlimit (1.0f, (float) (mask - 2), d);
        const float pos = (float) w - d;
        const int i = (int) std::floor (pos);
        const float fr = pos - (float) i;
        const float a = buf[(size_t) (i & mask)], b = buf[(size_t) ((i + 1) & mask)];
        return a + fr * (b - a);
    }
private:
    std::vector<float> buf;
    int mask = 0, w = 0;
};

// Cytomic TPT state variable filter.
class Svf
{
public:
    enum Mode { LP, BP, Notch };
    void reset() { ic1 = ic2 = 0.0f; }
    float process (float x, float cutoff, float res, float sr, Mode m) noexcept
    {
        cutoff = juce::jlimit (20.0f, sr * 0.45f, cutoff);
        const float g = std::tan (kPi * cutoff / sr);
        const float k = 2.0f - 1.96f * juce::jlimit (0.0f, 1.0f, res);
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        switch (m)
        {
            case LP:    return v2;
            case BP:    return v1 * k;      // unity-ish gain at centre
            case Notch: return x - k * v1;
        }
        return v2;
    }
private:
    float ic1 = 0.0f, ic2 = 0.0f;
};

// RBJ biquad (direct form II transposed).
class Biquad
{
public:
    void reset() { z1 = z2 = 0.0f; }
    void setHighPass (float f, float q, float sr)
    {
        const float w0 = 2.0f * kPi * juce::jlimit (10.0f, sr * 0.45f, f) / sr, c = std::cos (w0), al = std::sin (w0) / (2.0f * q);
        const float a0 = 1.0f + al;
        b0 = (1.0f + c) * 0.5f / a0; b1 = -(1.0f + c) / a0; b2 = b0; a1 = -2.0f * c / a0; a2 = (1.0f - al) / a0;
    }
    void setPeak (float f, float q, float gainDb, float sr)
    {
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float w0 = 2.0f * kPi * juce::jlimit (10.0f, sr * 0.45f, f) / sr, c = std::cos (w0), al = std::sin (w0) / (2.0f * q);
        const float a0 = 1.0f + al / A;
        b0 = (1.0f + al * A) / a0; b1 = -2.0f * c / a0; b2 = (1.0f - al * A) / a0; a1 = -2.0f * c / a0; a2 = (1.0f - al / A) / a0;
    }
    void setLowPass (float f, float q, float sr)
    {
        const float w0 = 2.0f * kPi * juce::jlimit (10.0f, sr * 0.45f, f) / sr, c = std::cos (w0), al = std::sin (w0) / (2.0f * q);
        const float a0 = 1.0f + al;
        b0 = (1.0f - c) * 0.5f / a0; b1 = (1.0f - c) / a0; b2 = b0; a1 = -2.0f * c / a0; a2 = (1.0f - al) / a0;
    }
    void setShelf (bool high, float f, float q, float gainDb, float sr)
    {
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float w0 = 2.0f * kPi * juce::jlimit (10.0f, sr * 0.45f, f) / sr, c = std::cos (w0), s = std::sin (w0);
        const float al = s / (2.0f * q), sq = 2.0f * std::sqrt (A) * al;
        float a0;
        if (high)
        {
            a0 = (A + 1) - (A - 1) * c + sq;
            b0 = A * ((A + 1) + (A - 1) * c + sq) / a0; b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0; b2 = A * ((A + 1) + (A - 1) * c - sq) / a0;
            a1 = 2 * ((A - 1) - (A + 1) * c) / a0; a2 = ((A + 1) - (A - 1) * c - sq) / a0;
        }
        else
        {
            a0 = (A + 1) + (A - 1) * c + sq;
            b0 = A * ((A + 1) - (A - 1) * c + sq) / a0; b1 = 2 * A * ((A - 1) - (A + 1) * c) / a0; b2 = A * ((A + 1) - (A - 1) * c - sq) / a0;
            a1 = -2 * ((A - 1) + (A + 1) * c) / a0; a2 = ((A + 1) + (A - 1) * c - sq) / a0;
        }
    }
    void setHighShelf (float f, float q, float g, float sr) { setShelf (true, f, q, g, sr); }
    void setLowShelf (float f, float q, float g, float sr)  { setShelf (false, f, q, g, sr); }
    float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
private:
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
};

// One-pole parameter smoother.
struct Smoother
{
    float v = 0.0f, coef = 0.0f;
    void prepare (float sr, float ms) { coef = std::exp (-1.0f / (0.001f * ms * sr)); }
    float next (float target) noexcept { v = target + coef * (v - target); return v; }
};
}
