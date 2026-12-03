#include "Editor.h"

namespace deo
{
namespace
{
const juce::Colour background(0xff151a1e), edge(0xff3b484f), slate(0xff21292e);
const juce::Colour paper(0xffeef1eb), muted(0xffaebbc1), amber(0xffe9b775), cyan(0xff7ad2db);
constexpr int panelWidth = 936, panelHeight = 532;

void text(juce::Graphics& g, const juce::String& value, juce::Rectangle<int> area,
          float size, juce::Colour colour, juce::Justification alignment, bool bold = false)
{
    g.setColour(colour);
    g.setFont(juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain)));
    g.drawFittedText(value, area, alignment, 1);
}

void enclosure(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    const auto r = bounds.toFloat();
    g.setGradientFill({slate.brighter(.06f), r.getX(), r.getY(), slate.darker(.18f),
                       r.getX(), r.getBottom(), false});
    g.fillRoundedRectangle(r, 7);
    g.setColour(edge);
    g.drawRoundedRectangle(r.reduced(.5f), 7, 1);
}

class Drawbar final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Drawbar(juce::RangedAudioParameter& parameter, std::size_t index, std::function<void()> changed)
        : rank(index), attachment(parameter, [this, callback = std::move(changed)](float value)
          {
              position = juce::roundToInt(value);
              setTitle(juce::String(ranks[rank].footage) + " foot drawbar, " + juce::String(position));
              repaint();
              callback();
          }, nullptr)
    {
        setName(juce::String(ranks[rank].footage) + " foot drawbar");
        setTooltip("Pull down to bring this rank into the sound. 0 is off, 8 is full.");
        setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
        setWantsKeyboardFocus(true);
    }

    ~Drawbar() override { if (dragging) attachment.endGesture(); }
    void sync() { attachment.sendInitialUpdate(); }

    void paint(juce::Graphics& g) override
    {
        constexpr auto centered = juce::Justification::centred;
        const auto middle = static_cast<float>(getWidth()) * .5f;
        text(g, juce::String(ranks[rank].footage) + "'", {0, 0, getWidth(), 30}, 16, paper, centered, true);
        g.setColour(background);
        g.fillRoundedRectangle(middle - 6, 52, 12.f, 153, 5);
        for (int i = 0; i <= 8; ++i)
        {
            const auto y = juce::roundToInt(56 + 18.0f * static_cast<float>(i));
            g.setColour(i <= position ? amber.withAlpha(.7f) : edge);
            g.drawHorizontalLine(y, middle + 12, middle + (i % 4 == 0 ? 23.f : 18.f));
        }
        const float capY = 56 + 18.0f * static_cast<float>(position);
        if (position > 0)
        {
            g.setColour(amber.withAlpha(.62f));
            g.fillRoundedRectangle(middle - 2, 56, 4.f, capY - 56, 2);
        }
        const auto dark = rank == 4 || rank == 6 || rank == 7;
        const auto cap = rank < 2 ? juce::Colour(0xff9a6642)
            : dark ? juce::Colour(0xff3b444a) : juce::Colour(0xffd5d4c5);
        const juce::Rectangle<float> bounds(middle - 25, capY - 15, 50, 30);
        g.setColour(juce::Colours::black.withAlpha(.45f));
        g.fillRoundedRectangle(bounds.translated(0, 3), 4);
        g.setGradientFill({cap.brighter(.22f), middle, bounds.getY(), cap.darker(.15f),
                           middle, bounds.getBottom(), false});
        g.fillRoundedRectangle(bounds, 4);
        g.setColour(dragging || isMouseOver() || hasKeyboardFocus(false) ? amber : cap.brighter(.24f));
        g.drawRoundedRectangle(bounds, 4, 1);
        text(g, juce::String(position), bounds.toNearestInt(), 14,
             rank < 2 || dark ? paper : background, centered, true);
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        if (!event.mods.isLeftButtonDown()) return;
        if (isShowing()) grabKeyboardFocus();
        dragging = true;
        attachment.beginGesture();
        edit(event.position.y);
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& event) override { if (dragging) edit(event.position.y); }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (dragging) attachment.endGesture();
        dragging = false;
        repaint();
    }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (!key.isKeyCode(juce::KeyPress::downKey) && !key.isKeyCode(juce::KeyPress::upKey)) return false;
        const auto delta = key.isKeyCode(juce::KeyPress::downKey) ? 1 : -1;
        attachment.setValueAsCompleteGesture(static_cast<float>(juce::jlimit(0, 8, position + delta)));
        return true;
    }

private:
    void edit(float y)
    {
        attachment.setValueAsPartOfGesture(static_cast<float>(
            juce::jlimit(0, 8, juce::roundToInt((y - 56) / 18))));
    }
    std::size_t rank;
    int position = 0;
    bool dragging = false;
    juce::ParameterAttachment attachment;
};
}

class Editor::Panel final : public juce::Component
{
public:
    explicit Panel(Processor& p) : processor(p), help(this, 500)
    {
        setSize(panelWidth, panelHeight);
        setLookAndFeel(&look);
        look.setColour(juce::PopupMenu::backgroundColourId, slate);
        look.setColour(juce::PopupMenu::textColourId, paper);
        look.setColour(juce::PopupMenu::highlightedBackgroundColourId, edge);
        selection.setBounds(679, 36, 236, 31);
        selection.setName("Registration");
        selection.setTextWhenNothingSelected("Custom registration");
        selection.setColour(juce::ComboBox::backgroundColourId, slate);
        selection.setColour(juce::ComboBox::outlineColourId, edge);
        selection.setColour(juce::ComboBox::textColourId, paper);
        selection.setColour(juce::ComboBox::arrowColourId, amber);
        for (std::size_t i = 0; i < registrations.size(); ++i)
            selection.addItem(registrations[i].name, static_cast<int>(i) + 1);
        selection.onChange = [this] { processor.loadRegistration(selection.getSelectedId() - 1); refresh(); };
        addAndMakeVisible(selection);

        for (std::size_t i = 0; i < rankCount; ++i)
        {
            auto bar = std::make_unique<Drawbar>(*p.state.getParameter(ranks[i].id), i, [this] { refresh(); });
            bar->setBounds(55 + 94 * static_cast<int>(i), 151, 74, 222);
            addAndMakeVisible(*bar);
            bar->sync();
            bars[i] = std::move(bar);
        }
        attach(volume, volumeControl, volumeId, 54, "Master volume");
        attach(tone, toneControl, toneId, 510, "Tone, dark to bright");
        watchTone = std::make_unique<juce::ParameterAttachment>(*p.state.getParameter(toneId),
            [this](float) { refresh(); }, nullptr);
        refresh();
    }

    ~Panel() override { setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override
    {
        constexpr auto left = juce::Justification::centredLeft;
        constexpr auto right = juce::Justification::centredRight;
        g.fillAll(background);
        g.setColour(amber);
        g.fillRoundedRectangle(20, 25, 4, 28, 1);
        text(g, "LITHOPHONE-03", {34, 16, 430, 43}, 29, paper, left, true);
        text(g, "DRAWBAR EVERYTHING ORGAN", {35, 56, 415, 19}, 12, amber, left, true);
        text(g, "REGISTRATION", {679, 14, 236, 18}, 11, muted, left, true);
        enclosure(g, {20, 94, 896, 294});
        text(g, "TONEWHEEL DRAWBARS", {37, 106, 275, 27}, 13, paper, left, true);
        text(g, "Pull down to add a rank", {613, 106, 286, 27}, 12, muted, right);
        g.setColour(edge);
        g.drawHorizontalLine(140, 37, 898);
        enclosure(g, {20, 405, 440, 106});
        enclosure(g, {476, 405, 440, 106});
        text(g, "MASTER VOLUME", {38, 415, 220, 25}, 12, cyan, left, true);
        text(g, "MASTER TONE", {494, 415, 220, 25}, 12, cyan, left, true);
        text(g, "DARK", {510, 483, 60, 15}, 10, muted, left);
        text(g, "BRIGHT", {750, 483, 78, 15}, 10, muted, right);
    }

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    void attach(juce::Slider& slider, std::unique_ptr<SliderAttachment>& attachment,
                const char* id, int x, const char* name)
    {
        slider.setName(name);
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::TextBoxRight, true, 62, 25);
        slider.setColour(juce::Slider::trackColourId, cyan);
        slider.setColour(juce::Slider::thumbColourId, cyan);
        slider.setColour(juce::Slider::backgroundColourId, background);
        slider.setColour(juce::Slider::textBoxTextColourId, paper);
        slider.setColour(juce::Slider::textBoxOutlineColourId, edge);
        slider.setBounds(x, 444, 372, 36);
        addAndMakeVisible(slider);
        attachment = std::make_unique<SliderAttachment>(processor.state, id, slider);
    }
    void refresh() { selection.setSelectedId(processor.matchingRegistration() + 1, juce::dontSendNotification); }

    Processor& processor;
    juce::LookAndFeel_V4 look;
    juce::TooltipWindow help;
    juce::ComboBox selection;
    std::array<std::unique_ptr<Drawbar>, rankCount> bars;
    juce::Slider volume, tone;
    std::unique_ptr<SliderAttachment> volumeControl, toneControl;
    std::unique_ptr<juce::ParameterAttachment> watchTone;
};

Editor::Editor(Processor& p) : AudioProcessorEditor(p), panel(std::make_unique<Panel>(p))
{
    addAndMakeVisible(*panel);
    setResizable(true, true);
    setResizeLimits(702, 399, 1170, 665);
    if (auto* size = getConstrainer()) size->setFixedAspectRatio(static_cast<double>(panelWidth) / panelHeight);
    setSize(panelWidth, panelHeight);
}
Editor::~Editor() = default;
void Editor::paint(juce::Graphics& g) { g.fillAll(background); }

void Editor::resized()
{
    const auto scale = std::min(static_cast<float>(getWidth()) / panelWidth,
                                static_cast<float>(getHeight()) / panelHeight);
    panel->setTransform(juce::AffineTransform::scale(scale).translated(
        (static_cast<float>(getWidth()) - panelWidth * scale) * .5f,
        (static_cast<float>(getHeight()) - panelHeight * scale) * .5f));
}
}
