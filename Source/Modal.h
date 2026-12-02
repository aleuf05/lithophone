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

struct Target
{
    Complex pole {};
    float frequency = 0, input = 0, pickup = 0;
};

inline Target designMode(const Body& body, float fundamental, int index, float rate) noexcept
{
    const auto n = static_cast<float>(index + 1);
    const auto rigid = .42f * body.material + .58f * body.x;
    const auto irregular = .48f * body.disorder + .52f * body.y;
    const auto stretch = std::pow(n, (body.geometry - .5f) * .57f);
    const auto jitter = std::exp2(variation(static_cast<unsigned>(index)) * irregular
                                * (body.shape == Shape::abstract ? .84f : .47f));
    const auto harmonic = modeRatio(body.shape, index);
    const auto ratio = index == 0 ? 1.0f : harmonic * stretch * jitter
        * (1 + body.inharmonicity * .78f * static_cast<float>(index) / (5 + n));
    const auto frequency = fundamental * ratio;
    const auto available = std::clamp((.446f - frequency / rate) * 19.0f, 0.0f, 1.0f);

    const auto dampingExponent = 1.68f - 1.39f * rigid;
    const auto duration = body.decay * (.43f + 1.06f * rigid) * std::pow(ratio, -dampingExponent)
                        * (1 + .32f * irregular * variation(static_cast<unsigned>(index + 32)));
    const auto spectral = std::pow(n, -1.87f + .59f * body.brightness + .63f * body.hardness + .36f * rigid);
    const auto node = std::sin(pi * body.position * n);
    const auto contact = index == 0 ? (.28f + .72f * std::abs(node)) : node;
    return { coefficient(frequency, duration, rate), frequency,
             contact * spectral * available, available * (index == 0 ? 1.0f : .75f) };
}

class ModalBank
{
public:
    struct Mode
    {
        Complex state {}, pole {}, poleStep {};
        float frequency = 0, input = 0, pickup = 0, inputStep = 0, pickupStep = 0;
    };
    std::array<Mode, modeLimit> modes {};

    void clear() noexcept { modes.fill({}); }

    void tune(int index, const Target& target, int samples) noexcept
    {
        auto& mode = modes[static_cast<std::size_t>(index)];
        mode.frequency = target.frequency;
        if (samples == 0)
        {
            mode.pole = target.pole;
            mode.input = target.input;
            mode.pickup = target.pickup;
            mode.poleStep = {};
            mode.inputStep = mode.pickupStep = 0;
            return;
        }
        const auto inverse = 1.0f / static_cast<float>(samples);
        mode.poleStep = { (target.pole.x - mode.pole.x) * inverse, (target.pole.y - mode.pole.y) * inverse };
        mode.inputStep = (target.input - mode.input) * inverse;
        mode.pickupStep = (target.pickup - mode.pickup) * inverse;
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
            previous = old;
            const auto sample = mode.state.x * mode.pickup;
            sum += sample;
            // Alternating offsets leave the lowest mode near the centre.
            spread += sample * pan[index];
        }
        return { sum, spread };
    }

private:
    static constexpr auto pan = [] {
        std::array<float, modeLimit> result {};
        for (int i = 1; i < modeLimit; ++i)
            result[static_cast<std::size_t>(i)] = (i & 1 ? 1.0f : -1.0f) * (.26f + .13f * static_cast<float>(i % 6));
        return result;
    }();
};
}

