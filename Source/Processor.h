#pragma once
#include "Organ.h"

namespace deo
{
class Processor final : public juce::AudioProcessor
{
public:
    Processor();
    const juce::String getName() const override { return "Lithophone-03"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return .03; }
    void prepareToPlay(double, int) override;
    void releaseResources() override { reset(); }
    void reset() override { organ.reset(); }
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Current Registration"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    void loadRegistration(int);
    int matchingRegistration() const noexcept;
    juce::AudioProcessorValueTreeState state;

private:
    Levels drawbars() const noexcept;
    Organ organ;
    std::array<std::atomic<float>*, rankCount> rankValues {};
    const std::atomic<float>* volume;
    const std::atomic<float>* tone;
};
}
