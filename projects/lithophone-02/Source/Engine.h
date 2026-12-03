#pragma once
#include "Modal.h"
#include "Parameters.h"
#include <atomic>

namespace matter
{
struct ModalFrame
{
    std::array<float, modeLimit> frequency {}, energy {};
    int note = -1;
};

class Telemetry
{
public:
    void publish(const ModalBank* bank, int note, float rate) noexcept;
    bool read(ModalFrame&) const noexcept;

private:
    static_assert(std::atomic<float>::is_always_lock_free);
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::atomic<unsigned> sequence { 0 };
    std::atomic<int> selected { -1 };
    std::array<std::atomic<float>, modeLimit> frequency {}, energy {};
};

class Engine
{
public:
    static constexpr int voicesPerInstrument = 8;
    void prepare(double sampleRate, const Values&) noexcept;
    void reset() noexcept;
    void render(juce::AudioBuffer<float>&, const juce::MidiBuffer&, const Values&) noexcept;
    const Telemetry& visualisation() const noexcept { return telemetry; }

private:
    static constexpr int controlPeriod = 128;
    enum class Exciter { strike, pluck, bow, air };
    struct Pickup { float gain = 0, loss = 0; };
    struct Voice
    {
        ModalBank bank;
        std::array<Pickup, modeLimit> pickups;
        int note = -1, channel = 0, positionInNote = 0;
        std::uint64_t age = 0;
        std::uint32_t noiseState = 1;
        unsigned tuning = 0;
        bool held = false, sounding = false, interpolating = false;
        Exciter type = Exciter::strike;
        float frequency = 0, velocity = 0, gate = 0, phase = 0, noise = 0, previousCarrier = 0;
        float pickup = 0, energy = 0;
        Complex last {}, tail {};
    };
    struct Channel { bool pedal = false; float pitch = 1; };

    void start(int channel, int note, int velocity) noexcept;
    void handle(const juce::MidiMessageMetadata&) noexcept;
    void evaluateBody() noexcept;
    void retune(Voice&, int samples) noexcept;
    void updateControls(const Values&) noexcept;
    void samples(float*, float*, int first, int end, const Values&) noexcept;
    float excitationSample(Voice&) noexcept;

    std::array<Voice, voicesPerInstrument> voices;
    std::array<Channel, 16> channels;
    Values controls {};
    std::array<ModeProfile, modeLimit> profiles {};
    Telemetry telemetry;
    std::uint64_t counter = 0;
    unsigned tuningGeneration = 1;
    int controlTick = 0, visualTick = 0;
    float coupledTransfer = 0;
    float rate = 48000, inverseRate = 1.0f / 48000, smoothing = 1, tailDecay = 0, fall = 0;
    juce::SmoothedValue<float> stereoWidth;
};
}

