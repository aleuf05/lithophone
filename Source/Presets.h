#pragma once
#include "Parameters.h"
#include <initializer_list>
#include <utility>

namespace lithophone
{
struct Preset { const char* name; Values values; };

inline Values patch(std::initializer_list<std::pair<Param, float>> overrides)
{
    Values values {};
    for (int i = 0; i < count; ++i) values[i] = specs[i].initial;
    for (const auto& [param, value] : overrides) values[param] = value;
    return values;
}

inline const std::array<Preset, 7> presets {{
    { "Fat Analog Bass", patch({
        {wave1, 2.0f}, {wave2, 3.0f}, {oct2, -1.0f}, {detune2, 4.0f}, {level2, .58f},
        {cutoff, 390.0f}, {resonance, 1.08f}, {filterDepth, 2.0f}, {filterA, .005f},
        {filterD, .24f}, {filterS, .16f}, {filterR, .18f}, {ampA, .004f},
        {ampD, .19f}, {ampS, .8f}, {ampR, .14f}, {lfoFilter, 0.0f},
        {drive, 8.0f}, {delayMix, 0.0f}, {reverbMix, .035f}, {master, -10.0f}
    }) },
    { "Warm Poly", patch({}) },
    { "Velvet Pad", patch({
        {wave1, 1.0f}, {wave2, 2.0f}, {detune1, -10.0f}, {detune2, 12.0f}, {level2, .54f},
        {cutoff, 1080.0f}, {resonance, .68f}, {filterDepth, 1.4f}, {filterA, 1.32f},
        {filterD, 1.65f}, {filterS, .59f}, {filterR, 2.1f}, {ampA, .78f},
        {ampD, 1.4f}, {ampS, .8f}, {ampR, 2.18f}, {lfoRate, .38f},
        {lfoPitch, 6.0f}, {lfoFilter, .24f}, {drive, 1.0f}, {delayTime, 475.0f},
        {feedback, .33f}, {delayMix, .16f}, {room, .72f}, {reverbMix, .30f}
    }) },
    { "Acid Sequence", patch({
        {wave1, 2.0f}, {wave2, 3.0f}, {level1, .91f}, {level2, .14f},
        {cutoff, 310.0f}, {resonance, 4.3f}, {filterDepth, 3.1f}, {filterA, .004f},
        {filterD, .16f}, {filterS, .035f}, {filterR, .1f}, {ampA, .003f},
        {ampD, .16f}, {ampS, .58f}, {ampR, .087f},
        {lfoRate, .78f}, {lfoFilter, .14f}, {drive, 13.0f}, {delayTime, 225.0f},
        {delayMix, .065f}, {reverbMix, .06f}, {master, -12.0f}
    }) },
    { "Glass Keys", patch({
        {wave1, 0.0f}, {wave2, 1.0f}, {oct2, 1.0f}, {detune2, 2.0f}, {level2, .49f},
        {cutoff, 1440.0f}, {resonance, 1.5f}, {filterDepth, 2.3f}, {filterA, .003f},
        {filterD, .14f}, {filterS, .10f}, {ampA, .003f}, {ampD, .43f},
        {ampS, .25f}, {ampR, .29f}, {lfoRate, 5.4f}, {lfoPitch, 2.9f},
        {lfoFilter, 0.0f}, {drive, 1.2f}, {delayTime, 308.0f}, {feedback, .24f},
        {delayMix, .14f}, {room, .57f}, {reverbMix, .23f}, {master, -7.0f}
    }) },
    { "Space Lead", patch({
        {wave1, 3.0f}, {wave2, 2.0f}, {oct2, 1.0f}, {detune1, -4.0f}, {detune2, 8.0f}, {level2, .30f},
        {cutoff, 1730.0f}, {resonance, 1.7f}, {filterDepth, 1.9f}, {filterA, .09f},
        {filterD, .45f}, {filterS, .46f}, {ampA, .034f}, {ampS, .78f}, {ampR, .59f},
        {lfoRate, 5.2f}, {lfoPitch, 15.0f}, {lfoFilter, .28f}, {drive, 5.4f},
        {delayTime, 385.0f}, {feedback, .49f}, {delayMix, .29f},
        {room, .72f}, {damping, .39f}, {reverbMix, .26f}, {master, -10.0f}
    }) },
    { "Init Patch", patch({
        {wave1, 2.0f}, {level2, 0.0f}, {detune2, 0.0f},
        {cutoff, 18000.0f}, {resonance, .707f}, {filterDepth, 0.0f},
        {ampA, .005f}, {ampD, .15f}, {ampS, 1.0f}, {ampR, .12f},
        {lfoFilter, 0.0f}, {drive, 0.0f}, {delayMix, 0.0f}, {reverbMix, 0.0f}
    }) }
}};
inline constexpr int initPatchIndex = static_cast<int>(presets.size()) - 1;
}
