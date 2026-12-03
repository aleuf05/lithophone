#pragma once
#include "Processor.h"

namespace matter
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

