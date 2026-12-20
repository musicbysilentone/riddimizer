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
      autoLvl (s, ID::autoLevel, "LEVEL MATCH"),
      outBar (s, ID::outGain, "OUT"),
      modeTabs (s, ID::mode, modeNames()),
      wave (p),
      mainMute (s, ID::mainMute, "M", Col::red), mainSolo (s, ID::mainSolo, "S", juce::Colour (0xffffd23d)),
      subMute (s, ID::subMute, "M", Col::red), subSolo (s, ID::subSolo, "S", juce::Colour (0xffffd23d)),
      stack (p),
      subFollow (s, ID::subFollow, "Sub follows bass envelope"),
      tuneMode (s, ID::tuneMode, tuneModeNames(), true),
      adsr (s),
      rateBtns (s, ID::rate, rateNames(), true),
      target (s, ID::target, targetNames()),
      shape (s, ID::shape, shapeNames()),
      steps (p),
      retrig (s, ID::retrig, "RETRIG")
{
    for (auto* c : std::initializer_list<juce::Component*> { &prevBtn, &nextBtn, &aBtn, &bBtn, &autoLvl, &outBar,
                                                             &modeTabs, &wave, &prevSample, &nextSample,
                                                             &mainMute, &mainSolo, &subMute, &subSolo,
                                                             &stack, &subFollow, &adsr, &tuneMode, &updateBtn, &rateBtns, &target,
                                                             &shape, &steps, &retrig, &riddimizeBtn,
                                                             &lockEngine, &lockSub, &lockRhythm, &lockFx })
        addAndMakeVisible (c);

    prevBtn.setTooltip ("Previous RIDDIMIZE result");
    nextBtn.setTooltip ("Next RIDDIMIZE result");
    prevBtn.onClick = [this] { proc.historyStep (-1); };
    nextBtn.onClick = [this] { proc.historyStep (1); };
    aBtn.onClick = [this] { proc.selectAB (0); };
    bBtn.onClick = [this] { proc.selectAB (1); };
    prevSample.setTooltip ("Previous sample in this folder");
    nextSample.setTooltip ("Next sample in this folder");
    prevSample.onClick = [this] { proc.browseSample (-1); };
    nextSample.onClick = [this] { proc.browseSample (1); };
    mainMute.setTooltip ("Mute the sample voice");  mainSolo.setTooltip ("Solo the sample voice");
    subMute.setTooltip ("Mute the sub");            subSolo.setTooltip ("Solo the sub");
    updateBtn.onClick = [this]
    {
        auto st = proc.updater.getState();
        if (st == Updater::State::Available || st == Updater::State::Failed) proc.updater.downloadAndInstall();
    };
    proc.updater.addChangeListener (this);
    syncUpdater();
    proc.updater.checkIfDue();
    autoLvl.setTooltip ("Learns the loudness of a new patch while you play, then keeps it fixed");

    const std::pair<const char*, const char*> ek[] { { ID::scan, "SCAN" }, { ID::copies, "COPIES" }, { ID::spread, "SPREAD" }, { ID::detune, "DETUNE" },
                                                     { ID::grain, "GRAIN" }, { ID::fm, "FM" }, { ID::ratio, "RATIO" }, { ID::fold, "FOLD" } };
    for (auto& [id, l] : ek) addAndMakeVisible (engineKnobs.add (new Knob (s, id, l)));
    sinePdKnob = std::make_unique<Knob> (s, ID::pdSine, "SINE PD");
    addChildComponent (*sinePdKnob);

    const std::pair<const char*, const char*> sk[] { { ID::subLevel, "LEVEL" }, { ID::subOct, "OCTAVE" }, { ID::subShape, "SHAPE" }, { ID::xover, "X-OVER" } };
    for (auto& [id, l] : sk) addAndMakeVisible (subKnobs.add (new Knob (s, id, l, Col::sub)));

    const std::pair<const char*, const char*> env[] { { ID::ampA, "ATTACK" }, { ID::ampD, "DECAY" }, { ID::ampS, "SUSTAIN" }, { ID::ampR, "RELEASE" },
                                                      { ID::fadeIn, "FADE IN" }, { ID::fadeOut, "FADE OUT" } };
    for (auto& [id, l] : env) addAndMakeVisible (envKnobs.add (new Knob (s, id, l)));

    const std::pair<const char*, const char*> pk[] { { ID::smpOct, "OCTAVE" }, { ID::smpSemi, "SEMI" }, { ID::smpFine, "FINE" },
                                                     { ID::regStart, "START" }, { ID::regEnd, "END" }, { ID::playSpeed, "PLAY" } };
    for (auto& [id, l] : pk) addAndMakeVisible (playKnobs.add (new Knob (s, id, l)));

    const std::pair<const char*, const char*> rb[] { { ID::length, "STEPS" }, { ID::swing, "SWING" }, { ID::gate, "GATE" },
                                                     { ID::depth, "DEPTH" }, { ID::amtCut, "+CUTOFF" }, { ID::amtFm, "+FM" } };
    for (auto& [id, l] : rb) addAndMakeVisible (rhythmBars.add (new MiniBar (s, id, l)));

    const char* fillNames[] { "GUNSHOT", "STOP", "REVERSE", "BEND" };
    for (int f = 0; f < kNumFills; ++f)
        addAndMakeVisible (fills.add (new FillButton (p, f, fillNames[f], "note " + juce::String (kFillBaseNote + f))));
    addAndMakeVisible (fills.add (new FillButton (p, 4, "DRAG PATTERN LOOP AS WAV", {})));

    cards.add (new FxCard (s, "FILTER", ID::fltOn, ID::fltType, fltNames(), { { ID::fltCut, "CUTOFF" }, { ID::fltRes, "RES" } },
                           { { ID::fltKey, "KEY" }, { ID::fltPost, "POST" } }));
    cards.add (new FxCard (s, "DRIVE", ID::drvOn, ID::drvType, drvNames(), { { ID::drvAmt, "DRIVE" }, { ID::drvHp, "POST HP" } }));
    cards.add (new FxCard (s, "FLANGE", ID::flgOn, {}, {}, { { ID::flgTime, "TIME" }, { ID::flgFb, "FB" }, { ID::flgMix, "MIX" } },
                           { { ID::flgTune, "TUNE TO NOTE" } }));
    cards.add (new FxCard (s, "CHORUS", ID::chOn, {}, {}, { { ID::chDepth, "DEPTH" }, { ID::chMix, "MIX" } }));
    cards.add (new FxCard (s, "OTT", ID::ottOn, {}, {}, { { ID::ottDepth, "DEPTH" }, { ID::ottTime, "TIME" } }));
    cards.add (new FxCard (s, "CLIP + TAME", ID::clipOn, {}, {}, { { ID::clipCeil, "CEIL" }, { ID::eqFreq, "TAME" }, { ID::eqGain, "CUT" } }));
    cards.add (new FxCard (s, "MASTER DIST", ID::mdOn, ID::mdType, mdNames(), { { ID::mdDrive, "DRIVE" }, { ID::mdTone, "TONE" }, { ID::mdMix, "MIX" } }));
    for (auto* c : cards) addAndMakeVisible (c);

    const std::tuple<const char*, const char*, const char*> mk[] { { ID::grit, "GRIT", "drive + FM" }, { ID::wub, "WUB", "mod depth" },
                                                                   { ID::metal, "METAL", "flange + comb" }, { ID::squash, "SQUASH", "OTT" },
                                                                   { ID::flow, "FLOW", "swing + gate" } };
    for (auto& [id, l, sub] : mk) addAndMakeVisible (macros.add (new Knob (s, id, l, Col::accent, true, sub)));

    riddimizeBtn.getProperties().set ("big", true);
    riddimizeBtn.setTooltip ("New patch from the sample's DNA. Locked blocks stay as they are.");
    riddimizeBtn.onClick = [this] { proc.riddimizeNow(); };

    auto setupLock = [] (juce::TextButton& b, bool& flag)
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

RiddimContent::~RiddimContent() { proc.removeChangeListener (this); proc.updater.removeChangeListener (this); }

void RiddimContent::changeListenerCallback (juce::ChangeBroadcaster*) { syncFromProcessor(); syncUpdater(); repaint(); }

void RiddimContent::syncUpdater()
{
    using S = Updater::State;
    const auto st = proc.updater.getState();
    const bool show = st == S::Available || st == S::Downloading || st == S::Ready || st == S::Failed;
    updateBtn.setVisible (show);
    updateBtn.setToggleState (st == S::Available, juce::dontSendNotification);
    updateBtn.setButtonText (st == S::Available ? "UPDATE " + proc.updater.getLatestVersion()
                           : st == S::Downloading ? juce::String ("DOWNLOADING...")
                           : st == S::Ready ? juce::String ("RESTART DAW")
                           : juce::String ("UPDATE FAILED"));
    updateBtn.setTooltip (proc.updater.getMessage().isNotEmpty() ? proc.updater.getMessage()
                                                                 : "Download and install RIDDIMIZER " + proc.updater.getLatestVersion());
}

// PD CHAIN re-uses FM / RATIO as square PD amount / square ratio and swaps GRAIN for SINE PD.
void RiddimContent::updateModeKnobs()
{
    const int mode = (int) s.getRawParameterValue (ID::mode)->load();
    if (mode == shownMode) return;
    shownMode = mode;
    const bool pd = mode == 3;
    engineKnobs[4]->setVisible (! pd);
    sinePdKnob->setVisible (pd);
    engineKnobs[5]->setLabel (pd ? "SQ PD" : "FM");
    engineKnobs[6]->setLabel (pd ? "SQ RATIO" : "RATIO");
    repaint (pEngine);
}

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
    pEnv    = { 16, 392, 616, 150 };
    pPlay   = { 644, 392, 620, 150 };
    pRhythm = { 16, 554, 996, 200 };
    pFills  = { 1024, 554, 240, 200 };
    pFx     = { 16, 766, 1248, 200 };
    pMacros = { 16, 978, 1248, 106 };

    // header
    {
        auto r = header.reduced (16, 10);
        r.removeFromLeft (230);
        prevBtn.setBounds (r.removeFromLeft (32));
        r.removeFromLeft (6 + 270 + 6);
        nextBtn.setBounds (r.removeFromLeft (32));
        r.removeFromLeft (16);
        aBtn.setBounds (r.removeFromLeft (36)); r.removeFromLeft (4);
        bBtn.setBounds (r.removeFromLeft (36));
        r.removeFromLeft (12);
        updateBtn.setBounds (r.removeFromLeft (126));
        r.removeFromRight (30); // meter
        outBar.setBounds (r.removeFromRight (150)); r.removeFromRight (12);
        r.removeFromRight (70); // learned level text
        autoLvl.setBounds (r.removeFromRight (120));
    }

    auto inner = [] (juce::Rectangle<int> p) { return p.reduced (16); };
    auto lockIn = [] (juce::Rectangle<int> p) { return juce::Rectangle<int> (p.getRight() - 16 - 46, p.getY() + 14, 46, 22); };

    // 01 source: header row = title | M S | < name >
    {
        auto r = inner (pSource);
        auto top = r.removeFromTop (22);
        nextSample.setBounds (top.removeFromRight (24));
        top.removeFromRight (118);
        prevSample.setBounds (top.removeFromRight (24));
        top.removeFromRight (10);
        mainSolo.setBounds (top.removeFromRight (24)); top.removeFromRight (4);
        mainMute.setBounds (top.removeFromRight (24));
        r.removeFromTop (10);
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
        sinePdKnob->setBounds (engineKnobs[4]->getBounds());
        shownMode = -1;
        updateModeKnobs();
    }
    // 03 sub
    {
        auto l = lockIn (pSub);
        lockSub.setBounds (l);
        subSolo.setBounds (l.getX() - 30, l.getY(), 24, 22);
        subMute.setBounds (l.getX() - 58, l.getY(), 24, 22);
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
    // 04 envelope
    {
        auto r = inner (pEnv);
        r.removeFromTop (30);
        adsr.setBounds (r.removeFromLeft (190));
        r.removeFromLeft (10);
        const int w = r.getWidth() / envKnobs.size();
        for (auto* k : envKnobs) k->setBounds (r.removeFromLeft (w).reduced (2, 0));
    }
    // 05 sample play
    {
        auto r = inner (pPlay);
        tuneMode.setBounds (r.removeFromTop (22).removeFromRight (240));
        r.removeFromTop (8);
        const int w = r.getWidth() / playKnobs.size();
        for (auto* k : playKnobs) k->setBounds (r.removeFromLeft (w).reduced (2, 0));
    }
    // 06 rhythm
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
    // 07 fills
    {
        auto r = inner (pFills);
        r.removeFromTop (32);
        fills[4]->setBounds (r.removeFromBottom (26));
        r.removeFromBottom (8);
        const int bw = (r.getWidth() - 8) / 2, bh = (r.getHeight() - 8) / 2;
        for (int i = 0; i < 4; ++i)
            fills[i]->setBounds (r.getX() + (i % 2) * (bw + 8), r.getY() + (i / 2) * (bh + 8), bw, bh);
    }
    // 08 fx
    {
        lockFx.setBounds (lockIn (pFx));
        auto r = inner (pFx);
        r.removeFromTop (30);
        const int gap = 8;
        const int w = (r.getWidth() - gap * (cards.size() - 1)) / cards.size();
        for (auto* c : cards) { c->setBounds (r.removeFromLeft (w)); r.removeFromLeft (gap); }
    }
    // macros
    {
        auto r = pMacros.reduced (20, 18);
        r.removeFromLeft (96);
        riddimizeBtn.setBounds (r.removeFromRight (230).withSizeKeepingCentre (230, 64));
        r.removeFromRight (150);
        const int mw = r.getWidth() / macros.size();
        for (auto* k : macros) { k->setBounds (r.removeFromLeft (mw).withSizeKeepingCentre (mw - 6, 62)); }
    }
}

void RiddimContent::panel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, const juce::String& right, int rightInset) const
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
        g.drawText (right, t.withTrimmedRight (rightInset), juce::Justification::centredRight);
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

        // learned level
        auto lv = juce::Rectangle<int> (autoLvl.getRight() + 2, header.getY(), 70, header.getHeight());
        g.setFont (Fonts::mono (10.5f));
        g.setColour (proc.isLearningLevel() ? Col::sub : Col::muted);
        const float db = proc.getLevelMatchDb();
        g.drawText (proc.isLearningLevel() ? juce::String ("LEARNING") : (db >= 0 ? "+" : "") + juce::String (db, 1) + " dB",
                    lv, juce::Justification::centredLeft);

        // meter
        auto m = juce::Rectangle<int> (header.getRight() - 16 - 18, header.getY() + 12, 18, header.getHeight() - 24);
        for (int c = 0; c < 2; ++c)
        {
            auto bar = m.removeFromLeft (7).toFloat();
            m.removeFromLeft (4);
            g.setColour (Col::inset);
            g.fillRoundedRectangle (bar, 2.0f);
            const float pk = juce::jlimit (0.0f, 1.0f, proc.getPeak (c));
            const float pdb = juce::jmax (-48.0f, dsp::gainToDb (pk));
            auto fill = bar.withTop (bar.getBottom() - bar.getHeight() * (pdb + 48.0f) / 48.0f);
            g.setColour (pk > 0.98f ? Col::red : Col::accent);
            g.fillRoundedRectangle (fill, 2.0f);
        }
    }

    auto sample = proc.getSample();

    // ---- 01 source
    panel (g, pSource, "01" + dot + "Source");
    {
        auto nameArea = juce::Rectangle<int> (prevSample.getRight() + 4, prevSample.getY(), nextSample.getX() - prevSample.getRight() - 8, prevSample.getHeight());
        const auto folderPos = proc.getFolderPosition();
        g.setColour (Col::text2);
        g.setFont (Fonts::ui (11.5f, true));
        g.drawFittedText (sample ? sample->name : juce::String(), nameArea.withTrimmedBottom (9), juce::Justification::centred, 1);
        g.setColour (Col::muted);
        g.setFont (Fonts::mono (9.0f));
        g.drawText ((folderPos.isNotEmpty() ? folderPos + dot : juce::String()) + (sample ? juce::String (sample->durationSeconds(), 2) + " s" : juce::String()),
                    nameArea.withTrimmedTop (13), juce::Justification::centred);
    }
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
    static const char* modeDesc[] { "Scans the sample like a graintable", "Sample cycles folded into phased copies", "Sample drives FM of a square carrier", "sine > PD > square > PD > sample (only the sample sounds)" };
    const int mode = juce::jlimit (0, 3, (int) s.getRawParameterValue (ID::mode)->load());
    panel (g, pEngine, "02" + dot + "Engine" + dot + modeNames()[mode], modeDesc[mode]);
    panel (g, pSub, "03" + dot + "Sub");
    panel (g, pEnv, "04" + dot + "Amp envelope", "ADSR per note" + dot + "fades per step", 0);
    panel (g, pPlay, "05" + dot + "Sample play" + dot + "tune mode", "", 0);
    panel (g, pRhythm, "06" + dot + "Rhythm");
    panel (g, pFills, "07" + dot + "Fills");
    panel (g, pFx, "08" + dot + "FX chain", "filter > drive > flange > chorus > OTT > clip" + dot + "master dist on everything incl. sub");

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
    setResizeLimits (640, 550, 1920, 1650);
    setSize (960, 825);
}

RiddimEditor::~RiddimEditor() { setLookAndFeel (nullptr); }

void RiddimEditor::resized()
{
    const float scale = (float) getWidth() / (float) RiddimContent::W;
    content.setTransform (juce::AffineTransform::scale (scale));
}
