#include "Editor.h"

namespace swarm
{
namespace
{
const juce::Colour graphite { 0xff171b1f }, inset { 0xff111619 }, edge { 0xff323c42 };
const juce::Colour amber { 0xffffbd72 }, cyan { 0xff73dfda }, paper { 0xffeef2ef }, muted { 0xffa3b0b5 };

juce::Font type(float height, bool bold = false)
{
    return juce::Font(juce::FontOptions(height, bold ? juce::Font::bold : juce::Font::plain));
}

class Knobs final : public juce::LookAndFeel_V4
{
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float value,
                          float start, float end, juce::Slider& slider) override
    {
        const auto radius = .43f * static_cast<float>(std::min(w, h));
        const auto centre = juce::Rectangle<int>(x, y, w, h).toFloat().getCentre();
        const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
        const auto angle = start + (end - start) * value;
        auto arc = [&](float to, juce::Colour colour)
        {
            juce::Path path;
            path.addCentredArc(centre.x, centre.y, radius, radius, 0, start, to, true);
            g.setColour(colour);
            g.strokePath(path, juce::PathStrokeType(3.f, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));
        };
        arc(end, edge);
        if (value > .001f) arc(angle, accent);
        auto cap = juce::Rectangle<float>().withSizeKeepingCentre(radius * 1.53f, radius * 1.53f)
                                           .withCentre(centre);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff40494c), cap.getTopLeft(),
                                              inset, cap.getBottomRight(), false));
        g.fillEllipse(cap);
        g.setColour(edge);
        g.drawEllipse(cap, 1.f);
        const auto direction = juce::Point<float>(std::sin(angle), -std::cos(angle));
        g.setColour(accent);
        g.drawLine({ centre + direction * (radius * .48f), centre + direction * (radius * .7f) }, 2.f);
    }
};

class PhaseDisplay final : public juce::Component, private juce::Timer
{
public:
    explicit PhaseDisplay(const Scope& reader) : scope(reader) { startTimerHz(30); }
    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.setColour(inset);
        g.fillRoundedRectangle(bounds, 12.f);
        g.setColour(edge);
        g.drawRoundedRectangle(bounds.reduced(.5f), 12.f, 1.f);
        auto area = bounds.reduced(16.f);
        auto title = area.removeFromTop(18);
        g.setFont(type(13, true));
        g.setColour(paper);
        g.drawText("PHASE SPACE", title, juce::Justification::centredLeft);
        g.setColour(muted);
        g.setFont(type(12));
        const auto note = frame.note < 0 ? juce::String("No active voice")
            : juce::MidiMessage::getMidiNoteName(frame.note, true, true, 4);
        g.drawText("Latest active voice  /  " + note, title, juce::Justification::centredRight);
        auto meter = area.removeFromBottom(30);
        const auto centre = area.getCentre();
        const auto radius = .43f * std::min(area.getWidth(), area.getHeight());
        g.setColour(edge);
        for (const auto factor : { .33f, .66f, 1.f })
        {
            const auto diameter = 2.f * radius * factor;
            g.drawEllipse(juce::Rectangle<float>(diameter, diameter).withCentre(centre), 1.f);
        }
        g.drawHorizontalLine(static_cast<int>(centre.y), centre.x - radius, centre.x + radius);
        g.drawVerticalLine(static_cast<int>(centre.x), centre.y - radius, centre.y + radius);
        if (frame.note >= 0)
        {
            const auto coordinate = [&](Point p) { return centre + juce::Point<float>(radius * p.x, -radius * p.y); };
            g.setColour(amber);
            const auto tip = coordinate(frame.mean);
            g.drawLine({ centre, tip }, 2.5f);
            g.fillEllipse(juce::Rectangle<float>(6, 6).withCentre(tip));
            for (const auto point : frame.points)
            {
                g.setColour(cyan.withAlpha(.16f));
                g.fillEllipse(juce::Rectangle<float>(16, 16).withCentre(coordinate(point)));
                g.setColour(cyan);
                g.fillEllipse(juce::Rectangle<float>(7, 7).withCentre(coordinate(point)));
            }
        }
        g.setFont(type(13, true));
        g.setColour(muted);
        auto readout = meter.removeFromTop(17);
        g.drawText("SYNCHRONY", readout, juce::Justification::centredLeft);
        g.setColour(amber);
        g.drawText(juce::String(frame.order, 2), readout, juce::Justification::centredRight);
        auto rail = meter.withSizeKeepingCentre(meter.getWidth(), 5);
        g.setColour(edge);
        g.fillRoundedRectangle(rail, 2.5f);
        g.setColour(amber);
        g.fillRoundedRectangle(rail.withWidth(rail.getWidth() * frame.order), 2.5f);
    }

private:
    void timerCallback() override
    {
        Frame incoming;
        if (scope.read(incoming) && (incoming.note >= 0 || frame.note >= 0))
        {
            frame = incoming;
            repaint();
        }
    }
    const Scope& scope;
    Frame frame;
};
}

class Editor::Panel final : public juce::Component, private juce::Timer
{
public:
    explicit Panel(Processor& p) : processor(p), display(p.scope())
    {
        setLookAndFeel(&theme);
        addAndMakeVisible(display);
        patch.setColour(juce::ComboBox::backgroundColourId, inset);
        patch.setColour(juce::ComboBox::outlineColourId, edge);
        patch.setColour(juce::ComboBox::textColourId, paper);
        patch.setTextWhenNothingSelected("Custom patch");
        patch.setTitle("Factory preset");
        for (std::size_t i = 0; i < presets.size(); ++i) patch.addItem(presets[i].name, static_cast<int>(i) + 1);
        patch.onChange = [this] { processor.loadPreset(patch.getSelectedId() - 1); };
        addAndMakeVisible(patch);
        wave.setColour(juce::ComboBox::backgroundColourId, inset);
        wave.setColour(juce::ComboBox::outlineColourId, edge);
        wave.setColour(juce::ComboBox::textColourId, paper);
        wave.setTitle("Waveshape");
        wave.addItem("Pure sine", 1);
        wave.addItem("Harmonic", 2);
        wave.addItem("Saw", 3);
        waveAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            p.state, controls[waveform].id, wave);
        addAndMakeVisible(wave);
        for (std::size_t i = 0; i < waveform; ++i)
        {
            const auto& spec = controls[i];
            auto& dial = dials[i];
            dial.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            dial.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 66, 20);
            dial.setColour(juce::Slider::rotarySliderFillColourId, i <= width ? amber : cyan);
            dial.setColour(juce::Slider::textBoxTextColourId, paper);
            dial.setColour(juce::Slider::textBoxOutlineColourId, edge);
            dial.setColour(juce::Slider::textBoxBackgroundColourId, inset);
            dial.setTitle(spec.name);
            dial.setTooltip(i == coupling ? "Normalized coupling. The transition is near 1.0." : spec.name);
            dial.setWantsKeyboardFocus(true);
            addAndMakeVisible(dial);
            attachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                p.state, spec.id, dial);
            auto& label = labels[i];
            label.setText(i == compensation ? juce::String("COMPENSATE") : juce::String(spec.name).toUpperCase(), juce::dontSendNotification);
            label.setColour(juce::Label::textColourId, muted);
            label.setFont(type(12.f, true));
            label.setJustificationType(juce::Justification::centred);
            addAndMakeVisible(label);
        }
        timerCallback();
        startTimerHz(8);
    }

    ~Panel() override { stopTimer(); setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(graphite);
        g.setColour(edge);
        g.drawHorizontalLine(75, 20.f, static_cast<float>(getWidth() - 20));
        g.setColour(paper);
        g.setFont(type(32, true));
        g.drawText("SWARM", 22, 16, 160, 43, juce::Justification::centredLeft);
        g.setColour(amber);
        g.setFont(type(13, true));
        g.drawText("LITHOPHONE-04", 183, 28, 155, 25, juce::Justification::centredLeft);
        g.setColour(muted);
        g.setFont(type(13, true));
        g.drawText("AMPLITUDE ENVELOPE", 23, getHeight() - 137, 240, 16, juce::Justification::centredLeft);
        g.drawText("PERFORMANCE", 20 + (getWidth() - 40) * 4 / 9, getHeight() - 137, 215, 16, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto bounds = getLocalBounds().reduced(20);
        auto header = bounds.removeFromTop(48);
        patch.setBounds(header.removeFromRight(170).reduced(0, 9));
        header.removeFromRight(10);
        wave.setBounds(header.removeFromRight(108).reduced(0, 9));
        bounds.removeFromTop(20);
        auto bottom = bounds.removeFromBottom(96);
        bounds.removeFromBottom(30);
        auto left = bounds.removeFromLeft(144);
        auto right = bounds.removeFromRight(144);
        display.setBounds(bounds.reduced(8, 0));
        const auto leftHeight = left.getHeight() * 56 / 100;
        const auto rightHeight = right.getHeight() * 56 / 100;
        place(coupling, left.removeFromTop(leftHeight));
        place(coherence, left.reduced(13, 0));
        place(spread, right.removeFromTop(rightHeight));
        place(width, right.reduced(13, 0));
        const auto cell = bottom.getWidth() / 9;
        for (auto i = static_cast<int>(attack); i <= static_cast<int>(compensation); ++i)
            place(i, bottom.removeFromLeft(cell));
    }

private:
    void place(int index, juce::Rectangle<int> region)
    {
        labels[static_cast<std::size_t>(index)].setBounds(region.removeFromTop(20));
        dials[static_cast<std::size_t>(index)].setBounds(region.reduced(4, 2));
    }

    void timerCallback() override
    {
        patch.setSelectedId(processor.matchingPreset() + 1, juce::dontSendNotification);
    }

    Processor& processor;
    Knobs theme;
    PhaseDisplay display;
    juce::ComboBox patch, wave;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> waveAttachment;
    std::array<juce::Slider, parameterCount> dials;
    std::array<juce::Label, parameterCount> labels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, parameterCount> attachments;
};

Editor::Editor(Processor& p) : AudioProcessorEditor(p), panel(std::make_unique<Panel>(p))
{
    addAndMakeVisible(*panel);
    setResizable(true, true);
    setResizeLimits(780, 525, 1180, 790);
    setSize(820, 560);
}

Editor::~Editor() = default;
void Editor::resized() { panel->setBounds(getLocalBounds()); }
}
