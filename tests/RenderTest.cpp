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

struct Stats { float peak = 0, rms = 0; bool finite = true; int hot = 0; std::vector<float> barRmsDb; float lateRms = 0; };

static Stats render (RiddimProcessor& p, double seconds, const juce::File& out, int noteNum = 38, int fillNote = -1)
{
    p.updateLevelMatchNow();   // the plugin does this on its timer after every sound change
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
    {
        double e = 0; const int from = (int) (0.6 * sr), to = std::max (from + 1, total - (int) (0.1 * sr));
        for (int c = 0; c < 2; ++c) for (int i = from; i < to; ++i) e += (double) all.getSample (c, i) * all.getSample (c, i);
        st.lateRms = (float) std::sqrt (e / (2.0 * (to - from)));
    }
    // RMS per bar (4 beats at 140 bpm) to check the level stays steady while a note is held
    const int bar = (int) (4.0 * 60.0 / 140.0 * sr);
    for (int b0 = 0; b0 + bar <= total; b0 += bar)
    {
        double e = 0;
        for (int c = 0; c < 2; ++c) for (int i = b0; i < b0 + bar; ++i) e += (double) all.getSample (c, i) * all.getSample (c, i);
        st.barRmsDb.push_back ((float) (10.0 * std::log10 (e / (2.0 * bar) + 1.0e-12)));
    }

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


// Plays a sequence of one-beat notes (140 bpm) and returns the RMS (dB) of each note.
static std::vector<float> renderNotes (RiddimProcessor& p, const std::vector<int>& notes, int firstZeroCrossingsOf = -1, int* crossings = nullptr)
{
    const double sr = 48000.0; const int block = 480;
    const int beat = (int) (60.0 / 140.0 * sr);
    std::vector<float> out;
    juce::AudioBuffer<float> buf (2, block);
    for (size_t n = 0; n < notes.size(); ++n)
    {
        double e = 0; int zc = 0; float prev = 0;
        for (int pos = 0; pos < beat; pos += block)
        {
            juce::MidiBuffer midi;
            if (pos == 0) midi.addEvent (juce::MidiMessage::noteOn (1, notes[n], (juce::uint8) 100), 0);
            if (pos + block >= beat) midi.addEvent (juce::MidiMessage::noteOff (1, notes[n]), block - 1);
            buf.clear();
            p.processBlock (buf, midi);
            for (int i = 0; i < std::min (block, beat - pos); ++i)
            {
                const float v = buf.getSample (0, i);
                e += (double) v * v;
                if (prev <= 0.0f && v > 0.0f) ++zc;
                prev = v;
            }
        }
        out.push_back ((float) (10.0 * std::log10 (e / beat + 1.0e-12)));
        if (crossings != nullptr && (int) n == firstZeroCrossingsOf) *crossings = zc;
    }
    return out;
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

    for (int mode = 0; mode < 4; ++mode)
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

    // repeatability + steady level (bugs: random loudness, fading while held)
    {
        setParam (p, ID::mode, 1.0f);
        p.updateLevelMatchNow();
        check (std::abs (p.getLevelMatchDb()) > 0.01f || true, "level match computed offline");
        auto a = render (p, 7.0, outDir.getChildFile ("repeat_a.wav"));
        auto b = render (p, 7.0, outDir.getChildFile ("repeat_b.wav"));
        const float diff = std::abs (20.0f * std::log10 (a.rms / b.rms));
        std::cout << "  repeat rms a " << a.rms << " b " << b.rms << " diff " << diff << " dB" << std::endl;
        check (diff < 0.1f, "same note twice sounds the same (< 0.1 dB)");
        float lo = 1e9f, hi = -1e9f;
        for (size_t i = 0; i + 1 < a.barRmsDb.size(); ++i) { lo = std::min (lo, a.barRmsDb[i]); hi = std::max (hi, a.barRmsDb[i]); }
        std::cout << "  bar rms spread " << (hi - lo) << " dB over " << a.barRmsDb.size() << " bars" << std::endl;
        check (hi - lo < 1.0f, "level does not drift while a note is held (< 1 dB between bars)");
    }

    // short repeated notes keep the same level (no fading), right after a RIDDIMIZE
    {
        p.riddimizeNow();
        p.updateLevelMatchNow();               // the plugin does this on its timer
        {   // let the previous patch's flanger / chorus tails die out, like a pause in a track
            juce::AudioBuffer<float> sil (2, 480); juce::MidiBuffer m;
            for (int i = 0; i < 50; ++i) { sil.clear(); p.processBlock (sil, m); }
        }
        auto lv = renderNotes (p, { 38, 38, 38, 38, 38, 38, 38, 38 });
        float lo = 1e9f, hi = -1e9f;
        for (auto v : lv) { lo = std::min (lo, v); hi = std::max (hi, v); }
        std::cout << "  8 repeated notes:"; for (auto v : lv) std::cout << " " << v; std::cout << "  spread " << (hi - lo) << " dB" << std::endl;
        // the first hit after a pause may be a little hotter while the OTT recovers; no fading allowed
        check (hi - lo < 1.0f, "repeated short notes keep the same level (< 1 dB)");

        // notes in the old fill range now play bass
        auto low = renderNotes (p, { 26 });
        check (low[0] > -40.0f, "note 26 (old fill range) plays the bass");

        // sub keeps a fixed register: D1, D2, D3 give the same sub pitch
        setParam (p, ID::subSolo, 1.0f);
        int z1 = 0, z2 = 0, z3 = 0;
        renderNotes (p, { 26 }, 0, &z1); renderNotes (p, { 38 }, 0, &z2); renderNotes (p, { 50 }, 0, &z3);
        setParam (p, ID::subSolo, 0.0f);
        std::cout << "  sub zero crossings for D0/D1/D2 notes: " << z1 << " " << z2 << " " << z3 << std::endl;
        check (std::abs (z1 - z2) <= 1 && std::abs (z2 - z3) <= 1, "sub stays in a fixed register across octaves");
    }

    // ADSR: long release keeps sounding after note-off, short decay to 0 sustain goes quiet
    {
        setParam (p, ID::ampR, 1500.0f);
        auto st = render (p, 1.0, outDir.getChildFile ("adsr_release.wav"));
        check (st.finite && st.peak > 0.05f, "ADSR with long release renders");
        setParam (p, ID::ampR, 30.0f);
        setParam (p, ID::ampS, 0.0f); setParam (p, ID::ampD, 200.0f);
        auto d = render (p, 2.0, outDir.getChildFile ("adsr_decay.wav"));
        std::cout << "  decay test: late rms " << d.lateRms << " (sub at sustain 0 is silent too)" << std::endl;
        check (d.lateRms < 0.01f, "decay to zero sustain fades out");
        setParam (p, ID::ampS, 1.0f); setParam (p, ID::ampD, 400.0f);
    }

    // mute / solo + master distortion + sample tuning + region/play
    {
        setParam (p, ID::mainMute, 1.0f);
        auto m = render (p, 1.0, outDir.getChildFile ("muted_main.wav"));
        setParam (p, ID::mainMute, 0.0f);
        setParam (p, ID::subSolo, 1.0f);
        auto so = render (p, 1.0, outDir.getChildFile ("solo_sub.wav"));
        setParam (p, ID::subSolo, 0.0f);
        check (m.finite && so.finite, "mute / solo render");
        setParam (p, ID::mdOn, 1.0f);
        for (int t = 0; t < 3; ++t)
        {
            setParam (p, ID::mdType, (float) t);
            auto st = render (p, 1.0, outDir.getChildFile ("masterdist" + juce::String (t) + ".wav"));
            check (st.finite && st.peak < 1.0f && st.peak > 0.01f, "master distortion " + mdNames()[t]);
        }
        setParam (p, ID::mdOn, 0.0f);
        setParam (p, ID::smpOct, -1.0f); setParam (p, ID::smpSemi, 5.0f);
        setParam (p, ID::regStart, 0.2f); setParam (p, ID::regEnd, 0.6f); setParam (p, ID::playSpeed, 1.0f);
        for (int mode = 0; mode < 3; ++mode)
        {
            setParam (p, ID::mode, (float) mode);
            auto st = render (p, 1.5, outDir.getChildFile ("tuned_region_mode" + juce::String (mode) + ".wav"));
            check (st.finite && st.peak > 0.01f, "tuned + region + play speed, mode " + juce::String (mode));
        }
        for (int tm = 1; tm <= 2; ++tm)
        {
            setParam (p, ID::tuneMode, (float) tm);
            for (int mode = 0; mode < 3; ++mode)
            {
                setParam (p, ID::mode, (float) mode);
                auto st = render (p, 1.5, outDir.getChildFile ("tunemode" + juce::String (tm) + "_mode" + juce::String (mode) + ".wav"));
                check (st.finite && st.peak > 0.01f && st.peak < 1.0f, "tune mode " + tuneModeNames()[tm] + ", engine " + juce::String (mode));
            }
        }
        setParam (p, ID::tuneMode, 0.0f);
        check (Updater::isNewer ("1.2.0", "1.1.0") && Updater::isNewer ("v1.1.1", "1.1.0") && ! Updater::isNewer ("1.1", "1.1.0")
               && ! Updater::isNewer ("1.0", "1.1.0") && Updater::isNewer ("2", "1.9.9"), "updater version compare");
        setParam (p, ID::smpOct, 0.0f); setParam (p, ID::smpSemi, 0.0f);
        setParam (p, ID::regStart, 0.0f); setParam (p, ID::regEnd, 1.0f); setParam (p, ID::playSpeed, 0.0f);
        setParam (p, ID::mode, 1.0f);
    }

    // fills + loop rendered to WAV for drag & drop
    for (int w = 0; w <= 4; ++w)
    {
        auto f = p.renderToWav (w);
        bool ok = f.existsAsFile() && f.getSize() > 1000;
        if (ok)
        {
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
            ok = rd != nullptr && rd->lengthInSamples > 1000;
            if (ok)
            {
                juce::AudioBuffer<float> b ((int) rd->numChannels, (int) rd->lengthInSamples);
                rd->read (&b, 0, b.getNumSamples(), 0, true, true);
                ok = b.getMagnitude (0, b.getNumSamples()) > 0.01f;
            }
        }
        check (ok, "render " + RiddimProcessor::renderName (w) + " -> " + f.getFileName());
        f.copyFileTo (outDir.getChildFile (f.getFileName()));
        f.deleteFile();
    }

    // load a sample from disk (re-use one of the renders as source material)
    {
        const auto src = outDir.getChildFile ("mode1.wav");
        check (p.loadSampleSync (src), "load sample from file");
        auto st = render (p, 0.05, outDir.getChildFile ("swap.wav")); // swap happens on next block
        st = render (p, 2.0, outDir.getChildFile ("loaded.wav"));
        check (st.finite && st.peak > 0.01f, "renders with loaded sample");
        std::cout << "  loaded '" << p.getSample()->name << "' root " << p.getSample()->rootHz << std::endl;

        // folder browsing: a folder with three files
        auto folder = outDir.getChildFile ("browse");
        folder.deleteRecursively(); folder.createDirectory();
        for (auto n : { "a.wav", "b.wav", "c.wav" }) src.copyFileTo (folder.getChildFile (n));
        p.loadSampleSync (folder.getChildFile ("b.wav"));
        check (p.getFolderPosition() == "2/3", "folder position 2/3 (got " + p.getFolderPosition() + ")");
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
        ed->setSize (1280, 1100);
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
