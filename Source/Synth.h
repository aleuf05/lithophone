#pragma once
#include "Parameters.h"
#include <juce_dsp/juce_dsp.h>

namespace lithophone
{
struct WaveTables
{
    static constexpr int bands = 10;
    static constexpr int length = 2048;
    using Table = std::array<float, length + 1>;
    std::array<std::array<Table, bands>, 4> waves {};

    struct Band { int index = 0; float mix = 0; };
    WaveTables();
    static Band select(float increment) noexcept;
    float lookup(int wave, Band band, float phase) const noexcept;
};

struct Envelope
{
    enum Stage { idle, attack, decay, sustain, release };
    Stage stage = idle;
    float value = 0, releaseStart = 0, progress = 0;

    void start() noexcept { stage = attack; value = progress = 0; }
    void stop() noexcept;
    float next(float a, float d, float s, float r, float inverseRate) noexcept;
};

class Synth
{
public:
    static constexpr int voiceCount = 8;
    Synth();
    void prepare(double sampleRate, int maxBlock, const Values& initial);
    void render(juce::AudioBuffer<float>&, const juce::MidiBuffer&, const Values&) noexcept;
    void reset() noexcept;

private:
    struct Voice
    {
        Envelope amp, filterEnvelope;
        juce::dsp::StateVariableTPTFilter<float> filter;
        std::array<float, 2> phases {};
        std::array<WaveTables::Band, 2> bands {};
        int note = -1, channel = 0;
        unsigned long long age = 0;
        bool held = false;
        float frequency = 0, velocity = 0, last = 0, tail = 0;
    };
    struct Channel
    {
        bool pedal = false;
        float bend = 1;
    };

    void event(const juce::MidiMessageMetadata&) noexcept;
    void start(int channel, int note, int velocity) noexcept;
    void release(Voice&) noexcept;
    void renderRange(float* left, float* right, int first, int end) noexcept;
    float renderVoice(Voice&, float lfo, const std::array<float, 2>& increments) noexcept;

    const WaveTables& tables;
    std::array<Voice, voiceCount> voices;
    std::array<Channel, 16> channels;
    Values values {};
    std::array<juce::SmoothedValue<float>, count> smooth;
    std::array<std::array<float, 4>, 2> waveWeights {};
    std::array<int, 2> waveTargets {};
    unsigned long long age = 0;
    float rate = 48000, inverseRate = 1.0f / 48000, lfoPhase = 0, tailDecay = 0;
    int controlTick = 0;
};
}

