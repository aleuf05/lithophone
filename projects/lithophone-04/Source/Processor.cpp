#include "Processor.h"
#include "Editor.h"

namespace swarm
{
namespace
{
auto layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout result;
    for (int i = 0; i < parameterCount; ++i)
    {
        const auto& spec = controls[static_cast<std::size_t>(i)];
        if (i == waveform)
        {
            result.add(std::make_unique<juce::AudioParameterChoice>(
                juce::ParameterID { spec.id, 1 }, spec.name,
                juce::StringArray { "Pure sine", "Harmonic", "Saw" }, static_cast<int>(defaults[waveform])));
            continue;
        }
        juce::NormalisableRange<float> range(spec.low, spec.high, spec.step);
        range.setSkewForCentre(spec.centre);
        auto attributes = juce::AudioParameterFloatAttributes().withLabel(spec.unit);
        if (i == compensation)
            attributes = attributes.withStringFromValueFunction([](float value, int)
            {
                return juce::String(juce::roundToInt(value * 100.f)) + "%";
            }).withValueFromStringFunction([](const juce::String& text)
            {
                return text.getFloatValue() / 100.f;
            });
        result.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { spec.id, 1 }, spec.name, range, defaults[static_cast<std::size_t>(i)],
            attributes));
    }
    return result;
}
}

Processor::Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "Lithophone04", layout())
{
    for (std::size_t i = 0; i < raw.size(); ++i) raw[i] = state.getRawParameterValue(controls[i].id);
}

Values Processor::values() const noexcept
{
    Values result;
    for (std::size_t i = 0; i < result.size(); ++i) result[i] = raw[i]->load(std::memory_order_relaxed);
    return result;
}

void Processor::prepareToPlay(double rate, int)
{
    engine.prepare(rate, values());
    scopePeriod = std::max(1, static_cast<int>(rate / 60.));
    scopeCountdown = 0;
}

bool Processor::isBusesLayoutSupported(const BusesLayout& buses) const
{
    const auto output = buses.getMainOutputChannelSet();
    return buses.getMainInputChannelSet().isDisabled()
        && (output == juce::AudioChannelSet::stereo() || output == juce::AudioChannelSet::mono());
}

void Processor::handle(const juce::MidiMessageMetadata& m) noexcept
{
    const auto type = m.data[0] & 0xf0;
    const auto channel = m.data[0] & 0x0f;
    if (type == 0xd0 && m.numBytes == 2)
    {
        engine.pressure(channel, m.data[1]);
        return;
    }
    if (m.numBytes != 3) return;
    if (type == 0x90 && m.data[2] != 0)
        engine.noteOn(channel, m.data[1], static_cast<float>(m.data[2]) / 127.f);
    else if (type == 0x80 || type == 0x90)
        engine.noteOff(channel, m.data[1]);
    else if (type == 0xb0)
        engine.control(channel, m.data[1], m.data[2]);
}

void Processor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals guard;
    audio.clear();
    engine.setTargets(values());
    auto* left = audio.getNumChannels() > 0 ? audio.getWritePointer(0) : nullptr;
    auto* right = audio.getNumChannels() > 1 ? audio.getWritePointer(1) : nullptr;
    auto event = midi.begin();
    const auto end = midi.end();
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        while (event != end && (*event).samplePosition <= i) handle(*event++);
        const auto sample = engine.next();
        if (right != nullptr)
        {
            left[i] = sample.x;
            right[i] = sample.y;
        }
        else if (left != nullptr)
            left[i] = (sample.x + sample.y) * .5f;
        if (--scopeCountdown <= 0)
        {
            engine.publish();
            scopeCountdown = scopePeriod;
        }
    }
    while (event != end) handle(*event++);
    midi.clear();
}

void Processor::loadPreset(int index)
{
    if (index < 0 || index >= static_cast<int>(presets.size())) return;
    const auto& patch = presets[static_cast<std::size_t>(index)];
    for (std::size_t i = 0; i < controls.size(); ++i)
    {
        auto* param = state.getParameter(controls[i].id);
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1(patch.values[i]));
        param->endChangeGesture();
    }
}

int Processor::matchingPreset() const noexcept
{
    const auto current = values();
    for (std::size_t i = 0; i < presets.size(); ++i)
    {
        bool match = true;
        for (std::size_t param = 0; param < current.size(); ++param)
            if (std::abs(current[param] - presets[i].values[param]) > controls[param].step * .51f)
            {
                match = false;
                break;
            }
        if (match) return static_cast<int>(i);
    }
    return -1;
}

void Processor::getStateInformation(juce::MemoryBlock& destination)
{
    if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, destination);
}

void Processor::setStateInformation(const void* data, int size)
{
    if (auto xml = getXmlFromBinary(data, size); xml != nullptr && xml->hasTagName(state.state.getType()))
        state.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new swarm::Processor; }
