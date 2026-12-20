#include "Sq4Editor.h"
#include <juce_dsp/juce_dsp.h>

namespace
{
    const juce::String dot (juce::CharPointer_UTF8 (" \xc2\xb7 "));

    class BigKnob : public juce::Component
    {
    public:
        BigKnob (juce::AudioProcessorValueTreeState& s, const char* id, juce::String l, juce::String hint) : label (std::move (l)), sub (std::move (hint))
        {
            slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
            slider.setTitle (label);
            addAndMakeVisible (slider);
            att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
            if (auto* p = s.getParameter (id)) slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
            slider.onValueChange = [this] { repaint(); };
        }
        void resized() override { auto r = getLocalBounds(); slider.setBounds (r.removeFromLeft (juce::jmin (78, r.getHeight()))); }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().withTrimmedLeft (slider.getRight() + 8).reduced (0, 4);
            g.setColour (Col::text); g.setFont (Fonts::ui (14.0f, true));
            g.drawText (label, r.removeFromTop (24), juce::Justification::bottomLeft);
            g.setColour (Col::accent); g.setFont (Fonts::mono (13.0f, true));
            g.drawText (slider.getTextFromValue (slider.getValue()), r.removeFromTop (20), juce::Justification::centredLeft);
            g.setColour (Col::muted); g.setFont (Fonts::ui (11.5f));
            g.drawFittedText (sub, r, juce::Justification::topLeft, 3, 1.0f);
        }
        juce::Slider slider;
    private:
        juce::String label, sub;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
}

//==============================================================================
class Sq4Editor::Content : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit Content (Sq4Processor& p)
        : proc (p),
          pdKnob (p.apvts, sq4id::pd, "PHASE DIST", "PD from the sine (preset 60%)"),
          distKnob (p.apvts, sq4id::dist, "DISTORTION", "0% clean, 100% preset, 200% double"),
          cleanKnob (p.apvts, sq4id::clean, "CLEAN", "tames noisy samples, AUTO by noise"),
          outKnob (p.apvts, sq4id::out, "OUTPUT", "not limited, like Serum")
    {
        for (auto* c : std::initializer_list<juce::Component*> { &pdKnob, &distKnob, &cleanKnob, &outKnob, &prevBtn, &nextBtn, &previewBtn })
            addAndMakeVisible (c);
        prevBtn.onClick = [this] { proc.browseSample (-1); };
        nextBtn.onClick = [this] { proc.browseSample (1); };
        prevBtn.setTooltip ("Previous sample in this folder");
        nextBtn.setTooltip ("Next sample in this folder");
        previewBtn.setTooltip ("Hold to play C2");
        previewBtn.onStateChange = [this] { const bool d = previewBtn.isDown(); if (d != wasDown) { wasDown = d; proc.preview (d); } };
        previewBtn.getProperties().set ("big", true);
    }

    void resized() override
    {
        header = { 16, 16, W - 32, 52 };
        inBox = { 16, 80, 400, 330 };
        outBox = { 428, 80, W - 444, 330 };
        ctrl = { 16, 422, W - 32, 162 };
        prevBtn.setBounds (header.getRight() - 16 - 30 - 260 - 30, header.getY() + 11, 30, 30);
        nextBtn.setBounds (header.getRight() - 16 - 30 - 30 + 0, header.getY() + 11, 30, 30);
        nextBtn.setTopLeftPosition (prevBtn.getRight() + 260, prevBtn.getY());
        auto r = ctrl.reduced (20, 20);
        auto right = r.removeFromRight (220);
        previewBtn.setBounds (right.removeFromTop (56));
        right.removeFromTop (10);
        dragArea = right.removeFromTop (56);
        const int w = r.getWidth() / 4;
        for (auto* k : { &pdKnob, &distKnob, &cleanKnob, &outKnob }) k->setBounds (r.removeFromLeft (w).withSizeKeepingCentre (w - 8, 96));
    }

    void resultChanged()
    {
        const auto& res = proc.getResult();
        const int n = res.getNumSamples();
        wave.assign (300, { 0.0f, 0.0f });
        spectrum.assign (120, -120.0f);
        if (n == 0) { repaint(); return; }
        peakDb = juce::Decibels::gainToDecibels (res.getMagnitude (0, n));
        for (int i = 0; i < n; ++i)
        {
            auto& b = wave[(size_t) std::min (299, i * 300 / n)];
            const float v = 0.5f * (res.getSample (0, i) + res.getSample (1, i));
            b.first = std::min (b.first, v); b.second = std::max (b.second, v);
        }
        // average spectrum over the note (8192-point FFT frames)
        constexpr int order = 13, N = 1 << order;
        juce::dsp::FFT fft (order);
        juce::dsp::WindowingFunction<float> win (N, juce::dsp::WindowingFunction<float>::hann);
        std::vector<float> acc (N / 2, 0.0f), buf (N * 2);
        int frames = 0;
        for (int st = 0; st + N <= n; st += N / 2, ++frames)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < N; ++i) buf[(size_t) i] = 0.5f * (res.getSample (0, st + i) + res.getSample (1, st + i));
            win.multiplyWithWindowingTable (buf.data(), N);
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            for (int k = 0; k < N / 2; ++k) acc[(size_t) k] += buf[(size_t) k] * buf[(size_t) k];
        }
        if (frames > 0)
        {
            float mx = -200.0f;
            for (int b = 0; b < 120; ++b)
            {
                const double f0 = 20.0 * std::pow (1000.0, b / 120.0), f1 = 20.0 * std::pow (1000.0, (b + 1) / 120.0);
                double e = 0.0; int cnt = 0;
                for (int k = (int) (f0 * N / 48000.0); k <= (int) (f1 * N / 48000.0) && k < N / 2; ++k) { e += acc[(size_t) k]; ++cnt; }
                spectrum[(size_t) b] = 10.0f * std::log10 ((float) (e / std::max (1, cnt)) + 1.0e-12f);
                mx = std::max (mx, spectrum[(size_t) b]);
            }
            for (auto& v : spectrum) v -= mx;
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Col::bg);
        auto panel = [&g] (juce::Rectangle<int> r, const juce::String& title, const juce::String& right = {})
        {
            g.setColour (Col::panel); g.fillRoundedRectangle (r.toFloat(), 10.0f);
            g.setColour (Col::border); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
            auto t = r.reduced (16).removeFromTop (20);
            g.setColour (Col::muted); g.setFont (Fonts::ui (12.0f, true).withExtraKerningFactor (0.14f));
            g.drawText (title.toUpperCase(), t, juce::Justification::centredLeft);
            if (right.isNotEmpty()) { g.setFont (Fonts::mono (10.5f)); g.drawText (right, t, juce::Justification::centredRight); }
        };

        // header
        panel (header, {});
        {
            auto r = header.reduced (16, 0);
            juce::Path logo; const float lx = (float) r.getX(), ly = (float) header.getCentreY();
            logo.startNewSubPath (lx, ly + 5); logo.lineTo (lx + 5, ly + 5); logo.lineTo (lx + 5, ly - 5); logo.lineTo (lx + 10, ly - 5);
            logo.lineTo (lx + 10, ly + 5); logo.lineTo (lx + 15, ly + 5); logo.lineTo (lx + 15, ly - 5); logo.lineTo (lx + 20, ly - 5); logo.lineTo (lx + 20, ly + 5);
            g.setColour (Col::accent.withAlpha (0.3f)); g.strokePath (logo, juce::PathStrokeType (5.0f));
            g.setColour (Col::accent); g.strokePath (logo, juce::PathStrokeType (2.2f));
            g.setColour (Col::text); g.setFont (Fonts::ui (22.0f, true).withExtraKerningFactor (0.06f));
            g.drawText ("RIDDIMIZER", r.withTrimmedLeft (30).removeFromLeft (150), juce::Justification::centredLeft);
            g.setColour (Col::accent); g.setFont (Fonts::ui (22.0f, true));
            g.drawText ("SQ4", r.withTrimmedLeft (182).removeFromLeft (60), juce::Justification::centredLeft);
            g.setColour (Col::muted); g.setFont (Fonts::mono (10.5f));
            g.drawText ("SERUM 2 \"SQUARE 4 (12)\" ENGINE", r.withTrimmedLeft (240).removeFromLeft (220), juce::Justification::centredLeft);

            auto s = proc.getSample();
            auto nameBox = juce::Rectangle<int> (prevBtn.getRight() + 6, prevBtn.getY(), nextBtn.getX() - prevBtn.getRight() - 12, 30);
            g.setColour (Col::inset); g.fillRoundedRectangle (nameBox.toFloat(), 6.0f);
            g.setColour (Col::text); g.setFont (Fonts::ui (13.5f, true));
            g.drawFittedText (proc.isAnalysing() ? juce::String ("analysing...") : (s ? s->name : juce::String()), nameBox.reduced (8, 0), juce::Justification::centred, 1);

            auto m = juce::Rectangle<float> ((float) header.getRight() - 28.0f, (float) header.getY() + 12.0f, 8.0f, (float) header.getHeight() - 24.0f);
            g.setColour (Col::inset); g.fillRoundedRectangle (m, 2.0f);
            const float pk = proc.getPeak(), db = juce::jlimit (-48.0f, 0.0f, juce::Decibels::gainToDecibels (pk));
            g.setColour (pk > 1.0f ? Col::red : Col::accent);
            g.fillRoundedRectangle (m.withTop (m.getBottom() - m.getHeight() * (db + 48.0f) / 48.0f), 2.0f);
        }

        // input
        auto s = proc.getSample();
        panel (inBox, "Input" + dot + "your sample", s ? juce::String (s->durationSeconds(), 2) + " s" + dot + s->rootName() : juce::String());
        {
            auto r = inBox.reduced (16).withTrimmedTop (30).toFloat();
            g.setColour (Col::inset); g.fillRoundedRectangle (r, 8.0f);
            juce::Path border; border.addRoundedRectangle (r.reduced (0.5f), 8.0f);
            juce::Path dashed; const float d[] { 4.0f, 3.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, border, d, 2);
            g.setColour (hover ? Col::accent : Col::track.brighter (0.3f)); g.fillPath (dashed);
            if (s && ! s->overview.empty())
            {
                g.setColour (Col::accent.withAlpha (0.45f));
                const int n = (int) s->overview.size();
                for (int i = 0; i < n; ++i)
                {
                    const float x = r.getX() + 6 + (r.getWidth() - 12) * (float) i / (float) (n - 1);
                    const float a = s->overview[(size_t) i] * r.getHeight() * 0.42f;
                    g.drawVerticalLine ((int) x, r.getCentreY() - a, r.getCentreY() + a);
                }
            }
            g.setColour (Col::muted); g.setFont (Fonts::mono (10.5f));
            g.drawText ("DROP ANY AUDIO HERE / CLICK TO BROWSE", r.reduced (10, 8), juce::Justification::bottomLeft);
            if (proc.getLastError().isNotEmpty()) { g.setColour (Col::red); g.drawText (proc.getLastError(), r.reduced (10, 8), juce::Justification::topLeft); }
        }

        // result
        panel (outBox, "Result" + dot + "C2, rendered", "peak " + juce::String (peakDb, 1) + " dBFS");
        {
            auto r = outBox.reduced (16).withTrimmedTop (30).toFloat();
            auto top = r.removeFromTop (r.getHeight() * 0.52f);
            r.removeFromTop (8);
            g.setColour (Col::inset); g.fillRoundedRectangle (top, 8.0f); g.fillRoundedRectangle (r, 8.0f);
            if (! wave.empty())
            {
                float mx = 0.001f;
                for (auto& b : wave) mx = std::max ({ mx, -b.first, b.second });
                const float sc = top.getHeight() * 0.45f / mx;
                g.setColour (Col::accent.withAlpha (0.8f));
                for (size_t i = 0; i < wave.size(); ++i)
                {
                    const float x = top.getX() + 6 + (top.getWidth() - 12) * (float) i / (float) (wave.size() - 1);
                    g.drawVerticalLine ((int) x, top.getCentreY() - wave[i].second * sc, top.getCentreY() - wave[i].first * sc);
                }
            }
            if (! spectrum.empty())
            {
                juce::Path sp;
                for (size_t b = 0; b < spectrum.size(); ++b)
                {
                    const float x = r.getX() + 6 + (r.getWidth() - 12) * (float) b / (float) (spectrum.size() - 1);
                    const float y = r.getY() + 6 + (r.getHeight() - 20) * juce::jlimit (0.0f, 1.0f, -spectrum[b] / 60.0f);
                    if (b == 0) sp.startNewSubPath (x, y); else sp.lineTo (x, y);
                }
                juce::Path fill (sp); fill.lineTo (r.getRight() - 6, r.getBottom() - 14); fill.lineTo (r.getX() + 6, r.getBottom() - 14); fill.closeSubPath();
                g.setColour (Col::accent.withAlpha (0.15f)); g.fillPath (fill);
                g.setColour (Col::accent); g.strokePath (sp, juce::PathStrokeType (1.5f));
                g.setColour (Col::muted); g.setFont (Fonts::mono (9.0f));
                const float freqs[] { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
                for (auto f : freqs)
                {
                    const float x = r.getX() + 6 + (r.getWidth() - 12) * std::log10 (f / 20.0f) / 3.0f;
                    g.drawText (f >= 1000 ? juce::String ((int) f / 1000) + "k" : juce::String ((int) f), juce::Rectangle<float> (x - 15, r.getBottom() - 13, 30, 12), juce::Justification::centred);
                }
            }
        }

        // controls
        panel (ctrl, {});
        {
            auto d = dragArea.toFloat();
            g.setColour (Col::button); g.fillRoundedRectangle (d, 10.0f);
            g.setColour (dragHot ? Col::accent : Col::track); g.drawRoundedRectangle (d.reduced (0.5f), 10.0f, 1.0f);
            g.setColour (Col::text); g.setFont (Fonts::ui (14.0f, true));
            g.drawText (busy ? "RENDERING..." : "DRAG WAV TO DAW", dragArea, juce::Justification::centred);
        }
    }

    // ---- input drop / click, and the DRAG WAV area
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void fileDragEnter (const juce::StringArray&, int, int) override { hover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { hover = false; repaint(); }
    void filesDropped (const juce::StringArray& f, int, int) override { hover = false; if (! f.isEmpty()) proc.loadSampleAsync (juce::File (f[0])); }

    void mouseMove (const juce::MouseEvent& e) override { const bool h = dragArea.contains (e.getPosition()); if (h != dragHot) { dragHot = h; repaint (dragArea); } }
    void mouseDown (const juce::MouseEvent& e) override { dragStarted = false; downInDrag = dragArea.contains (e.getPosition()); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! downInDrag || dragStarted || e.getDistanceFromDragStart() < 5) return;
        dragStarted = true;
        busy = true; repaint();
        auto f = proc.resultToWav();
        busy = false; repaint();
        if (f.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mouseWasClicked()) return;
        if (downInDrag) { if (auto f = proc.resultToWav(); f.existsAsFile()) f.revealToUser(); return; }
        if (inBox.contains (e.getPosition()))
        {
            chooser = std::make_unique<juce::FileChooser> ("Load a sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.loadSampleAsync (fc.getResult()); });
        }
    }

private:
    Sq4Processor& proc;
    BigKnob pdKnob, distKnob, cleanKnob, outKnob;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, previewBtn { juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6  PREVIEW C2")) };
    juce::Rectangle<int> header, inBox, outBox, ctrl, dragArea;
    std::vector<std::pair<float, float>> wave;
    std::vector<float> spectrum;
    float peakDb = -120.0f;
    bool hover = false, dragHot = false, busy = false, downInDrag = false, dragStarted = false, wasDown = false;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================
Sq4Editor::Sq4Editor (Sq4Processor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    content = std::make_unique<Content> (p);
    addAndMakeVisible (*content);
    content->setSize (W, H);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) W / H);
    setResizeLimits (640, 400, 1920, 1200);
    setSize (W, H);
    proc.addChangeListener (this);
    content->resultChanged();
    startTimerHz (20);
}

Sq4Editor::~Sq4Editor() { proc.removeChangeListener (this); setLookAndFeel (nullptr); }

void Sq4Editor::resized() { content->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) W)); }
void Sq4Editor::changeListenerCallback (juce::ChangeBroadcaster*) { content->resultChanged(); }
void Sq4Editor::timerCallback() { content->repaint (16, 16, W - 32, 52); }
