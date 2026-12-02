#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace matter
{
constexpr int modeLimit = 32;
constexpr float pi = 3.14159265358979323846f;
constexpr float ln1000 = 6.907755279f;

struct Complex
{
    float x = 0, y = 0;
};

inline Complex coefficient(float hz, float decaySeconds, float rate) noexcept
{
    const auto angle = 2 * pi * std::clamp(hz / rate, 0.0f, .46f);
    const auto radius = std::min(.999999f, std::exp(-ln1000 / (rate * std::max(.006f, decaySeconds))));
    return { radius * std::cos(angle), radius * std::sin(angle) };
}

enum class Shape : int { string, wood, metal, membrane, bell, plate, abstract };

inline float variation(unsigned index) noexcept
{
    auto hash = (index + 1) * 0x9e3779b9u;
    hash ^= hash >> 16;
    hash *= 0x7feb352du;
    hash ^= hash >> 15;
    return static_cast<float>(hash & 0xffffu) * (2.0f / 65535.0f) - 1;
}

inline float modeRatio(Shape shape, int index) noexcept
{
    if (index == 0) return 1;
    constexpr std::array wood { 1.0f, 2.756f, 5.404f, 8.933f, 13.34f, 18.65f };
    constexpr std::array metal { 1.0f, 3.011f, 5.805f, 9.38f, 13.81f, 19.14f };
    constexpr std::array skin { 1.0f, 1.593f, 2.136f, 2.296f, 2.653f, 2.917f, 3.155f, 3.501f };
    constexpr std::array bell { 1.0f, 2.0f, 2.397f, 2.997f, 4.0f, 4.96f, 5.42f, 6.31f };
    constexpr std::array plate { 1.0f, 1.47f, 2.09f, 2.57f, 3.24f, 3.64f, 4.08f };
    const auto i = static_cast<std::size_t>(index);
    const auto n = static_cast<float>(index + 1);
    switch (shape)
    {
        case Shape::string: return n;
        case Shape::wood: return i < wood.size() ? wood[i] : .45f * n * n + .8f * n;
        case Shape::metal: return i < metal.size() ? metal[i] : .47f * n * n + .77f * n;
        case Shape::membrane: return i < skin.size() ? skin[i] : 3.5f + .42f * (n - 8);
        case Shape::bell: return i < bell.size() ? bell[i] : 6.31f + .88f * (n - 8);
        case Shape::plate: return i < plate.size() ? plate[i] : 4.08f + .66f * (n - 7);
        case Shape::abstract: return std::pow(n, 1.14f) * (1 + .21f * variation(static_cast<unsigned>(i)));
    }
    return n;
}

struct Body
{
    float material = .5f, geometry = .5f, inharmonicity = .1f, decay = 1.5f;
    float brightness = .5f, disorder = .1f, x = .5f, y = .25f, hardness = .5f, position = .3f;
    Shape shape = Shape::string;
};

struct Archetype
{
    float decayScale, decaySlope, outputSlope, density, inputSlope, level, width, transfer;
};

// Array order matches bilinear XY weights: soft/ordered, rigid/ordered,
// soft/irregular, rigid/irregular.
inline constexpr std::array archetypes {
    Archetype { .68f, 1.76f, 1.17f,  6.5f, .70f, 1.22f, .18f, .42f },
    Archetype { 1.7f,  .43f,  .32f, 21.0f, .38f,  .60f, .74f, .24f },
    Archetype { .30f,  .58f,  .33f, 10.0f, .35f, 1.26f, .50f, 8.50f },
    Archetype { 1.9f,  .21f,  .19f, 29.0f, .23f,  .48f, .98f, 1.55f }
};

struct CornerMode
{
    float logRatio, logDecay, input, pickup, pan;
};

inline CornerMode cornerMode(int corner, int index)
{
    constexpr std::array hollow { 1.f, 1.38f, 1.79f, 2.23f, 2.59f, 3.42f, 3.60f,
                                  4.74f, 5.19f, 5.72f, 6.88f, 7.31f };
    constexpr std::array alloy { 1.f, 1.49f, 1.93f, 2.79f, 3.16f, 3.86f, 4.08f,
                                 5.56f, 5.89f, 6.22f, 7.77f, 7.95f };
    const auto i = static_cast<std::size_t>(index);
    const auto n = static_cast<float>(index + 1);
    const auto irregularity = variation(static_cast<unsigned>(index + 17));
    const auto& c = archetypes[static_cast<std::size_t>(corner)];
    if (index == 0)
        return { 0, std::log2(c.decayScale), 1, c.level, 0 };

    float ratio = n, formant = 1;
    if (corner == 0)
        formant = index % 2 == 0 ? 1.18f : .73f;
    else if (corner == 1)
    {
        ratio *= 1 + .0024f * static_cast<float>(index);
        formant = i == 2 || i == 4 || i == 7 ? 1.34f : .88f;
    }
    else if (corner == 2)
    {
        ratio = i < hollow.size() ? hollow[i] : 7.31f + (n - 12) * (.72f + .17f * irregularity);
        formant = i == 1 || i == 3 || i == 6 ? 1.55f : .54f + .24f * irregularity;
    }
    else
    {
        ratio = i < alloy.size() ? alloy[i] : 7.95f + (n - 12) * (.91f + .13f * irregularity);
        formant = i == 2 || i == 5 || i == 8 || i == 10 ? 1.48f : .77f + .23f * irregularity;
    }
    const auto span = static_cast<float>(index) / c.density;
    const auto spanSquared = span * span;
    const auto density = 1 / (1 + spanSquared * spanSquared);
    const auto tilt = std::pow(n, -c.outputSlope);
    const auto ring = std::log2(c.decayScale) - c.decaySlope * std::log2(ratio)
        + (corner == 2 ? .55f : .17f) * irregularity;
    const auto spread = (i & 1 ? 1.f : -1.f) * c.width * (.70f + .30f * std::abs(irregularity));
    const auto injection = std::pow(n, -c.inputSlope) * (.80f + .20f * formant);
    return { std::log2(ratio), ring, injection, c.level * tilt * density * formant, spread };
}

inline const auto cornerModes = []
{
    std::array<std::array<CornerMode, modeLimit>, 4> result {};
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < modeLimit; ++i)
            result[c][i] = cornerMode(c, i);
    return result;
}();

struct MatterBlend
{
    float x, y;

    float mix(float a, float b, float c, float d) const noexcept
    {
        const auto ordered = a + x * (b - a);
        const auto irregular = c + x * (d - c);
        return ordered + y * (irregular - ordered);
    }

    CornerMode mode(int index) const noexcept
    {
        const auto& a = cornerModes[0][index];
        const auto& b = cornerModes[1][index];
        const auto& c = cornerModes[2][index];
        const auto& d = cornerModes[3][index];
        return { mix(a.logRatio, b.logRatio, c.logRatio, d.logRatio),
                 mix(a.logDecay, b.logDecay, c.logDecay, d.logDecay),
                 mix(a.input, b.input, c.input, d.input),
                 mix(a.pickup, b.pickup, c.pickup, d.pickup),
                 mix(a.pan, b.pan, c.pan, d.pan) };
    }

    float transfer(float coupling, float rate) const noexcept
    {
        return mix(archetypes[0].transfer, archetypes[1].transfer,
                   archetypes[2].transfer, archetypes[3].transfer)
            * (3.30f * coupling) / rate;
    }
};

struct Target
{
    Complex pole {};
    float input = 0, pickup = 0, pan = 0, visibilityLoss = 0;
};

struct ModeProfile
{
    float ratio, input, pickup, pan, visibilityLoss, naturalRadius, latentRadius;
};

inline ModeProfile designProfile(const Body& body, int index, float rate) noexcept
{
    const auto n = static_cast<float>(index + 1);
    const auto mode = MatterBlend { body.x, body.y }.mode(index);
    const auto random = variation(static_cast<unsigned>(index));
    const auto logN = std::log2(n);
    const auto profile = std::clamp(std::log2(modeRatio(body.shape, index) / n), -1.05f, 1.25f);
    const auto form = profile * (.15f + .48f * body.geometry)
                    + logN * .24f * (body.geometry - .5f);
    const auto detune = .38f * body.inharmonicity * (n - 1) / (n + 7) + .36f * random * body.disorder;
    const auto ratio = index == 0 ? 1.0f : std::exp2(std::max(.20f, mode.logRatio + form + detune));

    const auto damping = 2.04f * (body.material - .5f)
                         + (body.material - .5f) * .60f * logN
                         + .48f * body.disorder * random;
    const auto naturalDecay = std::max(.014f, body.decay * std::exp2(mode.logDecay + damping));
    // Keep quiet vibration in the body so a pad movement can reveal it after an impact.
    // The pickup applies the rest of the audible T60 loss and can open again during a morph.
    const auto latentDecay = index > 0
        ? std::max(naturalDecay, std::clamp(body.decay * .62f, .85f, 4.0f)) : naturalDecay;
    const auto visibilityLoss = ln1000 * (1 / naturalDecay - 1 / latentDecay);
    const auto nodal = std::abs(std::sin(pi * body.position * n));
    const auto contact = .27f + .73f * nodal;
    const auto input = contact * (.14f + .86f * mode.input)
                       * std::exp2(.52f * (body.hardness - .5f) * logN);
    const auto tilt = std::exp2((.94f * (body.brightness - .5f) + .30f * (body.hardness - .5f)) * logN);
    const auto radius = [rate](float time) { return std::min(.999999f, std::exp(-ln1000 / (rate * time))); };
    const auto natural = radius(naturalDecay);
    return { ratio, input, mode.pickup * tilt, mode.pan, visibilityLoss,
             natural, latentDecay == naturalDecay ? natural : radius(latentDecay) };
}

inline Target tuneProfile(const ModeProfile& profile, float pitchOverRate, bool impact) noexcept
{
    const auto frequency = pitchOverRate * profile.ratio;
    const auto available = std::clamp((.453f - frequency) * 18.0f, 0.0f, 1.0f);
    const auto phase = 2 * pi * std::min(frequency, .46f);
    const auto radius = impact ? profile.latentRadius : profile.naturalRadius;
    return { {radius * std::cos(phase), radius * std::sin(phase)}, profile.input * available,
             profile.pickup * available, profile.pan, impact ? profile.visibilityLoss : 0.0f };
}
class ModalBank
{
public:
    struct Mode
    {
        Complex state {}, pole {}, poleStep {};
        float input = 0, pickup = 0, pan = 0, inputStep = 0, pickupStep = 0, panStep = 0;
    };
    std::array<Mode, modeLimit> modes {};

    void clear() noexcept { modes.fill({}); }

    void tune(int index, const Target& target, int samples) noexcept
    {
        auto& mode = modes[static_cast<std::size_t>(index)];
        if (samples == 0)
        {
            mode.pole = target.pole;
            mode.input = target.input;
            mode.pickup = target.pickup;
            mode.poleStep = {};
            mode.pan = target.pan;
            mode.inputStep = mode.pickupStep = mode.panStep = 0;
            return;
        }
        const auto inverse = 1.0f / static_cast<float>(samples);
        mode.poleStep = { (target.pole.x - mode.pole.x) * inverse, (target.pole.y - mode.pole.y) * inverse };
        mode.inputStep = (target.input - mode.input) * inverse;
        mode.pickupStep = (target.pickup - mode.pickup) * inverse;
        mode.panStep = (target.pan - mode.pan) * inverse;
    }

    Complex process(float excitation, float coupling) noexcept
    {
        // A convex blend with a permutation cannot increase the bank's energy.
        // Interpolating Cartesian poles keeps each intermediate rotation contractive.
        auto previous = modes.back().state;
        float sum = 0, spread = 0;
        for (std::size_t index = 0; index < modes.size(); ++index)
        {
            auto& mode = modes[index];
            const auto old = mode.state;
            const auto x = old.x + coupling * (previous.x - old.x);
            const auto y = old.y + coupling * (previous.y - old.y);
            mode.state = { mode.pole.x * x - mode.pole.y * y + excitation * mode.input,
                           mode.pole.y * x + mode.pole.x * y };
            mode.pole.x += mode.poleStep.x;
            mode.pole.y += mode.poleStep.y;
            mode.input += mode.inputStep;
            mode.pickup += mode.pickupStep;
            mode.pan += mode.panStep;
            previous = old;
            const auto sample = mode.state.x * mode.pickup;
            sum += sample;
            spread += sample * mode.pan;
        }
        return { sum, spread };
    }

};
}
