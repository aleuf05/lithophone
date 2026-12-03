#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

namespace deo
{
struct Rank
{
    const char* id;
    const char* footage;
    float ratio;
};

inline constexpr std::array ranks {
    Rank { "rank16",   "16",       .5f },
    Rank { "rank513",  "5 1/3",   1.5f },
    Rank { "rank8",    "8",        1.f },
    Rank { "rank4",    "4",        2.f },
    Rank { "rank223",  "2 2/3",    3.f },
    Rank { "rank2",    "2",        4.f },
    Rank { "rank135",  "1 3/5",    5.f },
    Rank { "rank113",  "1 1/3",    6.f },
    Rank { "rank1",    "1",        8.f }
};
inline constexpr auto rankCount = ranks.size();
struct Registration
{
    const char* name;
    std::array<int, rankCount> drawbars;
    float tone;
};
inline constexpr std::array registrations {
    Registration { "Jazz Trio",      { 8, 8, 8, 0, 0, 0, 0, 0, 0 }, .74f },
    Registration { "Late Night",     { 8, 4, 7, 2, 0, 0, 0, 0, 0 }, .42f },
    Registration { "Sunday Service", { 8, 8, 8, 8, 0, 0, 0, 0, 0 }, .79f },
    Registration { "Bright Lead",    { 8, 0, 8, 8, 0, 0, 0, 0, 8 }, .96f },
    Registration { "Full Organ",     { 8, 8, 8, 8, 8, 8, 8, 8, 8 }, .89f },
    Registration { "Eight Foot",     { 0, 0, 8, 0, 0, 0, 0, 0, 0 }, 1.f  }
};
inline constexpr const char* volumeId = "volume";
inline constexpr const char* toneId = "tone";
using Levels = std::array<float, rankCount>;

inline juce::AudioProcessorValueTreeState::ParameterLayout makeParameters()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (std::size_t i = 0; i < rankCount; ++i)
        layout.add(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID { ranks[i].id, 1 }, juce::String(ranks[i].footage) + "' Drawbar",
            0, 8, registrations[0].drawbars[i]));
    const auto percent = [](float value, int) { return juce::String(juce::roundToInt(value * 100)) + "%"; };
    const auto percentInput = [](const juce::String& value)
    {
        return value.getFloatValue() * (value.containsChar('%') ? .01f : 1.f);
    };
    const auto attributes = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction(percent).withValueFromStringFunction(percentInput);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { volumeId, 1 }, "Master Volume",
        juce::NormalisableRange<float> { 0, 1, .001f }, .68f, attributes));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { toneId, 1 }, "Master Tone",
        juce::NormalisableRange<float> { 0, 1, .001f }, registrations[0].tone, attributes));
    return layout;
}
}
