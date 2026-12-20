// Renders C2 through RIDDIMIZER SQ4 and compares band energies / stereo width with a Serum reference render.
// usage: Sq4RenderTest <outDir> [reference.wav] [input sample]
#include "Sq4Processor.h"
#include "Sq4Editor.h"
#include <juce_dsp/juce_dsp.h>

static std::vector<float> bands (const juce::AudioBuffer<float>& b, double sr, double t0, double t1, std::vector<float>* sideRatio = nullptr)
{
    const int a = (int) (t0 * sr), n = 1 << 13;
    juce::dsp::FFT fft (13);
    std::vector<float> mid (n * 2, 0.0f), side (n * 2, 0.0f);
    for (int i = 0; i < n && a + i < b.getNumSamples() && i < (int) ((t1 - t0) * sr); ++i)
    {
        const float w = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * i / n);
        mid[(size_t) i] = 0.5f * (b.getSample (0, a + i) + b.getSample (1, a + i)) * w;
        side[(size_t) i] = 0.5f * (b.getSample (0, a + i) - b.getSample (1, a + i)) * w;
    }
    fft.performFrequencyOnlyForwardTransform (mid.data(), true);
    fft.performFrequencyOnlyForwardTransform (side.data(), true);
    const double edges[] { 20, 60, 100, 200, 300, 500, 800, 1200, 2000, 3000, 5000, 8000, 12000, 20000 };
    double tot = 0; for (int k = 1; k < n / 2; ++k) tot += mid[(size_t) k] * mid[(size_t) k];
    std::vector<float> out;
    for (int e = 0; e + 1 < 14; ++e)
    {
        double m = 0, s = 0;
        for (int k = (int) (edges[e] * n / sr); k < (int) (edges[e + 1] * n / sr) && k < n / 2; ++k) { m += mid[(size_t) k] * mid[(size_t) k]; s += side[(size_t) k] * side[(size_t) k]; }
        out.push_back ((float) (10.0 * std::log10 (m / tot + 1e-12)));
        if (sideRatio) sideRatio->push_back ((float) (10.0 * std::log10 ((s + 1e-12) / (m + 1e-12))));
    }
    return out;
}

static float rmsDb (const juce::AudioBuffer<float>& b, double sr, double t0, double t1)
{
    double e = 0; int c = 0;
    for (int i = (int) (t0 * sr); i < (int) (t1 * sr) && i < b.getNumSamples(); ++i, ++c) e += 0.5 * (b.getSample (0, i) * b.getSample (0, i) + b.getSample (1, i) * b.getSample (1, i));
    return (float) (10.0 * std::log10 (e / std::max (1, c) + 1e-12));
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir (argc > 1 ? argv[1] : "/tmp/sq4-test");
    outDir.createDirectory();
    Sq4Processor p;
    p.setPlayConfigDetails (0, 2, 48000.0, 480);
    p.prepareToPlay (48000.0, 480);
    if (argc > 3) p.loadSampleSync (juce::File (argv[3]));

    auto res = p.renderNote (Sq4Processor::kPreviewNote, 0.32, 1.25);
    bool finite = true; for (int c = 0; c < 2; ++c) for (int i = 0; i < res.getNumSamples(); ++i) if (! std::isfinite (res.getSample (c, i))) finite = false;
    std::cout << "finite " << finite << "  peak " << juce::Decibels::gainToDecibels (res.getMagnitude (0, res.getNumSamples()))
              << " dBFS  rms(0.05-0.3s) " << rmsDb (res, 48000, 0.05, 0.30) << " dBFS" << std::endl;
    {
        juce::WavAudioFormat wav; auto f = outDir.getChildFile ("sq4_C2.wav"); f.deleteFile();
        if (auto os = f.createOutputStream()) if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), 48000, 2, 32, {}, 0))) { os.release(); w->writeFromAudioSampleBuffer (res, 0, res.getNumSamples()); }
    }
    std::vector<float> ws; auto ours = bands (res, 48000, 0.05, 0.30, &ws);
    if (argc > 2)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (argv[2])));
        juce::AudioBuffer<float> ref ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&ref, 0, ref.getNumSamples(), 0, true, true);
        std::vector<float> rs; auto refB = bands (ref, r->sampleRate, 0.05, 0.30, &rs);
        std::cout << "ref rms(0.05-0.3s) " << rmsDb (ref, r->sampleRate, 0.05, 0.30) << " dBFS, peak " << juce::Decibels::gainToDecibels (ref.getMagnitude (0, ref.getNumSamples())) << std::endl;
        const char* names[] { "20-60", "60-100", "100-200", "200-300", "300-500", "500-800", "800-1.2k", "1.2-2k", "2-3k", "3-5k", "5-8k", "8-12k", "12-20k" };
        std::cout << "band        ours   ref    | side/mid ours  ref" << std::endl;
        for (size_t i = 0; i < ours.size(); ++i)
            std::cout << juce::String (names[i]).paddedRight (' ', 10) << " " << juce::String (ours[i], 1).paddedLeft (' ', 6) << " " << juce::String (refB[i], 1).paddedLeft (' ', 6)
                      << "   | " << juce::String (ws[i], 1).paddedLeft (' ', 6) << " " << juce::String (rs[i], 1).paddedLeft (' ', 6) << std::endl;
        std::cout << "envelope dB (20 ms) ours / ref:" << std::endl;
        for (double t = 0; t < 0.8; t += 0.04) std::cout << juce::String (rmsDb (res, 48000, t, t + 0.02), 0) << "/" << juce::String (rmsDb (ref, r->sampleRate, t, t + 0.02), 0) << " ";
        std::cout << std::endl;
    }
    if (juce::SystemStats::getEnvironmentVariable ("DISPLAY", {}).isNotEmpty())
    {
        p.updateResultNow();
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        auto f = outDir.getChildFile ("sq4_editor.png"); f.deleteFile();
        juce::PNGImageFormat png; if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
    }
    return finite ? 0 : 1;
}
