#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "RiddimLookAndFeel.h"

class RiddimProcessor;
using APVTS = juce::AudioProcessorValueTreeState;

// Rotary LED knob with label + value underneath (or to the right when horizontal).
class Knob : public juce::Component
{
public:
    Knob (APVTS& s, const juce::String& paramId, const juce::String& label, juce::Colour colour = Col::accent, bool horizontal = false, juce::String subtitle = {});
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
    void setLabel (const juce::String& l) { if (l != label) { label = l; slider.setTitle (l); repaint(); } }
private:
    juce::String label, subtitle;
    bool horizontal;
    std::unique_ptr<APVTS::SliderAttachment> att;
};

// Compact horizontal bar with name + value text.
class MiniBar : public juce::Component
{
public:
    MiniBar (APVTS& s, const juce::String& paramId, const juce::String& label, juce::Colour colour = Col::accent);
    void resized() override { slider.setBounds (getLocalBounds()); }
    void paintOverChildren (juce::Graphics&) override;
    juce::Slider slider;
private:
    juce::String label;
    std::unique_ptr<APVTS::SliderAttachment> att;
};

// Row of radio buttons bound to a choice parameter.
class ChoiceButtons : public juce::Component
{
public:
    ChoiceButtons (APVTS& s, const juce::String& paramId, const juce::StringArray& names, bool compact = false);
    void resized() override;
private:
    juce::OwnedArray<juce::TextButton> buttons;
    std::unique_ptr<juce::ParameterAttachment> att;
    bool compact;
    void refresh (float v);
};

class Toggle : public juce::ToggleButton
{
public:
    Toggle (APVTS& s, const juce::String& paramId, const juce::String& text = {});
private:
    std::unique_ptr<APVTS::ButtonAttachment> att;
};

// Small text toggle (M / S / LOCK style) bound to a bool parameter.
class SmallToggle : public juce::TextButton
{
public:
    SmallToggle (APVTS& s, const juce::String& paramId, const juce::String& text, juce::Colour onColour = Col::accent);
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    juce::Colour onColour;
    std::unique_ptr<APVTS::ButtonAttachment> att;
};

// Draws the note ADSR curve with the step fades.
class AdsrView : public juce::Component, private juce::Timer
{
public:
    AdsrView (APVTS& s) : state (s) { startTimerHz (15); }
    void paint (juce::Graphics&) override;
private:
    APVTS& state;
    void timerCallback() override { repaint(); }
};

// Fill pad: hold the left part to play the fill live, drag the WAV tab into the DAW
// (or click it to render and show the file).
class FillButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    FillButton (RiddimProcessor& p, int what, const juce::String& name, const juce::String& sub);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
private:
    RiddimProcessor& proc;
    int what;
    juce::String name, sub;
    bool pressingFill = false, inTab = false, dragged = false, busy = false;
    juce::Rectangle<int> tabArea() const;
};

class Choice : public juce::ComboBox
{
public:
    Choice (APVTS& s, const juce::String& paramId, const juce::StringArray& items);
private:
    std::unique_ptr<APVTS::ComboBoxAttachment> att;
};

// Gate lane (dots) + value lane (bars), playhead highlight.
class StepEditor : public juce::Component, private juce::Timer
{
public:
    StepEditor (RiddimProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    RiddimProcessor& proc;
    int dragStep = -1;
    bool dragGateValue = false, draggingGate = false;
    juce::Rectangle<float> stepRect (int i) const;
    int stepAt (float x) const;
    void setValue (const juce::String& id, float v);
    void timerCallback() override { repaint(); }
};

// Waveform of the loaded sample, scan window, drag & drop / click to load.
class WaveView : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    WaveView (RiddimProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { hover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { hover = false; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
private:
    RiddimProcessor& proc;
    bool hover = false;
    int dragMarker = -1; // 0 start, 1 end
    juce::Rectangle<float> inner() const { return getLocalBounds().toFloat().reduced (4.0f, 0.0f); }
    float xFor (float norm) const { auto r = inner(); return r.getX() + r.getWidth() * norm; }
    int markerAt (float x) const;
    std::unique_ptr<juce::FileChooser> chooser;
    void timerCallback() override { repaint(); }
};

// Draws the current RESYNTH frame stacked into N phased copies.
class StackView : public juce::Component, private juce::Timer
{
public:
    StackView (RiddimProcessor& p) : proc (p) { startTimerHz (20); }
    void paint (juce::Graphics&) override;
private:
    RiddimProcessor& proc;
    void timerCallback() override { repaint(); }
};

// One FX module card: title + power + optional type + up to 3 knobs.
class FxCard : public juce::Component
{
public:
    FxCard (APVTS& s, const juce::String& title, const juce::String& powerId,
            const juce::String& typeId, const juce::StringArray& types,
            std::vector<std::pair<juce::String, juce::String>> knobs,
            std::vector<std::pair<juce::String, juce::String>> toggles = {});
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    juce::String title;
    Toggle power;
    std::unique_ptr<Choice> type;
    juce::OwnedArray<Toggle> extras;
    juce::OwnedArray<Knob> knobs;
};
