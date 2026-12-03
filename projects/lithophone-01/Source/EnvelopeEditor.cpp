#include "EnvelopeEditor.h"
#include <cmath>

namespace lithophone
{
namespace
{
constexpr float minWidth = 32, timeReference = .015f;
const juce::Colour paper { 0xffecf0ef }, muted { 0xffa6b3ba }, grid { 0xff343f46 };
const juce::Colour background { 0xff171d21 }, plotEdge { 0xff414a50 };

juce::Font face(float size, bool bold = false)
{
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

void drawText(juce::Graphics& g, const juce::String& s, juce::Rectangle<int> bounds, float size,
              juce::Colour colour, juce::Justification alignment, bool bold = false)
{
    g.setColour(colour);
    g.setFont(face(size, bold));
    g.drawFittedText(s, bounds, alignment, 1);
}

juce::Rectangle<int> centered(float x, int y, int width, int height)
{
    return { juce::roundToInt(x) - width / 2, y, width, height };
}
}

class EnvelopeEditor::Handle final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Handle(EnvelopeEditor& editor, Stage stage) : owner(editor), which(stage)
    {
        const auto parameter = owner.parameters[which];
        setName(specs[parameter].name);
        setTooltip(owner.explanation(parameter));
        setWantsKeyboardFocus(true);
        setMouseCursor(which == sustain ? juce::MouseCursor::UpDownResizeCursor
                                       : juce::MouseCursor::LeftRightResizeCursor);
    }

    void paint(juce::Graphics& g) override
    {
        const auto active = owner.highlighted() == which || hasKeyboardFocus(false);
        const auto bounds = getLocalBounds().toFloat();
        const auto diameter = active ? 13.f : 11.f;
        const auto handle = juce::Rectangle<float>(diameter, diameter).withCentre(bounds.getCentre());
        if (active)
        {
            g.setColour(owner.accent.withAlpha(.18f));
            g.fillEllipse(handle.expanded(4));
        }
        g.setColour(active ? owner.accent : background);
        g.fillEllipse(handle);
        g.setColour(owner.accent);
        g.drawEllipse(handle, active ? 2.0f : 1.65f);
        g.setColour(active ? background : owner.accent);
        const auto c = handle.getCentre();
        if (which == sustain) g.drawVerticalLine(juce::roundToInt(c.x), c.y - 2.1f, c.y + 2.1f);
        else g.drawHorizontalLine(juce::roundToInt(c.y), c.x - 2.1f, c.x + 2.1f);
    }

    void mouseEnter(const juce::MouseEvent&) override { owner.updateHover(which, true); }
    void mouseExit(const juce::MouseEvent&) override { owner.updateHover(which, false); }
    void focusGained(FocusChangeType) override { owner.updateHover(which, true); repaint(); }
    void focusLost(FocusChangeType) override { owner.updateHover(which, false); repaint(); }

    void mouseDown(const juce::MouseEvent& event) override
    {
        if (!event.mods.isLeftButtonDown()) return;
        if (isShowing()) grabKeyboardFocus();
        owner.begin(which, event.getEventRelativeTo(&owner).position);
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        owner.drag(event.getEventRelativeTo(&owner).position);
    }
    void mouseUp(const juce::MouseEvent&) override { owner.finish(); }
    bool keyPressed(const juce::KeyPress& key) override { return owner.step(which, key); }

private:
    EnvelopeEditor& owner;
    Stage which;
};

EnvelopeEditor::EnvelopeEditor(juce::AudioProcessorValueTreeState& state, bool filterEnvelope, juce::Colour colour)
    : parameters(filterEnvelope ? std::array { filterA, filterD, filterS, filterR }
                                : std::array { ampA, ampD, ampS, ampR }),
      filter(filterEnvelope), accent(colour)
{
    setName(filter ? "Filter envelope graph" : "Amplitude envelope graph");
    setDescription(filter ? "Filter modulation envelope. Hold until note-off."
                          : "Sound level envelope. Hold until note-off.");

    for (int i = 0; i < stages; ++i)
    {
        const auto stage = static_cast<Stage>(i);
        auto handle = std::make_unique<Handle>(*this, stage);
        addAndMakeVisible(*handle);
        handles[i] = std::move(handle);
        const auto parameter = parameters[i];
        attachments[i] = std::make_unique<juce::ParameterAttachment>(
            *state.getParameter(specs[parameter].id),
            [this, i](float value)
            {
                if (values[i] != value)
                {
                    values[i] = value;
                    updateShape();
                }
            }, nullptr);
        attachments[i]->sendInitialUpdate();
    }
}

EnvelopeEditor::~EnvelopeEditor() { finish(); }

juce::String EnvelopeEditor::explanation(Param parameter) const
{
    constexpr std::array ampHelp {
        "Attack: how quickly the sound rises from silence.",
        "Decay: how quickly the sound settles from the peak to the held level.",
        "Sustain: the sound level while the key is held.",
        "Release: how long the sound fades after letting go."
    };
    constexpr std::array filterHelp {
        "Attack: how quickly filter modulation rises to its peak.",
        "Decay: how quickly filter modulation settles to its held level.",
        "Sustain: the filter modulation level while the key is held.",
        "Release: how long filter modulation returns to zero after letting go."
    };
    const auto match = std::find(parameters.begin(), parameters.end(), parameter);
    if (match == parameters.end()) return {};
    const auto i = static_cast<std::size_t>(match - parameters.begin());
    return filter ? filterHelp[i] : ampHelp[i];
}

juce::Rectangle<float> EnvelopeEditor::plot() const
{
    return getLocalBounds().withTrimmedLeft(49).withTrimmedRight(17)
                           .withTrimmedTop(30).withTrimmedBottom(28).toFloat();
}

float EnvelopeEditor::holdWidth() const { return plot().getWidth() * .197f; }

float EnvelopeEditor::widthFor(Stage stage, float seconds) const
{
    const auto& s = specs[parameters[stage]];
    const auto lower = std::log1p(s.min / timeReference);
    const auto upper = std::log1p(s.max / timeReference);
    const auto fraction = (std::log1p(seconds / timeReference) - lower) / (upper - lower);
    const auto span = (plot().getWidth() - holdWidth()) / 3;
    return minWidth + (span - minWidth) * fraction;
}

float EnvelopeEditor::timeAtWidth(Stage stage, float width) const
{
    const auto& s = specs[parameters[stage]];
    const auto span = (plot().getWidth() - holdWidth()) / 3;
    const auto fraction = juce::jlimit(0.f, 1.f, (width - minWidth) / (span - minWidth));
    const auto lower = std::log1p(s.min / timeReference);
    const auto upper = std::log1p(s.max / timeReference);
    return juce::jlimit(s.min, s.max, timeReference * std::expm1(lower + fraction * (upper - lower)));
}

void EnvelopeEditor::resized() { updateShape(); }

void EnvelopeEditor::updateShape()
{
    if (getWidth() < 220 || getHeight() < 100) return;
    const auto area = plot();
    const auto sustainY = area.getBottom() - values[sustain] * area.getHeight();
    shape.onset = { area.getX(), area.getBottom() };
    shape.peak = { shape.onset.x + widthFor(attack, values[attack]), area.getY() };
    shape.settled = { shape.peak.x + widthFor(decay, values[decay]), sustainY };
    shape.keyUp = { shape.settled.x + holdWidth(), sustainY };
    shape.held = { (shape.settled.x + shape.keyUp.x) * .5f, sustainY };
    shape.end = { shape.keyUp.x + widthFor(release, values[release]), area.getBottom() };
    const std::array points { shape.peak, shape.settled, shape.held, shape.end };
    for (int i = 0; i < stages; ++i)
    {
        if (handles[i] == nullptr) continue;
        const auto point = points[i].roundToInt();
        handles[i]->setBounds(juce::Rectangle<int>(25, 25).withCentre(point));
        handles[i]->setTitle(juce::String(specs[parameters[i]].name) + " " + valueText(parameters[i], values[i]));
    }
    repaint();
}

int EnvelopeEditor::highlighted() const
{
    return dragging >= 0 ? dragging : knob >= 0 ? knob : hovering;
}

void EnvelopeEditor::highlightKnob(Param parameter, bool active)
{
    const auto match = std::find(parameters.begin(), parameters.end(), parameter);
    if (match == parameters.end()) return;
    const auto index = static_cast<int>(match - parameters.begin());
    if (active) knob = index;
    else if (knob == index) knob = -1;
    repaint();
}

void EnvelopeEditor::updateHover(Stage stage, bool active)
{
    if (active) hovering = stage;
    else if (hovering == stage) hovering = -1;
    repaint();
}

void EnvelopeEditor::begin(Stage stage, juce::Point<float> point)
{
    finish();
    dragging = stage;
    dragOrigin = point;
    dragValue = values[stage];
    attachments[stage]->beginGesture();
    repaint();
}

void EnvelopeEditor::drag(juce::Point<float> point)
{
    if (dragging < 0) return;
    const auto stage = static_cast<Stage>(dragging);
    const auto delta = point - dragOrigin;
    const auto target = stage == sustain
        ? juce::jlimit(0.0f, 1.0f, dragValue - delta.y / plot().getHeight())
        : timeAtWidth(stage, widthFor(stage, dragValue) + delta.x);
    const auto& spec = specs[parameters[stage]];
    // Quantise in native units, exactly as the attached APVTS parameter does.
    attachments[stage]->setValueAsPartOfGesture(juce::jlimit(spec.min, spec.max, target));
}

void EnvelopeEditor::finish()
{
    if (dragging < 0) return;
    attachments[dragging]->endGesture();
    dragging = -1;
    repaint();
}

bool EnvelopeEditor::step(Stage stage, const juce::KeyPress& key)
{
    const auto pitch = key.getModifiers().isShiftDown() ? .2f : 1.0f;
    const auto towardsMax = key.isKeyCode(stage == sustain ? juce::KeyPress::upKey : juce::KeyPress::rightKey);
    const auto towardsMin = key.isKeyCode(stage == sustain ? juce::KeyPress::downKey : juce::KeyPress::leftKey);
    if (!towardsMax && !towardsMin) return false;
    const auto direction = towardsMax ? pitch : -pitch;
    const auto target = stage == sustain
        ? juce::jlimit(0.0f, 1.0f, values[sustain] + .025f * direction)
        : timeAtWidth(stage, widthFor(stage, values[stage]) + 6 * direction);
    attachments[stage]->setValueAsCompleteGesture(target);
    return true;
}

void EnvelopeEditor::paint(juce::Graphics& g)
{
    const auto area = plot();
    if (area.isEmpty()) return;
    g.setColour(background);
    g.fillRoundedRectangle(area, 4);
    for (int stepIndex = 0; stepIndex <= 4; ++stepIndex)
    {
        const auto y = juce::roundToInt(area.getY() + area.getHeight() * static_cast<float>(stepIndex) / 4);
        g.setColour(grid.withAlpha(.72f));
        g.drawHorizontalLine(y, area.getX(), area.getRight());
        if (stepIndex % 2 == 0)
            drawText(g, juce::String(100 - 25 * stepIndex) + "%", {3, y - 7, 39, 14},
                     10.5f, muted, juce::Justification::centredRight);
    }
    for (int i = 1; i < 8; ++i)
    {
        g.setColour(grid.withAlpha(.50f));
        g.drawVerticalLine(juce::roundToInt(area.getX() + area.getWidth() * static_cast<float>(i) / 8),
                           area.getY(), area.getBottom());
    }

    juce::Path fill;
    fill.startNewSubPath(shape.onset);
    fill.lineTo(shape.peak);
    fill.lineTo(shape.settled);
    fill.lineTo(shape.keyUp);
    fill.lineTo(shape.end);
    fill.closeSubPath();
    g.setGradientFill({ accent.withAlpha(.24f), area.getCentreX(), area.getY(),
                        accent.withAlpha(.055f), area.getCentreX(), area.getBottom(), false });
    g.fillPath(fill);
    g.setColour(plotEdge);
    g.drawRoundedRectangle(area, 4, 1);

    const auto markKey = [&](float x, const char* name)
    {
        const auto dx = juce::roundToInt(x);
        g.setColour(muted.withAlpha(.54f));
        g.drawVerticalLine(dx, area.getY(), area.getBottom() + 4);
        drawText(g, name, centered(x, juce::roundToInt(area.getBottom()) + 6, 58, 15),
                 10.5f, muted, juce::Justification::centred, true);
    };
    markKey(shape.onset.x, "NOTE ON");
    markKey(shape.keyUp.x, "NOTE OFF");

    const std::array start { shape.onset, shape.peak, shape.settled, shape.keyUp };
    const std::array end { shape.peak, shape.settled, shape.keyUp, shape.end };
    const auto emphasis = highlighted();
    for (int i = 0; i < stages; ++i)
    {
        const auto line = juce::Line<float>(start[i], end[i]);
        g.setColour(i == emphasis ? paper : accent);
        if (i == sustain)
        {
            constexpr float dashes[] { 5, 4 };
            g.drawDashedLine(line, dashes, 2, i == emphasis ? 2.75f : 1.8f);
        }
        else
            g.drawLine(line, i == emphasis ? 3.2f : 2.1f);
    }

    const auto holdY = juce::roundToInt(shape.held.y);
    const auto labelY = holdY - 24 < area.getY() ? holdY + 10 : holdY - 24;
    drawText(g, "WHILE HELD", centered(shape.held.x, labelY, 72, 16), 10.5f,
             emphasis == sustain ? paper : muted, juce::Justification::centred, true);
    drawText(g, "TIME", {getWidth() - 73, getHeight() - 20, 56, 14},
             10, muted, juce::Justification::centredRight);

    drawText(g, filter ? "MOD LEVEL" : "LEVEL", {3, 2, 55, 18}, 10, muted, juce::Justification::centredLeft, true);
    constexpr std::array labels { "RISE", "SETTLE", "HOLD", "FADE" };
    const auto cell = static_cast<int>(area.getWidth()) / stages;
    for (int i = 0; i < stages; ++i)
    {
        const auto caption = juce::String(labels[i]) + "  " + valueText(parameters[i], values[i]);
        drawText(g, caption, {juce::roundToInt(area.getX()) + cell * i, 2, cell, 17}, 11,
                 emphasis == i ? paper : accent, juce::Justification::centred, true);
    }
}
}
