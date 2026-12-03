#include "Organ.h"
#include <cmath>

namespace deo
{
Organ::Organ()
{
    for (int i = 0; i < tableLength; ++i)
        sine[i] = static_cast<float>(std::sin(juce::MathConstants<double>::twoPi * i / tableLength));
    sine.back() = sine.front();
}

float Organ::gain(float position) noexcept
{
    // Each nonzero drawbar step adds about 3 dB.
    return position <= 0 ? 0.0f : std::exp2((position - 8) * .5f);
}

float Organ::toneCoefficient(float value) const noexcept
{
    const auto cutoff = std::min(rate * .44f, 650 * std::exp2(value * 5));
    return 1 - std::exp(-juce::MathConstants<float>::twoPi * cutoff / rate);
}

void Organ::prepare(double sampleRate, const Levels& levels, float volume, float colour) noexcept
{
    rate = static_cast<float>(sampleRate);
    attackStep = 1 / (.0045f * rate);
    releaseStep = 1 / (.022f * rate);
    stealDecay = std::exp(-1 / (.0016f * rate));
    reset();
    for (std::size_t i = 0; i < rankCount; ++i)
    {
        registration[i].reset(sampleRate, .018);
        registration[i].setCurrentAndTargetValue(gain(levels[i]));
    }
    master.reset(sampleRate, .025);
    master.setCurrentAndTargetValue(volume);
    tone.reset(sampleRate, .025);
    tone.setCurrentAndTargetValue(toneCoefficient(colour));
}

void Organ::reset() noexcept
{
    voices.fill({});
    sustain.fill(false);
    nextAge = 0;
    filtered = 0;
}

void Organ::start(int channel, int note) noexcept
{
    Voice* selected = nullptr;
    for (auto& voice : voices)
    {
        if (voice.note < 0) { selected = &voice; break; }
        if (selected == nullptr
            || (!voice.held && selected->held)
            || (voice.held == selected->held && voice.age < selected->age))
            selected = &voice;
    }
    auto& voice = *selected;
    const auto tail = voice.stealTail + voice.last;
    voice = {};
    voice.stealTail = tail;
    voice.note = note;
    voice.channel = channel;
    voice.held = true;
    voice.age = ++nextAge;
    const auto fundamental = 440 * std::exp2((static_cast<float>(note) - 69) / 12) / rate;
    for (std::size_t i = 0; i < rankCount; ++i)
    {
        auto& oscillator = voice.ranks[i];
        const auto step = fundamental * ranks[i].ratio;
        oscillator.advance = std::min(.49f, step);
        // Fade out before Nyquist instead of folding an ultrasonic rank into the mix.
        oscillator.bandwidth = std::clamp((.47f - step) * 20, 0.0f, 1.0f);
    }
}

void Organ::event(const juce::MidiMessageMetadata& message) noexcept
{
    const auto* bytes = message.data;
    if (message.numBytes < 3 || bytes[0] < 0x80 || bytes[0] >= 0xf0) return;
    const auto channel = bytes[0] & 15;
    const auto kind = bytes[0] & 0xf0;
    if (kind == 0x90 && bytes[2] != 0) { start(channel, bytes[1]); return; }
    if (kind == 0x80 || kind == 0x90)
    {
        Voice* oldest = nullptr;
        for (auto& voice : voices)
            if (voice.held && voice.channel == channel && voice.note == bytes[1]
                && (oldest == nullptr || voice.age < oldest->age))
                oldest = &voice;
        if (oldest != nullptr)
        {
            oldest->held = false;
            oldest->releasing = !sustain[channel];
        }
        return;
    }
    if (kind != 0xb0) return;
    if (bytes[1] == 64)
    {
        sustain[channel] = bytes[2] >= 64;
        if (!sustain[channel])
            for (auto& voice : voices) if (voice.channel == channel && !voice.held) voice.releasing = true;
    }
    else if (bytes[1] == 120 || bytes[1] == 123)
    {
        sustain[channel] = false;
        for (auto& voice : voices)
            if (voice.channel == channel)
            {
                voice.held = false;
                voice.releasing = true;
                if (bytes[1] == 120)
                {
                    voice.note = -1;
                    voice.stealTail += voice.last;
                    voice.last = 0;
                }
            }
    }
}

float Organ::renderVoice(Voice& voice, const Levels& levels) noexcept
{
    const auto tail = voice.stealTail;
    voice.stealTail = std::abs(tail) > 1.0e-7f ? tail * stealDecay : 0;
    if (voice.note < 0) return tail;

    if (voice.releasing)
    {
        voice.level -= releaseStep;
        if (voice.level <= 0)
        {
            voice.note = -1;
            voice.last = 0;
            return tail;
        }
    }
    else
        voice.level = std::min(1.0f, voice.level + attackStep);

    float mix = 0;
    for (std::size_t i = 0; i < rankCount; ++i)
    {
        auto& oscillator = voice.ranks[i];
        if (oscillator.bandwidth == 0) continue;
        if (levels[i] > 0)
        {
            const auto position = oscillator.phase * tableLength;
            const auto bin = static_cast<int>(position);
            const auto fraction = position - static_cast<float>(bin);
            const auto sample = sine[bin] + fraction * (sine[bin + 1] - sine[bin]);
            mix += sample * levels[i] * oscillator.bandwidth;
        }
        oscillator.phase += oscillator.advance;
        if (oscillator.phase >= 1) oscillator.phase -= 1;
    }
    voice.last = mix * voice.level * .066f;
    return voice.last + tail;
}

void Organ::renderRange(float* left, float* right, int start, int finish) noexcept
{
    for (int i = start; i < finish; ++i)
    {
        Levels levels;
        for (std::size_t rank = 0; rank < rankCount; ++rank) levels[rank] = registration[rank].getNextValue();
        float sample = 0;
        for (auto& voice : voices)
            if (voice.note >= 0 || voice.stealTail != 0) sample += renderVoice(voice, levels);
        filtered += tone.getNextValue() * (sample - filtered);
        sample = filtered * master.getNextValue();
        const auto magnitude = std::abs(sample);
        if (magnitude > .80f)
        {
            const auto excess = magnitude - .80f;
            sample = std::copysign(.80f + .20f * excess / (.20f + excess), sample);
        }
        left[i] = sample;
        if (right != nullptr) right[i] = sample;
    }
}

void Organ::render(juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi, const Levels& levels,
                   float volume, float colour) noexcept
{
    for (std::size_t rank = 0; rank < rankCount; ++rank) registration[rank].setTargetValue(gain(levels[rank]));
    master.setTargetValue(volume);
    tone.setTargetValue(toneCoefficient(colour));

    auto* left = audio.getWritePointer(0);
    auto* right = audio.getNumChannels() > 1 ? audio.getWritePointer(1) : nullptr;
    auto cursor = 0;
    for (const auto metadata : midi)
    {
        const auto next = std::clamp(metadata.samplePosition, cursor, audio.getNumSamples());
        renderRange(left, right, cursor, next);
        event(metadata);
        cursor = next;
    }
    renderRange(left, right, cursor, audio.getNumSamples());
}
}
