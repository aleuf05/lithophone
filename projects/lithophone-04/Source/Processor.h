#pragma once
#include "Swarm.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace swarm
{
struct Control { const char* id; const char* name; const char* unit; float low, high, step, centre; };
inline constexpr std::array<Control, parameterCount> controls {{
    { "coupling", "Coupling", "", 0, maxCoupling, .001f, 1.f },
    { "spread", "Spread", "ct", 0, 60, .1f, 24 },
    { "coherence", "Coherence", "", 0, 1, .001f, .5f },
    { "width", "Stereo Width", "", 0, 1, .001f, .5f },
    { "attack", "Attack", "s", .003f, 4, .001f, .18f },
    { "decay", "Decay", "s", .005f, 4, .001f, .4f },
    { "sustain", "Sustain", "", 0, 1, .001f, .5f },
    { "release", "Release", "s", .008f, 6, .001f, .4f },
    { "gain", "Master Gain", "dB", -36, 0, .1f, -9 },
        { "wheel", "Wheel Depth", "", 0, 1.5f, .001f, .55f },
    { "pressure", "Pressure Depth", "", 0, 1.5f, .001f, .5f },
    { "velocity", "Velocity Depth", "", 0, 1.5f, .001f, .5f },
    { "compensation", "Compensation", "", 0, 1, .001f, .5f },
    { "waveform", "Waveshape", "", 0, 2, 1, 1 }
}};
struct Preset { const char* name; Values values; };
inline constexpr std::array<Preset, 5> presets {{
    { "Migration", defaults },
    { "Drifting Lights", { .1f, 34, .12f, 1, .42f, 1.3f, .82f, 1.1f, -11, 1.2f, .45f, 0, 1, 1 } },
    { "Crossing", { .98f, 39, .08f, 1, .12f, .72f, .7f, .63f, -11, .72f, .46f, 0, .94f, 2 } },
    { "In Formation", { 2.3f, 25, .43f, .78f, .055f, .59f, .79f, .48f, -12, .2f, .2f, 0, .88f, 0 } },
    { "Scatter Pluck", { .38f, 57, .73f, .95f, .006f, .25f, .06f, .19f, -13, .81f, .35f, .42f, .70f, 2 } }
}};

class Processor final : public juce::AudioProcessor
{
public:
    Processor();
    const juce::String getName() const override { return "Lithophone-04 SWARM"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 6.; }
    void prepareToPlay(double, int) override;
    void releaseResources() override { reset(); }
    void reset() override { engine.reset(); scopeCountdown = 0; }
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Current Patch"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    void loadPreset(int);
    int matchingPreset() const noexcept;
    const Scope& scope() const noexcept { return engine.scope(); }

    juce::AudioProcessorValueTreeState state;

private:
    Values values() const noexcept;
    void handle(const juce::MidiMessageMetadata&) noexcept;
    Engine engine;
    std::array<const std::atomic<float>*, parameterCount> raw {};
    int scopeCountdown = 0, scopePeriod = 800;
};
}
