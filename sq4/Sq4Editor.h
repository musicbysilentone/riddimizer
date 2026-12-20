#pragma once
#include "Sq4Processor.h"
#include "gui/RiddimLookAndFeel.h"

class Sq4Editor : public juce::AudioProcessorEditor, private juce::ChangeListener, private juce::Timer
{
public:
    explicit Sq4Editor (Sq4Processor&);
    ~Sq4Editor() override;
    void paint (juce::Graphics&) override { }
    void resized() override;

    static constexpr int W = 960, H = 600;

    class Content;
private:
    RiddimLookAndFeel lnf;
    std::unique_ptr<Content> content;
    juce::TooltipWindow tips { this, 600 };
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    Sq4Processor& proc;
};
