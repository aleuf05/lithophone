#pragma once
#include "Parameters.h"

namespace lithophone
{
class Effects
{
public:
    void prepare(double sampleRate, const Values& initial);
    void reset() noexcept;
    void process(juce::AudioBuffer<float>&, const Values& targets) noexcept;
    std::array<float, 2> peaks() const noexcept { return peak; }

private:
    static float softLimit(float sample) noexcept;
    void updateReverb(const Values&) noexcept;

    juce::AudioBuffer<float> delay;
    juce::Reverb reverb;
    std::array<juce::SmoothedValue<float>, 5> smooth;
    std::array<float, 2> peak {};
    int writeIndex = 0;
    float samplesPerMs = 48;
    float lastRoom = -1, lastDamping = -1, lastMix = -1;
};
}
