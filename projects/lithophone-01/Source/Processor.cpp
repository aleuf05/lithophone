#include "Processor.h"
#include "Editor.h"
#include "Presets.h"
#include <cmath>

namespace lithophone
{
Processor::Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "Lithophone01", makeLayout())
{
    for (int i = 0; i < count; ++i)
        raw[i] = parameters.getRawParameterValue(specs[i].id);
    static_assert(std::atomic<float>::is_always_lock_free);
}

Values Processor::parameterValues() const noexcept
{
    Values result;
    for (int i = 0; i < count; ++i)
        result[i] = raw[i]->load(std::memory_order_relaxed);
    return result;
}

void Processor::prepareToPlay(double sampleRate, int maxBlockSize)
{
    const auto values = parameterValues();
    synth.prepare(sampleRate, maxBlockSize, values);
    effects.prepare(sampleRate, values);
    for (auto& meter : meters) meter.store(0, std::memory_order_relaxed);
}

void Processor::releaseResources() { reset(); }

void Processor::reset()
{
    synth.reset();
    effects.reset();
    for (auto& meter : meters) meter.store(0, std::memory_order_relaxed);
}

bool Processor::isBusesLayoutSupported(const BusesLayout& layout) const
{
    const auto output = layout.getMainOutputChannelSet();
    return layout.getMainInputChannelSet().isDisabled()
        && (output == juce::AudioChannelSet::stereo() || output == juce::AudioChannelSet::mono());
}

void Processor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals guard;
    if (audio.getNumChannels() == 0) { midi.clear(); return; }
    const auto values = parameterValues();
    synth.render(audio, midi, values);
    midi.clear();
    effects.process(audio, values);

    const auto levels = effects.peaks();
    for (int channel = 0; channel < 2; ++channel)
    {
        auto current = meters[channel].load(std::memory_order_relaxed);
        while (current < levels[channel]
            && !meters[channel].compare_exchange_weak(current, levels[channel], std::memory_order_relaxed))
        {}
    }
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }

void Processor::loadPreset(int index)
{
    if (index < 0 || index >= static_cast<int>(presets.size())) return;
    const auto& values = presets[static_cast<std::size_t>(index)].values;
    for (int i = 0; i < count; ++i)
    {
        auto* parameter = parameters.getParameter(specs[i].id);
        const auto target = parameter->convertTo0to1(values[i]);
        if (parameter->getValue() != target)
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost(target);
            parameter->endChangeGesture();
        }
    }
}

int Processor::matchingPreset() const noexcept
{
    const auto current = parameterValues();
    for (std::size_t i = 0; i < presets.size(); ++i)
    {
        bool matches = true;
        for (int p = 0; p < count; ++p)
            if (std::abs(current[p] - presets[i].values[p]) > specs[p].step * .51f)
            {
                matches = false;
                break;
            }
        if (matches) return static_cast<int>(i);
    }
    return -1;
}

void Processor::getStateInformation(juce::MemoryBlock& destination)
{
    if (auto xml = parameters.copyState().createXml())
        copyXmlToBinary(*xml, destination);
}

void Processor::setStateInformation(const void* data, int size)
{
    if (auto xml = getXmlFromBinary(data, size);
        xml != nullptr && xml->hasTagName(parameters.state.getType()))
        parameters.replaceState(juce::ValueTree::fromXml(*xml));
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new lithophone::Processor; }
