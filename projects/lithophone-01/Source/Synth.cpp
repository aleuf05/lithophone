#include "Synth.h"
#include <cmath>

namespace lithophone
{
namespace
{
constexpr auto pi = juce::MathConstants<double>::pi;
constexpr std::array<Param, 2> octave { oct1, oct2 };
constexpr std::array<Param, 2> detune { detune1, detune2 };
constexpr std::array<Param, 2> level { level1, level2 };
}

WaveTables::WaveTables()
{
    // Accumulate the same Fourier series into progressively brighter tables.
    for (int i = 0; i < length; ++i)
    {
        const auto angle = 2.0 * pi * i / length;
        double saw = 0, square = 0, triangle = 0;
        int harmonic = 1;
        for (int b = bands - 1; b >= 0; --b)
        {
            const auto limit = 1 << (bands - 1 - b);
            for (; harmonic <= limit; ++harmonic)
            {
                const auto sine = std::sin(angle * harmonic);
                saw += -sine / harmonic;
                if ((harmonic & 1) != 0)
                {
                    square += sine / harmonic;
                    const auto sign = harmonic % 4 == 1 ? 1.0 : -1.0;
                    triangle += sign * sine / (harmonic * harmonic);
                }
            }
            waves[0][b][i] = static_cast<float>(std::sin(angle));
            waves[1][b][i] = static_cast<float>(triangle * 8.0 / (pi * pi));
            waves[2][b][i] = static_cast<float>(saw * 2.0 / pi);
            waves[3][b][i] = static_cast<float>(square * 4.0 / pi);
        }
    }
    for (auto& wave : waves)
        for (auto& table : wave)
            table[length] = table[0];
}

WaveTables::Band WaveTables::select(float increment) noexcept
{
    // Crossfade before the higher table's last partial reaches Nyquist.
    const auto ratio = increment * 512.0f / .44f;
    int exponent = 0;
    static_cast<void>(std::frexp(ratio, &exponent));
    const auto index = juce::jlimit(0, bands - 1, exponent);
    const auto normalized = std::ldexp(ratio, -index);
    return { index, index == bands - 1 ? 0.0f : juce::jlimit(0.0f, 1.0f, 2 * normalized - 1) };
}

float WaveTables::lookup(int wave, Band band, float phase) const noexcept
{
    const auto position = phase * length;
    const auto index = static_cast<int>(position);
    const auto fraction = position - static_cast<float>(index);
    const auto read = [&](int b)
    {
        const auto& table = waves[wave][b];
        return table[index] + fraction * (table[index + 1] - table[index]);
    };
    const auto lower = read(band.index);
    return wave == 0 || band.mix == 0 ? lower : lower + band.mix * (read(band.index + 1) - lower);
}

void Envelope::stop() noexcept
{
    if (stage != idle && stage != release)
    {
        releaseStart = value;
        progress = 0;
        stage = release;
    }
}

float Envelope::next(float a, float d, float s, float r, float inverseRate) noexcept
{
    switch (stage)
    {
        case attack:
            value = juce::jmin(1.0f, value + inverseRate / a);
            if (value >= 1) { stage = decay; progress = 0; }
            break;
        case decay:
            progress = juce::jmin(1.0f, progress + inverseRate / d);
            value = 1 + progress * (s - 1);
            if (progress >= 1) stage = sustain;
            break;
        case sustain: value = s; break;
        case release:
            progress = juce::jmin(1.0f, progress + inverseRate / r);
            value = releaseStart * (1 - progress);
            if (progress >= 1) stage = idle;
            break;
        case idle: value = 0; break;
    }
    return value;
}

Synth::Synth() : tables([]() -> const WaveTables& { static const WaveTables bank; return bank; }()) {}

void Synth::prepare(double sampleRate, int maxBlock, const Values& initial)
{
    rate = static_cast<float>(sampleRate);
    inverseRate = 1 / rate;
    tailDecay = std::exp(-1 / (.0013f * rate));
    for (auto& voice : voices)
        voice.filter.prepare({ sampleRate, static_cast<juce::uint32>(maxBlock), 1 });
    reset();

    for (int i = 0; i < count; ++i)
    {
        smooth[i].reset(sampleRate, .022);
        smooth[i].setCurrentAndTargetValue(initial[i]);
    }
    waveTargets = { juce::roundToInt(initial[wave1]), juce::roundToInt(initial[wave2]) };
    for (int osc = 0; osc < 2; ++osc)
    {
        waveWeights[osc].fill(0);
        waveWeights[osc][waveTargets[osc]] = 1;
    }
}

void Synth::reset() noexcept
{
    channels.fill({});
    age = 0;
    lfoPhase = 0;
    controlTick = 0;
    for (auto& voice : voices)
    {
        voice.amp = {};
        voice.filterEnvelope = {};
        voice.filter.reset();
        voice.note = -1;
        voice.held = false;
        voice.last = voice.tail = 0;
    }
}

void Synth::start(int channel, int note, int velocity) noexcept
{
    Voice* selected = nullptr;
    for (auto& voice : voices)
    {
        if (voice.amp.stage == Envelope::idle)
        {
            selected = &voice;
            break;
        }
        if (selected == nullptr
            || (!voice.held && selected->held)
            || (voice.held == selected->held && voice.age < selected->age))
            selected = &voice;
    }

    auto& voice = *selected;
    // Carry the old voice's final sample into a short, allocation-free declick tail.
    voice.tail += voice.last;
    voice.last = 0;
    voice.note = note;
    voice.channel = channel;
    voice.age = ++age;
    voice.held = true;
    voice.frequency = 440.0f * std::exp2((static_cast<float>(note) - 69) / 12);
    const auto normalized = static_cast<float>(velocity) / 127;
    voice.velocity = normalized * (.55f + .45f * normalized);
    voice.phases = { 0, .19f };
    voice.filter.reset();
    voice.amp.start();
    voice.filterEnvelope.start();
    controlTick = 0;
}

void Synth::release(Voice& voice) noexcept
{
    voice.held = false;
    voice.amp.stop();
    voice.filterEnvelope.stop();
}

void Synth::event(const juce::MidiMessageMetadata& event) noexcept
{
    // Read the short messages in place. Constructing MidiMessage for SysEx can allocate.
    const auto* bytes = event.data;
    if (event.numBytes < 3 || bytes[0] < 0x80 || bytes[0] >= 0xf0)
        return;

    const auto channel = bytes[0] & 15;
    const auto status = bytes[0] & 0xf0;
    auto& state = channels[channel];
    if (status == 0x90 && bytes[2] != 0)
    {
        start(channel, bytes[1], bytes[2]);
        return;
    }
    if (status == 0x80 || status == 0x90)
    {
        Voice* oldest = nullptr;
        for (auto& voice : voices)
            if (voice.channel == channel && voice.note == bytes[1] && voice.held
                && (oldest == nullptr || voice.age < oldest->age))
                oldest = &voice;
        if (oldest != nullptr)
        {
            oldest->held = false;
            if (!state.pedal) release(*oldest);
        }
        return;
    }
    if (status == 0xe0)
    {
        const auto bend = static_cast<float>((bytes[2] << 7 | bytes[1]) - 8192) / 8192;
        state.bend = std::exp2(bend / 6); // +/- two semitones
        controlTick = 0;
        return;
    }
    if (status != 0xb0) return;

    if (bytes[1] == 64)
    {
        state.pedal = bytes[2] >= 64;
        if (!state.pedal)
            for (auto& voice : voices)
                if (voice.channel == channel && !voice.held) release(voice);
    }
    else if (bytes[1] == 120 || bytes[1] == 123)
    {
        state.pedal = false;
        for (auto& voice : voices)
            if (voice.channel == channel)
            {
                if (bytes[1] == 120)
                {
                    voice.amp = {};
                    voice.filterEnvelope = {};
                    voice.tail = voice.last = 0;
                    voice.held = false;
                }
                else
                    release(voice);
            }
    }
}

float Synth::renderVoice(Voice& voice, float lfo, const std::array<float, 2>& increments) noexcept
{
    const auto declick = voice.tail;
    voice.tail = std::abs(declick) > 1.0e-6f ? declick * tailDecay : 0;
    if (voice.amp.stage == Envelope::idle)
    {
        voice.last = 0;
        return declick;
    }

    const auto amp = voice.amp.next(values[ampA], values[ampD], values[ampS], values[ampR], inverseRate);
    const auto envelope = voice.filterEnvelope.next(values[filterA], values[filterD],
                                                     values[filterS], values[filterR], inverseRate);
    const auto base = voice.frequency * channels[voice.channel].bend;
    if (controlTick == 0)
    {
        const auto modulation = envelope * values[filterDepth] + lfo * values[lfoFilter];
        voice.filter.setCutoffFrequency(juce::jlimit(20.0f, rate * .45f,
                                                     values[cutoff] * std::exp2(modulation)));
        voice.filter.setResonance(values[resonance]);

        // Reserve pitch margin for modulation between control updates.
        for (int osc = 0; osc < 2; ++osc)
            voice.bands[osc] = WaveTables::select(juce::jmin(.449f, increments[osc] * base * 1.03f));
    }
    float mixed = 0;
    for (int osc = 0; osc < 2; ++osc)
    {
        const auto advance = increments[osc] * base;
        if (advance < .45f)
        {
            float sample = 0;
            for (int wave = 0; wave < 4; ++wave)
                if (const auto weight = waveWeights[osc][wave]; weight > .0001f)
                    sample += weight * tables.lookup(wave, voice.bands[osc], voice.phases[osc]);
            // Fade fundamentals before the edge of the representable band.
            mixed += sample * values[level[osc]] * juce::jmin(1.0f, (.45f - advance) * 20);
        }
        auto phase = voice.phases[osc] + juce::jmin(advance, .45f);
        voice.phases[osc] = phase >= 1 ? phase - 1 : phase;
    }
    voice.last = voice.filter.processSample(0, mixed * .17f) * amp * voice.velocity;
    return voice.last + declick;
}

void Synth::renderRange(float* left, float* right, int first, int end) noexcept
{
    for (int i = first; i < end; ++i)
    {
        for (int p = 0; p <= lfoFilter; ++p)
            values[p] = smooth[p].getNextValue();

        for (int osc = 0; osc < 2; ++osc)
            for (int wave = 0; wave < 4; ++wave)
            {
                const auto target = wave == waveTargets[osc] ? 1.0f : 0.0f;
                auto& weight = waveWeights[osc][wave];
                weight += (target - weight) * juce::jmin(1.0f, 420 * inverseRate);
                if (std::abs(target - weight) < .0001f) weight = target;
            }

        const auto lfo = std::sin(juce::MathConstants<float>::twoPi * lfoPhase);
        lfoPhase += values[lfoRate] * inverseRate;
        if (lfoPhase >= 1) lfoPhase -= 1;
        std::array<float, 2> increments;
        for (int osc = 0; osc < 2; ++osc)
            increments[osc] = inverseRate * std::exp2(values[octave[osc]]
                + (values[detune[osc]] + lfo * values[lfoPitch]) / 1200);

        float sample = 0;
        for (auto& voice : voices)
            sample += renderVoice(voice, lfo, increments);
        controlTick = (controlTick + 1) & 7;
        left[i] = sample;
        if (right != nullptr) right[i] = sample;
    }
}

void Synth::render(juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi,
                   const Values& targets) noexcept
{
    for (int i = 0; i <= lfoFilter; ++i)
        smooth[i].setTargetValue(targets[i]);
    waveTargets = { juce::roundToInt(targets[wave1]), juce::roundToInt(targets[wave2]) };

    auto* left = audio.getWritePointer(0);
    auto* right = audio.getNumChannels() > 1 ? audio.getWritePointer(1) : nullptr;
    int cursor = 0;
    for (const auto message : midi)
    {
        const auto position = juce::jlimit(cursor, audio.getNumSamples(), message.samplePosition);
        renderRange(left, right, cursor, position);
        event(message);
        cursor = position;
    }
    renderRange(left, right, cursor, audio.getNumSamples());
}
}
