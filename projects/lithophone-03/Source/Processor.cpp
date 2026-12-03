#include "Processor.h"
#include "Editor.h"

namespace deo
{
Processor::Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "Lithophone03", makeParameters()),
      volume(state.getRawParameterValue(volumeId)), tone(state.getRawParameterValue(toneId))
{
    static_assert(std::atomic<float>::is_always_lock_free);
    for (std::size_t i = 0; i < rankCount; ++i) rankValues[i] = state.getRawParameterValue(ranks[i].id);
}

Levels Processor::drawbars() const noexcept
{
    Levels values;
    for (std::size_t i = 0; i < rankCount; ++i) values[i] = rankValues[i]->load(std::memory_order_relaxed);
    return values;
}

void Processor::prepareToPlay(double rate, int)
{
    organ.prepare(rate, drawbars(), volume->load(std::memory_order_relaxed),
                  tone->load(std::memory_order_relaxed));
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
    if (audio.getNumChannels() > 0)
        organ.render(audio, midi, drawbars(), volume->load(std::memory_order_relaxed),
                     tone->load(std::memory_order_relaxed));
    midi.clear();
}

void Processor::loadRegistration(int index)
{
    if (index < 0 || index >= static_cast<int>(registrations.size())) return;
    const auto& patch = registrations[static_cast<std::size_t>(index)];
    const auto set = [this](const char* id, float value)
    {
        auto* parameter = state.getParameter(id);
        const auto normalised = parameter->convertTo0to1(value);
        if (normalised == parameter->getValue()) return;
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(normalised);
        parameter->endChangeGesture();
    };
    for (std::size_t i = 0; i < rankCount; ++i)
        set(ranks[i].id, static_cast<float>(patch.drawbars[i]));
    set(toneId, patch.tone);
}

int Processor::matchingRegistration() const noexcept
{
    const auto levels = drawbars();
    for (std::size_t i = 0; i < registrations.size(); ++i)
    {
        const auto& patch = registrations[i];
        if (std::abs(patch.tone - tone->load(std::memory_order_relaxed)) > .00051f) continue;
        bool matches = true;
        for (std::size_t rank = 0; rank < rankCount; ++rank)
            if (juce::roundToInt(levels[rank]) != patch.drawbars[rank]) { matches = false; break; }
        if (matches) return static_cast<int>(i);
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

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new deo::Processor; }
