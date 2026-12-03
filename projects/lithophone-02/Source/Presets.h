#pragma once
#include "Parameters.h"
#include <initializer_list>

namespace matter
{
struct Setting { Param parameter; float value; };
struct Preset { const char* name; Values values; };

constexpr Values patch(std::initializer_list<Setting> settings)
{
    Values result {};
    for (int i = 0; i < count; ++i) result[i] = specs[i].initial;
    for (const auto& setting : settings) result[setting.parameter] = setting.value;
    return result;
}

inline constexpr std::array presets {
    Preset { "Rosewood", patch({
        {excitation, 0}, {structure, 1}, {force, .86f}, {hardness, .35f}, {position, .29f},
        {duration, 7}, {material, .19f}, {decay, 1.6f}, {brightness, .48f},
        {matterX, .21f}, {matterY, .12f}, {reverbMix, .12f}, {master, -2}
    }) },
    Preset { "Cathedral Bells", patch({
        {excitation, 0}, {structure, 4}, {force, .69f}, {hardness, .8f}, {position, .42f},
        {duration, 4}, {material, .83f}, {geometry, .42f}, {inharmonicity, .16f}, {decay, 8.3f},
        {brightness, .75f}, {coupling, .06f}, {dispersion, .75f}, {matterX, .79f},
        {matterY, .21f}, {delayMix, .07f}, {room, .89f}, {damping, .36f}, {reverbMix, .38f}
    }) },
    Preset { "Glass Garden", patch({
        {excitation, 0}, {structure, 5}, {force, .68f}, {hardness, .82f}, {position, .22f},
        {duration, 2}, {material, .76f}, {geometry, .72f}, {inharmonicity, .34f},
        {decay, 4.1f}, {brightness, .92f}, {disorder, .19f}, {dispersion, .92f},
        {matterX, .91f}, {matterY, .29f}, {delayTime, 277}, {delayMix, .13f}, {reverbMix, .23f}
    }) },
    Preset { "Hammered Bronze", patch({
        {excitation, 0}, {structure, 2}, {force, .85f}, {hardness, .76f}, {position, .37f},
        {duration, 9}, {material, .76f}, {geometry, .51f}, {decay, 3.7f}, {brightness, .76f},
        {coupling, .17f}, {matterX, .71f}, {matterY, .2f}, {drive, 3}, {reverbMix, .15f}
    }) },
    Preset { "Broken Music Box", patch({
        {excitation, 1}, {structure, 4}, {force, .85f}, {hardness, .74f}, {position, .69f},
        {duration, 24}, {material, .76f}, {geometry, .41f}, {inharmonicity, .32f}, {decay, 2.4f},
        {brightness, .75f}, {disorder, .67f}, {dispersion, .68f}, {matterX, .67f}, {matterY, .78f},
        {delayTime, 174}, {delayMix, .17f}, {master, -7}
    }) },
    Preset { "Singing Steel", patch({
        {excitation, 2}, {structure, 2}, {force, .74f}, {hardness, .57f}, {position, .31f},
        {duration, 132}, {material, .69f}, {geometry, .58f}, {decay, 3.25f}, {brightness, .68f},
        {coupling, .20f}, {matterX, .69f}, {matterY, .3f}, {dispersion, .76f},
        {reverbMix, .31f}, {room, .78f}, {master, -11}
    }) },
    Preset { "Alien Dulcimer", patch({
        {excitation, 1}, {structure, 0}, {force, .87f}, {hardness, .7f}, {position, .23f},
        {duration, 47}, {material, .66f}, {geometry, .72f}, {inharmonicity, .61f}, {decay, 3.25f},
        {brightness, .78f}, {disorder, .39f}, {matterX, .69f}, {matterY, .57f},
        {delayTime, 288}, {delayMix, .16f}, {reverbMix, .24f}, {master, -8}
    }) },
    Preset { "Frozen Rain", patch({
        {excitation, 3}, {structure, 5}, {force, .91f}, {hardness, .67f}, {position, .26f},
        {duration, 189}, {material, .73f}, {geometry, .74f}, {inharmonicity, .39f}, {decay, 4.9f},
        {brightness, .88f}, {disorder, .32f}, {matterX, .81f}, {matterY, .45f}, {dispersion, 1},
        {delayTime, 393}, {delayMix, .21f}, {reverbMix, .32f}, {room, .79f}, {master, -10}
    }) },
    Preset { "Impossible Membrane", patch({
        {excitation, 0}, {structure, 3}, {force, .86f}, {hardness, .66f}, {position, .44f},
        {duration, 22}, {material, .52f}, {geometry, .8f}, {inharmonicity, .7f}, {decay, 2.9f},
        {brightness, .68f}, {coupling, .65f}, {disorder, .49f}, {matterX, .66f}, {matterY, .73f},
        {drive, 4}, {delayTime, 236}, {delayMix, .13f}, {reverbMix, .17f}, {master, -4}
    }) },
    Preset { "Dark Matter", patch({
        {excitation, 3}, {structure, 6}, {force, .95f}, {hardness, .4f}, {position, .52f},
        {duration, 260}, {material, .49f}, {geometry, .23f}, {inharmonicity, .91f}, {decay, 7.2f},
        {brightness, .62f}, {coupling, .72f}, {disorder, .93f}, {matterX, .52f}, {matterY, .93f},
        {drive, 4}, {delayTime, 518}, {feedback, .47f}, {delayMix, .21f}, {room, .93f},
        {damping, .6f}, {reverbMix, .34f}, {dispersion, .84f}, {master, -7}
    }) }
};
}

