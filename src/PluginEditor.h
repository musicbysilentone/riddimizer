#pragma once
#include "PluginProcessor.h"
#include "gui/Widgets.h"

// All widgets live on a fixed design canvas which the editor scales.
class RiddimContent : public juce::Component, private juce::ChangeListener, private juce::Timer
{
public:
    explicit RiddimContent (RiddimProcessor& p);
    ~RiddimContent() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int W = 1280, H = 1100;

private:
    RiddimProcessor& proc;
    APVTS& s;

    // header
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, aBtn { "A" }, bBtn { "B" }, updateBtn;
    ChoiceButtons tuneMode;
    Toggle autoLvl;
    MiniBar outBar;

    // 01 source / 02 engine / 03 sub
    ChoiceButtons modeTabs;
    WaveView wave;
    juce::TextButton prevSample { "<" }, nextSample { ">" };
    SmallToggle mainMute, mainSolo, subMute, subSolo;
    StackView stack;
    juce::OwnedArray<Knob> engineKnobs, subKnobs;
    std::unique_ptr<Knob> sinePdKnob;
    int shownMode = -1;
    void updateModeKnobs();
    Toggle subFollow;

    // 04 envelope / 05 sample play
    AdsrView adsr;
    juce::OwnedArray<Knob> envKnobs, playKnobs;

    // 06 rhythm / 07 fills
    ChoiceButtons rateBtns;
    Choice target, shape;
    StepEditor steps;
    juce::OwnedArray<MiniBar> rhythmBars;
    Toggle retrig;
    juce::OwnedArray<FillButton> fills;

    // 08 fx
    juce::OwnedArray<FxCard> cards;

    // macros
    juce::OwnedArray<Knob> macros;
    juce::TextButton riddimizeBtn { "RIDDIMIZE" };

    // locks
    juce::TextButton lockEngine { "LOCK" }, lockSub { "LOCK" }, lockRhythm { "LOCK" }, lockFx { "LOCK" };

    // panel rectangles (design coordinates)
    juce::Rectangle<int> header, pSource, pEngine, pSub, pEnv, pPlay, pRhythm, pFills, pFx, pMacros;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override { repaint (header); repaint (pSource.withHeight (40)); updateModeKnobs(); }
    void syncFromProcessor();
    void syncUpdater();
    void panel (juce::Graphics&, juce::Rectangle<int> r, const juce::String& title, const juce::String& right = {}, int rightInset = 60) const;
};

class RiddimEditor : public juce::AudioProcessorEditor
{
public:
    explicit RiddimEditor (RiddimProcessor&);
    ~RiddimEditor() override;
    void paint (juce::Graphics& g) override { g.fillAll (Col::bg); }
    void resized() override;

private:
    RiddimLookAndFeel lnf;
    RiddimContent content;
    juce::TooltipWindow tooltips { this, 600 };
};
