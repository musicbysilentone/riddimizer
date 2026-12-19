#include "RiddimLookAndFeel.h"

juce::Font Fonts::ui (float h, bool bold)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}

juce::Font Fonts::mono (float h, bool bold)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, bold ? juce::Font::bold : juce::Font::plain));
}

RiddimLookAndFeel::RiddimLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Col::bg);
    setColour (juce::Slider::rotarySliderFillColourId, Col::accent);
    setColour (juce::Slider::textBoxTextColourId, Col::text);
    setColour (juce::ComboBox::backgroundColourId, Col::inset);
    setColour (juce::ComboBox::textColourId, Col::accent);
    setColour (juce::ComboBox::outlineColourId, Col::track);
    setColour (juce::ComboBox::arrowColourId, Col::accent);
    setColour (juce::PopupMenu::backgroundColourId, Col::panel);
    setColour (juce::PopupMenu::textColourId, Col::text2);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Col::accentBg);
    setColour (juce::PopupMenu::highlightedTextColourId, Col::accent);
    setColour (juce::TextButton::buttonColourId, Col::button);
    setColour (juce::TextButton::buttonOnColourId, Col::accent);
    setColour (juce::TextButton::textColourOffId, Col::text2);
    setColour (juce::TextButton::textColourOnId, Col::bg);
    setColour (juce::ToggleButton::textColourId, Col::text2);
    setColour (juce::ToggleButton::tickColourId, Col::accent);
    setColour (juce::Label::textColourId, Col::text);
}

// LED ring knob: 24 segments, lit ones glow, dark centre with a dotted ring and a pointer dot.
void RiddimLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                          float a0, float a1, juce::Slider& s)
{
    const auto col = s.findColour (juce::Slider::rotarySliderFillColourId);
    const float size = (float) juce::jmin (w, h);
    const float cx = (float) x + (float) w * 0.5f, cy = (float) y + (float) h * 0.5f;
    const float R = size * 0.5f - 1.0f;
    const float rOut = R * 0.89f, rIn = R * 0.72f;
    constexpr int N = 24;

    g.setColour (Col::border);
    g.drawEllipse (cx - R, cy - R, 2 * R, 2 * R, 1.0f);

    auto seg = [&] (int i)
    {
        const float a = a0 + (a1 - a0) * (float) i / (float) (N - 1) - juce::MathConstants<float>::halfPi;
        return juce::Line<float> (cx + rIn * std::cos (a), cy + rIn * std::sin (a), cx + rOut * std::cos (a), cy + rOut * std::sin (a));
    };
    const float thick = juce::jmax (1.6f, size * 0.045f);
    for (int i = 0; i < N; ++i)
    {
        const bool lit = (float) i / (float) (N - 1) <= pos + 0.001f && s.isEnabled();
        const auto ln = seg (i);
        if (lit)
        {
            g.setColour (col.withAlpha (0.22f));
            g.drawLine (ln, thick * 3.0f);
        }
        g.setColour (lit ? col : Col::track);
        g.drawLine (ln, thick);
    }

    const float rd = R * 0.56f;
    g.setColour (Col::inset);
    g.fillEllipse (cx - rd, cy - rd, 2 * rd, 2 * rd);
    g.setColour (Col::track);
    g.drawEllipse (cx - rd, cy - rd, 2 * rd, 2 * rd, 1.5f);

    const float rr = R * 0.42f;
    juce::Path ring; ring.addEllipse (cx - rr, cy - rr, 2 * rr, 2 * rr);
    juce::Path dashed;
    const float dashes[] { 1.5f, 2.5f };
    juce::PathStrokeType (1.0f).createDashedStroke (dashed, ring, dashes, 2);
    g.setColour (col.withAlpha (0.4f));
    g.fillPath (dashed);

    const float a = a0 + (a1 - a0) * pos - juce::MathConstants<float>::halfPi;
    const float pr = R * 0.4f, dot = juce::jmax (2.0f, size * 0.05f);
    const float px = cx + pr * std::cos (a), py = cy + pr * std::sin (a);
    g.setColour (col.withAlpha (0.35f));
    g.fillEllipse (px - dot * 2, py - dot * 2, dot * 4, dot * 4);
    g.setColour (col);
    g.fillEllipse (px - dot, py - dot, dot * 2, dot * 2);
}

void RiddimLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const bool big = b.getProperties()["big"];
    if (big)
    {
        g.setColour (Col::accent.withAlpha (down ? 0.5f : 0.25f));
        g.fillRoundedRectangle (r.expanded (2.0f), 12.0f);
        g.setColour (down ? Col::accent.darker (0.2f) : (over ? Col::accent.brighter (0.2f) : Col::accent));
        g.fillRoundedRectangle (r, 10.0f);
        return;
    }
    g.setColour (on ? Col::accent : (down ? Col::accentBg : Col::button));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (on ? Col::accent : (over ? Col::accent.withAlpha (0.6f) : Col::track));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
}

void RiddimLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool big = b.getProperties()["big"];
    const bool on = b.getToggleState();
    g.setColour (big || on ? Col::bg : Col::text2);
    g.setFont (big ? Fonts::ui (20.0f, true) : Fonts::ui (12.5f, true));
    juce::String t = b.getButtonText();
    if (big) { juce::String sp; for (auto c : t) { sp << juce::String::charToString (c) << " "; } t = sp.trimEnd(); }
    g.drawFittedText (t, b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 2);
}

// Small power-LED toggle.
void RiddimLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const auto r = b.getLocalBounds().toFloat();
    const float d = 9.0f;
    const float cx = r.getX() + d * 0.5f + 2.0f, cy = r.getCentreY();
    const bool on = b.getToggleState();
    if (on)
    {
        g.setColour (Col::accent.withAlpha (0.3f));
        g.fillEllipse (cx - d, cy - d, d * 2, d * 2);
    }
    g.setColour (on ? Col::accent : (over ? Col::muted : Col::track));
    g.fillEllipse (cx - d * 0.5f, cy - d * 0.5f, d, d);
    if (b.getButtonText().isNotEmpty())
    {
        g.setColour (on ? Col::text2 : Col::muted);
        g.setFont (Fonts::ui (12.0f));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (d + 8.0f), juce::Justification::centredLeft);
    }
}

void RiddimLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& c)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (Col::inset);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (c.hasKeyboardFocus (true) ? Col::accent : Col::track);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    juce::Path p;
    const float ax = (float) w - 12.0f, ay = (float) h * 0.5f;
    p.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour (Col::accent);
    g.fillPath (p);
}

void RiddimLookAndFeel::positionComboBoxText (juce::ComboBox& c, juce::Label& l)
{
    l.setBounds (6, 0, c.getWidth() - 22, c.getHeight());
    l.setFont (getComboBoxFont (c));
}

// Bar slider used for compact values (swing, gate...).
void RiddimLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                          juce::Slider::SliderStyle, juce::Slider& s)
{
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    g.setColour (Col::inset);
    g.fillRoundedRectangle (r, 4.0f);
    auto fill = r.withRight (juce::jmax (r.getX(), pos));
    g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId).withAlpha (0.28f));
    g.fillRoundedRectangle (fill, 4.0f);
    g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId));
    g.fillRect (juce::Rectangle<float> (pos - 1.0f, r.getY() + 3, 2.0f, r.getHeight() - 6));
    g.setColour (Col::track);
    g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
}
