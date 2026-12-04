#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace swarm
{
enum Parameter
{
    coupling, spread, coherence, width, attack, decay, sustain, release, gain,
    wheelDepth, pressureDepth, velocityDepth, compensation, waveform, parameterCount
};
using Values = std::array<float, parameterCount>;
inline constexpr Values defaults { .96f, 24.f, .22f, .85f, .035f, .42f, .73f, .29f,
                                   -12.f, .55f, .50f, 0.f, .85f, 1.f };
inline constexpr int population = 16, polyphony = 8;
inline constexpr float criticalRatio = 1.08f, maxCoupling = 2.5f;
inline constexpr std::array<float, population> quantiles {
    -1.f, -.756f, -.594f, -.464f, -.352f, -.247f, -.147f, -.049f,
    .049f, .147f, .247f, .352f, .464f, .594f, .756f, 1.f
};

struct Point { float x = 0, y = 0; };
struct Frame
{
    std::array<Point, population> points {};
    Point mean {};
    float order = 0;
    int note = -1;
};

class Scope
{
public:
    void publish(const Frame&) noexcept;
    bool read(Frame&) const noexcept;

private:
    static_assert(std::atomic<float>::is_always_lock_free && std::atomic<unsigned>::is_always_lock_free);
    std::atomic<unsigned> sequence { 0 };
    std::array<std::atomic<float>, 2 * population + 4> data {};
};

class Engine
{
public:
    explicit Engine(int stride = 32);
    void prepare(double sampleRate, const Values&) noexcept;
    void reset() noexcept;
    void setTargets(const Values&) noexcept;
    void noteOn(int channel, int note, float velocity) noexcept;
    void noteOff(int channel, int note) noexcept;
    void control(int channel, int controller, int value) noexcept;
    void pressure(int channel, int value) noexcept;
    Point next() noexcept;
    void publish() noexcept;
    const Scope& scope() const noexcept { return telemetry; }

private:
    struct Envelope
    {
        enum Stage { idle, rise, fall, hold, fade } stage = idle;
        float level = 0, remaining = 0, step = 0;
        void stop(float samples) noexcept;
        float next(const Values&, float rate) noexcept;
    };

    struct Voice
    {
        std::array<float, population> phase {}, increment {};
        Envelope envelope;
        std::uint64_t age = 0;
        int channel = 0, note = -1, tick = 0, parity = 0;
        int band = 0;
        bool held = false;
        float hz = 0, carrier = 0, velocity = 0, bandMix = 0;
        float correction = 1, targetCorrection = 1;
        Point last {}, stolen {};
    };

    static constexpr unsigned tableSize = 2048;
    static constexpr int bands = 8;
    using Table = std::array<float, tableSize + 1>;
    static float wrap(float cycles) noexcept;
    static float lookup(const Table&, float cycles) noexcept;
    Point phasor(float cycles) const noexcept;
    Point update(Voice&) noexcept;
    void updatePopulation(Voice&, float setting) noexcept;
    void letGo(Voice&) noexcept;
    static float protect(float value) noexcept;

    Table sine {};
    std::array<Table, bands> harmonic {}, saw {};
    std::array<Voice, polyphony> voices {};
    std::array<float, 16> wheels {}, pressures {}, expression {};
    std::array<bool, 16> pedals {};
    Values current = defaults, targets = defaults;
    std::array<float, 3> waveMix {};
    int maxStride;
    float rate = 48000.f, inverseRate = 1.f / 48000.f;
    float smoothing = 0, fastSmoothing = 0, gainSmoothing = 0, tailDecay = 0;
    float targetGain = .251f, level = .251f, spreadFactor = 0;
    std::uint64_t age = 0;
    Scope telemetry;
};
}
