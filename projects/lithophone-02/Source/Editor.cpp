#include "Editor.h"
#include "Presets.h"

namespace matter
{
namespace
{
const juce::Colour graphite { 0xff14191d }, panelTop { 0xff252c32 }, panelBottom { 0xff1c2227 };
const juce::Colour edge { 0xff3a454d }, muted { 0xffa6b3ba }, paper { 0xffecf0ef };
const juce::Colour amber { 0xffeab66d }, cyan { 0xff7bd5df };
constexpr int panelWidth = 1120, panelHeight = 678;

juce::Font face(float size, bool bold = false)
{
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

void text(juce::Graphics& g, const juce::String& label, juce::Rectangle<int> bounds,
          float size, juce::Colour colour, juce::Justification position = juce::Justification::centredLeft,
          bool bold = false)
{
    g.setColour(colour);
    g.setFont(face(size, bold));
    g.drawFittedText(label, bounds, position, 1);
}

void enclosure(juce::Graphics& g, juce::Rectangle<int> area, const char* name, juce::Colour colour)
{
    const auto r = area.toFloat();
    g.setGradientFill({ panelTop, r.getX(), r.getY(), panelBottom, r.getX(), r.getBottom(), false });
    g.fillRoundedRectangle(r, 7);
    g.setColour(edge);
    g.drawRoundedRectangle(r.reduced(.5f), 7, 1);
    g.setColour(colour);
    g.fillRoundedRectangle(r.getX() + 12, r.getY() + 12, 3, 12, 1);
    text(g, name, area.withTrimmedLeft(24).withHeight(35), 12, paper, juce::Justification::centredLeft, true);
}

class Knob final : public juce::Slider
{
public:
    Knob(Param p, juce::Colour colour) : param(p), accent(colour)
    {
        setSliderStyle(RotaryHorizontalVerticalDrag);
        setTextBoxStyle(NoTextBox, true, 0, 0);
        setRotaryParameters(juce::degreesToRadians(220.0f), juce::degreesToRadians(500.0f), true);
        setDoubleClickReturnValue(true, specs[p].initial);
        setScrollWheelEnabled(false);
        setWantsKeyboardFocus(true);
        setName(hostName(p));
    }

    void paint(juce::Graphics& g) override
    {
        const juce::Point<float> centre(static_cast<float>(getWidth()) * .5f, 32);
        constexpr float start = 3.83972435f, end = 8.72664626f, radius = 23;
        const auto angle = start + (end - start) * static_cast<float>(valueToProportionOfLength(getValue()));
        juce::Path track, active;
        track.addCentredArc(centre.x, centre.y, radius, radius, 0, start, end, true);
        if (angle > start) active.addCentredArc(centre.x, centre.y, radius, radius, 0, start, angle, true);
        const juce::PathStrokeType stroke(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour(edge.brighter(.15f));
        g.strokePath(track, stroke);
        g.setColour(accent);
        g.strokePath(active, stroke);
        for (int i = 0; i <= 10; ++i)
        {
            const auto mark = start + (end - start) * static_cast<float>(i) / 10;
            g.setColour(i % 5 == 0 ? muted.withAlpha(.55f) : edge);
            g.drawLine({ centre.getPointOnCircumference(radius + 4, mark),
                         centre.getPointOnCircumference(radius + (i % 5 == 0 ? 7 : 6), mark) }, 1);
        }
        const auto dial = juce::Rectangle<float>(38, 38).withCentre(centre);
        g.setColour(juce::Colours::black.withAlpha(.4f));
        g.fillEllipse(dial.translated(0, 2));
        g.setGradientFill({ juce::Colour(0xff4b555e), centre.x, dial.getY(),
                            juce::Colour(0xff1a2025), centre.x, dial.getBottom(), false });
        g.fillEllipse(dial);
        g.setColour(hasKeyboardFocus(false) || isMouseOverOrDragging() ? accent : edge);
        g.drawEllipse(dial, 1);
        g.setColour(accent);
        g.drawLine({ centre.getPointOnCircumference(8, angle), centre.getPointOnCircumference(15, angle) }, 2);
        text(g, specs[param].name, { 0, 63, getWidth(), 15 }, 11.7f, paper, juce::Justification::centred, true);
        text(g, valueText(param, static_cast<float>(getValue())), { 0, 78, getWidth(), 15 }, 11.5f,
             accent, juce::Justification::centred);
    }

private:
    Param param;
    juce::Colour accent;
};

class MatterPad final : public juce::Component
{
public:
    explicit MatterPad(Processor& processor)
        : x(*processor.parameters.getParameter(specs[matterX].id),
            [this](float value) { xValue = value; repaint(); }, nullptr),
          y(*processor.parameters.getParameter(specs[matterY].id),
            [this](float value) { yValue = value; repaint(); }, nullptr)
    {
        setName("Matter Morphing. Left and right adjust rigidity, up and down adjust irregularity.");
        setWantsKeyboardFocus(true);
        setMouseCursor(juce::MouseCursor::CrosshairCursor);
        x.sendInitialUpdate();
        y.sendInitialUpdate();
    }

    ~MatterPad() override
    {
        if (dragging) { x.endGesture(); y.endGesture(); }
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        if (!grid().contains(event.getPosition().toFloat())) return;
        grabKeyboardFocus();
        dragging = true;
        x.beginGesture();
        y.beginGesture();
        move(event.position);
    }

    void mouseDrag(const juce::MouseEvent& event) override { if (dragging) move(event.position); }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (!dragging) return;
        dragging = false;
        x.endGesture();
        y.endGesture();
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        const auto step = key.getModifiers().isShiftDown() ? .005f : .025f;
        const auto adjust = [step](juce::ParameterAttachment& parameter, float value, bool positive)
        {
            parameter.setValueAsCompleteGesture(juce::jlimit(0.0f, 1.0f, value + (positive ? step : -step)));
        };
        if (key.isKeyCode(juce::KeyPress::leftKey) || key.isKeyCode(juce::KeyPress::rightKey))
        {
            adjust(x, xValue, key.isKeyCode(juce::KeyPress::rightKey));
            return true;
        }
        if (key.isKeyCode(juce::KeyPress::upKey) || key.isKeyCode(juce::KeyPress::downKey))
        {
            adjust(y, yValue, key.isKeyCode(juce::KeyPress::upKey));
            return true;
        }
        return false;
    }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = grid();
        g.setGradientFill({ juce::Colour(0xff25292c), bounds.getX(), bounds.getBottom(),
                            juce::Colour(0xff463a30), bounds.getRight(), bounds.getY(), false });
        g.fillRoundedRectangle(bounds, 5);
        for (int i = 1; i < 8; ++i)
        {
            const auto f = static_cast<float>(i) / 8;
            const auto px = bounds.getX() + bounds.getWidth() * f;
            const auto py = bounds.getY() + bounds.getHeight() * f;
            g.setColour(amber.withAlpha(i == 4 ? .23f : .105f));
            g.drawVerticalLine(juce::roundToInt(px), bounds.getY(), bounds.getBottom());
            g.drawHorizontalLine(juce::roundToInt(py), bounds.getX(), bounds.getRight());
        }
        const auto cursorX = bounds.getX() + bounds.getWidth() * xValue;
        const auto cursorY = bounds.getBottom() - bounds.getHeight() * yValue;
        g.setColour(amber.withAlpha(.49f));
        g.drawVerticalLine(juce::roundToInt(cursorX), bounds.getY(), bounds.getBottom());
        g.drawHorizontalLine(juce::roundToInt(cursorY), bounds.getX(), bounds.getRight());
        const auto point = juce::Rectangle<float>(18, 18).withCentre({ cursorX, cursorY });
        g.setColour(amber.withAlpha(.21f));
        g.fillEllipse(point.expanded(5));
        g.setColour(amber);
        g.fillEllipse(point);
        g.setColour(graphite);
        g.drawEllipse(point.reduced(4), 1.3f);
        g.setColour(hasKeyboardFocus(false) ? amber : edge);
        g.drawRoundedRectangle(bounds, 5, 1);

        text(g, "IRREGULAR", { 19, 1, 108, 22 }, 11, muted, juce::Justification::centredLeft, true);
        text(g, "ORDERED", { 19, getHeight() - 50, 100, 22 }, 11, muted, juce::Justification::centredLeft, true);
        text(g, "SOFT", { 19, getHeight() - 24, 100, 21 }, 11, amber, juce::Justification::centredLeft, true);
        text(g, "RIGID", { getWidth() - 115, getHeight() - 24, 96, 21 }, 11, amber,
             juce::Justification::centredRight, true);
        const auto positionText = juce::String(juce::roundToInt(xValue * 100)) + "% rigid  /  "
                                + juce::String(juce::roundToInt(yValue * 100)) + "% irregular";
        text(g, positionText, { getWidth() / 2 - 94, getHeight() - 24, 188, 21 }, 11, paper,
             juce::Justification::centred);
    }

private:
    juce::Rectangle<float> grid() const { return getLocalBounds().reduced(19, 0).withTrimmedTop(25).withTrimmedBottom(53).toFloat(); }
    void move(juce::Point<float> point)
    {
        const auto bounds = grid();
        x.setValueAsPartOfGesture(juce::jlimit(0.0f, 1.0f, (point.x - bounds.getX()) / bounds.getWidth()));
        y.setValueAsPartOfGesture(juce::jlimit(0.0f, 1.0f, (bounds.getBottom() - point.y) / bounds.getHeight()));
    }

    float xValue = .5f, yValue = .5f;
    bool dragging = false;
    juce::ParameterAttachment x, y;
};

class ModalDisplay final : public juce::Component
{
public:
    explicit ModalDisplay(const Telemetry& source) : telemetry(source) { setName("Resonant body modal energy"); }
    void refresh() { if (telemetry.read(frame)) repaint(); }

    void paint(juce::Graphics& g) override
    {
        const auto area = getLocalBounds().reduced(16, 0).withTrimmedRight(27).withTrimmedTop(32).withTrimmedBottom(40).toFloat();
        const auto x = [area](float frequency)
        {
            return area.getX() + area.getWidth() * std::clamp(std::log(frequency / 30) / std::log(20000.f / 30), 0.f, 1.f);
        };
        const auto y = [area](float db) { return area.getBottom() - area.getHeight() * (db + 72) / 72; };
        g.setColour(juce::Colour(0xff171e22));
        g.fillRoundedRectangle(area, 5);
        for (const auto db : { -72, -48, -24, 0 })
        {
            g.setColour(edge.withAlpha(.78f));
            const auto py = juce::roundToInt(y(static_cast<float>(db)));
            g.drawHorizontalLine(py, area.getX(), area.getRight());
            text(g, juce::String(db), {juce::roundToInt(area.getRight()) + 4, py - 7, 25, 14},
                 10, muted, juce::Justification::centredRight);
        }
        for (const auto hz : { 30, 100, 300, 1000, 3000, 10000 })
        {
            const auto px = juce::roundToInt(x(static_cast<float>(hz)));
            g.setColour(edge.withAlpha(.78f));
            g.drawVerticalLine(px, area.getY(), area.getBottom());
            text(g, hz >= 1000 ? juce::String(hz / 1000) + "k" : juce::String(hz),
                 { px - 15, juce::roundToInt(area.getBottom()) + 7, 30, 16 }, 10.5f, muted, juce::Justification::centred);
        }
        for (int i = 0; i < modeLimit; ++i)
        {
            if (frame.frequency[i] < 30 || frame.frequency[i] > 20000 || frame.energy[i] < 6.31e-8f) continue;
            const auto px = x(frame.frequency[i]);
            const auto db = std::clamp(10 * std::log10(frame.energy[i]), -72.0f, 0.0f);
            const auto py = y(db);
            g.setColour(amber.withAlpha(.13f));
            g.fillRect(px - 3, py, 6.0f, area.getBottom() - py);
            g.setColour(amber.withAlpha(i == 0 ? 1.0f : .64f));
            g.drawLine(px, area.getBottom(), px, py, 1.7f);
            g.fillEllipse(px - 2.2f, py - 2.2f, 4.4f, 4.4f);
        }
        if (frame.note < 0)
            text(g, "Play a note to see its modes", area.toNearestInt(), 13, muted, juce::Justification::centred);
        text(g, "MODAL ENERGY", { 16, 1, 150, 23 }, 11, muted, juce::Justification::centredLeft, true);
        const auto note = frame.note < 0 ? juce::String("Idle")
            : juce::MidiMessage::getMidiNoteName(frame.note, true, true, 4);
        text(g, note, { getWidth() - 100, 1, 84, 23 }, 13, amber, juce::Justification::centredRight, true);
        text(g, "FREQUENCY  /  HZ", { 16, getHeight() - 18, getWidth() - 32, 16 }, 10, muted,
             juce::Justification::centred, true);
    }

private:
    const Telemetry& telemetry;
    ModalFrame frame;
};

const juce::Rectangle<int> excitePanel {18, 85, 282, 148}, bodyPanel {18, 245, 282, 250};
const juce::Rectangle<int> matterPanel {312, 85, 390, 410}, displayPanel {714, 85, 388, 410};
const juce::Rectangle<int> drivePanel {18, 523, 124, 139}, delayPanel {154, 523, 270, 139};
const juce::Rectangle<int> reverbPanel {436, 523, 270, 139}, outputPanel {718, 523, 384, 139};
}

class Editor::Panel final : public juce::Component
{
public:
    explicit Panel(Processor& p) : processor(p), pad(p), display(p.visualisation())
    {
        setSize(panelWidth, panelHeight);
        setLookAndFeel(&look);
        look.setColour(juce::PopupMenu::backgroundColourId, panelTop);
        look.setColour(juce::PopupMenu::textColourId, paper);
        look.setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff41555e));
        look.setColour(juce::PopupMenu::highlightedTextColourId, paper);
        const auto combo = [&](juce::ComboBox& box, juce::Rectangle<int> area, const char* name)
        {
            box.setBounds(area);
            box.setName(name);
            box.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff232c32));
            box.setColour(juce::ComboBox::outlineColourId, edge);
            box.setColour(juce::ComboBox::textColourId, paper);
            box.setColour(juce::ComboBox::arrowColourId, amber);
            addAndMakeVisible(box);
        };
        combo(presetBox, {850, 25, 252, 33}, "Factory preset");
        presetBox.setTextWhenNothingSelected("Custom patch");
        for (std::size_t i = 0; i < presets.size(); ++i)
            presetBox.addItem(presets[i].name, static_cast<int>(i) + 1);
        presetBox.onChange = [this] { processor.loadPreset(presetBox.getSelectedId() - 1); };

        combo(exciterBox, {143, 94, 142, 25}, "Excitation type");
        combo(structureBox, {143, 254, 142, 25}, "Body structure");
        exciterBox.addItemList(choices(excitation), 1);
        structureBox.addItemList(choices(structure), 1);
        exciterAttachment = std::make_unique<ComboAttachment>(p.parameters, specs[excitation].id, exciterBox);
        structureAttachment = std::make_unique<ComboAttachment>(p.parameters, specs[structure].id, structureBox);

        addRow({25, 124, 268, 96}, { force, hardness, position, duration }, amber);
        addRow({25, 285, 268, 96}, { material, geometry, inharmonicity, decay }, amber);
        addRow({25, 389, 268, 96}, { brightness, coupling, disorder, dispersion }, amber);
        addRow({28, 559, 102, 96}, { drive }, cyan);
        addRow({164, 559, 250, 96}, { delayTime, feedback, delayMix }, cyan);
        addRow({446, 559, 250, 96}, { room, damping, reverbMix }, cyan);
        addRow({731, 559, 92, 96}, { master }, cyan);
        pad.setBounds(matterPanel.withTrimmedTop(41).withTrimmedBottom(13));
        display.setBounds(displayPanel.withTrimmedTop(41).withTrimmedBottom(13));
        addAndMakeVisible(pad);
        addAndMakeVisible(display);
        update();
    }

    ~Panel() override { setLookAndFeel(nullptr); }

    void update()
    {
        const auto selected = processor.matchingPreset() + 1;
        if (selected != presetBox.getSelectedId())
            presetBox.setSelectedId(selected, juce::dontSendNotification);
        for (int i = 0; i < 2; ++i)
            meters[i] = juce::jmax(processor.peak(i), meters[i] * .86f);
        display.refresh();
        repaint(829, 555, 257, 91);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(graphite);
        g.setColour(amber);
        g.fillRect(18, 22, 4, 30);
        text(g, "LITHOPHONE-02", {31, 12, 430, 48}, 30, paper, juce::Justification::centredLeft, true);
        text(g, "RESONANT MATTER", {33, 55, 290, 19}, 12, amber, juce::Justification::centredLeft, true);
        text(g, "FACTORY PRESET", {714, 25, 123, 33}, 12, muted, juce::Justification::centredRight, true);

        enclosure(g, excitePanel, "EXCITATION", amber);
        enclosure(g, bodyPanel, "RESONANT BODY", amber);
        enclosure(g, matterPanel, "MATTER MORPHING", amber);
        enclosure(g, displayPanel, "VIBRATIONAL MODES", amber);
        enclosure(g, drivePanel, "SATURATION", cyan);
        enclosure(g, delayPanel, "STEREO DELAY", cyan);
        enclosure(g, reverbPanel, "REVERB", cyan);
        enclosure(g, outputPanel, "MASTER OUTPUT", cyan);
        text(g, "EFFECTS & OUTPUT", {19, 500, 148, 18}, 11, cyan, juce::Justification::centredLeft, true);
        g.setColour(edge);
        g.drawHorizontalLine(509, 149, 1102);
        drawMeters(g);
    }

private:
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    void addRow(juce::Rectangle<int> area, std::initializer_list<Param> params, juce::Colour accent)
    {
        const auto cell = area.getWidth() / static_cast<int>(params.size());
        for (const auto param : params)
        {
            auto knob = std::make_unique<Knob>(param, accent);
            knob->setBounds(area.removeFromLeft(cell));
            addAndMakeVisible(*knob);
            attachments[param] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                processor.parameters, specs[param].id, *knob);
            knobs[param] = std::move(knob);
        }
    }

    void drawMeters(juce::Graphics& g) const
    {
        constexpr int start = 850, cells = 26;
        for (int channel = 0; channel < 2; ++channel)
        {
            const auto y = 574 + channel * 22;
            const auto db = juce::Decibels::gainToDecibels(meters[channel], -60.0f);
            text(g, channel == 0 ? "L" : "R", {829, y - 2, 16, 14}, 11, muted, juce::Justification::centred);
            for (int i = 0; i < cells; ++i)
            {
                const auto active = db + 60 >= static_cast<float>(i + 1) * 60 / cells;
                g.setColour(active ? (i >= 23 ? amber : cyan) : juce::Colour(0xff303f47));
                g.fillRoundedRectangle(static_cast<float>(start + i * 9), static_cast<float>(y), 6.2f, 10, 1.3f);
            }
        }
        for (const auto db : { -60, -48, -36, -24, -12, 0 })
        {
            const int x = start + ((60 + db) * 230) / 60;
            text(g, juce::String(db), {x - 13, 614, 26, 15}, 10, muted, juce::Justification::centred);
        }
    }

    Processor& processor;
    juce::LookAndFeel_V4 look;
    juce::ComboBox presetBox, exciterBox, structureBox;
    std::unique_ptr<ComboAttachment> exciterAttachment, structureAttachment;
    MatterPad pad;
    ModalDisplay display;
    std::array<std::unique_ptr<Knob>, count> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, count> attachments;
    std::array<float, 2> meters {};
};

Editor::Editor(Processor& owner) : AudioProcessorEditor(owner), panel(std::make_unique<Panel>(owner))
{
    addAndMakeVisible(*panel);
    setResizable(true, true);
    setResizeLimits(840, 509, 1420, 860);
    if (auto* limits = getConstrainer()) limits->setFixedAspectRatio(static_cast<double>(panelWidth) / panelHeight);
    setSize(panelWidth, panelHeight);
    startTimerHz(30);
}

Editor::~Editor() { stopTimer(); }
void Editor::paint(juce::Graphics& g) { g.fillAll(graphite); }

void Editor::resized()
{
    const auto scale = juce::jmin(static_cast<float>(getWidth()) / panelWidth,
                                 static_cast<float>(getHeight()) / panelHeight);
    panel->setTransform(juce::AffineTransform::scale(scale).translated(
        (static_cast<float>(getWidth()) - panelWidth * scale) / 2,
        (static_cast<float>(getHeight()) - panelHeight * scale) / 2));
}

void Editor::timerCallback() { panel->update(); }
}

