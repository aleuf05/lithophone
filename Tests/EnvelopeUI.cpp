#include "EnvelopeUI.h"
#include "Processor.h"
#include <stdexcept>
#include <thread>

namespace
{
using namespace lithophone;

void require(bool success, const char* message)
{
    if (!success) throw std::runtime_error(message);
}

juce::Component* find(juce::Component& root, const juce::String& name)
{
    if (root.getName() == name) return &root;
    for (auto* child : root.getChildren())
        if (auto* match = find(*child, name)) return match;
    return nullptr;
}

struct Gestures final : juce::AudioProcessorParameter::Listener
{
    explicit Gestures(juce::AudioProcessorParameter& p) : parameter(p) { parameter.addListener(this); }
    ~Gestures() override { parameter.removeListener(this); }
    void parameterValueChanged(int, float) override { ++changes; }
    void parameterGestureChanged(int, bool started) override { if (started) ++begins; else ++ends; }

    juce::AudioProcessorParameter& parameter;
    int begins = 0, ends = 0, changes = 0;
};

void dragHandle(juce::Component& graph, juce::Component& handle, juce::Point<float> displacement)
{
    const auto started = graph.getLocalPoint(&handle, handle.getLocalBounds().getCentre().toFloat());
    const auto time = juce::Time::getCurrentTime();
    const auto mouse = juce::Desktop::getInstance().getMainMouseSource();
    const auto event = [&](juce::Point<float> position, bool down, bool dragged)
    {
        return juce::MouseEvent(mouse, handle.getLocalPoint(&graph, position),
            juce::ModifierKeys(down ? juce::ModifierKeys::leftButtonModifier : 0),
            0, 0, 0, 0, 0, &handle, &handle, time,
            handle.getLocalPoint(&graph, started), time, 1, dragged);
    };
    handle.mouseDown(event(started, true, false));
    handle.mouseDrag(event(started + displacement * .55f, true, true));
    handle.mouseDrag(event(started + displacement, true, true));
    handle.mouseUp(event(started + displacement, false, true));
}

bool pixelsDiffer(const juce::Image& first, const juce::Image& second)
{
    for (int y = 0; y < first.getHeight(); ++y)
        for (int x = 0; x < first.getWidth(); ++x)
            if (first.getPixelAt(x, y) != second.getPixelAt(x, y)) return true;
    return false;
}

void expectPosition(juce::Component& graph)
{
    int previous = -1;
    for (auto* h : graph.getChildren())
    {
        require(graph.getLocalBounds().contains(h->getBounds()), "An envelope handle was clipped");
        const auto x = h->getBounds().getCentreX();
        require(x > previous + 24, "Envelope handles overlapped");
        previous = x;
    }
}

void exercise(Processor& p, juce::AudioProcessorEditor& editor, bool isFilter)
{
    const auto group = isFilter ? "FILTER ENVELOPE " : "AMPLITUDE ENVELOPE ";
    const auto graphName = isFilter ? "Filter envelope graph" : "Amplitude envelope graph";
    const auto parameters = isFilter ? std::array { filterA, filterD, filterS, filterR }
                                     : std::array { ampA, ampD, ampS, ampR };
    auto* graph = find(editor, graphName);
    require(graph != nullptr && graph->getNumChildComponents() == 4, "Envelope graph did not expose four handles");

    for (std::size_t i = 0; i < parameters.size(); ++i)
    {
        const auto param = parameters[i];
        auto* handle = find(*graph, specs[param].name);
        auto* knob = dynamic_cast<juce::Slider*>(find(editor, juce::String(group) + specs[param].name));
        auto* parameter = p.parameters.getParameter(specs[param].id);
        require(handle != nullptr && knob != nullptr && parameter != nullptr, "Envelope control is missing");

        const auto unhighlighted = graph->createComponentSnapshot(graph->getLocalBounds());
        require(knob->onDragStart && knob->onDragEnd, "Knob highlight was not connected");
        knob->onDragStart();
        const auto highlighted = graph->createComponentSnapshot(graph->getLocalBounds());
        knob->onDragEnd();
        require(pixelsDiffer(unhighlighted, highlighted), "Knob manipulation did not highlight the graph");

        const auto oldState = p.parameterValues();
        const auto origin = handle->getBounds().getCentre();
        {
            Gestures events(*parameter);
            const juce::Point<float> delta = i == 2 ? juce::Point<float> {0, 40} : juce::Point<float> {38, 0};
            dragHandle(*graph, *handle, delta);
            require(events.begins == 1 && events.ends == 1 && events.changes == 2,
                    "Graph drag did not emit one complete host gesture");
        }
        const auto newState = p.parameterValues();
        for (int n = 0; n < count; ++n)
            if (n != param) require(newState[n] == oldState[n], "Graph drag changed another parameter");
        require(i == 2 ? newState[param] < oldState[param] : newState[param] > oldState[param],
                "Graph drag did not change the intended axis");
        require(std::abs(knob->getValue() - newState[param]) < .0001, "Graph did not update the rotary control");
        require((i == 2 ? handle->getBounds().getCentreX() == origin.x
                        : handle->getBounds().getCentreY() == origin.y),
                "Dragged handle moved on the wrong axis");

        const auto afterDrag = handle->getBounds();
        knob->setValue(specs[param].initial, juce::sendNotificationSync);
        require(handle->getBounds() != afterDrag, "Rotary control did not update graph");

        const auto hostValue = i == 2 ? .04f : 2.3f;
#if JUCE_MODAL_LOOPS_PERMITTED
        std::thread host([&] { parameter->setValueNotifyingHost(parameter->convertTo0to1(hostValue)); });
        host.join();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
#else
        parameter->setValueNotifyingHost(parameter->convertTo0to1(hostValue));
#endif
        const auto display = valueText(param, p.parameterValues()[param]);
        require(handle->getTitle().endsWith(display) && std::abs(knob->getValue() - hostValue) < .001,
                "Host automation did not synchronize the graph and rotary control");
    }

    for (const auto preset : {0, 2, 5, 6})
    {
        p.loadPreset(preset);
        const auto values = p.parameterValues();
        for (const auto param : parameters)
        {
            const auto title = find(*graph, specs[param].name)->getTitle();
            require(title.endsWith(valueText(param, values[param])), "Factory preset did not synchronize the graph");
        }
    }

    for (const auto maximum : {false, true})
    {
        for (const auto param : parameters)
        {
            auto* parameter = p.parameters.getParameter(specs[param].id);
            parameter->setValueNotifyingHost(maximum ? 1.0f : 0.0f);
        }
        for (const auto bounds : {juce::Point<int>{894, 597}, {1192, 796}, {1490, 995}})
        {
            editor.setSize(bounds.x, bounds.y);
            require(editor.getLocalBounds().contains(editor.getLocalArea(graph, graph->getLocalBounds())),
                    "Envelope graph did not fit at the resized editor bounds");
            expectPosition(*graph);
        }
    }
}
}

void verifyEnvelopeEditors()
{
    Processor p;
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    require(editor != nullptr, "Could not create the editor");
    exercise(p, *editor, false);
    p.loadPreset(1);
    editor->setSize(1192, 796);
    exercise(p, *editor, true);
}
