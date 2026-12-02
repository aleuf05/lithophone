#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

namespace lithophone
{
enum Param
{
    wave1, oct1, detune1, level1, wave2, oct2, detune2, level2,
    cutoff, resonance, filterDepth, filterA, filterD, filterS, filterR,
    ampA, ampD, ampS, ampR, lfoRate, lfoPitch, lfoFilter,
    drive, delayTime, feedback, delayMix, room, damping, reverbMix, master, count
};
struct Spec
{
    const char* id;
    const char* name;
    const char* unit;
    float min, max, initial, step, skew = 1.0f;
};
inline constexpr std::array<Spec, count> specs {{
    { "osc1Wave", "Wave", "", 0, 3, 2, 1 },
    { "osc1Oct", "Octave", "", -2, 2, 0, 1 },
    { "osc1Detune", "Detune", "ct", -50, 50, 0, 0.1f },
    { "osc1Level", "Level", "", 0, 1, .75f, .001f },
    { "osc2Wave", "Wave", "", 0, 3, 1, 1 },
    { "osc2Oct", "Octave", "", -2, 2, 0, 1 },
    { "osc2Detune", "Detune", "ct", -50, 50, 7, .1f },
    { "osc2Level", "Level", "", 0, 1, .45f, .001f },
    { "cutoff", "Cutoff", "Hz", 25, 18000, 2300, 1, .28f },
    { "resonance", "Resonance", "Q", .5f, 8, .8f, .01f, .48f },
    { "filterDepth", "Env depth", "oct", -6, 6, 1.3f, .01f },
    { "filterAttack", "Attack", "s", .001f, 8, .015f, .001f, .28f },
    { "filterDecay", "Decay", "s", .001f, 8, .36f, .001f, .28f },
    { "filterSustain", "Sustain", "", 0, 1, .28f, .001f },
    { "filterRelease", "Release", "s", .001f, 12, .4f, .001f, .27f },
    { "ampAttack", "Attack", "s", .001f, 8, .012f, .001f, .28f },
    { "ampDecay", "Decay", "s", .001f, 8, .28f, .001f, .28f },
    { "ampSustain", "Sustain", "", 0, 1, .69f, .001f },
    { "ampRelease", "Release", "s", .001f, 12, .32f, .001f, .27f },
    { "lfoRate", "Rate", "Hz", .05f, 20, 4, .01f, .38f },
    { "lfoPitch", "Pitch", "ct", 0, 100, 0, .1f, .55f },
    { "lfoFilter", "Filter", "oct", 0, 4, .08f, .01f, .55f },
    { "drive", "Drive", "dB", 0, 24, 2, .1f },
    { "delayTime", "Time", "ms", 35, 1000, 330, 1, .6f },
    { "delayFeedback", "Feedback", "", 0, .85f, .27f, .001f },
    { "delayMix", "Mix", "", 0, .65f, .10f, .001f },
    { "room", "Size", "", 0, 1, .46f, .001f },
    { "damping", "Damping", "", 0, 1, .52f, .001f },
    { "reverbMix", "Mix", "", 0, .65f, .13f, .001f },
    { "master", "Volume", "dB", -60, 0, -9, .1f, 1.7f }
}};

inline bool isWave(Param p) { return p == wave1 || p == wave2; }
inline bool isOctave(Param p) { return p == oct1 || p == oct2; }
inline bool isPercent(Param p)
{
    return p == level1 || p == level2 || p == filterS || p == ampS
        || p == feedback || p == delayMix || p == room || p == damping || p == reverbMix;
}
inline juce::String valueText(Param p, float value)
{
    if (isWave(p))
        return juce::StringArray { "Sine", "Triangle", "Saw", "Square" }[juce::roundToInt(value)];
    if (isPercent(p))
        return juce::String(juce::roundToInt(value * 100)) + "%";

    const auto& spec = specs[p];
    if (isOctave(p))
        return (value > 0 ? "+" : "") + juce::String(juce::roundToInt(value));
    if (p == filterA || p == filterD || p == filterR || p == ampA || p == ampD || p == ampR)
        return value < 1.0f ? juce::String(juce::roundToInt(value * 1000)) + " ms"
                            : juce::String(value, 2) + " s";
    return juce::String(value, spec.step >= 1 ? 0 : (spec.step >= .1f ? 1 : 2))
        + " " + spec.unit;
}
inline juce::String hostName(Param p)
{
    const char* group = p <= level1 ? "Oscillator 1"
        : p <= level2 ? "Oscillator 2"
        : p <= filterDepth ? "Filter"
        : p <= filterR ? "Filter Envelope"
        : p <= ampR ? "Amplitude Envelope"
        : p <= lfoFilter ? "LFO"
        : p == drive ? "Saturation"
        : p <= delayMix ? "Delay"
        : p <= reverbMix ? "Reverb" : "Master";
    return juce::String(group) + " " + specs[p].name;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < count; ++i)
    {
        const auto p = static_cast<Param>(i);
        const auto& s = specs[p];
        const juce::ParameterID id { s.id, 1 };
        if (isWave(p))
        {
            layout.add(std::make_unique<juce::AudioParameterChoice>(
                id, hostName(p), juce::StringArray { "Sine", "Triangle", "Saw", "Square" },
                juce::roundToInt(s.initial)));
        }
        else if (isOctave(p))
        {
            layout.add(std::make_unique<juce::AudioParameterInt>(id, hostName(p), -2, 2, 0));
        }
        else
        {
            auto attributes = juce::AudioParameterFloatAttributes()
                .withLabel(s.unit)
                .withStringFromValueFunction([p](float value, int) { return valueText(p, value); })
                .withValueFromStringFunction([p](const juce::String& string)
                {
                    const auto value = string.getFloatValue();
                    if (isPercent(p) && string.containsChar('%'))
                        return value * .01f;
                    if ((p == filterA || p == filterD || p == filterR
                         || p == ampA || p == ampD || p == ampR) && string.containsIgnoreCase("ms"))
                        return value * .001f;
                    return value;
                });
            layout.add(std::make_unique<juce::AudioParameterFloat>(
                id, hostName(p), juce::NormalisableRange<float>(s.min, s.max, s.step, s.skew),
                s.initial, attributes));
        }
    }
    return layout;
}
using Values = std::array<float, count>;
}
