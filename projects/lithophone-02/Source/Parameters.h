#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

namespace matter
{
enum Param
{
    excitation, force, hardness, position, duration, structure, material, geometry, inharmonicity,
    decay, brightness, coupling, disorder, dispersion, matterX, matterY,
    drive, delayTime, feedback, delayMix, room, damping, reverbMix, master, count
};

struct Spec
{
    const char* id;
    const char* name;
    const char* unit;
    float min, max, initial, step, skew = 1;
};

inline constexpr std::array<Spec, count> specs {{
    { "excitation", "Type", "", 0, 3, 0, 1 },
    { "force", "Force", "%", 0, 1, .64f, .001f },
    { "hardness", "Hardness", "%", 0, 1, .46f, .001f },
    { "position", "Contact", "%", .025f, .975f, .31f, .001f },
    { "duration", "Duration", "ms", 1, 340, 9, 1, .40f },
    { "structure", "Structure", "", 0, 6, 1, 1 },
    { "material", "Material", "%", 0, 1, .4f, .001f },
    { "geometry", "Geometry", "%", 0, 1, .5f, .001f },
    { "inharmonicity", "Inharmonicity", "%", 0, 1, .08f, .001f },
    { "decay", "Decay", "s", .09f, 16, 1.7f, .01f, .34f },
    { "brightness", "Brightness", "%", 0, 1, .55f, .001f },
    { "coupling", "Coupling", "%", 0, 1, .07f, .001f },
    { "disorder", "Disorder", "%", 0, 1, .07f, .001f },
    { "dispersion", "Dispersion", "%", 0, 1, .5f, .001f },
    { "matterX", "Matter X", "%", 0, 1, .36f, .001f },
    { "matterY", "Matter Y", "%", 0, 1, .14f, .001f },
    { "drive", "Drive", "dB", 0, 24, 0, .1f },
    { "delayTime", "Time", "ms", 35, 1000, 330, 1, .6f },
    { "delayFeedback", "Feedback", "%", 0, .85f, .26f, .001f },
    { "delayMix", "Mix", "%", 0, .65f, .04f, .001f },
    { "room", "Size", "%", 0, 1, .48f, .001f },
    { "damping", "Damping", "%", 0, 1, .52f, .001f },
    { "reverbMix", "Mix", "%", 0, .65f, .14f, .001f },
    { "master", "Volume", "dB", -60, 0, -7, .1f, 1.7f }
}};
using Values = std::array<float, count>;

inline juce::StringArray choices(Param p)
{
    return p == excitation ? juce::StringArray { "Strike", "Pluck", "Bow", "Air" }
        : juce::StringArray { "String", "Wooden Bar", "Metal Bar", "Membrane", "Bell", "Plate", "Abstract" };
}

inline juce::String valueText(Param p, float v)
{
    if (p == excitation || p == structure)
        return choices(p)[juce::roundToInt(v)];
    const auto& s = specs[p];
    if (s.unit[0] == '%')
        return juce::String(juce::roundToInt(v * 100)) + "%";
    return juce::String(v, s.step >= 1 ? 0 : (s.step >= .1f ? 1 : 2)) + " " + s.unit;
}

inline juce::String hostName(Param p)
{
    const juce::String group = p <= duration ? "Exciter " : p <= dispersion ? "Body "
        : p <= matterY ? "" : p == drive ? "Saturation " : p <= delayMix ? "Delay "
        : p <= reverbMix ? "Reverb " : "Master ";
    return group + specs[p].name;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < count; ++i)
    {
        const auto p = static_cast<Param>(i);
        const auto& s = specs[p];
        const juce::ParameterID id { s.id, 1 };
        if (p == excitation || p == structure)
        {
            layout.add(std::make_unique<juce::AudioParameterChoice>(id, hostName(p), choices(p),
                                                                   juce::roundToInt(s.initial)));
            continue;
        }
        auto attributes = juce::AudioParameterFloatAttributes()
            .withLabel(s.unit)
            .withStringFromValueFunction([p](float value, int) { return valueText(p, value); })
            .withValueFromStringFunction([p](const juce::String& text)
            {
                return text.getFloatValue() * (specs[p].unit[0] == '%' && text.containsChar('%') ? .01f : 1.0f);
            });
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            id, hostName(p), juce::NormalisableRange<float>(s.min, s.max, s.step, s.skew), s.initial, attributes));
    }
    return layout;
}
}


