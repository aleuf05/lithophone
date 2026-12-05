#pragma once
#include <array>
#include <complex>

namespace mobius
{
constexpr int capacity = 256, defaultPartials = 128, polyphony = 8, interval = 32;
constexpr float nominalRms = .063095734f, gateHz = 20.f;
enum Param { center, focus, ratio, absolute, mode, width, dispersion, gain, parameterCount };
using Values = std::array<float, parameterCount>;
inline constexpr Values defaults { 3.5f, 2.f, 1.f, 80.f, 0.f, .55f, 0.f, 0.f };
using Complex = std::complex<float>;
struct Stereo { float l = 0, r = 0; };

struct Spectrum
{
    std::array<Complex, capacity> weights {};
    int count = 1;
};

Spectrum spectrum(float centroid, float order, float beta, float carrier, float spacing, float rate, int limit = defaultPartials) noexcept;
Complex horner(const Spectrum&, Complex step) noexcept;
std::complex<double> rationalReference(std::complex<double> z, std::complex<double> p) noexcept;
float initialBeat(const Spectrum&) noexcept;

class Engine
{
public:
    explicit Engine(int limit = defaultPartials);
    void prepare(double rate, const Values&) noexcept;
    void reset() noexcept;
    void set(const Values&) noexcept;
    void noteOn(int channel, int midi, float velocity) noexcept;
    void noteOff(int channel, int midi) noexcept;
    void controller(int channel, int number, int value) noexcept;
    void pitchBend(int channel, int value) noexcept;
    Stereo next() noexcept;

private:
    static constexpr int tableSize = 4096;
    struct Voice
    {
        Spectrum current, target, slope;
        int activeCount = 1, note = -1, channel = 0, age = 0, remaining = 0;
        bool held = false, releasing = false, morphing = false;
        float hz = 0, spacing = 0, bend = 1, level = 0, velocity = 0;
        std::array<float, 5> lastShape {};
        double carrierPhase = 0, beatPhase = 0;
        Stereo last, tail;
    };
    void update(Voice&) noexcept;
    Complex unit(double phase) const noexcept;
    static float ceiling(float) noexcept;
    float spacingFor(float frequency) const noexcept;

    std::array<Complex, tableSize + 1> phasors {};
    std::array<Voice, polyphony> voices {};
    std::array<float, 16> bends {};
    std::array<bool, 16> pedals {};
    Values target = defaults, smooth = defaults;
    double phaseRate = 1. / 48000.;
    float rate = 48000, invRate = 1.f / 48000.f, alpha = 0, controlAlpha = 0, gainTarget = 1, gainLinear = 1;
    float attackStep = 0, releaseMultiplier = 0, tailMultiplier = 0;
    float mid = 1, side = 0;
    int partialLimit;
    int serial = 0, controlCountdown = 0;
};
}
