#pragma once
#include "Processor.h"

namespace deo
{
class Editor final : public juce::AudioProcessorEditor
{
public:
    explicit Editor(Processor&);
    ~Editor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    class Panel;
    std::unique_ptr<Panel> panel;
};
}
