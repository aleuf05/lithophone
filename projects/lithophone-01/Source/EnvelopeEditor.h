#pragma once
#include "Parameters.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace lithophone
{
class EnvelopeEditor final : public juce::Component
{
public:
    EnvelopeEditor(juce::AudioProcessorValueTreeState&, bool filterEnvelope, juce::Colour accent);
    ~EnvelopeEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void highlightKnob(Param, bool);
    juce::String explanation(Param) const;

private:
    enum Stage { attack, decay, sustain, release, stages };
    class Handle;
    struct Shape
    {
        juce::Point<float> onset, peak, settled, held, keyUp, end;
    };

    juce::Rectangle<float> plot() const;
    float holdWidth() const;
    float widthFor(Stage, float seconds) const;
    float timeAtWidth(Stage, float width) const;
    void updateShape();
    void updateHover(Stage, bool);
    void begin(Stage, juce::Point<float>);
    void drag(juce::Point<float>);
    void finish();
    bool step(Stage, const juce::KeyPress&);
    int highlighted() const;

    const std::array<Param, stages> parameters;
    const bool filter;
    const juce::Colour accent;
    std::array<float, stages> values {};
    std::array<std::unique_ptr<Handle>, stages> handles;
    std::array<std::unique_ptr<juce::ParameterAttachment>, stages> attachments;
    Shape shape {};
    juce::Point<float> dragOrigin;
    float dragValue = 0;
    int hovering = -1, knob = -1, dragging = -1;
};
}
