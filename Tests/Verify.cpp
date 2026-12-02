#include "Processor.h"
#include "EnvelopeUI.h"
#include "Presets.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
using namespace lithophone;
using Clock = std::chrono::steady_clock;
constexpr int rate = 48000;
constexpr int block = 128;

void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void set(Processor& processor, Param p, float value)
{
    auto* parameter = processor.parameters.getParameter(specs[p].id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void prepare(Processor& processor, int sampleRate = rate)
{
    processor.setRateAndBufferSizeDetails(sampleRate, block);
    processor.prepareToPlay(sampleRate, block);
}

struct Stats
{
    float peak = 0, stereoDifference = 0;
    double squareSum = 0;
    int frames = 0;

    void add(const juce::AudioBuffer<float>& audio)
    {
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const auto left = audio.getSample(0, i);
            const auto right = audio.getSample(1, i);
            require(std::isfinite(left) && std::isfinite(right), "Non-finite sample");
            peak = juce::jmax(peak, std::abs(left), std::abs(right));
            stereoDifference = juce::jmax(stereoDifference, std::abs(left - right));
            squareSum += static_cast<double>(left) * left;
        }
        frames += audio.getNumSamples();
        require(peak <= 1.0f, "Output exceeded full scale");
    }
    double rms() const { return std::sqrt(squareSum / frames); }
};

void dry(Processor& p)
{
    set(p, wave1, 0);
    set(p, level2, 0);
    set(p, ampA, .004f);
    set(p, ampS, 1);
    set(p, ampR, .05f);
    set(p, master, -3);
    set(p, cutoff, 10000);
    set(p, filterDepth, 0);
    set(p, lfoFilter, 0);
    set(p, drive, 0);
    set(p, delayMix, 0);
    set(p, reverbMix, 0);
}

double singleNote(int velocity, int sampleRate)
{
    Processor p;
    dry(p);
    prepare(p, sampleRate);
    juce::AudioBuffer<float> audio(2, block);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 69, static_cast<juce::uint8>(velocity)), 72);
    p.processBlock(audio, midi);
    require(midi.isEmpty(), "Instrument unexpectedly emitted MIDI");
    require(audio.getMagnitude(0, 72) < 1.0e-6f, "MIDI sample offset was ignored");
    require(audio.getMagnitude(74, 50) > .00005f, "Note produced no output");
    Stats stats;
    int crossings = 0;
    float previous = 0;
    for (int n = 0; n < 100; ++n)
    {
        p.processBlock(audio, midi);
        if (n < 10) continue;
        stats.add(audio);
        for (int i = 0; i < block; ++i)
        {
            const auto sample = audio.getSample(0, i);
            if (sample > 0 && previous <= 0) ++crossings;
            previous = sample;
        }
    }
    require(std::abs(crossings * static_cast<double>(sampleRate) / stats.frames - 440) < 6, "A4 oscillators out of tune");
    require(std::abs(p.peak(0) - p.peak(1)) < .00001f, "Dry stereo meters disagree");
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
    midi.addEvent(juce::MidiMessage::noteOff(1, 69), 1);
    p.processBlock(audio, midi);
    for (int n = 0; n < 35; ++n) p.processBlock(audio, midi);
    require(audio.getMagnitude(0, block) > .001f, "Sustain pedal did not hold note");
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);
    p.processBlock(audio, midi);
    for (int n = 0; n < 45; ++n) p.processBlock(audio, midi);
    require(audio.getMagnitude(0, block) < 1.0e-6f, "Release failed to return to silence");
    return stats.rms();
}

void checkState()
{
    Processor original, loaded;
    require(original.getParameters().size() == count, "Unexpected host parameter count");
    juce::StringArray names;
    for (auto* parameter : original.getParameters())
    {
        require(parameter->isAutomatable(), "A control is not exposed to host automation");
        names.addIfNotAlreadyThere(parameter->getName(64));
    }
    require(names.size() == count, "Host parameter names are ambiguous");

    original.loadPreset(initPatchIndex);
    const auto initial = original.parameterValues();
    require(original.matchingPreset() == initPatchIndex, "Init Patch did not apply");
    require(initial[level2] == 0 && initial[drive] == 0 && initial[delayMix] == 0
            && initial[reverbMix] == 0 && initial[lfoFilter] == 0,
            "Init Patch is not dry and unmodulated");

    original.loadPreset(5);
    const auto* oldPreset = presets[5].name;
    require(original.matchingPreset() == 5, oldPreset);
    set(original, cutoff, 2387);
    set(original, delayMix, .417f);
    set(original, wave1, 1);
    require(original.matchingPreset() == -1, "Edited preset was not detected");
    juce::MemoryBlock state;
    original.getStateInformation(state);
    require(state.getSize() > 0, "Empty host state");
    loaded.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    require(original.parameterValues() == loaded.parameterValues(), "Host state round-trip changed values");

    prepare(original);
    prepare(loaded);
    loaded.setNonRealtime(true);
    juce::AudioBuffer<float> first(2, block), second(2, block);
    juce::MidiBuffer a, b;
    a.addEvent(juce::MidiMessage::noteOn(1, 58, static_cast<juce::uint8>(113)), 23);
    b.addEvents(a, 0, block, 0);
    for (int n = 0; n < 500; ++n)
    {
        original.processBlock(first, a);
        loaded.processBlock(second, b);
        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < block; ++i)
                require(first.getSample(channel, i) == second.getSample(channel, i),
                        "Restored offline render differs from the original");
    }
}

void verifyAutomation()
{
    Processor p;
    dry(p);
    prepare(p);
    juce::AudioBuffer<float> audio(2, block);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 45, static_cast<juce::uint8>(120)), 0);
    p.processBlock(audio, midi);
    for (int n = 0; n < 30; ++n) p.processBlock(audio, midi);
    const auto before = audio.getMagnitude(0, block);
    set(p, master, -33);
    p.processBlock(audio, midi);
    require(audio.getMagnitude(0, block) > before * .5f, "Master automation stepped abruptly");
    for (int n = 0; n < 25; ++n) p.processBlock(audio, midi);
    require(audio.getMagnitude(0, block) < before * .08f, "Host automation did not reach DSP");
}

void stress()
{
    Processor p;
    p.loadPreset(5);
    set(p, cutoff, 5500);
    set(p, resonance, 7.9f);
    set(p, feedback, .85f);
    set(p, delayMix, .48f);
    set(p, room, 1);
    set(p, ampS, .91f);
    set(p, master, 0);
    prepare(p);
    juce::AudioBuffer<float> audio(2, block);
    juce::MidiBuffer midi;
    midi.ensureSize(1024);
    for (int note = 42; note < 50; ++note)
        midi.addEvent(juce::MidiMessage::noteOn(1, note, static_cast<juce::uint8>(127)), note - 42);

    const auto check = [&](int blocks, bool active)
    {
        Stats stats;
        std::vector<double> times;
        times.reserve(static_cast<std::size_t>(blocks));
        for (int n = 0; n < blocks; ++n)
        {
            const int frames = n % 3 == 0 ? 64 : (n % 3 == 1 ? 96 : block);
            audio.setSize(2, frames, false, false, true);
            if (active && n > 200 && n % 75 == 0)
            {
                const int note = 49 + (n / 75) % 24;
                midi.addEvent(juce::MidiMessage::noteOn(1, note, static_cast<juce::uint8>(115)), 19);
                set(p, cutoff, static_cast<float>(130 + n % 4700));
                set(p, drive, static_cast<float>((n / 75) % 24));
                set(p, delayTime, static_cast<float>(40 + n % 920));
            }
            const auto began = Clock::now();
            p.processBlock(audio, midi);
            times.push_back(std::chrono::duration<double>(Clock::now() - began).count() * rate / frames);
            if (active && n > 195)
                require(audio.getMagnitude(0, frames) > 1.0e-5f, "Silent block during sustain");
            stats.add(audio);
        }
        std::sort(times.begin(), times.end());
        const auto p99 = times[static_cast<std::size_t>(blocks * 99 / 100)];
        std::cout << (active ? "Stress" : "Decay/idle") << " peak=" << stats.peak
                  << " p99 deadline=" << p99 * 100 << "% max=" << times.back() * 100 << "%\n";
        require(p99 < 1.0, "99th-percentile processing time exceeded block deadline");
        if (active)
        {
            require(stats.peak > .02f, "No playable polyphonic output");
            require(stats.stereoDifference > .001f, "Effects did not produce stereo separation");
        }
    };
    check(30000, true);  // 60 seconds of synthetic audio
    midi.addEvent(juce::MidiMessage::allNotesOff(1), 0);
    check(39000, false); // 78 seconds for long feedback and reverb tails to decay
    require(audio.getMagnitude(0, audio.getNumSamples()) < .0001f, "Effects tail failed to decay");
}

void checkPresets(const juce::File& audition)
{
    std::unique_ptr<juce::AudioFormatWriter> writer;
    if (audition != juce::File())
    {
        require(audition.deleteFile(), "Could not replace generated audition file");
        std::unique_ptr<juce::OutputStream> stream = audition.createOutputStream();
        juce::WavAudioFormat wav;
        writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions()
            .withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
        require(writer != nullptr, "Could not open audition WAV");
    }

    const std::array<int, 8> bassNotes { 35, 35, 42, 38, 40, 40, 47, 42 };
    const std::array<int, 8> leadNotes { 71, 74, 78, 81, 80, 76, 74, 71 };
    const std::array<int, 4> chord1 { 47, 54, 62, 69 };
    const std::array<int, 4> chord2 { 52, 59, 64, 68 };
    for (int preset = 0; preset < initPatchIndex; ++preset)
    {
        Processor p;
        p.loadPreset(preset);
        require(p.matchingPreset() == preset, "Factory patch did not match applied values");
        p.setNonRealtime(true);
        prepare(p);
        juce::AudioBuffer<float> audio(2, block);
        juce::MidiBuffer sequence, midi;
        const auto play = [&](int note, int time, int length, int velocity)
        {
            sequence.addEvent(juce::MidiMessage::noteOn(1, note, static_cast<juce::uint8>(velocity)), time);
            sequence.addEvent(juce::MidiMessage::noteOff(1, note), time + length);
        };
        if (preset == 0 || preset == 3 || preset == 5)
        {
            for (int i = 0; i < 8; ++i)
                play((preset == 5 ? leadNotes[i] : bassNotes[i] + (preset == 3 ? 12 : 0)),
                     i * 18000, i % 4 == 3 ? 15000 : 10500, i % 3 == 0 ? 118 : 88);
        }
        else
        {
            for (int i = 0; i < 4; ++i)
            {
                const auto stagger = preset == 4 ? i * 4300 : 0;
                play(chord1[i], stagger, 75500 - stagger, 92 + 4 * i);
                play(chord2[i], 81000 + stagger, 72500 - stagger, 86 + 6 * i);
            }
        }
        Stats stats;
        for (int position = 0; position < 6 * rate; position += block)
        {
            midi.addEvents(sequence, position, block, -position);
            p.processBlock(audio, midi);
            stats.add(audio);
            if (writer)
                require(writer->writeFromAudioSampleBuffer(audio, 0, block), "Audition WAV write failed");
        }
        require(stats.rms() > .0007, "Factory preset is inaudible");
        require(stats.stereoDifference > .00015f, "Factory preset produced no stereo effects");
        std::cout << presets[static_cast<std::size_t>(preset)].name
                  << " rms=" << stats.rms() << " peak=" << stats.peak << '\n';
    }
}
void writeEditorPreview(const juce::File& file)
{
    Processor p;
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    require(editor != nullptr && editor->getWidth() > 0, "Editor did not initialize");
    const auto snapshot = editor->createComponentSnapshot(editor->getLocalBounds());
    juce::PNGImageFormat png;
    require(file.deleteFile(), "Could not replace generated editor preview");
    const auto stream = file.createOutputStream();
    require(stream != nullptr && png.writeImageToStream(snapshot, *stream), "Editor preview write failed");
}
}

int main(int argc, char** argv)
{
    try
    {
        juce::ScopedJuceInitialiser_GUI initialiseJuce;
        for (const auto sampleRate : { 44100, 48000, 96000 })
        {
            const auto loud = singleNote(120, sampleRate);
            const auto quiet = singleNote(40, sampleRate);
            require(loud > quiet * 3, "MIDI velocity did not affect amplitude");
        }
        verifyEnvelopeEditors();
        if (argc == 2 && juce::String(argv[1]) == "--envelope-ui")
        {
            std::cout << "Envelope editor verification passed\n";
            return 0;
        }
        checkState();
        verifyAutomation();
        stress();
        if (argc == 3)
            writeEditorPreview(juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]));
        checkPresets(argc >= 2 ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]) : juce::File());
        std::cout << "Lithophone-01 verification passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
