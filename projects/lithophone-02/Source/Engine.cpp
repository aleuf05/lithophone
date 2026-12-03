#include "Engine.h"

namespace matter
{
void Telemetry::publish(const ModalBank* bank, int note, float rate) noexcept
{
    sequence.fetch_add(1, std::memory_order_acq_rel);
    selected.store(note, std::memory_order_relaxed);
    for (int i = 0; i < modeLimit; ++i)
    {
        const auto f = bank != nullptr ? std::atan2(bank->modes[i].pole.y, bank->modes[i].pole.x) * rate / (2 * pi) : 0;
        const auto a = bank != nullptr ? bank->modes[i].state : Complex {};
        const auto pickup = bank != nullptr ? bank->modes[i].pickup : 0;
        frequency[i].store(f, std::memory_order_relaxed);
        energy[i].store((a.x * a.x + a.y * a.y) * pickup * pickup, std::memory_order_relaxed);
    }
    sequence.fetch_add(1, std::memory_order_release);
}

bool Telemetry::read(ModalFrame& frame) const noexcept
{
    const auto before = sequence.load(std::memory_order_acquire);
    if ((before & 1u) != 0) return false;
    ModalFrame next;
    next.note = selected.load(std::memory_order_relaxed);
    for (int i = 0; i < modeLimit; ++i)
    {
        next.frequency[i] = frequency[i].load(std::memory_order_relaxed);
        next.energy[i] = energy[i].load(std::memory_order_relaxed);
    }
    std::atomic_thread_fence(std::memory_order_acquire);
    if (before != sequence.load(std::memory_order_relaxed)) return false;
    frame = next;
    return true;
}

void Engine::prepare(double sampleRate, const Values& initial) noexcept
{
    rate = static_cast<float>(sampleRate);
    inverseRate = 1 / rate;
    smoothing = 1 - std::exp(-controlPeriod * inverseRate / .04f);
    tailDecay = std::exp(-inverseRate / .0015f);
    fall = 1 - std::exp(-inverseRate / .014f);
    controls = initial;
    evaluateBody();
    stereoWidth.reset(sampleRate, .03);
    stereoWidth.setCurrentAndTargetValue(initial[dispersion]);
    reset();
}

void Engine::reset() noexcept
{
    voices.fill({});
    channels.fill({});
    counter = 0;
    tuningGeneration = 1;
    controlTick = visualTick = 0;
    telemetry.publish(nullptr, -1, rate);
}

void Engine::evaluateBody() noexcept
{
    const Body body {
        controls[material], controls[geometry], controls[inharmonicity], controls[decay],
        controls[brightness], controls[disorder], controls[matterX], controls[matterY],
        controls[hardness], controls[position], static_cast<Shape>(juce::roundToInt(controls[structure]))
    };
    for (int i = 0; i < modeLimit; ++i)
        profiles[i] = designProfile(body, i, rate);
}

void Engine::retune(Voice& voice, int frames) noexcept
{
    const auto pitch = voice.frequency * channels[voice.channel].pitch * inverseRate;
    const auto pulse = voice.type == Exciter::strike || voice.type == Exciter::pluck;
    const auto age = static_cast<float>(voice.positionInNote + frames) * inverseRate;
    for (int i = 0; i < modeLimit; ++i)
    {
        auto target = tuneProfile(profiles[i], pitch, pulse);
        voice.pickups[i] = { target.pickup, target.visibilityLoss };
        target.pickup *= std::exp(-age * target.visibilityLoss);
        voice.bank.tune(i, target, frames);
    }
    voice.interpolating = frames > 0;
    voice.tuning = tuningGeneration;
}

void Engine::start(int channel, int note, int velocity) noexcept
{
    Voice* candidate = nullptr;
    for (auto& voice : voices)
    {
        if (!voice.sounding) { candidate = &voice; break; }
        if (candidate == nullptr
            || (!voice.held && candidate->held)
            || (voice.held == candidate->held && voice.age < candidate->age))
            candidate = &voice;
    }
    auto& voice = *candidate;
    const auto tail = Complex { voice.tail.x + voice.last.x, voice.tail.y + voice.last.y };
    voice = {};
    voice.tail = tail;
    voice.note = note;
    voice.channel = channel;
    voice.age = ++counter;
    voice.noiseState = static_cast<std::uint32_t>(voice.age) * 0x9e3779b9u + 0x9e3779b9u;
    if (voice.noiseState == 0) voice.noiseState = 1;
    voice.frequency = 440 * std::exp2((static_cast<float>(note) - 69) / 12);
    const auto v = static_cast<float>(velocity) / 127;
    voice.velocity = v * (.42f + .58f * v);
    voice.held = voice.sounding = true;
    voice.type = static_cast<Exciter>(juce::roundToInt(controls[excitation]));
    retune(voice, 0);
}

void Engine::handle(const juce::MidiMessageMetadata& event) noexcept
{
    const auto* data = event.data;
    if (event.numBytes < 3 || data[0] < 0x80 || data[0] >= 0xf0) return;
    const auto channel = data[0] & 15;
    const auto kind = data[0] & 0xf0;
    auto& settings = channels[channel];
    if (kind == 0x90 && data[2] > 0) { start(channel, data[1], data[2]); return; }
    if (kind == 0x80 || kind == 0x90)
    {
        Voice* oldest = nullptr;
        for (auto& voice : voices)
            if (voice.channel == channel && voice.note == data[1] && voice.held
                && (oldest == nullptr || voice.age < oldest->age))
                oldest = &voice;
        if (oldest != nullptr) oldest->held = false;
        return;
    }
    if (kind == 0xe0)
    {
        const auto bend = static_cast<float>((data[2] << 7 | data[1]) - 8192) / 8192;
        settings.pitch = std::exp2(bend / 6);
        ++tuningGeneration;
        return;
    }
    if (kind != 0xb0) return;
    if (data[1] == 64) settings.pedal = data[2] >= 64;
    if (data[1] == 120 || data[1] == 123)
    {
        settings.pedal = false;
        for (auto& voice : voices)
            if (voice.channel == channel)
            {
                if (data[1] == 120) voice = {};
                else voice.held = false;
            }
    }
}

float Engine::excitationSample(Voice& voice) noexcept
{
    auto& random = voice.noiseState;
    random ^= random << 13;
    random ^= random >> 17;
    random ^= random << 5;
    const auto white = static_cast<float>(random >> 8) * (2.0f / 16777215.0f) - 1;
    const auto hardnessValue = controls[hardness];
    voice.noise += (.035f + .47f * hardnessValue) * (white - voice.noise);
    const auto elapsed = voice.positionInNote;
    if (voice.positionInNote < 100000000) ++voice.positionInNote;

    const auto durationSamples = juce::jmax(1.0f, controls[duration] * rate * .001f);
    const auto decayEnvelope = juce::jmax(0.0f, 1 - static_cast<float>(elapsed) / durationSamples);
    const auto strength = controls[force] * voice.velocity;
    switch (voice.type)
    {
        case Exciter::strike:
            return strength * ((elapsed == 0 ? .20f + .16f * hardnessValue : 0)
                + voice.noise * decayEnvelope * (.023f + .053f * hardnessValue));
        case Exciter::pluck:
            return strength * voice.noise * decayEnvelope * decayEnvelope * (.045f + .07f * hardnessValue);
        case Exciter::bow:
        case Exciter::air:
            break;
    }

    const auto held = voice.held || channels[voice.channel].pedal;
    const auto rise = juce::jmin(1.0f, 3 / durationSamples);
    voice.gate += (held ? rise : fall) * ((held ? 1.0f : 0.0f) - voice.gate);
    if (!held && voice.gate < .0001f) voice.gate = 0;
    if (voice.type == Exciter::air)
        return strength * voice.gate * (.011f + .017f * hardnessValue)
            * (.68f * voice.noise + .32f * (white - voice.noise));

    const auto phaseStep = juce::jmin(.4f, voice.frequency * channels[voice.channel].pitch * inverseRate);
    voice.phase += phaseStep;
    if (voice.phase >= 1) voice.phase -= 1;
    const auto carrier = 1 - 4 * std::abs(voice.phase - .5f);
    const auto motion = juce::jlimit(-1.0f, 1.0f, (carrier - voice.previousCarrier) * 5);
    voice.previousCarrier = carrier;
    // Friction saturates with slip velocity and receives only a bounded pickup term.
    const auto slip = motion - juce::jlimit(-.25f, .25f, voice.pickup * .28f);
    const auto friction = slip / (.15f + std::abs(slip));
    return strength * voice.gate * (.0012f + .0018f * hardnessValue)
        * (.84f * friction + .16f * voice.noise);
}

void Engine::updateControls(const Values& targets) noexcept
{
    bool update = false;
    for (int i = 0; i <= matterY; ++i)
    {
        const auto distance = targets[i] - controls[i];
        const auto next = (i == excitation || i == structure || std::abs(distance) < .00002f)
            ? targets[i] : controls[i] + distance * smoothing;
        if (next != controls[i] && (i == hardness || i == position || i == structure
            || (i >= material && i <= matterY && i != dispersion && i != coupling)))
            update = true;
        controls[i] = next;
    }
    if (update)
    {
        evaluateBody();
        ++tuningGeneration;
    }

    for (auto& voice : voices)
    {
        if (!voice.sounding) continue;
        if (voice.tuning != tuningGeneration)
            retune(voice, controlPeriod);
        else if (voice.interpolating)
        {
            for (auto& mode : voice.bank.modes)
            {
                mode.poleStep = {};
                mode.inputStep = mode.panStep = 0;
            }
            voice.interpolating = false;
        }

        const auto velocitySustained = voice.type == Exciter::bow || voice.type == Exciter::air;
        if (voice.tuning == tuningGeneration && !voice.interpolating && !velocitySustained)
        {
            const auto time = static_cast<float>(voice.positionInNote + controlPeriod) * inverseRate;
            for (int i = 0; i < modeLimit; ++i)
            {
                auto& mode = voice.bank.modes[i];
                const auto& pickup = voice.pickups[i];
                const auto target = pickup.gain * (pickup.loss > 0 ? std::exp(-time * pickup.loss) : 1.0f);
                mode.pickupStep = (target - mode.pickup) / controlPeriod;
            }
        }
        const auto stillExciting = velocitySustained
            ? (voice.held || channels[voice.channel].pedal || voice.gate > .0001f)
            : (static_cast<float>(voice.positionInNote) <= controls[duration] * rate * .001f);
        voice.energy = 0;
        for (const auto& mode : voice.bank.modes)
            voice.energy += mode.state.x * mode.state.x + mode.state.y * mode.state.y;
        if (!stillExciting && voice.energy < 3.0e-11f)
        {
            voice.sounding = false;
            voice.tail.x += voice.last.x;
            voice.tail.y += voice.last.y;
            voice.last = {};
        }
    }

    if ((visualTick++ & 15) == 0)
    {
        const Voice* loudest = nullptr;
        for (const auto& voice : voices)
            if (voice.sounding && (loudest == nullptr || voice.energy > loudest->energy))
                loudest = &voice;
        telemetry.publish(loudest == nullptr ? nullptr : &loudest->bank,
                          loudest == nullptr ? -1 : loudest->note, rate);
    }
}

void Engine::samples(float* left, float* right, int first, int end, const Values& targets) noexcept
{
    for (int i = first; i < end; ++i)
    {
        if (controlTick == 0)
        {
            updateControls(targets);
            coupledTransfer = MatterBlend { controls[matterX], controls[matterY] }.transfer(controls[coupling], rate);
        }
        controlTick = (controlTick + 1) % controlPeriod;
        const auto width = stereoWidth.getNextValue();
        const auto transfer = coupledTransfer;
        Complex sum;
        for (auto& voice : voices)
        {
            if (voice.sounding)
            {
                const auto body = voice.bank.process(excitationSample(voice), transfer);
                voice.pickup = body.x;
                voice.last = { .43f * body.x, .43f * body.y };
            }
            sum.x += voice.last.x + voice.tail.x;
            sum.y += voice.last.y + voice.tail.y;
            voice.tail.x = std::abs(voice.tail.x) > 1.0e-7f ? voice.tail.x * tailDecay : 0;
            voice.tail.y = std::abs(voice.tail.y) > 1.0e-7f ? voice.tail.y * tailDecay : 0;
        }
        left[i] = sum.x;
        if (right != nullptr) right[i] = sum.y * width;
    }
}

void Engine::render(juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi,
                    const Values& targets) noexcept
{
    // Exciter type is latched on note-on. Body, position and damping affect ringing voices.
    controls[excitation] = targets[excitation];
    stereoWidth.setTargetValue(targets[dispersion]);
    auto* left = audio.getWritePointer(0);
    auto* right = audio.getNumChannels() > 1 ? audio.getWritePointer(1) : nullptr;
    int cursor = 0;
    for (const auto message : midi)
    {
        const auto offset = juce::jlimit(cursor, audio.getNumSamples(), message.samplePosition);
        samples(left, right, cursor, offset, targets);
        handle(message);
        cursor = offset;
    }
    samples(left, right, cursor, audio.getNumSamples(), targets);
}
}

