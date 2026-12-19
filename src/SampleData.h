#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <vector>
#include <memory>

// Band-limited wavetable: numFrames frames, each stored at kLevels mip levels.
// Level 0 keeps all 1023 harmonics, level l keeps 1024 >> l harmonics.
class Wavetable
{
public:
    static constexpr int kSize   = 2048;
    static constexpr int kLevels = 11;

    void build (const std::vector<std::vector<float>>& rawFrames);
    int  getNumFrames() const noexcept { return numFrames; }

    const float* table (int frame, int level) const noexcept
    {
        return data.data() + ((size_t) frame * kLevels + (size_t) level) * kSize;
    }

    static int levelFor (double freqHz, double sampleRate) noexcept
    {
        const double maxHarm = juce::jmax (1.0, 0.5 * sampleRate / juce::jmax (1.0, freqHz));
        int l = 0;
        while (l < kLevels - 1 && (1024 >> l) > maxHarm) ++l;
        return l;
    }

    // framePos in [0, numFrames-1], phase in cycles (any real value).
    float read (float framePos, double phase, int level) const noexcept
    {
        if (numFrames == 0) return 0.0f;
        framePos = juce::jlimit (0.0f, (float) (numFrames - 1), framePos);
        const int f0 = (int) framePos;
        const int f1 = juce::jmin (f0 + 1, numFrames - 1);
        const float ff = framePos - (float) f0;

        const double p = (phase - std::floor (phase)) * kSize;
        const int i0 = (int) p & (kSize - 1);
        const int i1 = (i0 + 1) & (kSize - 1);
        const float fr = (float) (p - std::floor (p));

        const float* a = table (f0, level);
        const float* b = table (f1, level);
        const float va = a[i0] + fr * (a[i1] - a[i0]);
        const float vb = b[i0] + fr * (b[i1] - b[i0]);
        return va + ff * (vb - va);
    }

private:
    int numFrames = 0;
    std::vector<float> data;
};

// The "DNA" of a loaded sample plus everything the engine needs to play it.
struct SampleData
{
    juce::String name;
    juce::File   file;              // empty for the built-in sample
    std::vector<float> audio;       // mono, peak-normalised
    double sampleRate = 48000.0;

    // DNA
    double rootHz      = 110.0;
    bool   pitched     = true;
    float  noise       = 0.0f;      // 0 = pure tone, 1 = pure noise
    float  brightnessHz = 1000.0f;  // spectral centroid
    float  attackMs    = 10.0f;
    std::vector<float> hotspots;    // normalised positions worth scanning
    std::vector<float> overview;    // 512 peak values for drawing

    Wavetable frames;               // RESYNTH frames taken across the sample
    static constexpr int kNumFrames = 64;

    double durationSeconds() const { return audio.empty() ? 0.0 : (double) audio.size() / sampleRate; }
    juce::String rootName() const;
    juce::String attackName() const { return attackMs < 15.0f ? "Hard" : (attackMs < 60.0f ? "Medium" : "Soft"); }

    static std::shared_ptr<SampleData> fromAudio (std::vector<float> mono, double sr, const juce::String& name);
    static std::shared_ptr<SampleData> fromFile (const juce::File& f, juce::String& error);
    static std::shared_ptr<SampleData> createBuiltIn();
};

// A plain band-limited square table shared by the FM carrier / modulators.
const Wavetable& squareTable();
