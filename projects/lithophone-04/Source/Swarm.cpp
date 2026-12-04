#include "Swarm.h"

namespace swarm
{
namespace
{
constexpr float tau = 2.f * std::numbers::pi_v<float>;
constexpr float pan(int index) noexcept
{
    const auto distance = .4f + .6f * static_cast<float>(index / 2) / 7.f;
    return index % 2 == 0 ? -distance : distance;
}
}

void Scope::publish(const Frame& frame) noexcept
{
    sequence.fetch_add(1);
    for (int i = 0; i < population; ++i)
    {
        data[2 * i].store(frame.points[i].x);
        data[2 * i + 1].store(frame.points[i].y);
    }
    data[2 * population].store(frame.mean.x);
    data[2 * population + 1].store(frame.mean.y);
    data[2 * population + 2].store(frame.order);
    data[2 * population + 3].store(static_cast<float>(frame.note));
    sequence.fetch_add(1);
}

bool Scope::read(Frame& frame) const noexcept
{
    const auto before = sequence.load();
    if (before % 2u != 0u) return false;
    Frame copy;
    for (int i = 0; i < population; ++i)
        copy.points[i] = { data[2 * i].load(), data[2 * i + 1].load() };
    copy.mean = { data[2 * population].load(), data[2 * population + 1].load() };
    copy.order = data[2 * population + 2].load();
    copy.note = static_cast<int>(data[2 * population + 3].load());
    if (before != sequence.load()) return false;
    frame = copy;
    return true;
}

Engine::Engine(int stride) : maxStride(std::clamp(stride, 1, 32))
{
    constexpr std::array harmonicWeights { .65f, .19f, .10f, .06f };
    for (unsigned i = 0; i < tableSize; ++i)
    {
        const auto radians = tau * static_cast<float>(i) / static_cast<float>(tableSize);
        sine[i] = std::sin(radians);
        float harmonicSum = 0, sawSum = 0;
        int partial = 1;
        for (int band = 0; band < bands; ++band)
        {
            for (; partial <= (1 << band); ++partial)
            {
                const auto component = std::sin(radians * static_cast<float>(partial));
                if (partial <= static_cast<int>(harmonicWeights.size()))
                    harmonicSum += harmonicWeights[static_cast<std::size_t>(partial - 1)] * component;
                sawSum += (partial % 2 != 0 ? 1.f : -1.f) * component / static_cast<float>(partial);
            }
            harmonic[band][i] = harmonicSum;
            saw[band][i] = .63f * sawSum;
        }
    }
    sine.back() = sine.front();
    for (int band = 0; band < bands; ++band)
    {
        harmonic[band].back() = harmonic[band].front();
        saw[band].back() = saw[band].front();
    }
    publish();
}

float Engine::wrap(float cycles) noexcept
{
    if (cycles >= 1.f) return cycles - 1.f;
    if (cycles < 0.f) return cycles + 1.f;
    return cycles;
}

float Engine::lookup(const Table& table, float cycles) noexcept
{
    const auto position = cycles * static_cast<float>(tableSize);
    const auto index = std::min(static_cast<unsigned>(position), tableSize - 1);
    const auto fraction = position - static_cast<float>(index);
    return table[index] + fraction * (table[index + 1] - table[index]);
}

Point Engine::phasor(float cycles) const noexcept
{
    return { lookup(sine, wrap(cycles + .25f)), lookup(sine, cycles) };
}

void Engine::prepare(double sampleRate, const Values& values) noexcept
{
    rate = static_cast<float>(sampleRate);
    inverseRate = 1.f / rate;
    smoothing = -std::expm1(-inverseRate / .018f);
    fastSmoothing = -std::expm1(-inverseRate / .010f);
    gainSmoothing = -std::expm1(-inverseRate / .045f);
    tailDecay = std::exp(-inverseRate / .0025f);
    targetGain = std::pow(10.f, values[gain] / 20.f);
    targets = current = values;
    waveMix = {};
    waveMix[static_cast<std::size_t>(values[waveform])] = 1.f;
    level = targetGain;
    reset();
}

void Engine::reset() noexcept
{
    voices = {};
    wheels = {};
    pressures = {};
    expression = {};
    pedals = {};
    age = 0;
    publish();
}

void Engine::setTargets(const Values& values) noexcept
{
    if (values[gain] != targets[gain]) targetGain = std::pow(10.f, values[gain] / 20.f);
    targets = values;
}

void Engine::Envelope::stop(float samples) noexcept
{
    stage = fade;
    remaining = std::max(1.f, std::round(samples));
    step = level / remaining;
}

float Engine::Envelope::next(const Values& v, float rate) noexcept
{
    switch (stage)
    {
        case idle: break;
        case rise:
            level += 1.f / std::max(1.f, v[attack] * rate);
            if (level >= 1.f) { level = 1.f; stage = fall; remaining = 1.f; }
            break;
        case fall:
            remaining = std::max(0.f, remaining - 1.f / std::max(1.f, v[decay] * rate));
            level = v[sustain] + (1.f - v[sustain]) * remaining;
            if (remaining <= 0.f) stage = hold;
            break;
        case hold:
            level = v[sustain];
            break;
        case fade:
            level = std::max(0.f, level - step);
            if (--remaining <= 0.f) { level = 0.f; stage = idle; }
            break;
    }
    return level;
}

void Engine::noteOn(int channel, int note, float velocity) noexcept
{
    const auto hz = 440.f * std::exp2(static_cast<float>(note - 69) / 12.f);
    if (hz >= .45f * rate) return;
    auto* voice = &voices.front();
    for (auto& candidate : voices)
    {
        if (candidate.note < 0) { voice = &candidate; break; }
        const bool fading = candidate.envelope.stage == Envelope::fade;
        const bool selectedFading = voice->envelope.stage == Envelope::fade;
        if (fading != selectedFading ? fading : candidate.age < voice->age) voice = &candidate;
    }
    const auto tail = voice->last;
    *voice = Voice {};
    voice->stolen = tail;
    voice->age = ++age;
    voice->channel = channel;
    voice->note = note;
    voice->held = true;
    voice->hz = hz;
    voice->velocity = velocity * std::clamp((.45f - hz * inverseRate) / .07f, 0.f, 1.f);
    // Allow for maximum possible detuning and attraction, even while automation is moving.
    constexpr auto maxNaturalOffset = .035265f;
    const auto upperHz = hz * (1.f + maxNaturalOffset * (1.f + maxCoupling * criticalRatio));
    const auto partialBudget = .45f * rate / upperHz;
    while (voice->band + 1 < bands && partialBudget >= static_cast<float>(2 << voice->band))
        ++voice->band;
    if (voice->band != 0)
        voice->bandMix = std::clamp(partialBudget / static_cast<float>(1 << voice->band) - 1.f, 0.f, 1.f);
    voice->envelope.stage = Envelope::rise;

    // Permute a uniform circle relative to the frequency ranks. Rotate the pattern between notes.
    const auto rotation = static_cast<float>(age % 31) / 31.f;
    for (int i = 0; i < population; ++i)
    {
        const auto offset = (static_cast<float>((i * 7) % population) + .5f) / population - .5f;
        voice->phase[i] = wrap(rotation + (1.f - targets[coherence]) * offset);
    }
}

void Engine::letGo(Voice& v) noexcept
{
    if (v.envelope.stage != Envelope::fade)
        v.envelope.stop(rate * targets[release]);
}

void Engine::noteOff(int channel, int note) noexcept
{
    for (auto& v : voices)
        if (v.note == note && v.channel == channel && v.held)
        {
            v.held = false;
            if (!pedals[static_cast<std::size_t>(channel)]) letGo(v);
        }
}

void Engine::control(int channel, int controller, int value) noexcept
{
    const auto index = static_cast<std::size_t>(channel);
    if (controller == 1)
        wheels[index] = static_cast<float>(value) / 127.f;
    else if (controller == 64)
    {
        pedals[index] = value >= 64;
        if (!pedals[index])
            for (auto& v : voices)
                if (v.note >= 0 && v.channel == channel && !v.held) letGo(v);
    }
    else if (controller == 120 || controller == 123)
    {
        pedals[index] = false;
        for (auto& v : voices)
            if (v.note >= 0 && v.channel == channel)
            {
                v.held = false;
                if (controller == 120) v = Voice {};
                else letGo(v);
            }
    }
}

void Engine::pressure(int channel, int value) noexcept
{
    pressures[static_cast<std::size_t>(channel)] = static_cast<float>(value) / 127.f;
}

void Engine::updatePopulation(Voice& v, float setting) noexcept
{
    const auto detuningHz = v.hz * spreadFactor;
    // At zero spread the residual 0.5 Hz characteristic rate still permits phase attraction.
    const auto kHz = std::max(.5f, criticalRatio * detuningHz) * setting;
    const auto maximumStep = (detuningHz + kHz) * inverseRate;
    // Shorten the stride for the highest pitch/spread combinations.
    int stride = maxStride;
    while (stride > 1 && maximumStep * static_cast<float>(stride) > .015f) stride /= 2;
    v.tick = stride;
    const auto gradient = [&](const auto& phases, auto& result)
    {
        std::array<Point, population> points;
        Point mean {};
        for (int i = 0; i < population; ++i)
        {
            const auto p = phasor(phases[i]);
            points[i] = p;
            mean.x += p.x / population;
            mean.y += p.y / population;
        }
        for (int i = 0; i < population; ++i)
        {
            const auto p = points[i];
            const auto attraction = mean.y * p.x - mean.x * p.y;
            result[i] = (detuningHz * quantiles[i] + kHz * attraction) * inverseRate;
        }
        return mean.x * mean.x + mean.y * mean.y;
    };

    const auto orderSquared = gradient(v.phase, v.increment);
    std::array<float, population> midpoint;
    for (int i = 0; i < population; ++i)
        midpoint[i] = wrap(v.phase[i] + .5f * static_cast<float>(stride) * v.increment[i]);
    gradient(midpoint, v.increment);
    const auto corrected = std::sqrt(population / (1.f + (population - 1.f) * orderSquared));
    v.targetCorrection = 1.f + current[compensation] * (corrected - 1.f);
}

Point Engine::update(Voice& v) noexcept
{
    if (v.note < 0) return {};
    const auto envelope = v.envelope.next(current, rate);
    if (v.tick == 0)
    {
        const auto setting = std::clamp(current[coupling] + expression[static_cast<std::size_t>(v.channel)]
                                      + v.velocity * current[velocityDepth], 0.f, maxCoupling);
        updatePopulation(v, setting);
    }
    --v.tick;
    float mid = 0, side = 0;
    const auto band = v.band;
    const auto previous = std::max(0, band - 1);
    const auto rich = [&](const auto& tables, float cycles)
    {
        const auto lower = lookup(tables[previous], cycles);
        if (v.bandMix == 0.f) return lower;
        return lower + v.bandMix * (lookup(tables[band], cycles) - lower);
    };
    // Select active tables outside the population loop. Smooth waveform edits can mix modes briefly.
    const auto sum = [&](auto sample)
    {
        for (int i = 0; i < population; ++i)
        {
            const auto signal = sample(wrap(v.phase[i] + v.carrier));
            mid += signal;
            side += pan(i) * signal;
            v.phase[i] = wrap(v.phase[i] + v.increment[i]);
        }
    };
    if (waveMix[0] > .999f)
        sum([&](float cycles) { return lookup(sine, cycles); });
    else if (waveMix[1] > .999f)
        sum([&](float cycles) { return band > 2 ? lookup(harmonic[2], cycles) : rich(harmonic, cycles); });
    else if (waveMix[2] > .999f)
        sum([&](float cycles) { return rich(saw, cycles); });
    else
        sum([&](float cycles)
        {
            return waveMix[0] * lookup(sine, cycles)
                 + waveMix[1] * (band > 2 ? lookup(harmonic[2], cycles) : rich(harmonic, cycles))
                 + waveMix[2] * rich(saw, cycles);
        });

    v.carrier = wrap(v.carrier + v.hz * inverseRate);
    v.correction += gainSmoothing * (v.targetCorrection - v.correction);
    const auto amplitude = .35f / population * envelope * v.velocity * v.correction;
    side *= current[width];
    v.last = { (mid - side) * amplitude + v.stolen.x, (mid + side) * amplitude + v.stolen.y };
    v.stolen.x *= tailDecay;
    v.stolen.y *= tailDecay;
    if (v.envelope.stage == Envelope::idle) v.note = -1;
    return v.last;
}

float Engine::protect(float value) noexcept
{
    const auto excess = std::max(0.f, std::abs(value) - .64f);
    const auto bounded = std::min(std::abs(value), .64f) + .34f * excess / (.34f + excess);
    return std::copysign(bounded, value);
}

Point Engine::next() noexcept
{
    for (const auto param : { spread, width, attack, decay, sustain, wheelDepth,
                              pressureDepth, velocityDepth, compensation })
        current[param] += smoothing * (targets[param] - current[param]);
    current[coupling] += fastSmoothing * (targets[coupling] - current[coupling]);
    const auto spreadExponent = current[spread] * (std::numbers::ln2_v<float> / 1200.f);
    spreadFactor = spreadExponent * (1.f + spreadExponent * (.5f + spreadExponent / 6.f));
    const auto mode = static_cast<std::size_t>(targets[waveform]);
    for (std::size_t i = 0; i < waveMix.size(); ++i)
        waveMix[i] += fastSmoothing * ((i == mode ? 1.f : 0.f) - waveMix[i]);
    level += smoothing * (targetGain - level);
    unsigned channelsUpdated = 0;
    Point mix {};
    for (auto& v : voices)
    {
        if (v.note < 0) continue;
        const auto index = static_cast<std::size_t>(v.channel);
        const auto bit = 1u << index;
        if ((channelsUpdated & bit) == 0)
        {
            channelsUpdated |= bit;
            expression[index] += fastSmoothing *
                (wheels[index] * current[wheelDepth] + pressures[index] * current[pressureDepth] - expression[index]);
        }
        const auto sample = update(v);
        mix.x += sample.x;
        mix.y += sample.y;
    }
    return { protect(mix.x * level), protect(mix.y * level) };
}

void Engine::publish() noexcept
{
    Frame frame;
    const Voice* latest = nullptr;
    for (const auto& v : voices)
        if (v.note >= 0 && (latest == nullptr || v.age > latest->age)) latest = &v;
    if (latest != nullptr)
    {
        frame.note = latest->note;
        for (int i = 0; i < population; ++i)
        {
            const auto p = phasor(latest->phase[i]);
            frame.points[i] = p;
            frame.mean.x += p.x / population;
            frame.mean.y += p.y / population;
        }
        frame.order = std::clamp(std::hypot(frame.mean.x, frame.mean.y), 0.f, 1.f);
    }
    telemetry.publish(frame);
}
}
