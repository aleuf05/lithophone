#pragma once
#include "Processor.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace lithophone
{
class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor(Processor&);
    ~Editor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    class Panel;
    void timerCallback() override;
    std::unique_ptr<Panel> panel;
};
}

