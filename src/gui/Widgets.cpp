#include "Widgets.h"
#include "../PluginProcessor.h"

//==============================================================================
Knob::Knob (APVTS& s, const juce::String& id, const juce::String& l, juce::Colour c, bool h, juce::String sub)
    : label (l), subtitle (std::move (sub)), horizontal (h)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setColour (juce::Slider::rotarySliderFillColourId, c);
    slider.setTitle (l);
    addAndMakeVisible (slider);
    att = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
    if (auto* p = s.getParameter (id))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    slider.onValueChange = [this] { repaint(); };
}

void Knob::resized()
{
    auto r = getLocalBounds();
    if (horizontal)
        slider.setBounds (r.removeFromLeft (r.getHeight()));
    else
    {
        const int sz = juce::jmin (r.getWidth(), r.getHeight() - 28);
        slider.setBounds (r.removeFromTop (sz).withSizeKeepingCentre (sz, sz));
    }
}

void Knob::paint (juce::Graphics& g)
{
    const auto value = slider.getTextFromValue (slider.getValue());
    if (horizontal)
    {
        auto r = getLocalBounds().withTrimmedLeft (slider.getRight() + 8);
        g.setColour (Col::text);
        g.setFont (Fonts::ui (15.0f, true));
        g.drawText (label, r.removeFromTop (r.getHeight() / 2).withTrimmedTop (2), juce::Justification::bottomLeft);
        g.setColour (Col::muted);
        g.setFont (Fonts::ui (11.5f));
        g.drawText (subtitle.isNotEmpty() ? subtitle : value, r, juce::Justification::topLeft);
        return;
    }
    auto r = getLocalBounds().withTop (slider.getBottom() + 2);
    g.setColour (Col::text2);
    g.setFont (Fonts::ui (11.5f, true));
    g.drawText (label, r.removeFromTop (14), juce::Justification::centred);
    g.setColour (Col::muted);
    g.setFont (Fonts::mono (10.5f));
    g.drawText (value, r.removeFromTop (13), juce::Justification::centred);
}

//==============================================================================
MiniBar::MiniBar (APVTS& s, const juce::String& id, const juce::String& l, juce::Colour c) : label (l)
{
    slider.setSliderStyle (juce::Slider::LinearBar);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setColour (juce::Slider::rotarySliderFillColourId, c);
    slider.setTitle (l);
    addAndMakeVisible (slider);
    att = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
    if (auto* p = s.getParameter (id))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    slider.onValueChange = [this] { repaint(); };
}

void MiniBar::paintOverChildren (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (8, 0);
    g.setFont (Fonts::mono (11.0f));
    g.setColour (Col::muted);
    g.drawText (label, r, juce::Justification::centredLeft);
    g.setColour (Col::text);
    g.setFont (Fonts::mono (11.0f, true));
    g.drawText (slider.getTextFromValue (slider.getValue()), r, juce::Justification::centredRight);
}

//==============================================================================
ChoiceButtons::ChoiceButtons (APVTS& s, const juce::String& id, const juce::StringArray& names, bool c) : compact (c)
{
    for (int i = 0; i < names.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (names[i]));
        b->setClickingTogglesState (false);
        b->onClick = [this, i] { if (att) att->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    if (auto* p = s.getParameter (id))
    {
        att = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { refresh (v); }, nullptr);
        att->sendInitialUpdate();
    }
}

void ChoiceButtons::refresh (float v)
{
    const int idx = juce::roundToInt (v);
    for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState (i == idx, juce::dontSendNotification);
}

void ChoiceButtons::resized()
{
    auto r = getLocalBounds();
    const int gap = compact ? 4 : 4;
    const int w = (r.getWidth() - gap * (buttons.size() - 1)) / juce::jmax (1, buttons.size());
    for (auto* b : buttons) { b->setBounds (r.removeFromLeft (w)); r.removeFromLeft (gap); }
}

//==============================================================================
Toggle::Toggle (APVTS& s, const juce::String& id, const juce::String& text)
{
    setButtonText (text);
    att = std::make_unique<APVTS::ButtonAttachment> (s, id, *this);
}

Choice::Choice (APVTS& s, const juce::String& id, const juce::StringArray& items)
{
    addItemList (items, 1);
    att = std::make_unique<APVTS::ComboBoxAttachment> (s, id, *this);
}

//==============================================================================
StepEditor::StepEditor (RiddimProcessor& p) : proc (p) { startTimerHz (30); }

juce::Rectangle<float> StepEditor::stepRect (int i) const
{
    auto r = getLocalBounds().toFloat().reduced (8.0f, 6.0f);
    const float gap = 5.0f;
    const float w = (r.getWidth() - gap * (kMaxSteps - 1)) / (float) kMaxSteps;
    return { r.getX() + (float) i * (w + gap), r.getY(), w, r.getHeight() };
}

int StepEditor::stepAt (float x) const
{
    for (int i = 0; i < kMaxSteps; ++i)
    {
        auto r = stepRect (i);
        if (x < r.getRight() + 2.5f) return i;
    }
    return kMaxSteps - 1;
}

void StepEditor::setValue (const juce::String& id, float v)
{
    if (auto* p = proc.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (v));
        p->endChangeGesture();
    }
}

void StepEditor::paint (juce::Graphics& g)
{
    g.setColour (Col::inset);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    const int len = (int) proc.apvts.getRawParameterValue (ID::length)->load();
    const int cur = proc.getCurrentStep();

    for (int i = 0; i < kMaxSteps; ++i)
    {
        auto r = stepRect (i);
        const bool active = i < len;
        const bool on = proc.apvts.getRawParameterValue (ID::stepOn (i))->load() > 0.5f;
        const float v = proc.apvts.getRawParameterValue (ID::stepVal (i))->load();
        auto gateLane = r.removeFromBottom (12.0f);
        r.removeFromBottom (5.0f);

        const float alpha = active ? 1.0f : 0.25f;
        if (on)
        {
            auto bar = r.withTop (r.getBottom() - juce::jmax (6.0f, r.getHeight() * v));
            if (i == cur && active)
            {
                g.setColour (Col::accent.withAlpha (0.25f));
                g.fillRoundedRectangle (bar.expanded (3.0f), 5.0f);
            }
            g.setColour (Col::accent.withAlpha (alpha));
            g.fillRoundedRectangle (bar, 3.0f);
        }
        else
        {
            g.setColour (Col::track.withAlpha (alpha));
            g.fillRoundedRectangle (r.withTop (r.getBottom() - 6.0f), 3.0f);
        }
        g.setColour ((on ? Col::accent : Col::track).withAlpha (alpha));
        g.fillEllipse (gateLane.withSizeKeepingCentre (9.0f, 9.0f));
        if (i == cur && active)
        {
            g.setColour (Col::text.withAlpha (0.8f));
            g.drawEllipse (gateLane.withSizeKeepingCentre (13.0f, 13.0f), 1.0f);
        }
    }
}

void StepEditor::mouseDown (const juce::MouseEvent& e)
{
    const int i = stepAt ((float) e.x);
    auto r = stepRect (i);
    dragStep = i;
    if ((float) e.y > r.getBottom() - 16.0f)
    {
        draggingGate = true;
        dragGateValue = ! (proc.apvts.getRawParameterValue (ID::stepOn (i))->load() > 0.5f);
        setValue (ID::stepOn (i), dragGateValue ? 1.0f : 0.0f);
    }
    else
    {
        draggingGate = false;
        mouseDrag (e);
    }
}

void StepEditor::mouseDrag (const juce::MouseEvent& e)
{
    const int i = stepAt ((float) e.x);
    if (draggingGate)
    {
        if (i != dragStep) { dragStep = i; setValue (ID::stepOn (i), dragGateValue ? 1.0f : 0.0f); }
        return;
    }
    auto r = stepRect (i);
    r.removeFromBottom (17.0f);
    const float v = juce::jlimit (0.0f, 1.0f, (r.getBottom() - (float) e.y) / r.getHeight());
    if (proc.apvts.getRawParameterValue (ID::stepOn (i))->load() < 0.5f) setValue (ID::stepOn (i), 1.0f);
    setValue (ID::stepVal (i), v);
}

void StepEditor::mouseUp (const juce::MouseEvent&) { dragStep = -1; draggingGate = false; }

//==============================================================================
WaveView::WaveView (RiddimProcessor& p) : proc (p) { startTimerHz (30); }

void WaveView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Col::inset);
    g.fillRoundedRectangle (r, 8.0f);
    juce::Path border; border.addRoundedRectangle (r.reduced (0.5f), 8.0f);
    juce::Path dashed; const float d[] { 4.0f, 3.0f };
    juce::PathStrokeType (1.0f).createDashedStroke (dashed, border, d, 2);
    g.setColour (hover ? Col::accent : Col::track.brighter (0.3f));
    g.fillPath (dashed);

    auto s = proc.getSample();
    const float mid = r.getCentreY(), half = r.getHeight() * 0.42f;
    if (s && ! s->overview.empty())
    {
        g.setColour (Col::accent.withAlpha (0.38f));
        const int n = (int) s->overview.size();
        for (int i = 0; i < n; ++i)
        {
            const float x = r.getX() + 4.0f + (r.getWidth() - 8.0f) * (float) i / (float) (n - 1);
            const float a = s->overview[(size_t) i] * half;
            g.drawVerticalLine ((int) x, mid - a, mid + a);
        }
    }

    const float scanParam = proc.apvts.getRawParameterValue (ID::scan)->load();
    const float scanLive = proc.getCurrentScan();
    const float grainMs = proc.apvts.getRawParameterValue (ID::grain)->load();
    const float dur = s ? (float) s->durationSeconds() : 1.0f;
    const float winW = juce::jlimit (6.0f, r.getWidth() * 0.5f, r.getWidth() * grainMs * 0.001f / juce::jmax (0.05f, dur));
    const float xs = r.getX() + 4.0f + (r.getWidth() - 8.0f) * scanParam;
    const float xl = r.getX() + 4.0f + (r.getWidth() - 8.0f) * scanLive;
    g.setColour (Col::accent.withAlpha (0.12f));
    g.fillRect (juce::Rectangle<float> (xs, r.getY(), winW, r.getHeight()));
    g.setColour (Col::accent);
    g.fillRect (juce::Rectangle<float> (xs - 1.0f, r.getY(), 2.0f, r.getHeight()));
    g.setColour (Col::text.withAlpha (0.6f));
    g.fillRect (juce::Rectangle<float> (xl - 0.5f, r.getY() + 6.0f, 1.0f, r.getHeight() - 12.0f));

    g.setFont (Fonts::mono (10.0f));
    g.setColour (Col::muted);
    const auto hint = proc.isAnalysing() ? juce::String ("ANALYSING...")
                    : juce::String ("DROP ANY AUDIO / CLICK TO LOAD");
    g.drawText (hint, r.reduced (8.0f, 5.0f), juce::Justification::topLeft);
    g.setColour (Col::accent);
    g.drawText ("SCAN " + juce::String (juce::roundToInt (scanParam * 100)) + "%", r.reduced (8.0f, 5.0f), juce::Justification::bottomRight);
    if (proc.getLastError().isNotEmpty())
    {
        g.setColour (Col::red);
        g.drawText (proc.getLastError(), r.reduced (8.0f, 5.0f), juce::Justification::bottomLeft);
    }
}

void WaveView::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked()) return;
    chooser = std::make_unique<juce::FileChooser> ("Load a sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f.existsAsFile()) proc.loadSampleAsync (f);
                          });
}

void WaveView::filesDropped (const juce::StringArray& files, int, int)
{
    hover = false;
    if (! files.isEmpty()) proc.loadSampleAsync (juce::File (files[0]));
}

//==============================================================================
void StackView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Col::inset);
    g.fillRoundedRectangle (r, 8.0f);

    auto s = proc.getSample();
    if (s == nullptr) return;
    const int mode = (int) proc.apvts.getRawParameterValue (ID::mode)->load();
    const int copies = (int) proc.apvts.getRawParameterValue (ID::copies)->load();
    const float spread = proc.apvts.getRawParameterValue (ID::spread)->load();
    const float scan = proc.getCurrentScan();
    const Wavetable& wt = mode == 2 ? squareTable() : s->frames;
    const float frame = mode == 2 ? 0.0f : scan * (float) (wt.getNumFrames() - 1);

    auto area = r.reduced (10.0f, 14.0f);
    const int cycles = 3;
    for (int k = copies - 1; k >= 0; --k)
    {
        juce::Path p;
        const int N = 300;
        for (int i = 0; i <= N; ++i)
        {
            const double ph = (double) i / N * cycles + spread / 360.0 * k;
            const float v = wt.read (frame, ph, 4);
            const float x = area.getX() + area.getWidth() * (float) i / (float) N;
            const float y = area.getCentreY() - v * area.getHeight() * 0.48f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        const float a = 1.0f - 0.7f * (float) k / (float) juce::jmax (1, copies - 1);
        g.setColour (Col::accent.withAlpha (0.25f * a));
        g.strokePath (p, juce::PathStrokeType (4.0f));
        g.setColour (Col::accent.withAlpha (a));
        g.strokePath (p, juce::PathStrokeType (1.6f));
    }
    g.setFont (Fonts::mono (10.0f));
    g.setColour (Col::muted);
    g.drawText (juce::String (copies) + " COPIES " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7 \xce\x94\xcf\x86 ")) + juce::String (juce::roundToInt (spread)) + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0")),
                r.reduced (10.0f, 4.0f), juce::Justification::topRight);
}

//==============================================================================
FxCard::FxCard (APVTS& s, const juce::String& t, const juce::String& powerId, const juce::String& typeId,
                const juce::StringArray& types, std::vector<std::pair<juce::String, juce::String>> ks,
                std::vector<std::pair<juce::String, juce::String>> toggles)
    : title (t), power (s, powerId)
{
    addAndMakeVisible (power);
    power.setTitle (t + " on");
    if (typeId.isNotEmpty()) { type = std::make_unique<Choice> (s, typeId, types); addAndMakeVisible (*type); }
    for (auto& [id, text] : toggles) addAndMakeVisible (extras.add (new Toggle (s, id, text)));
    for (auto& [id, label] : ks) addAndMakeVisible (knobs.add (new Knob (s, id, label)));
}

void FxCard::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (Col::inset);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (power.getToggleState() ? Col::accent.withAlpha (0.45f) : Col::track);
    g.drawRoundedRectangle (r, 8.0f, 1.0f);
    g.setColour (Col::text);
    g.setFont (Fonts::ui (13.0f, true));
    g.drawText (title, getLocalBounds().reduced (10, 6).removeFromTop (18), juce::Justification::centredLeft);
}

void FxCard::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    auto top = r.removeFromTop (18);
    power.setBounds (top.removeFromRight (20));
    r.removeFromTop (4);
    if (type && extras.size() >= 2)
    {
        type->setBounds (r.removeFromTop (20));
        r.removeFromTop (4);
        auto row = r.removeFromTop (16);
        const int w = row.getWidth() / extras.size();
        for (auto* t : extras) t->setBounds (row.removeFromLeft (w));
        r.removeFromTop (4);
    }
    else if (type || ! extras.isEmpty())
    {
        auto row = r.removeFromTop (20);
        if (type) { type->setBounds (extras.isEmpty() ? row : row.removeFromLeft (row.getWidth() * 55 / 100)); row.removeFromLeft (4); }
        if (! extras.isEmpty())
        {
            const int w = row.getWidth() / extras.size();
            for (auto* t : extras) t->setBounds (row.removeFromLeft (w));
        }
        r.removeFromTop (6);
    }
    if (knobs.isEmpty()) return;
    const int w = r.getWidth() / knobs.size();
    for (auto* k : knobs) k->setBounds (r.removeFromLeft (w));
}
