#include "Editor.h"
#include "EnvelopeEditor.h"
#include "Presets.h"
#include <cmath>

namespace lithophone
{
namespace
{
const juce::Colour graphite { 0xff14191d };
const juce::Colour panelTop { 0xff242b31 };
const juce::Colour panelBottom { 0xff1c2227 };
const juce::Colour panelEdge { 0xff3a454d };
const juce::Colour muted { 0xffa6b3ba };
const juce::Colour paper { 0xffecf0ef };
const juce::Colour amber { 0xffeab66d };
const juce::Colour cyan { 0xff7bd5df };
constexpr int width = 1192, height = 796;
constexpr int graphHeight = 174, graphOffset = 40;

juce::Font face(float size, bool bold = false)
{
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

struct Section
{
    const char* title;
    juce::Rectangle<int> bounds;
    std::initializer_list<Param> controls;
    bool effects = false;
    int envelope = -1;
};

const std::array sections {
    Section { "OSCILLATOR 1", { 18, 89, 302, 144 }, { wave1, oct1, detune1, level1 } },
    Section { "OSCILLATOR 2", { 332, 89, 302, 144 }, { wave2, oct2, detune2, level2 } },
    Section { "LOW-PASS FILTER", { 646, 89, 250, 144 }, { cutoff, resonance, filterDepth } },
    Section { "AMPLITUDE ENVELOPE", { 18, 243, 572, 338 }, { ampA, ampD, ampS, ampR }, false, 0 },
    Section { "FILTER ENVELOPE", { 602, 243, 572, 338 }, { filterA, filterD, filterS, filterR }, false, 1 },
    Section { "LFO", { 908, 89, 266, 144 }, { lfoRate, lfoPitch, lfoFilter } },
    Section { "SATURATION", { 18, 613, 136, 165 }, { drive }, true },
    Section { "STEREO DELAY", { 166, 613, 294, 165 }, { delayTime, feedback, delayMix }, true },
    Section { "REVERB", { 472, 613, 294, 165 }, { room, damping, reverbMix }, true },
    Section { "MASTER OUTPUT", { 778, 613, 396, 165 }, { master }, true }
};

class Knob final : public juce::Slider
{
public:
    Knob(Param p, juce::Colour colour) : param(p), accent(colour)
    {
        setSliderStyle(RotaryHorizontalVerticalDrag);
        setRotaryParameters(juce::degreesToRadians(220.0f), juce::degreesToRadians(500.0f), true);
        setTextBoxStyle(NoTextBox, true, 0, 0);
        setDoubleClickReturnValue(true, specs[p].initial);
        setWantsKeyboardFocus(true);
        setScrollWheelEnabled(false);
    }

    void paint(juce::Graphics& g) override
    {
        const auto centre = juce::Point<float>(static_cast<float>(getWidth()) * .5f, 42);
        constexpr float radius = 27;
        constexpr float start = 3.83972435f, end = 8.72664626f;
        const auto amount = static_cast<float>(valueToProportionOfLength(getValue()));
        const auto angle = start + (end - start) * amount;
        for (int i = 0; i <= 10; ++i)
        {
            const auto theta = start + (end - start) * static_cast<float>(i) / 10;
            g.setColour(i % 5 == 0 ? muted.withAlpha(.66f) : panelEdge);
            const auto p = centre.getPointOnCircumference(radius + 4, theta);
            const auto q = centre.getPointOnCircumference(radius + (i % 5 == 0 ? 8.0f : 6.0f), theta);
            g.drawLine({ p, q }, 1.0f);
        }
        juce::Path track, marker;
        track.addCentredArc(centre.x, centre.y, radius, radius, 0, start, end, true);
        if (angle > start) marker.addCentredArc(centre.x, centre.y, radius, radius, 0, start, angle, true);
        const juce::PathStrokeType stroke(2.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour(juce::Colour(0xff4a555d));
        g.strokePath(track, stroke);
        g.setColour(accent);
        g.strokePath(marker, stroke);

        const auto dial = juce::Rectangle<float>(44, 44).withCentre(centre);
        g.setColour(juce::Colours::black.withAlpha(.46f));
        g.fillEllipse(dial.translated(0, 2));
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4b555e), centre.x, dial.getY(),
                                              juce::Colour(0xff1a2025), centre.x, dial.getBottom(), false));
        g.fillEllipse(dial);
        g.setColour(hasKeyboardFocus(false) || isMouseOverOrDragging() ? accent.withAlpha(.75f) : panelEdge);
        g.drawEllipse(dial, 1);
        g.setColour(juce::Colour(0xff272e34));
        g.drawEllipse(dial.reduced(3), 1);
        g.setColour(accent);
        g.drawLine({ centre.getPointOnCircumference(10, angle), centre.getPointOnCircumference(18, angle) }, 2.2f);

        const auto value = valueText(param, static_cast<float>(getValue()));
        g.setFont(face(13, true));
        g.setColour(paper);
        g.drawFittedText(specs[param].name, 0, 77, getWidth(), 17, juce::Justification::centred, 1);
        g.setFont(face(12));
        g.setColour(accent);
        g.drawFittedText(value, 0, 95, getWidth(), 17, juce::Justification::centred, 1);
    }

    std::function<void(bool)> emphasize;
    void mouseEnter(const juce::MouseEvent& event) override
    {
        Slider::mouseEnter(event);
        if (emphasize) emphasize(true);
    }
    void mouseExit(const juce::MouseEvent& event) override
    {
        Slider::mouseExit(event);
        if (emphasize && !isMouseButtonDown()) emphasize(false);
    }
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }

private:
    Param param;
    juce::Colour accent;
};
}

class Editor::Panel final : public juce::Component
{
public:
    explicit Panel(Processor& p) : processor(p), tooltips(this, 470)
    {
        setSize(width, height);
        setLookAndFeel(&look);
        look.setColour(juce::PopupMenu::backgroundColourId, panelTop);
        look.setColour(juce::PopupMenu::textColourId, paper);
        look.setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff41555e));
        look.setColour(juce::PopupMenu::highlightedTextColourId, paper);
        presetsBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff232c32));
        presetsBox.setColour(juce::ComboBox::outlineColourId, panelEdge);
        presetsBox.setColour(juce::ComboBox::textColourId, paper);
        presetsBox.setColour(juce::ComboBox::arrowColourId, amber);
        presetsBox.setTextWhenNothingSelected("Custom patch");
        presetsBox.setName("Factory preset");
        for (std::size_t i = 0; i < presets.size(); ++i)
            presetsBox.addItem(presets[i].name, static_cast<int>(i) + 1);
        presetsBox.onChange = [this] { processor.loadPreset(presetsBox.getSelectedId() - 1); };
        presetsBox.setBounds(948, 26, 226, 33);
        addAndMakeVisible(presetsBox);

        for (const auto& section : sections)
        {
            EnvelopeEditor* graph = nullptr;
            if (section.envelope >= 0)
            {
                auto editor = std::make_unique<EnvelopeEditor>(p.parameters, section.envelope == 1, amber);
                const auto graphArea = section.bounds.reduced(12, 0).withTrimmedTop(graphOffset).withHeight(graphHeight);
                editor->setBounds(graphArea);
                addAndMakeVisible(*editor);
                graph = editor.get();
                graphs[section.envelope] = std::move(editor);
            }
            const auto controlsTop = graph != nullptr ? graphOffset + graphHeight + 4 : 29;
            const auto area = section.bounds.withTrimmedTop(controlsTop).reduced(8, 0);
            const auto cell = section.controls.size() == 1 && *section.controls.begin() == master
                ? 94 : area.getWidth() / static_cast<int>(section.controls.size());
            int x = area.getX();
            for (const auto param : section.controls)
            {
                auto knob = std::make_unique<Knob>(param, section.effects ? cyan : amber);
                knob->setName(juce::String(section.title) + " " + specs[param].name);
                if (graph != nullptr)
                {
                    knob->setTooltip(graph->explanation(param));
                    knob->emphasize = [graph, param](bool active) { graph->highlightKnob(param, active); };
                    knob->onDragStart = [graph, param] { graph->highlightKnob(param, true); };
                    knob->onDragEnd = [graph, param] { graph->highlightKnob(param, false); };
                }
                auto* slider = knob.get();
                addAndMakeVisible(*slider);
                slider->setBounds(x, area.getY() + (section.effects ? 8 : 0), cell, 113);
                knobs[param] = std::move(knob);
                attachments[param] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                    processor.parameters, specs[param].id, *slider);
                x += cell;
            }
        }
        update();
    }

    ~Panel() override { setLookAndFeel(nullptr); }

    void update()
    {
        const auto selected = processor.matchingPreset() + 1;
        if (selected != presetsBox.getSelectedId())
            presetsBox.setSelectedId(selected, juce::dontSendNotification);
        for (int i = 0; i < 2; ++i)
        {
            const auto signal = processor.peak(i);
            meters[i] = juce::jmax(signal, meters[i] * .86f);
            held[i] = juce::jmax(signal, held[i] * .974f);
        }
        repaint(886, 659, 274, 102);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(graphite);
        g.setColour(amber);
        g.fillRect(18, 21, 4, 31);
        g.setColour(paper);
        g.setFont(face(30, true));
        g.drawText("LITHOPHONE-01", 32, 15, 510, 39, juce::Justification::centredLeft);
        g.setFont(face(12, true));
        g.setColour(muted);
        g.drawText("8-VOICE SUBTRACTIVE SYNTHESIZER", 34, 53, 360, 16, juce::Justification::centredLeft);
        g.drawText("FACTORY PRESET", 825, 26, 111, 32, juce::Justification::centredRight);
        g.setColour(panelEdge);
        g.drawHorizontalLine(76, 18, 1174);
        g.setColour(cyan);
        g.setFont(face(11, true));
        g.drawText("EFFECTS & OUTPUT", 20, 586, 155, 22, juce::Justification::centredLeft);
        g.setColour(panelEdge);
        g.drawHorizontalLine(599, 151, 1174);

        for (const auto& section : sections)
        {
            const auto r = section.bounds.toFloat();
            g.setGradientFill(juce::ColourGradient(panelTop, r.getX(), r.getY(), panelBottom,
                                                   r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle(r, 7);
            g.setColour(panelEdge);
            g.drawRoundedRectangle(r.reduced(.5f), 7, 1);
            g.setColour(section.effects ? cyan : amber);
            g.fillRoundedRectangle(r.getX() + 13, r.getY() + 12, 3, 12, 1);
            g.setFont(face(12, true));
            g.setColour(paper);
            g.drawText(section.title, section.bounds.withTrimmedLeft(24).withHeight(34),
                       juce::Justification::centredLeft);
            if (section.envelope >= 0)
            {
                g.setFont(face(10));
                g.setColour(muted);
                g.drawText("SHORT STAGES EXPANDED", section.bounds.withTrimmedRight(17).withHeight(34),
                           juce::Justification::centredRight);
            }
        }
        drawMeters(g);
    }

private:
    void drawMeters(juce::Graphics& g)
    {
        constexpr int x = 915, length = 231;
        const auto fraction = [](float gain)
        {
            return juce::jlimit(0.0f, 1.0f, (juce::Decibels::gainToDecibels(gain, -54.0f) + 54) / 54);
        };
        g.setFont(face(11, true));
        for (int channel = 0; channel < 2; ++channel)
        {
            const auto y = 684 + channel * 21;
            g.setColour(muted);
            g.drawText(channel == 0 ? "L" : "R", 892, y - 2, 15, 14, juce::Justification::centred);
            for (int cell = 0; cell < 22; ++cell)
            {
                const auto on = static_cast<float>(cell + 1) / 22 <= fraction(meters[channel]);
                g.setColour(on ? (cell >= 19 ? amber : cyan) : juce::Colour(0xff303f47));
                g.fillRoundedRectangle(static_cast<float>(x) + cell * 10.5f, static_cast<float>(y), 8.0f, 10, 1.3f);
            }
            if (held[channel] > .002f)
            {
                g.setColour(paper);
                g.fillRect(static_cast<float>(x) + fraction(held[channel]) * (length - 1), static_cast<float>(y), 1.4f, 10.0f);
            }
        }
        g.setColour(muted);
        g.setFont(face(10));
        for (const auto db : { -48, -36, -24, -12, 0 })
        {
            const auto position = x + juce::roundToInt(static_cast<float>(length - 1) * (54 + db) / 54.0f);
            g.drawText(juce::String(db), position - 14, 724, 28, 18, juce::Justification::centred);
        }
    }

    Processor& processor;
    juce::LookAndFeel_V4 look;
    juce::ComboBox presetsBox;
    juce::TooltipWindow tooltips;
    std::array<std::unique_ptr<EnvelopeEditor>, 2> graphs;
    std::array<std::unique_ptr<Knob>, count> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, count> attachments;
    std::array<float, 2> meters {}, held {};
};

Editor::Editor(Processor& p) : AudioProcessorEditor(p), panel(std::make_unique<Panel>(p))
{
    addAndMakeVisible(*panel);
    setResizable(true, true);
    setResizeLimits(894, 597, 1490, 995);
    if (auto* limits = getConstrainer())
        limits->setFixedAspectRatio(static_cast<double>(width) / height);
    setSize(width, height);
    startTimerHz(30);
}

Editor::~Editor() { stopTimer(); }

void Editor::paint(juce::Graphics& g) { g.fillAll(graphite); }

void Editor::resized()
{
    const auto scale = juce::jmin(static_cast<float>(getWidth()) / width, static_cast<float>(getHeight()) / height);
    const auto offsetX = (static_cast<float>(getWidth()) - width * scale) / 2;
    const auto offsetY = (static_cast<float>(getHeight()) - height * scale) / 2;
    panel->setTransform(juce::AffineTransform::scale(scale).translated(offsetX, offsetY));
}

void Editor::timerCallback() { panel->update(); }
}
