#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace Col
{
    const juce::Colour bg      { 0xff000000 };
    const juce::Colour panel   { 0xff050a07 };
    const juce::Colour border  { 0xff0f2a1c };
    const juce::Colour inset   { 0xff020604 };
    const juce::Colour button  { 0xff07130d };
    const juce::Colour track   { 0xff12301f };
    const juce::Colour muted   { 0xff6fa88a };
    const juce::Colour text2   { 0xffb5d9c4 };
    const juce::Colour text    { 0xffe6fff1 };
    const juce::Colour accent  { 0xff00ff9c };
    const juce::Colour sub     { 0xff5cffe1 };
    const juce::Colour accentBg{ 0xff00331f };
    const juce::Colour red     { 0xffff5c5c };
}

namespace Fonts
{
    juce::Font ui (float h, bool bold = false);
    juce::Font mono (float h, bool bold = false);
}

class RiddimLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RiddimLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return Fonts::ui (13.0f, true); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override { return Fonts::ui (14.0f); }
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
};
