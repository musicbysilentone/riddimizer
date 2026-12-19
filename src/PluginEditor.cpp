#include "PluginEditor.h"

#ifndef JucePlugin_VersionString
 #define JucePlugin_VersionString "dev"
#endif

namespace
{
    const juce::String dot (juce::CharPointer_UTF8 (" \xc2\xb7 "));
}

RiddimContent::RiddimContent (RiddimProcessor& p)
    : proc (p), s (p.apvts),
      autoLvl (s, ID::autoLevel, "AUTO LVL"),
      outBar (s, ID::outGain, "OUT"),
      modeTabs (s, ID::mode, modeNames()),
      wave (p), stack (p),
      subFollow (s, ID::subFollow, "Sub follows bass envelope"),
      rateBtns (s, ID::rate, rateNames(), true),
      target (s, ID::target, targetNames()),
      shape (s, ID::shape, shapeNames()),
      steps (p),
      retrig (s, ID::retrig, "RETRIG")
{
    for (auto* c : std::initializer_list<juce::Component*> { &prevBtn, &nextBtn, &aBtn, &bBtn, &autoLvl, &outBar,
                                                             &modeTabs, &wave, &stack, &subFollow, &rateBtns, &target,
                                                             &shape, &steps, &retrig, &riddimizeBtn,
                                                             &lockEngine, &lockSub, &lockRhythm, &lockFx })
        addAndMakeVisible (c);

    prevBtn.setTooltip ("Previous RIDDIMIZE result");
    nextBtn.setTooltip ("Next RIDDIMIZE result");
    prevBtn.onClick = [this] { proc.historyStep (-1); };
    nextBtn.onClick = [this] { proc.historyStep (1); };
    aBtn.onClick = [this] { proc.selectAB (0); };
    bBtn.onClick = [this] { proc.selectAB (1); };

    const std::pair<const char*, const char*> ek[] { { ID::scan, "SCAN" }, { ID::copies, "COPIES" }, { ID::spread, "SPREAD" }, { ID::detune, "DETUNE" },
                                                     { ID::grain, "GRAIN" }, { ID::fm, "FM" }, { ID::ratio, "RATIO" }, { ID::fold, "FOLD" } };
    for (auto& [id, l] : ek) addAndMakeVisible (engineKnobs.add (new Knob (s, id, l)));

    const std::pair<const char*, const char*> sk[] { { ID::subLevel, "LEVEL" }, { ID::subOct, "OCTAVE" }, { ID::subShape, "SHAPE" }, { ID::xover, "X-OVER" } };
    for (auto& [id, l] : sk) addAndMakeVisible (subKnobs.add (new Knob (s, id, l, Col::sub)));

    const std::pair<const char*, const char*> rb[] { { ID::length, "STEPS" }, { ID::swing, "SWING" }, { ID::gate, "GATE" },
                                                     { ID::depth, "DEPTH" }, { ID::amtCut, "+CUTOFF" }, { ID::amtFm, "+FM" } };
    for (auto& [id, l] : rb) addAndMakeVisible (rhythmBars.add (new MiniBar (s, id, l)));

    const char* fillNames[] { "GUNSHOT", "STOP", "REVERSE", "BEND" };
    for (int f = 0; f < kNumFills; ++f)
    {
        auto* b = fills.add (new juce::TextButton (fillNames[f]));
        b->onStateChange = [this, b, f] { proc.setGuiFill (f, b->isDown()); };
        b->setTooltip ("Hold, or play MIDI note " + juce::MidiMessage::getMidiNoteName (kFillBaseNote + f, true, true, 3)
                       + " (" + juce::String (kFillBaseNote + f) + ")");
        addAndMakeVisible (b);
    }

    cards.add (new FxCard (s, "FILTER", ID::fltOn, ID::fltType, fltNames(), { { ID::fltCut, "CUTOFF" }, { ID::fltRes, "RES" } },
                           { { ID::fltKey, "KEYTRACK" }, { ID::fltPost, "POST" } }));
    cards.add (new FxCard (s, "DRIVE", ID::drvOn, ID::drvType, drvNames(), { { ID::drvAmt, "DRIVE" }, { ID::drvHp, "POST HP" } }));
    cards.add (new FxCard (s, "FLANGE", ID::flgOn, {}, {}, { { ID::flgTime, "TIME" }, { ID::flgFb, "FB" }, { ID::flgMix, "MIX" } },
                           { { ID::flgTune, "TUNE TO NOTE" } }));
    cards.add (new FxCard (s, "CHORUS", ID::chOn, {}, {}, { { ID::chDepth, "DEPTH" }, { ID::chMix, "MIX" } }));
    cards.add (new FxCard (s, "OTT", ID::ottOn, {}, {}, { { ID::ottDepth, "DEPTH" }, { ID::ottTime, "TIME" } }));
    cards.add (new FxCard (s, "CLIP + TAME", ID::clipOn, {}, {}, { { ID::clipCeil, "CEIL" }, { ID::eqFreq, "TAME" }, { ID::eqGain, "CUT" } }));
    for (auto* c : cards) addAndMakeVisible (c);

    const std::tuple<const char*, const char*, const char*> mk[] { { ID::grit, "GRIT", "drive + FM" }, { ID::wub, "WUB", "mod depth" },
                                                                   { ID::metal, "METAL", "flange + comb" }, { ID::squash, "SQUASH", "OTT" },
                                                                   { ID::flow, "FLOW", "swing + gate" } };
    for (auto& [id, l, sub] : mk) addAndMakeVisible (macros.add (new Knob (s, id, l, Col::accent, true, sub)));

    riddimizeBtn.getProperties().set ("big", true);
    riddimizeBtn.setTooltip ("New patch from the sample's DNA. Locked blocks stay as they are.");
    riddimizeBtn.onClick = [this] { proc.riddimizeNow(); };

    auto setupLock = [this] (juce::TextButton& b, bool& flag)
    {
        b.setClickingTogglesState (true);
        b.setTooltip ("Keep this block when you press RIDDIMIZE");
        b.onClick = [&b, &flag] { flag = b.getToggleState(); };
    };
    setupLock (lockEngine, proc.locks.engine);
    setupLock (lockSub, proc.locks.sub);
    setupLock (lockRhythm, proc.locks.rhythm);
    setupLock (lockFx, proc.locks.fx);

    proc.addChangeListener (this);
    syncFromProcessor();
    startTimerHz (30);
}

RiddimContent::~RiddimContent() { proc.removeChangeListener (this); }

void RiddimContent::changeListenerCallback (juce::ChangeBroadcaster*) { syncFromProcessor(); repaint(); }

void RiddimContent::syncFromProcessor()
{
    aBtn.setToggleState (proc.getABSlot() == 0, juce::dontSendNotification);
    bBtn.setToggleState (proc.getABSlot() == 1, juce::dontSendNotification);
    lockEngine.setToggleState (proc.locks.engine, juce::dontSendNotification);
    lockSub.setToggleState (proc.locks.sub, juce::dontSendNotification);
    lockRhythm.setToggleState (proc.locks.rhythm, juce::dontSendNotification);
    lockFx.setToggleState (proc.locks.fx, juce::dontSendNotification);
}

//==============================================================================
void RiddimContent::resized()
{
    header  = { 16, 16, 1248, 52 };
    pSource = { 16, 80, 400, 300 };
    pEngine = { 428, 80, 584, 300 };
    pSub    = { 1024, 80, 240, 300 };
    pRhythm = { 16, 392, 996, 196 };
    pFills  = { 1024, 392, 240, 196 };
    pFx     = { 16, 600, 1248, 200 };
    pMacros = { 16, 812, 1248, 112 };

    // header
    {
        auto r = header.reduced (16, 10);
        r.removeFromLeft (230);
        prevBtn.setBounds (r.removeFromLeft (32));
        r.removeFromLeft (6 + 320 + 6);
        nextBtn.setBounds (r.removeFromLeft (32));
        r.removeFromLeft (16);
        aBtn.setBounds (r.removeFromLeft (36)); r.removeFromLeft (4);
        bBtn.setBounds (r.removeFromLeft (36));
        r.removeFromRight (30); // meter
        outBar.setBounds (r.removeFromRight (150)); r.removeFromRight (12);
        autoLvl.setBounds (r.removeFromRight (90));
    }

    auto inner = [] (juce::Rectangle<int> p) { return p.reduced (16); };
    auto lockIn = [] (juce::Rectangle<int> p) { return juce::Rectangle<int> (p.getRight() - 16 - 46, p.getY() + 14, 46, 22); };

    // 01 source
    {
        auto r = inner (pSource);
        r.removeFromTop (32);
        modeTabs.setBounds (r.removeFromTop (30));
        r.removeFromTop (10);
        wave.setBounds (r.removeFromTop (130));
    }
    // 02 engine
    {
        lockEngine.setBounds (lockIn (pEngine));
        auto r = inner (pEngine);
        r.removeFromTop (32);
        stack.setBounds (r.removeFromTop (110));
        r.removeFromTop (12);
        const int w = r.getWidth() / engineKnobs.size();
        for (auto* k : engineKnobs) k->setBounds (r.removeFromLeft (w).reduced (2, 0));
    }
    // 03 sub
    {
        lockSub.setBounds (lockIn (pSub));
        auto r = inner (pSub);
        r.removeFromTop (32);
        subFollow.setBounds (r.removeFromBottom (22));
        r.removeFromBottom (6);
        auto top = r.removeFromTop (r.getHeight() / 2);
        subKnobs[0]->setBounds (top.removeFromLeft (top.getWidth() / 2).reduced (8, 2));
        subKnobs[1]->setBounds (top.reduced (8, 2));
        subKnobs[2]->setBounds (r.removeFromLeft (r.getWidth() / 2).reduced (8, 2));
        subKnobs[3]->setBounds (r.reduced (8, 2));
    }
    // 04 rhythm
    {
        lockRhythm.setBounds (lockIn (pRhythm));
        auto r = inner (pRhythm);
        auto top = r.removeFromTop (26);
        top.removeFromLeft (110);
        rateBtns.setBounds (top.removeFromLeft (330));
        top.removeFromRight (56);
        shape.setBounds (top.removeFromRight (118)); top.removeFromRight (8);
        target.setBounds (top.removeFromRight (150));
        r.removeFromTop (10);
        auto bottom = r.removeFromBottom (24);
        r.removeFromBottom (10);
        steps.setBounds (r);
        retrig.setBounds (bottom.removeFromRight (80));
        bottom.removeFromRight (8);
        const int w = (bottom.getWidth() - 8 * (rhythmBars.size() - 1)) / rhythmBars.size();
        for (auto* b : rhythmBars) { b->setBounds (bottom.removeFromLeft (w)); bottom.removeFromLeft (8); }
    }
    // 05 fills
    {
        auto r = inner (pFills);
        r.removeFromTop (32);
        const int bw = (r.getWidth() - 8) / 2, bh = (r.getHeight() - 8) / 2;
        for (int i = 0; i < fills.size(); ++i)
            fills[i]->setBounds (r.getX() + (i % 2) * (bw + 8), r.getY() + (i / 2) * (bh + 8), bw, bh);
    }
    // 06 fx
    {
        lockFx.setBounds (lockIn (pFx));
        auto r = inner (pFx);
        r.removeFromTop (30);
        const int gap = 10;
        const int w = (r.getWidth() - gap * (cards.size() - 1)) / cards.size();
        for (auto* c : cards) { c->setBounds (r.removeFromLeft (w)); r.removeFromLeft (gap); }
    }
    // macros
    {
        auto r = pMacros.reduced (20, 20);
        r.removeFromLeft (96);
        riddimizeBtn.setBounds (r.removeFromRight (230).withSizeKeepingCentre (230, 66));
        r.removeFromRight (150);
        const int mw = r.getWidth() / macros.size();
        for (auto* k : macros) { k->setBounds (r.removeFromLeft (mw).withSizeKeepingCentre (mw - 6, 64)); }
    }
}

void RiddimContent::panel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, const juce::String& right) const
{
    auto rf = r.toFloat();
    g.setColour (Col::panel);
    g.fillRoundedRectangle (rf, 10.0f);
    g.setColour (Col::border);
    g.drawRoundedRectangle (rf.reduced (0.5f), 10.0f, 1.0f);
    g.setColour (Col::border.brighter (0.4f));
    g.drawHorizontalLine (r.getY() + 1, rf.getX() + 10, rf.getRight() - 10);

    auto t = r.reduced (16).removeFromTop (22);
    g.setColour (Col::muted);
    g.setFont (Fonts::ui (12.0f, true).withExtraKerningFactor (0.14f));
    g.drawText (title.toUpperCase(), t, juce::Justification::centredLeft);
    if (right.isNotEmpty())
    {
        g.setFont (Fonts::mono (11.0f));
        g.drawText (right, t.withTrimmedRight (60), juce::Justification::centredRight);
    }
}

void RiddimContent::paint (juce::Graphics& g)
{
    g.fillAll (Col::bg);

    // ---- header
    {
        auto hf = header.toFloat();
        g.setColour (Col::panel);
        g.fillRoundedRectangle (hf, 10.0f);
        g.setColour (Col::border);
        g.drawRoundedRectangle (hf.reduced (0.5f), 10.0f, 1.0f);

        auto r = header.reduced (16, 0);
        juce::Path logo;
        const float lx = (float) r.getX(), ly = (float) header.getCentreY();
        logo.startNewSubPath (lx, ly + 5); logo.lineTo (lx + 5, ly + 5); logo.lineTo (lx + 5, ly - 5); logo.lineTo (lx + 10, ly - 5);
        logo.lineTo (lx + 10, ly + 5); logo.lineTo (lx + 15, ly + 5); logo.lineTo (lx + 15, ly - 5); logo.lineTo (lx + 20, ly - 5); logo.lineTo (lx + 20, ly + 5);
        g.setColour (Col::accent.withAlpha (0.3f));
        g.strokePath (logo, juce::PathStrokeType (5.0f, juce::PathStrokeType::mitered));
        g.setColour (Col::accent);
        g.strokePath (logo, juce::PathStrokeType (2.2f, juce::PathStrokeType::mitered));

        g.setColour (Col::text);
        g.setFont (Fonts::ui (22.0f, true).withExtraKerningFactor (0.06f));
        g.drawText ("RIDDIMIZER", r.withTrimmedLeft (30).removeFromLeft (150), juce::Justification::centredLeft);
        g.setColour (Col::muted);
        g.setFont (Fonts::mono (11.0f));
        g.drawText ("v" + juce::String (JucePlugin_VersionString), r.withTrimmedLeft (182).removeFromLeft (50), juce::Justification::centredLeft);

        auto nameBox = juce::Rectangle<int> (prevBtn.getRight() + 6, prevBtn.getY(), nextBtn.getX() - prevBtn.getRight() - 12, prevBtn.getHeight());
        g.setColour (Col::inset);
        g.fillRoundedRectangle (nameBox.toFloat(), 6.0f);
        g.setColour (Col::track);
        g.drawRoundedRectangle (nameBox.toFloat().reduced (0.5f), 6.0f, 1.0f);
        g.setColour (Col::muted);
        g.setFont (Fonts::mono (11.0f));
        g.drawText ("BASS", nameBox.reduced (10, 0), juce::Justification::centredLeft);
        g.setColour (Col::text);
        g.setFont (Fonts::ui (14.0f));
        g.drawFittedText (proc.getPatchName(), nameBox.withTrimmedLeft (52).reduced (4, 0), juce::Justification::centredLeft, 1);

        // meter
        auto m = juce::Rectangle<int> (header.getRight() - 16 - 18, header.getY() + 12, 18, header.getHeight() - 24);
        for (int c = 0; c < 2; ++c)
        {
            auto bar = m.removeFromLeft (7).toFloat();
            m.removeFromLeft (4);
            g.setColour (Col::inset);
            g.fillRoundedRectangle (bar, 2.0f);
            const float pk = juce::jlimit (0.0f, 1.0f, proc.getPeak (c));
            const float db = juce::jmax (-48.0f, dsp::gainToDb (pk));
            auto fill = bar.withTop (bar.getBottom() - bar.getHeight() * (db + 48.0f) / 48.0f);
            g.setColour (pk > 0.98f ? Col::red : Col::accent);
            g.fillRoundedRectangle (fill, 2.0f);
        }
    }

    auto sample = proc.getSample();

    // ---- 01 source
    panel (g, pSource, "01" + dot + "Source sample",
           sample ? sample->name.substring (0, 24) + dot + juce::String (sample->durationSeconds(), 2) + " s" : juce::String());
    if (sample)
    {
        auto r = pSource.reduced (16);
        auto cells = r.removeFromBottom (48);
        const juce::String vals[] { sample->rootName(), juce::String (juce::roundToInt (sample->noise * 100)) + "%",
                                    sample->brightnessHz >= 1000 ? juce::String (sample->brightnessHz / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (sample->brightnessHz)) + " Hz",
                                    sample->attackName() };
        const juce::String keys[] { sample->pitched ? "ROOT" + dot + juce::String (sample->rootHz, 1) + " Hz" : juce::String ("ROOT"), "NOISE", "BRIGHT", "ATTACK" };
        const int w = (cells.getWidth() - 18) / 4;
        for (int i = 0; i < 4; ++i)
        {
            auto c = cells.removeFromLeft (w);
            cells.removeFromLeft (6);
            g.setColour (Col::inset);
            g.fillRoundedRectangle (c.toFloat(), 6.0f);
            g.setColour (Col::muted);
            g.setFont (Fonts::mono (9.5f));
            g.drawText (keys[i], c.reduced (8, 5).removeFromTop (12), juce::Justification::centredLeft);
            g.setColour (Col::text);
            g.setFont (Fonts::ui (15.0f, true));
            g.drawText (vals[i], c.reduced (8, 5).withTrimmedTop (16), juce::Justification::centredLeft);
        }
    }

    // ---- 02 engine
    static const char* modeDesc[] { "Scans the sample like a graintable", "Sample cycles folded into phased copies", "Sample drives FM of a square carrier" };
    const int mode = juce::jlimit (0, 2, (int) s.getRawParameterValue (ID::mode)->load());
    panel (g, pEngine, "02" + dot + "Engine" + dot + modeNames()[mode], modeDesc[mode]);

    panel (g, pSub, "03" + dot + "Sub");
    g.setColour (juce::Colour (0xff003322));
    auto mono = juce::Rectangle<int> (pSub.getX() + 92, pSub.getY() + 17, 40, 16);
    g.fillRoundedRectangle (mono.toFloat(), 4.0f);
    g.setColour (Col::sub);
    g.setFont (Fonts::mono (10.0f, true));
    g.drawText ("MONO", mono, juce::Justification::centred);

    panel (g, pRhythm, "04" + dot + "Rhythm");
    panel (g, pFills, "05" + dot + "Fills" + dot + "notes " + juce::String (kFillBaseNote) + "-" + juce::String (kFillBaseNote + 3));
    panel (g, pFx, "06" + dot + "FX chain", "filter > drive > flange > chorus > OTT > clip" + dot + "sub bypasses chain");

    // ---- macros
    {
        auto rf = pMacros.toFloat();
        g.setColour (Col::panel);
        g.fillRoundedRectangle (rf, 10.0f);
        g.setColour (Col::border);
        g.drawRoundedRectangle (rf.reduced (0.5f), 10.0f, 1.0f);
        g.setColour (Col::muted);
        g.setFont (Fonts::ui (12.0f, true).withExtraKerningFactor (0.14f));
        g.drawText ("MACROS", pMacros.reduced (20, 0).removeFromLeft (90), juce::Justification::centredLeft);

        auto seedBox = juce::Rectangle<int> (riddimizeBtn.getX() - 150, pMacros.getY(), 138, pMacros.getHeight());
        g.setFont (Fonts::mono (12.0f, true));
        g.setColour (Col::text2);
        g.drawText ("SEED " + juce::String (proc.getSeed()).paddedLeft ('0', 4), seedBox.withTrimmedBottom (pMacros.getHeight() / 2), juce::Justification::bottomRight);
        g.setFont (Fonts::ui (11.5f));
        g.setColour (Col::muted);
        g.drawText ("from sample DNA", seedBox.withTrimmedTop (pMacros.getHeight() / 2 + 2), juce::Justification::topRight);
    }
}

//==============================================================================
RiddimEditor::RiddimEditor (RiddimProcessor& p) : AudioProcessorEditor (p), content (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    content.setSize (RiddimContent::W, RiddimContent::H);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) RiddimContent::W / RiddimContent::H);
    setResizeLimits (640, 470, 1920, 1410);
    setSize (1024, 752);
}

RiddimEditor::~RiddimEditor() { setLookAndFeel (nullptr); }

void RiddimEditor::resized()
{
    const float scale = (float) getWidth() / (float) RiddimContent::W;
    content.setTransform (juce::AffineTransform::scale (scale));
}
