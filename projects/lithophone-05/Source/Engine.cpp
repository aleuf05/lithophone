#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace mobius
{
namespace
{
constexpr double tau = 2 * std::numbers::pi;
float taper(float hz, float nyquist)
{
    // A small guard above the taper leaves space for coefficient and pitch modulation.
    const float t = std::clamp((hz / nyquist - .82f) / .16f, 0.f, 1.f);
    return (1.f - t) * (1.f - t) * (1.f + 2.f * t);
}
}

Spectrum spectrum(float centroid, float order, float beta, float carrier, float spacing, float rate, int limit) noexcept
{
    Spectrum result;
    const double rho = static_cast<double>(centroid) / (centroid + order);
    const auto advance = std::polar(1., 2. * beta);
    auto rotation = std::polar(1., static_cast<double>(beta));
    std::complex<double> phase { 1, 0 };
    double amplitude = 1, energy = 0, maximum = 0;
    for (int k = 0; k < std::min(capacity, limit); ++k)
    {
        const float f = carrier + static_cast<float>(k) * spacing;
        const double weighted = amplitude * taper(f, .5f * rate);
        if (weighted == 0) break;
        maximum = std::max(maximum, weighted);
        if (k > centroid && weighted < maximum * 1.e-5) break;
        result.weights[k] = { static_cast<float>(weighted * phase.real()),
                              static_cast<float>(weighted * phase.imag()) };
        result.count = k + 1;
        energy += weighted * weighted;
        amplitude *= rho * (order + k) / (k + 1.);
        phase *= rotation;
        rotation *= advance;
    }
    // Keep the fundamental fade effective when no higher partial remains.
    const float scale = energy > 0 ? static_cast<float>(taper(carrier, .5f * rate) / std::sqrt(energy)) : 0.f;
    for (int k = 0; k < result.count; ++k) result.weights[k] *= scale;
    return result;
}

Complex horner(const Spectrum& s, Complex step) noexcept
{
    Complex sum {};
    for (int k = s.count - 1; k >= 0; --k) sum = sum * step + s.weights[k];
    return sum;
}

std::complex<double> rationalReference(std::complex<double> z, std::complex<double> p) noexcept
{
    const auto denominator = 1. - std::conj(p) * z;
    return std::norm(denominator) > 1.e-16 ? (1. - std::norm(p)) * z / denominator
                                          : std::complex<double> {};
}

float initialBeat(const Spectrum& s) noexcept
{
    // Pick the first crossing of unit magnitude, so stationary spacing starts near nominal RMS.
    const auto offset = [&](double cycles)
    {
        return std::abs(horner(s, std::polar(1.f, static_cast<float>(tau * cycles)))) - 1.f;
    };
    const auto start = offset(0);
    if (std::abs(start) < .0001f) return 0;
    float best = std::abs(start);
    double closest = 0;
    double low = 0;
    for (int probe = 1; probe <= 64; ++probe)
    {
        const double high = static_cast<double>(probe) / 64.;
        const auto error = offset(high);
        if (std::abs(error) < best) { best = std::abs(error); closest = high; }
        if ((error > 0) != (start > 0))
        {
            double a = low, b = high;
            for (int iteration = 0; iteration < 14; ++iteration)
            {
                const double middle = (a + b) * .5;
                if ((offset(middle) > 0) == (start > 0)) a = middle;
                else b = middle;
            }
            return static_cast<float>((a + b) * .5);
        }
        low = high;
    }
    return static_cast<float>(closest);
}

Engine::Engine(int limit) : partialLimit(std::clamp(limit, 1, capacity))
{
    for (int i = 0; i < tableSize; ++i)
        phasors[i] = std::polar(1.f, static_cast<float>(tau * i / tableSize));
    phasors.back() = phasors.front();
    reset();
}

void Engine::reset() noexcept
{
    voices = {};
    bends.fill(1);
    pedals = {};
    serial = controlCountdown = 0;
}

void Engine::prepare(double sampleRate, const Values& values) noexcept
{
    rate = static_cast<float>(sampleRate);
    invRate = 1.f / rate;
    phaseRate = 1. / sampleRate;
    controlAlpha = -std::expm1(-static_cast<float>(interval) * invRate / .018f);
    alpha = -std::expm1(-invRate / .018f);
    attackStep = invRate / .008f;
    releaseMultiplier = std::exp(-invRate / .030f);
    tailMultiplier = std::exp(-invRate / .002f);
    set(values);
    smooth = target;
    gainLinear = gainTarget;
    reset();
}

void Engine::set(const Values& values) noexcept
{
    if (target[gain] != values[gain]) gainTarget = std::pow(10.f, values[gain] / 20.f);
    target = values;
}

float Engine::spacingFor(float frequency) const noexcept
{
    return target[mode] < .5f ? target[ratio] * frequency : target[absolute];
}

Complex Engine::unit(double phase) const noexcept
{
    const auto at = phase * tableSize;
    const auto i = std::min(tableSize - 1, static_cast<int>(at));
    const auto a = phasors[i];
    return a + static_cast<float>(at - i) * (phasors[i + 1] - a);
}

void Engine::noteOn(int channel, int midi, float velocity) noexcept
{
    auto* voice = &voices.front();
    for (auto& v : voices)
    {
        if (v.note < 0) { voice = &v; break; }
        if (v.releasing != voice->releasing ? v.releasing : v.age < voice->age) voice = &v;
    }
    const auto tail = voice->last;
    *voice = {};
    voice->tail = tail;
    voice->note = midi;
    voice->channel = channel;
    voice->age = ++serial;
    voice->held = true;
    voice->velocity = velocity;
    voice->hz = 440.f * std::exp2(static_cast<float>(midi - 69) / 12.f);
    voice->bend = bends[channel];
    const auto frequency = voice->hz * voice->bend;
    voice->spacing = spacingFor(frequency);
    voice->current = spectrum(smooth[center], smooth[focus], smooth[dispersion], frequency, voice->spacing, rate, partialLimit);
    voice->target = voice->current;
    voice->activeCount = voice->current.count;
    voice->carrierPhase = static_cast<double>(voice->age % 17) / 17.;
    if (voice->spacing <= gateHz) voice->beatPhase = initialBeat(voice->current);
}

void Engine::noteOff(int channel, int midi) noexcept
{
    for (auto& v : voices)
        if (v.channel == channel && v.note == midi && v.held)
        {
            v.held = false;
            v.releasing = !pedals[channel];
        }
}

void Engine::controller(int channel, int number, int value) noexcept
{
    if (number == 64 || number == 120 || number == 123)
    {
        pedals[channel] = number == 64 && value >= 64;
        for (auto& v : voices)
            if (v.note >= 0 && v.channel == channel)
            {
                if (number == 120) v = {};
                else if (number == 123 || (!pedals[channel] && !v.held))
                {
                    v.held = false;
                    v.releasing = true;
                }
            }
    }
}

void Engine::pitchBend(int channel, int value) noexcept
{
    bends[channel] = std::exp2(static_cast<float>(value - 8192) / (8192.f * 6.f));
}

void Engine::update(Voice& v) noexcept
{
    if (v.morphing) v.current = v.target;
    const auto forecast = controlAlpha * (2.f - controlAlpha);
    const auto futureBend = v.bend + forecast * (bends[v.channel] - v.bend);
    const auto frequency = std::max(v.hz * v.bend, v.hz * futureBend);
    const auto spacing = std::max(v.spacing, v.spacing + forecast * (spacingFor(frequency) - v.spacing));
    const std::array shape { smooth[center], smooth[focus], smooth[dispersion], frequency, spacing };
    v.morphing = shape != v.lastShape;
    v.remaining = interval;
    if (!v.morphing) { v.activeCount = v.current.count; return; }
    v.lastShape = shape;
    v.target = spectrum(shape[0], shape[1], shape[2], shape[3], shape[4], rate, partialLimit);
    v.activeCount = std::max(v.current.count, v.target.count);
    for (int k = 0; k < v.activeCount; ++k)
        v.slope.weights[k] = (v.target.weights[k] - v.current.weights[k]) * (1.f / interval);
    v.remaining = interval;
}

float Engine::ceiling(float x) noexcept
{
    const float excess = std::max(0.f, std::abs(x) - .7f);
    return std::copysign(std::min(.7f, std::abs(x)) + .28f * excess / (.28f + excess), x);
}

Stereo Engine::next() noexcept
{
    const bool updateControl = controlCountdown == 0;
    if (updateControl)
    {
        for (const auto parameter : { center, focus, width, dispersion })
            smooth[parameter] += controlAlpha * (target[parameter] - smooth[parameter]);
        const auto angle = smooth[width] * (std::numbers::pi_v<float> / 4.f);
        mid = std::cos(angle);
        side = std::sin(angle);
        controlCountdown = interval;
    }
    --controlCountdown;
    gainLinear += alpha * (gainTarget - gainLinear);
    Stereo mix {};
    for (auto& v : voices)
    {
        if (v.note < 0) continue;
        v.bend += alpha * (bends[v.channel] - v.bend);
        const float frequency = v.hz * v.bend;
        auto spacingStep = alpha * (spacingFor(frequency) - v.spacing);
        // Give a falling partial time to fade before a sharp positive spacing jump reaches Nyquist.
        const auto highest = static_cast<float>(std::max(1, v.activeCount - 1));
        const auto riseBudget = .01f * rate / interval;
        if (spacingStep * highest > riseBudget) spacingStep = riseBudget / highest;
        v.spacing += spacingStep;
        // A note can begin at any sample offset independently of the other voices.
        if (v.remaining == 0) update(v);
        --v.remaining;
        const auto step = unit(v.beatPhase);
        float re = 0, im = 0;
        const auto evaluate = [&]<bool moving>()
        {
            for (int k = v.activeCount - 1; k >= 0; --k)
            {
                const auto w = v.current.weights[k];
                const auto previousRe = re;
                re = previousRe * step.real() - im * step.imag() + w.real();
                im = im * step.real() + previousRe * step.imag() + w.imag();
                if constexpr (moving) v.current.weights[k] += v.slope.weights[k];
            }
        };
        if (v.morphing) evaluate.template operator()<true>();
        else evaluate.template operator()<false>();
        const auto sample = Complex(re, im) * unit(v.carrierPhase);
        v.carrierPhase += frequency * phaseRate;
        v.carrierPhase -= std::floor(v.carrierPhase);
        v.beatPhase += v.spacing * phaseRate;
        v.beatPhase -= std::floor(v.beatPhase);
        v.level = v.releasing ? v.level * releaseMultiplier : std::min(1.f, v.level + attackStep);
        const auto scale = v.velocity * v.level * nominalRms * 1.41421356f;
        const auto m = sample.real() * mid * scale;
        const auto s = sample.imag() * side * scale;
        v.last = { m + s + v.tail.l, m - s + v.tail.r };
        v.tail.l *= tailMultiplier;
        v.tail.r *= tailMultiplier;
        mix.l += v.last.l;
        mix.r += v.last.r;
        if (v.releasing && v.level < .001f) v = {};
    }
    return { ceiling(mix.l * gainLinear), ceiling(mix.r * gainLinear) };
}
}
