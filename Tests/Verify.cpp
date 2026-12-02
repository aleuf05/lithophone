#include "Processor.h"
#include "Morph.h"
#include "Presets.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
using namespace matter;
constexpr int rate = 48000, block = 128;
using Clock = std::chrono::steady_clock;

void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void set(Processor& p, Param param, float value)
{
    auto* parameter = p.parameters.getParameter(specs[param].id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void prepare(Processor& p, int sampleRate = rate)
{
    p.setRateAndBufferSizeDetails(sampleRate, block);
    p.prepareToPlay(sampleRate, block);
}
void bypassEffects(Processor& p)
{
    set(p, drive, 0); set(p, delayMix, 0); set(p, reverbMix, 0);
}

struct Statistics
{
    float peak = 0, stereo = 0;
    double square = 0;
    int frames = 0;

    void add(const juce::AudioBuffer<float>& audio)
    {
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const auto l = audio.getSample(0, i), r = audio.getSample(1, i);
            require(std::isfinite(l) && std::isfinite(r) && std::abs(l) <= 1 && std::abs(r) <= 1,
                    "Rendered audio was non-finite or exceeded full scale");
            peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
            stereo = std::max(stereo, std::abs(l - r));
            square += static_cast<double>(l) * l + static_cast<double>(r) * r;
        }
        frames += audio.getNumSamples();
    }
    double rms() const { return std::sqrt(square / (2 * frames)); }
};

double velocity(int value)
{
    Processor p;
    p.loadPreset(0);
    bypassEffects(p);
    prepare(p);
    juce::AudioBuffer<float> audio(2, block);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 57, static_cast<juce::uint8>(value)), 53);
    p.processBlock(audio, midi);
    require(audio.getMagnitude(0, 53) == 0, "Note began before its sample offset");
    require(audio.getMagnitude(53, 75) > .0001f, "Strike did not excite the model");
    require(midi.isEmpty(), "Unexpected MIDI output");
    Statistics stats;
    for (int i = 0; i < 36; ++i) { p.processBlock(audio, midi); stats.add(audio); }
    return stats.rms();
}

void morph()
{
    Processor moving, reference;
    for (auto* p : { &moving, &reference })
    {
        p->loadPreset(1);
        bypassEffects(*p);
        set(*p, matterX, .08f);
        set(*p, matterY, .09f);
        set(*p, decay, 13);
        prepare(*p);
    }
    juce::AudioBuffer<float> a(2, block), b(2, block);
    juce::MidiBuffer first, second;
    first.addEvent(juce::MidiMessage::noteOn(1, 48, static_cast<juce::uint8>(123)), 0);
    first.addEvent(juce::MidiMessage::noteOff(1, 48), 64);
    second.addEvents(first, 0, block, 0);
    for (int i = 0; i < 90; ++i)
    {
        moving.processBlock(a, first);
        reference.processBlock(b, second);
    }
    ModalFrame before;
    require(moving.visualisation().read(before) && before.note == 48 && before.energy[0] > 0,
            "Modal telemetry is missing the ringing note");
    set(moving, matterX, 1);
    set(moving, matterY, 1);
    float difference = 0, level = 0, firstDifference = 0;
    for (int n = 0; n < 140; ++n)
    {
        moving.processBlock(a, first);
        reference.processBlock(b, second);
        for (int i = 0; i < block; ++i)
        {
            const auto delta = std::abs(a.getSample(0, i) - b.getSample(0, i));
            if (n == 0 && i < 16) firstDifference = std::max(firstDifference, delta);
            difference = std::max(difference, delta);
            level = std::max(level, std::abs(a.getSample(0, i)));
        }
    }
    ModalFrame after;
    require(moving.visualisation().read(after) && after.note == before.note && after.energy[0] > 0,
            "Morph interrupted the ringing voice");
    require(firstDifference < .004f && difference > .001f && level > .004f,
            "Morph was discontinuous or had no audible effect");
    float maximumShift = 0;
    for (int i = 1; i < 10; ++i)
        maximumShift = std::max(maximumShift, std::abs(after.frequency[i] - before.frequency[i]));
    require(maximumShift > 9, "Morph telemetry frequencies did not move");
    std::cout << "Ringing morph: maximum modal shift " << maximumShift << " Hz, initial audio deviation "
              << firstDifference << ", eventual deviation " << difference << '\n';
}

void state()
{
    Processor first, restored;
    first.loadPreset(9);
    set(first, matterX, .123f);
    set(first, matterY, .875f);
    set(first, feedback, .61f);
    juce::MemoryBlock data;
    first.getStateInformation(data);
    restored.setStateInformation(data.getData(), static_cast<int>(data.getSize()));
    require(first.parameterValues() == restored.parameterValues(), "State recall lost parameter values");
    require(first.getParameters().size() == count, "Missing automation parameters");
    juce::StringArray names;
    for (auto* parameter : first.getParameters())
    {
        require(parameter->isAutomatable(), "A parameter does not support automation");
        names.addIfNotAlreadyThere(parameter->getName(64));
    }
    require(names.size() == count, "Host parameter names are ambiguous");

    restored.setNonRealtime(true);
    prepare(first);
    prepare(restored);
    juce::AudioBuffer<float> a(2, block), b(2, block);
    juce::MidiBuffer midi, copied;
    midi.addEvent(juce::MidiMessage::noteOn(1, 52, static_cast<juce::uint8>(108)), 43);
    copied.addEvents(midi, 0, block, 0);
    for (int i = 0; i < 380; ++i)
    {
        first.processBlock(a, midi);
        restored.processBlock(b, copied);
        for (int channel = 0; channel < 2; ++channel)
            for (int sample = 0; sample < block; ++sample)
                require(a.getSample(channel, sample) == b.getSample(channel, sample),
                        "Offline render changed after state restore");
    }
}

void stress()
{
    for (const int sampleRate : { 44100, 48000, 96000 })
    {
        Processor p;
        p.loadPreset(9);
        set(p, structure, 3);
        set(p, decay, specs[decay].max);
        set(p, force, 1);
        set(p, hardness, 1);
        set(p, brightness, 1);
        set(p, dispersion, 1);
        set(p, coupling, 1);
        set(p, delayMix, specs[delayMix].max);
        set(p, reverbMix, specs[reverbMix].max);
        set(p, feedback, specs[feedback].max);
        set(p, room, 1);
        set(p, master, 0);
        prepare(p, sampleRate);
        juce::AudioBuffer<float> audio(2, block);
        juce::MidiBuffer midi;
        midi.ensureSize(1024);
        for (int i = 0; i < 8; ++i)
            midi.addEvent(juce::MidiMessage::noteOn(1, 35 + i * 2, static_cast<juce::uint8>(125)), i);

        Statistics stats;
        std::vector<double> budget;
        const auto blocks = sampleRate == 48000 ? 12000 : 1600;
        budget.reserve(static_cast<std::size_t>(blocks));
        for (int i = 0; i < blocks; ++i)
        {
            const auto frames = i % 2 == 0 ? 64 : block;
            audio.setSize(2, frames, false, false, true);
            if (i % 119 == 0)
            {
                const auto direction = (i / 119) % 2 == 0 ? 1.0f : 0.0f;
                set(p, material, direction); set(p, geometry, 1 - direction);
                set(p, inharmonicity, direction); set(p, disorder, 1 - direction);
                set(p, matterX, direction); set(p, matterY, 1 - direction);
                set(p, drive, direction * specs[drive].max);
                set(p, structure, static_cast<float>((i / 119) % 7));
                if (i > 0) midi.addEvent(juce::MidiMessage::noteOn(
                    1, 41 + (i / 119) % 28, static_cast<juce::uint8>(114)), 31);
            }
            const auto began = Clock::now();
            p.processBlock(audio, midi);
            budget.push_back(std::chrono::duration<double>(Clock::now() - began).count() * sampleRate / frames);
            stats.add(audio);
            if (i > 180) require(audio.getMagnitude(0, frames) > .000001f, "Silent block during held polyphony");
        }
        std::sort(budget.begin(), budget.end());
        const auto p99 = budget[budget.size() * 99 / 100];
        require(stats.peak > .01f && stats.stereo > .001f, "Stress test did not produce stereo audio");
        require(p99 < 1, "99th percentile exceeded the audio block deadline");
        midi.addEvent(juce::MidiMessage::allSoundOff(1), 0);
        p.processBlock(audio, midi);
        p.reset();
        p.processBlock(audio, midi);
        require(audio.getMagnitude(0, audio.getNumSamples()) < 1.0e-6f, "Reset did not clear output");
        std::cout << "Stress " << sampleRate << " Hz: peak " << stats.peak << ", p99 "
                  << p99 * 100 << "%, max " << budget.back() * 100 << "% of block deadline\n";
    }
}

juce::File output(int argc, char** argv, int index)
{
    return argc > index ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[index]) : juce::File();
}

void audition(const juce::File& path)
{
    std::unique_ptr<juce::AudioFormatWriter> writer;
    if (path != juce::File())
    {
        require(path.deleteFile(), "Could not replace audition file");
        std::unique_ptr<juce::OutputStream> stream = path.createOutputStream();
        juce::WavAudioFormat wav;
        writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions()
            .withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
        require(writer != nullptr, "Could not write audition WAV");
    }
    constexpr std::array melody { 48, 55, 60, 62, 67, 63, 60, 55 };
    for (int index = 0; index < static_cast<int>(presets.size()); ++index)
    {
        Processor p;
        p.loadPreset(index);
        require(p.matchingPreset() == index, "Preset failed to apply");
        p.setNonRealtime(true);
        prepare(p);
        juce::AudioBuffer<float> audio(2, block);
        juce::MidiBuffer sequence, midi;
        const auto schedule = [&](int note, int velocityValue, int start, int durationFrames)
        {
            sequence.addEvent(juce::MidiMessage::noteOn(1, note, static_cast<juce::uint8>(velocityValue)), start);
            sequence.addEvent(juce::MidiMessage::noteOff(1, note), start + durationFrames);
        };
        if (index == 5 || index == 7 || index == 9)
        {
            schedule(43 + index, 107, 0, 145000);
            schedule(50 + index, 93, 22000, 131000);
            schedule(55 + index, 89, 60000, 101000);
        }
        else
        {
            for (int i = 0; i < static_cast<int>(melody.size()); ++i)
                schedule(melody[static_cast<std::size_t>(i)] + (index == 2 || index == 4 ? 12 : 0),
                         i % 3 == 0 ? 119 : 86, i * 18800, 8000);
        }
        Statistics stats;
        for (int frame = 0; frame < rate * 5; frame += block)
        {
            if (frame == 89856 && index >= 7)
            {
                set(p, matterX, .9f);
                set(p, matterY, .8f);
            }
            midi.addEvents(sequence, frame, block, -frame);
            p.processBlock(audio, midi);
            stats.add(audio);
            if (writer) require(writer->writeFromAudioSampleBuffer(audio, 0, block), "WAV write failed");
        }
        require(stats.rms() > .0004 && stats.stereo > .0004f, "Patch was silent or lacked stereo output");
        std::cout << presets[static_cast<std::size_t>(index)].name << " rms " << stats.rms()
                  << ", peak " << stats.peak << '\n';
    }
}

void editorPreview(const juce::File& path)
{
    if (path == juce::File()) return;
    Processor p;
    p.loadPreset(1);
    prepare(p);
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio(2, block);
    midi.addEvent(juce::MidiMessage::noteOn(1, 42, static_cast<juce::uint8>(127)), 0);
    for (int n = 0; n < 25; ++n) p.processBlock(audio, midi);
    juce::Thread::sleep(55);
    juce::Timer::callPendingTimersSynchronously();
    const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
    require(path.deleteFile(), "Could not replace preview");
    auto stream = path.createOutputStream();
    juce::PNGImageFormat png;
    require(stream != nullptr && image.isValid() && png.writeImageToStream(image, *stream), "Editor preview failed");
}
}

int main(int argc, char** argv)
{
    try
    {
        juce::ScopedJuceInitialiser_GUI juce;
        if (argc >= 2 && juce::String(argv[1]) == "--morph")
        {
            verifyMatterSurface(output(argc, argv, 2));
            return 0;
        }
        require(velocity(118) > velocity(42) * 3, "MIDI velocity did not change energy");
        morph();
        state();
        stress();
        audition(output(argc, argv, 1));
        editorPreview(output(argc, argv, 2));
        std::cout << "Resonant Matter verification passed\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
