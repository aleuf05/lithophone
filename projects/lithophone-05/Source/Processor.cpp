#include "Engine.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace mobius
{
namespace
{
struct Parameter { const char* id; const char* name; const char* unit; float lo, hi, interval, skew; };
constexpr std::array<Parameter, parameterCount> specs {{
    { "center", "Center", "", .25f, 27.f, .001f, 2.598076f },
    { "focus", "Focus", "", 1.f, 16.f, .001f, 4.f },
    { "ratio", "Spacing Ratio", "", 0.f, 4.f, .0001f, .6f },
    { "absolute", "Spacing Hz", "Hz", 0.f, 500.f, .001f, 20.f },
    { "mode", "Spacing Mode", "", 0.f, 1.f, 1.f, .5f },
    { "width", "Width", "", 0.f, 1.f, .001f, .5f },
    { "beta", "Dispersion (Experimental)", "rad", 0.f, .4f, .00001f, .08f },
    { "gain", "Output Gain", "dB", -30.f, 6.f, .1f, -6.f }
}};
constexpr std::array detents { 0.f, .125f, .25f, 1.f / 3.f, .5f, 2.f / 3.f, .75f,
                              1.f, 1.25f, 4.f / 3.f, 1.5f, 5.f / 3.f, 2.f, 2.5f, 3.f, 4.f };

juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout result;
    for (int i = 0; i < parameterCount; ++i)
    {
        const auto& spec = specs[i];
        const juce::ParameterID id { spec.id, 1 };
        if (i == mode)
        {
            result.add(std::make_unique<juce::AudioParameterChoice>(id, spec.name,
                juce::StringArray { "Note relative", "Absolute Hz" }, 0));
            continue;
        }
        juce::NormalisableRange<float> range(spec.lo, spec.hi, spec.interval);
        range.setSkewForCentre(spec.skew);
        if (i == center || i == focus)
        {
            // Exact exponential mapping across the normalized host range.
            range = { spec.lo, spec.hi,
                [](float lo, float hi, float x) { return lo * std::pow(hi / lo, x); },
                [](float lo, float hi, float x) { return std::log(x / lo) / std::log(hi / lo); } };
        }
        auto attributes = juce::AudioParameterFloatAttributes().withLabel(spec.unit);
        if (i == ratio)
            attributes = attributes.withStringFromValueFunction([](float value, int)
            {
                return juce::String(value, 4);
            }).withValueFromStringFunction([](const juce::String& text)
            {
                if (!text.containsChar('/')) return text.getFloatValue();
                const auto denominator = text.fromFirstOccurrenceOf("/", false, false).getFloatValue();
                return denominator > 0 ? text.upToFirstOccurrenceOf("/", false, false).getFloatValue() / denominator : 0.f;
            });
        result.add(std::make_unique<juce::AudioParameterFloat>(id, spec.name, range, defaults[i], attributes));
    }
    return result;
}
}

class Processor final : public juce::AudioProcessor
{
public:
    Processor() : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
                  state(*this, nullptr, "MobiusHarness", layout())
    {
        static_assert(std::atomic<float>::is_always_lock_free);
        for (std::size_t i = 0; i < raw.size(); ++i) raw[i] = state.getRawParameterValue(specs[i].id);
    }
    const juce::String getName() const override { return "Lithophone-05 MOBIUS"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return .22; }
    bool isBusesLayoutSupported(const BusesLayout& b) const override
    {
        const auto output = b.getMainOutputChannelSet();
        return b.getMainInputChannelSet().isDisabled()
            && (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo());
    }
    void prepareToPlay(double rate, int) override { engine.prepare(rate, values()); }
    void releaseResources() override { reset(); }
    void reset() override { engine.reset(); }
    using AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        juce::ScopedNoDenormals noDenormals;
        engine.set(values());
        auto event = midi.begin();
        const auto end = midi.end();
        const auto channels = audio.getNumChannels();
        auto* l = channels > 0 ? audio.getWritePointer(0) : nullptr;
        auto* r = channels > 1 ? audio.getWritePointer(1) : nullptr;
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            while (event != end && (*event).samplePosition <= i) dispatch(*event++);
            const auto sample = engine.next();
            if (r != nullptr) { l[i] = sample.l; r[i] = sample.r; }
            else if (l != nullptr) l[i] = .5f * (sample.l + sample.r);
        }
        while (event != end) dispatch(*event++);
        midi.clear();
    }

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Audition"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& data) override
    {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, data);
    }
    void setStateInformation(const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary(data, size); xml != nullptr && xml->hasTagName(state.state.getType()))
            state.replaceState(juce::ValueTree::fromXml(*xml));
    }
    void setRatio(float value)
    {
        auto* parameter = state.getParameter("ratio");
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
        parameter->endChangeGesture();
    }

private:
    Values values() const noexcept
    {
        Values out;
        for (std::size_t i = 0; i < out.size(); ++i) out[i] = raw[i]->load(std::memory_order_relaxed);
        return out;
    }
    void dispatch(const juce::MidiMessageMetadata& event) noexcept
    {
        if (event.numBytes != 3) return;
        const int status = event.data[0] & 0xf0, channel = event.data[0] & 15;
        const int a = event.data[1], b = event.data[2];
        if (status == 0x90 && b > 0) engine.noteOn(channel, a, static_cast<float>(b) / 127.f);
        else if (status == 0x80 || status == 0x90) engine.noteOff(channel, a);
        else if (status == 0xb0) engine.controller(channel, a, b);
        else if (status == 0xe0) engine.pitchBend(channel, a + (b << 7));
    }
    juce::AudioProcessorValueTreeState state;
    std::array<const std::atomic<float>*, parameterCount> raw {};
    Engine engine;
};

namespace
{
class Harness final : public juce::AudioProcessorEditor
{
public:
    explicit Harness(Processor& p) : AudioProcessorEditor(p), generic(p)
    {
        addAndMakeVisible(generic);
        const char* labels[] { "0", "1/8", "1/4", "1/3", "1/2", "2/3", "3/4",
                              "1", "5/4", "4/3", "3/2", "5/3", "2", "5/2", "3", "4" };
        for (std::size_t i = 0; i < detents.size(); ++i)
            jumps.addItem(labels[i], static_cast<int>(i) + 1);
        jumps.setTextWhenNothingSelected("Ratio detents");
        jumps.onChange = [this, &p]
        {
            const int selected = jumps.getSelectedId() - 1;
            if (selected >= 0) p.setRatio(detents[static_cast<std::size_t>(selected)]);
            jumps.setSelectedId(0, juce::dontSendNotification);
        };
        jumps.setTitle("Set a note-relative spacing ratio");
        addAndMakeVisible(jumps);
        setSize(570, 440);
    }
    void resized() override
    {
        auto bounds = getLocalBounds();
        jumps.setBounds(bounds.removeFromTop(40).removeFromRight(150).reduced(8));
        bounds.removeFromBottom(27);
        generic.setBounds(bounds);
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff1a2025));
        g.setColour(juce::Colour(0xfff2bb78));
        g.setFont(19.f);
        g.drawText("MOBIUS  /  OSCILLATOR AUDITION", 12, 0, getWidth() - 162, 40, juce::Justification::centredLeft);
        g.setFont(13.f);
        g.drawText("Beat-gating region: 0 < spacing <= 20 Hz. Zero spacing holds the beat phase.",
                   12, getHeight() - 27, getWidth() - 24, 27, juce::Justification::centredLeft);
    }
private:
    juce::GenericAudioProcessorEditor generic;
    juce::ComboBox jumps;
};
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Harness(*this); }
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new mobius::Processor; }
