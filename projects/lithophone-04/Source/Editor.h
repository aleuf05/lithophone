#pragma once
#include "Processor.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace swarm
{
class Editor final : public juce::AudioProcessorEditor
{
public:
    explicit Editor(Processor&);
    ~Editor() override;
    void resized() override;

private:
    class Panel;
    std::unique_ptr<Panel> panel;
};
}
