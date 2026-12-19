#include "SampleData.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <numeric>
#include <cmath>

using Cpx = juce::dsp::Complex<float>;

//==============================================================================
void Wavetable::build (const std::vector<std::vector<float>>& rawFrames)
{
    numFrames = (int) rawFrames.size();
    data.assign ((size_t) numFrames * kLevels * kSize, 0.0f);

    juce::dsp::FFT fft (11); // 2048
    std::vector<Cpx> in (kSize), spec (kSize), work (kSize), out (kSize);

    for (int f = 0; f < numFrames; ++f)
    {
        const auto& src = rawFrames[(size_t) f];
        for (int n = 0; n < kSize; ++n)
            in[(size_t) n] = { n < (int) src.size() ? src[(size_t) n] : 0.0f, 0.0f };

        fft.perform (in.data(), spec.data(), false);
        spec[0] = { 0.0f, 0.0f }; // remove DC

        float scale = 0.0f;
        for (int l = 0; l < kLevels; ++l)
        {
            const int maxH = 1024 >> l;
            for (int k = 0; k < kSize; ++k)
            {
                const int h = k <= kSize / 2 ? k : kSize - k;
                work[(size_t) k] = (h >= 1 && h <= maxH && h < kSize / 2) ? spec[(size_t) k] : Cpx { 0.0f, 0.0f };
            }
            fft.perform (work.data(), out.data(), true);

            float* dst = data.data() + ((size_t) f * kLevels + (size_t) l) * kSize;
            for (int n = 0; n < kSize; ++n) dst[n] = out[(size_t) n].real();

            if (l == 0)
            {
                float peak = 0.0f;
                for (int n = 0; n < kSize; ++n) peak = std::max (peak, std::abs (dst[n]));
                scale = peak > 1.0e-9f ? 1.0f / peak : 0.0f;
            }
            for (int n = 0; n < kSize; ++n) dst[n] *= scale;
        }
    }
}

const Wavetable& squareTable()
{
    static const Wavetable t = []
    {
        std::vector<std::vector<float>> f (1, std::vector<float> (Wavetable::kSize));
        for (int n = 0; n < Wavetable::kSize; ++n)
            f[0][(size_t) n] = n < Wavetable::kSize / 2 ? 1.0f : -1.0f;
        Wavetable w;
        w.build (f);
        return w;
    }();
    return t;
}

//==============================================================================
juce::String SampleData::rootName() const
{
    if (! pitched) return "Noise";
    const double midi = 69.0 + 12.0 * std::log2 (rootHz / 440.0);
    return juce::MidiMessage::getMidiNoteName (juce::roundToInt (midi), true, true, 3);
}

namespace
{
    float interp (const std::vector<float>& x, double pos)
    {
        if (x.empty()) return 0.0f;
        pos = juce::jlimit (0.0, (double) x.size() - 1.001, pos);
        const auto i = (size_t) pos;
        const float fr = (float) (pos - (double) i);
        return x[i] + fr * (x[i + 1] - x[i]);
    }

    // YIN pitch estimate for one window. Returns {hz, confidence}.
    std::pair<double, float> yin (const float* x, int w, int tauMin, int tauMax, double sr)
    {
        std::vector<float> d ((size_t) tauMax + 2, 0.0f);
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            double s = 0.0;
            for (int j = 0; j < w; ++j)
            {
                const double diff = x[j] - x[j + tau];
                s += diff * diff;
            }
            d[(size_t) tau] = (float) s;
        }
        // cumulative mean normalised difference
        double run = 0.0;
        std::vector<float> c ((size_t) tauMax + 2, 1.0f);
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            run += d[(size_t) tau];
            c[(size_t) tau] = run > 0.0 ? (float) (d[(size_t) tau] * tau / run) : 1.0f;
        }
        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
        {
            if (c[(size_t) tau] < 0.15f)
            {
                while (tau + 1 < tauMax && c[(size_t) tau + 1] < c[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0)
        {
            best = tauMin;
            for (int tau = tauMin; tau < tauMax; ++tau)
                if (c[(size_t) tau] < c[(size_t) best]) best = tau;
        }
        // parabolic interpolation
        double tauF = best;
        if (best > 1 && best < tauMax)
        {
            const double a = c[(size_t) best - 1], b = c[(size_t) best], cc = c[(size_t) best + 1];
            const double den = a - 2.0 * b + cc;
            if (std::abs (den) > 1.0e-12) tauF = best + 0.5 * (a - cc) / den;
        }
        return { sr / tauF, 1.0f - juce::jlimit (0.0f, 1.0f, c[(size_t) best]) };
    }
}

std::shared_ptr<SampleData> SampleData::fromAudio (std::vector<float> mono, double sr, const juce::String& nm)
{
    auto s = std::make_shared<SampleData>();
    s->name = nm;
    s->sampleRate = sr;

    // cap at 30 s, trim leading/trailing silence
    mono.resize (std::min (mono.size(), (size_t) (sr * 30.0)));
    float peak = 0.0f;
    for (auto v : mono) peak = std::max (peak, std::abs (v));
    if (peak < 1.0e-6f || mono.size() < 2048)
    {
        mono.assign (4096, 0.0f);
        peak = 1.0f;
    }
    size_t a = 0, b = mono.size();
    while (a < b && std::abs (mono[a]) < peak * 0.003f) ++a;
    while (b > a + 2048 && std::abs (mono[b - 1]) < peak * 0.003f) --b;
    std::vector<float> trimmed (mono.begin() + (long) a, mono.begin() + (long) b);
    if (trimmed.size() < 2048) trimmed.resize (2048, 0.0f);
    for (auto& v : trimmed) v *= 0.9f / peak;
    s->audio = std::move (trimmed);
    const auto& x = s->audio;
    const int len = (int) x.size();

    // ---- attack: time from onset to 90% of envelope peak
    {
        float env = 0.0f, envPeak = 0.0f;
        const float coef = std::exp (-1.0f / (float) (0.005 * sr));
        std::vector<float> e ((size_t) len);
        for (int i = 0; i < len; ++i) { env = std::max (std::abs (x[(size_t) i]), env * coef); e[(size_t) i] = env; envPeak = std::max (envPeak, env); }
        int on = 0, top = 0;
        while (on < len && e[(size_t) on] < envPeak * 0.1f) ++on;
        top = on;
        while (top < len && e[(size_t) top] < envPeak * 0.9f) ++top;
        s->attackMs = (float) ((top - on) * 1000.0 / sr);
    }

    // ---- overview for drawing
    {
        s->overview.assign (512, 0.0f);
        for (int i = 0; i < len; ++i)
        {
            auto& o = s->overview[(size_t) std::min (511, (int) ((int64_t) i * 512 / len))];
            o = std::max (o, std::abs (x[(size_t) i]));
        }
    }

    // ---- spectral stats + flux hotspots
    {
        constexpr int N = 2048, hop = 1024;
        juce::dsp::FFT fft (11);
        juce::dsp::WindowingFunction<float> win (N, juce::dsp::WindowingFunction<float>::hann, false);
        std::vector<float> buf (N * 2), prev (N / 2 + 1, 0.0f);
        double centroidSum = 0.0, energySum = 0.0, flatSum = 0.0; int flatCount = 0;
        std::vector<std::pair<float, int>> flux;

        for (int start = 0; start + N <= len; start += hop)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            std::copy (x.begin() + start, x.begin() + start + N, buf.begin());
            win.multiplyWithWindowingTable (buf.data(), N);
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);

            double e = 0.0, wc = 0.0, logSum = 0.0, linSum = 0.0, fl = 0.0;
            for (int k = 1; k <= N / 2; ++k)
            {
                const double m = buf[(size_t) k];
                const double hzk = k * sr / N;
                e += m * m; wc += m * m * hzk;
                logSum += std::log (m + 1.0e-9); linSum += m;
                const double d = m - prev[(size_t) k];
                if (d > 0.0) fl += d;
                prev[(size_t) k] = (float) m;
            }
            if (e > 1.0e-6)
            {
                centroidSum += wc; energySum += e;
                const double gm = std::exp (logSum / (N / 2)), am = linSum / (N / 2);
                flatSum += am > 0 ? gm / am : 0.0; ++flatCount;
            }
            flux.push_back ({ (float) fl, start + N / 2 });
        }
        s->brightnessHz = energySum > 0 ? (float) (centroidSum / energySum) : 1000.0f;
        const float flat = flatCount ? (float) (flatSum / flatCount) : 0.0f;

        // hotspots: largest flux peaks, kept apart from each other
        std::sort (flux.begin(), flux.end(), [] (auto& p, auto& q) { return p.first > q.first; });
        for (auto& [v, pos] : flux)
        {
            const float n = juce::jlimit (0.0f, 0.95f, (float) pos / (float) len);
            bool farEnough = true;
            for (auto h : s->hotspots) if (std::abs (h - n) < 0.06f) farEnough = false;
            if (farEnough) s->hotspots.push_back (n);
            if (s->hotspots.size() >= 8) break;
        }
        for (float d : { 0.1f, 0.25f, 0.38f, 0.5f, 0.7f })
            if (s->hotspots.size() < 5) s->hotspots.push_back (d);

        // ---- root pitch via YIN on the loudest windows
        const int w = 2048, tauMax = std::min ((int) (sr / 30.0), 2400), tauMin = std::max (2, (int) (sr / 1200.0));
        std::vector<std::pair<float, int>> loud;
        for (int st = 0; st + w + tauMax < len; st += w / 2)
        {
            double r = 0; for (int j = 0; j < w; ++j) r += x[(size_t) (st + j)] * x[(size_t) (st + j)];
            loud.push_back ({ (float) r, st });
        }
        std::sort (loud.begin(), loud.end(), [] (auto& p, auto& q) { return p.first > q.first; });
        std::vector<double> hzs; float confSum = 0.0f; int confN = 0;
        for (size_t i = 0; i < std::min<size_t> (loud.size(), 12); ++i)
        {
            auto [hz, conf] = yin (x.data() + loud[i].second, w, tauMin, tauMax, sr);
            confSum += conf; ++confN;
            if (conf > 0.8f && hz > 30.0 && hz < 1200.0) hzs.push_back (hz);
        }
        const float conf = confN ? confSum / (float) confN : 0.0f;
        s->noise = juce::jlimit (0.0f, 1.0f, 0.5f * juce::jlimit (0.0f, 1.0f, (flat - 0.02f) / 0.4f) + 0.5f * (1.0f - conf));
        if (hzs.size() >= 2)
        {
            std::sort (hzs.begin(), hzs.end());
            s->rootHz = hzs[hzs.size() / 2];
            s->pitched = true;
        }
        else
        {
            s->rootHz = 130.81; // C3: unpitched material is played relative to C
            s->pitched = false;
        }
    }

    // ---- RESYNTH frames: one cycle per position across the sample
    {
        const double P = sr / s->rootHz;
        std::vector<std::vector<float>> raw ((size_t) kNumFrames, std::vector<float> (Wavetable::kSize));
        const double first = P + 1.0, last = std::max (first + 1.0, (double) len - 2.0 * P - 2.0);
        for (int f = 0; f < kNumFrames; ++f)
        {
            double st = first + (last - first) * f / (kNumFrames - 1);
            // align to an upward zero crossing within one period
            for (int k = 0; k < (int) P && st + k + 1 < len; ++k)
                if (interp (x, st + k) <= 0.0f && interp (x, st + k + 1) > 0.0f) { st += k; break; }

            auto& fr = raw[(size_t) f];
            for (int n = 0; n < Wavetable::kSize; ++n)
            {
                const double t = P * n / Wavetable::kSize;
                const float w = (float) juce::jlimit (0.0, 1.0, (t / P - 0.75) / 0.25);
                fr[(size_t) n] = (1.0f - w) * interp (x, st + t) + w * interp (x, st + t - P);
            }
        }
        s->frames.build (raw);
    }
    return s;
}

std::shared_ptr<SampleData> SampleData::fromFile (const juce::File& f, juce::String& error)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) { error = "Unsupported or unreadable file"; return nullptr; }

    const auto n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 30.0));
    juce::AudioBuffer<float> buf ((int) r->numChannels, n);
    r->read (&buf, 0, n, 0, true, true);

    std::vector<float> mono ((size_t) n, 0.0f);
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
        for (int i = 0; i < n; ++i) mono[(size_t) i] += buf.getSample (ch, i) / (float) buf.getNumChannels();

    auto s = fromAudio (std::move (mono), r->sampleRate, f.getFileNameWithoutExtension());
    if (s) s->file = f;
    return s;
}

std::shared_ptr<SampleData> SampleData::createBuiltIn()
{
    // A vowel-ish buzz (a -> o) at 110 Hz so the plugin makes sound before you drop anything.
    const double sr = 48000.0, f0 = 110.0;
    const int n = (int) (sr * 1.6);
    std::vector<float> x ((size_t) n);
    auto formant = [] (double hz, double c, double bw) { const double d = (hz - c) / bw; return std::exp (-0.5 * d * d); };
    juce::Random rng (7);
    double ph = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = (double) i / n;
        const double f1 = 800 - 300 * t, f2 = 1250 - 400 * t, f3 = 2600;
        ph += f0 * (1.0 + 0.003 * std::sin (i * 2.0 * juce::MathConstants<double>::pi * 5.0 / sr)) / sr;
        double v = 0.0;
        for (int h = 1; h <= 60; ++h)
        {
            const double hz = h * f0;
            const double g = (0.15 + formant (hz, f1, 120) + 0.7 * formant (hz, f2, 160) + 0.3 * formant (hz, f3, 250)) / std::sqrt ((double) h);
            v += g * std::sin (2.0 * juce::MathConstants<double>::pi * h * ph);
        }
        const double env = std::min (1.0, i / (0.004 * sr)) * (0.85 + 0.15 * (1.0 - t));
        x[(size_t) i] = (float) (env * (v * 0.2 + 0.02 * (rng.nextFloat() * 2.0f - 1.0f)));
    }
    return fromAudio (std::move (x), sr, "Init Vox (built-in)");
}
