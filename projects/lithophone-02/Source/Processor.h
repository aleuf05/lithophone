#pragma once
#include "Engine.h"
#include "Effects.h"
#include <atomic>

namespace matter
{
class Processor final : public juce::AudioProcessor
{
public:
    Processor();
    const juce::String getName() const override { return "Lithophone-02"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 95; }
    void prepareToPlay(double, int) override;
    void releaseResources() override;
    void reset() override;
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

    const Telemetry& visualisation() const noexcept { return engine.visualisation(); }
    Values parameterValues() const noexcept;
    void loadPreset(int index);
    int matchingPreset() const noexcept;
    float peak(int channel) noexcept { return meters[channel].exchange(0, std::memory_order_relaxed); }
    juce::AudioProcessorValueTreeState parameters;

private:
    Engine engine;
    Effects effects;
    std::array<std::atomic<float>*, count> raw {};
    std::array<std::atomic<float>, 2> meters {};
};
}
