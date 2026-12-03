#pragma once
#include "Registration.h"
#include <cstdint>

namespace deo
{
class Organ
{
public:
    static constexpr int polyphony = 32;
    Organ();
    void prepare(double sampleRate, const Levels&, float volume, float tone) noexcept;
    void reset() noexcept;
    void render(juce::AudioBuffer<float>&, const juce::MidiBuffer&, const Levels&,
                float volume, float tone) noexcept;

private:
    static constexpr int tableLength = 2048;
    struct Oscillator { float phase = 0, advance = 0, bandwidth = 0; };
    struct Voice
    {
        std::array<Oscillator, rankCount> ranks {};
        std::uint64_t age = 0;
        int note = -1, channel = 0;
        bool held = false, releasing = false;
        float level = 0, last = 0, stealTail = 0;
    };
    void start(int channel, int note) noexcept;
    void event(const juce::MidiMessageMetadata&) noexcept;
    void renderRange(float*, float*, int start, int finish) noexcept;
    float renderVoice(Voice&, const Levels&) noexcept;
    float toneCoefficient(float value) const noexcept;
    static float gain(float position) noexcept;

    std::array<float, tableLength + 1> sine {};
    std::array<Voice, polyphony> voices {};
    std::array<bool, 16> sustain {};
    std::array<juce::SmoothedValue<float>, rankCount> registration;
    juce::SmoothedValue<float> master, tone;
    std::uint64_t nextAge = 0;
    float rate = 48000, attackStep = 0, releaseStep = 0, stealDecay = 0, filtered = 0;
};
}
