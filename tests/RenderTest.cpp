// Offline smoke test: renders every engine mode and several RIDDIMIZE seeds,
// checks for NaN / silence / clipping, round-trips the plugin state and
// optionally saves a screenshot of the editor.
#include "PluginProcessor.h"
#include "PluginEditor.h"

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok   " : "  FAIL ") << what << std::endl;
    if (! ok) ++failures;
}

static void setParam (RiddimProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

struct Stats { float peak = 0, rms = 0; bool finite = true; int hot = 0; };

static Stats render (RiddimProcessor& p, double seconds, const juce::File& out, int noteNum = 38, int fillNote = -1)
{
    const double sr = 48000.0;
    const int block = 480;
    const int total = (int) (seconds * sr);
    juce::AudioBuffer<float> all (2, total);
    juce::AudioBuffer<float> buf (2, block);
    Stats st;
    double sum = 0;
    for (int pos = 0; pos < total; pos += block)
    {
        juce::MidiBuffer midi;
        if (pos == 0) midi.addEvent (juce::MidiMessage::noteOn (1, noteNum, (juce::uint8) 100), 0);
        if (fillNote >= 0 && pos == block * 50) midi.addEvent (juce::MidiMessage::noteOn (1, fillNote, (juce::uint8) 100), 3);
        if (fillNote >= 0 && pos == block * 70) midi.addEvent (juce::MidiMessage::noteOff (1, fillNote), 3);
        if (pos + block >= total) midi.addEvent (juce::MidiMessage::noteOff (1, noteNum), block - 1);
        buf.clear();
        p.processBlock (buf, midi);
        const int n = std::min (block, total - pos);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                const float v = buf.getSample (c, i);
                if (! std::isfinite (v)) st.finite = false;
                st.peak = std::max (st.peak, std::abs (v));
                if (std::abs (v) > 0.97f) ++st.hot;
                sum += (double) v * v;
                all.setSample (c, pos + i, v);
            }
    }
    st.rms = (float) std::sqrt (sum / (2.0 * total));

    out.deleteFile();
    juce::WavAudioFormat wav;
    if (auto os = out.createOutputStream())
        if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0)))
        {
            os.release();
            w->writeFromAudioSampleBuffer (all, 0, total);
        }
    return st;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir (argc > 1 ? argv[1] : "/tmp/riddimizer-test");
    outDir.createDirectory();

    RiddimProcessor p;
    p.setPlayConfigDetails (0, 2, 48000.0, 480);
    p.prepareToPlay (48000.0, 480);

    std::cout << "Built-in sample DNA" << std::endl;
    {
        auto s = p.getSample();
        std::cout << "  root " << s->rootHz << " Hz (" << s->rootName() << "), noise " << s->noise
                  << ", bright " << s->brightnessHz << " Hz, attack " << s->attackMs << " ms" << std::endl;
        check (std::abs (s->rootHz - 110.0) < 3.0, "built-in root detected near 110 Hz");
    }

    for (int mode = 0; mode < 3; ++mode)
    {
        setParam (p, ID::mode, (float) mode);
        auto st = render (p, 3.0, outDir.getChildFile ("mode" + juce::String (mode) + ".wav"));
        std::cout << "mode " << modeNames()[mode] << ": peak " << st.peak << " rms " << st.rms << " samples>0.97: " << st.hot << std::endl;
        check (st.finite, "finite output");
        check (st.peak > 0.05f, "not silent");
        check (st.peak < 1.0f, "below full scale");
    }

    for (int i = 0; i < 6; ++i)
    {
        p.riddimizeNow();
        auto st = render (p, 3.0, outDir.getChildFile ("riddimize_seed" + juce::String (p.getSeed()) + ".wav"));
        std::cout << "RIDDIMIZE seed " << p.getSeed() << " mode " << modeNames()[(int) p.apvts.getRawParameterValue (ID::mode)->load()]
                  << ": peak " << st.peak << " rms " << st.rms << std::endl;
        check (st.finite && st.peak > 0.05f && st.peak <= 1.0f, "riddimized patch renders");
    }

    // fills
    for (int f = 0; f < kNumFills; ++f)
    {
        auto st = render (p, 2.0, outDir.getChildFile ("fill" + juce::String (f) + ".wav"), 38, kFillBaseNote + f);
        check (st.finite && st.peak <= 1.0f, "fill " + juce::String (f) + " renders");
    }

    // load a sample from disk (re-use one of the renders as source material)
    {
        const auto src = outDir.getChildFile ("mode1.wav");
        check (p.loadSampleSync (src), "load sample from file");
        auto st = render (p, 0.05, outDir.getChildFile ("swap.wav")); // swap happens on next block
        st = render (p, 2.0, outDir.getChildFile ("loaded.wav"));
        check (st.finite && st.peak > 0.01f, "renders with loaded sample");
        std::cout << "  loaded '" << p.getSample()->name << "' root " << p.getSample()->rootHz << std::endl;
    }

    // state round trip
    {
        setParam (p, ID::scan, 0.77f);
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        RiddimProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (q.apvts.getRawParameterValue (ID::scan)->load() - 0.77f) < 1.0e-4f, "state restores parameters");
        check (q.getSample() && q.getSample()->name == p.getSample()->name, "state restores embedded sample");
    }

    // editor screenshot
    if (juce::SystemStats::getEnvironmentVariable ("DISPLAY", {}).isNotEmpty())
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        ed->setSize (1280, 940);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        auto f = outDir.getChildFile ("editor.png");
        f.deleteFile();
        if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
        check (f.existsAsFile(), "editor screenshot written");
    }

    std::cout << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " FAILURE(S)") << std::endl;
    return failures == 0 ? 0 : 1;
}
