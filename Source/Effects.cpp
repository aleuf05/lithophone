#include "Effects.h"
#include <cmath>

namespace matter
{
namespace
{
constexpr std::array effectParameters { drive, delayTime, feedback, delayMix, master };
}
void Effects::prepare(double sampleRate, const Values& values)
{
    samplesPerMs = static_cast<float>(sampleRate) / 1000;
    delay.setSize(2, static_cast<int>(std::ceil(sampleRate * 1.2)) + 4);
    reset();
    updateReverb(values);
    reverb.setSampleRate(sampleRate);
    for (std::size_t slot = 0; slot < effectParameters.size(); ++slot)
    {
        const auto i = effectParameters[slot];
        auto& parameter = smooth[slot];
        parameter.reset(sampleRate, i == delayTime ? .18 : .025);
        const auto value = i == drive || i == master
            ? juce::Decibels::decibelsToGain(values[i]) : values[i];
        parameter.setCurrentAndTargetValue(value);
    }
}

void Effects::reset() noexcept
{
    delay.clear();
    reverb.reset();
    peak.fill(0);
    writeIndex = 0;
    lastRoom = lastDamping = lastMix = -1;
}

float Effects::softLimit(float sample) noexcept
{
    constexpr float knee = .90f;
    const auto magnitude = std::abs(sample);
    if (magnitude <= knee) return sample;
    const auto excess = magnitude - knee;
    return std::copysign(knee + .10f * excess / (.10f + excess), sample);
}

void Effects::updateReverb(const Values& targets) noexcept
{
    // JUCE Reverb smooths its internal wet, dry, feedback and damping coefficients.
    if (targets[room] != lastRoom || targets[damping] != lastDamping
        || targets[reverbMix] != lastMix)
    {
        juce::Reverb::Parameters reverbParameters;
        reverbParameters.roomSize = targets[room];
        reverbParameters.damping = targets[damping];
        // JUCE applies a factor of three to wet gain and two to dry gain.
        reverbParameters.wetLevel = targets[reverbMix] / 3;
        reverbParameters.dryLevel = (1 - targets[reverbMix]) / 2;
        reverbParameters.width = 1;
        reverb.setParameters(reverbParameters);
        lastRoom = targets[room];
        lastDamping = targets[damping];
        lastMix = targets[reverbMix];
    }
}

void Effects::process(juce::AudioBuffer<float>& audio, const Values& targets) noexcept
{
    const auto samples = audio.getNumSamples();
    peak.fill(0);
    if (samples == 0) return;

    for (std::size_t slot = 0; slot < effectParameters.size(); ++slot)
    {
        const auto i = effectParameters[slot];
        const auto value = i == drive || i == master
            ? juce::Decibels::decibelsToGain(targets[i]) : targets[i];
        smooth[slot].setTargetValue(value);
    }

    const auto stereo = audio.getNumChannels() > 1;
    auto* left = audio.getWritePointer(0);
    auto* right = stereo ? audio.getWritePointer(1) : nullptr;
    auto* ringL = delay.getWritePointer(0);
    auto* ringR = delay.getWritePointer(1);
    const auto length = delay.getNumSamples();

    for (int i = 0; i < samples; ++i)
    {
        const auto gain = smooth[drive - drive].getNextValue();
        const auto time = smooth[delayTime - drive].getNextValue() * samplesPerMs;
        const auto repeats = smooth[feedback - drive].getNextValue();
        const auto mix = smooth[delayMix - drive].getNextValue();
        const auto read = [&](const float* buffer, float offset)
        {
            auto position = static_cast<float>(writeIndex) - offset;
            if (position < 0) position += static_cast<float>(length);
            // Adding length can round the final fractional position up to length.
            if (position >= static_cast<float>(length)) position = 0;
            const auto index = static_cast<int>(position);
            const auto next = index + 1 == length ? 0 : index + 1;
            return buffer[index] + (position - static_cast<float>(index)) * (buffer[next] - buffer[index]);
        };
        const auto saturated = [gain](float x)
        {
            const auto wet = x * gain;
            const auto amount = juce::jmin(1.0f, (gain - 1) * 2);
            return x + amount * (wet / (1 + std::abs(wet)) - x);
        };
        const auto mid = saturated(left[i]);
        const auto side = stereo ? saturated(right[i]) : 0.0f;
        const auto dryL = mid + side;
        const auto dryR = mid - side;
        const auto echoL = read(ringL, time);
        const auto echoR = read(ringR, time * 1.13f);
        ringL[writeIndex] = dryL + repeats * (.30f * echoL + .70f * echoR);
        ringR[writeIndex] = dryR + repeats * (.30f * echoR + .70f * echoL);
        if (++writeIndex == length) writeIndex = 0;
        left[i] = dryL + mix * (echoL - dryL);
        if (stereo) right[i] = dryR + mix * (echoR - dryR);
    }

    updateReverb(targets);
    if (stereo) reverb.processStereo(left, right, samples);
    else reverb.processMono(left, samples);

    for (int i = 0; i < samples; ++i)
    {
        const auto gain = smooth.back().getNextValue();
        left[i] = softLimit(left[i] * gain);
        peak[0] = juce::jmax(peak[0], std::abs(left[i]));
        if (stereo)
        {
            right[i] = softLimit(right[i] * gain);
            peak[1] = juce::jmax(peak[1], std::abs(right[i]));
        }
    }
    if (!stereo) peak[1] = peak[0];
}
}
