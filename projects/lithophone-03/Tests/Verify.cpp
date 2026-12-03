#include "Processor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
using namespace deo;
constexpr int rate = 48000, block = 128;
using Clock = std::chrono::steady_clock;

void require(bool success, const char* message)
{
    if (!success) throw std::runtime_error(message);
}
void set(Processor& p, const char* id, float value)
{
    auto* parameter = p.state.getParameter(id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}
float get(Processor& p, const char* id)
{
    return p.state.getRawParameterValue(id)->load();
}
void prepare(Processor& p, int sampleRate = rate)
{
    p.setRateAndBufferSizeDetails(sampleRate, block);
    p.prepareToPlay(sampleRate, block);
}
void note(juce::MidiBuffer& midi, int pitch, int at = 0, int channel = 1)
{
    midi.addEvent(juce::MidiMessage::noteOn(channel, pitch, static_cast<juce::uint8>(100)), at);
}

void footage()
{
    for (const auto sr : {44100, 48000, 96000})
    {
        for (std::size_t r = 0; r < rankCount; ++r)
        {
            Processor p;
            for (std::size_t i = 0; i < rankCount; ++i) set(p, ranks[i].id, i == r ? 8.f : 0.f);
            set(p, toneId, 1);
            prepare(p, sr);
            juce::AudioBuffer<float> audio(2, block);
            juce::MidiBuffer midi;
            note(midi, 57, 63);
            p.processBlock(audio, midi);
            require(audio.getMagnitude(0, 63) == 0 && audio.getMagnitude(64, 64) > .0001f,
                    "MIDI note sample offset or onset failed");
            require(midi.isEmpty(), "Organ unexpectedly emitted MIDI");
            int crossings = 0;
            float previous = audio.getSample(0, block - 1);
            for (int n = 0; n < 130; ++n)
            {
                p.processBlock(audio, midi);
                for (int i = 0; i < block; ++i)
                {
                    const auto value = audio.getSample(0, i);
                    if (value > 0 && previous <= 0) ++crossings;
                    previous = value;
                }
            }
            const auto measured = static_cast<float>(crossings * sr) / (130 * block);
            require(std::abs(measured - 220 * ranks[r].ratio) <= static_cast<float>(sr) / (130 * block) + .1f,
                    "A rank did not match its drawbar footage");
        }
    }

    Processor p;
    for (std::size_t i = 0; i < rankCount; ++i) set(p, ranks[i].id, i == rankCount - 1 ? 8.f : 0.f);
    prepare(p, 44100);
    juce::AudioBuffer<float> audio(2, block);
    juce::MidiBuffer midi;
    note(midi, 127);
    for (int i = 0; i < 30; ++i) p.processBlock(audio, midi);
    require(audio.getMagnitude(0, block) == 0, "Ultrasonic sine rank aliased");
}

void smoothingAndNotes()
{
    Processor p;
    for (const auto& rank : ranks) set(p, rank.id, 0);
    prepare(p);
    juce::AudioBuffer<float> audio(2, block);
    juce::MidiBuffer midi;
    note(midi, 60);
    p.processBlock(audio, midi);
    require(audio.getMagnitude(0, block) == 0, "Zero drawbars should sound silent");
    set(p, ranks[2].id, 8);
    p.processBlock(audio, midi);
    const auto early = audio.getMagnitude(0, block);
    for (int n = 0; n < 20; ++n) p.processBlock(audio, midi);
    const auto settled = audio.getMagnitude(0, block);
    require(early > 0 && early < settled * .30f && settled > .02f,
            "Drawbar did not ramp while the note was held");
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
    midi.addEvent(juce::MidiMessage::noteOff(1, 60), 13);
    for (int n = 0; n < 16; ++n) p.processBlock(audio, midi);
    require(audio.getMagnitude(0, block) > .02f, "Sustain did not hold the released key");
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);
    for (int n = 0; n < 30; ++n) p.processBlock(audio, midi);
    require(audio.getMagnitude(0, block) < 1.0e-6f, "Note remained active after pedal release");
}

void state()
{
    Processor original, restored;
    require(original.getParameters().size() == 11, "Unexpected parameter count");
    for (auto* parameter : original.getParameters()) require(parameter->isAutomatable(), "Missing automation");
    for (int patch = 0; patch < static_cast<int>(registrations.size()); ++patch)
    {
        original.loadRegistration(patch);
        require(original.matchingRegistration() == patch, "Factory registration failed");
    }
    original.loadRegistration(2);
    set(original, ranks[7].id, 5);
    set(original, volumeId, .43f);
    require(original.matchingRegistration() == -1, "Custom registration not recognised");
    juce::MemoryBlock blob;
    original.getStateInformation(blob);
    require(blob.getSize() > 0, "Empty host state");
    restored.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    for (const auto& rank : ranks) require(get(original, rank.id) == get(restored, rank.id), "Drawbar restore failed");
    require(get(original, toneId) == get(restored, toneId) && get(original, volumeId) == get(restored, volumeId),
            "Master controls did not restore");
    prepare(original);
    prepare(restored);
    restored.setNonRealtime(true);
    juce::AudioBuffer<float> a(2, block), b(2, block);
    juce::MidiBuffer first, second;
    note(first, 48, 17);
    note(first, 55, 39);
    note(first, 62, 89);
    second.addEvents(first, 0, block, 0);
    for (int n = 0; n < 120; ++n)
    {
        original.processBlock(a, first);
        restored.processBlock(b, second);
        for (int i = 0; i < block; ++i)
            require(a.getSample(0, i) == b.getSample(0, i), "Render changed after state restore");
    }
}

void stress()
{
    Processor p;
    p.loadRegistration(4);
    set(p, volumeId, 1);
    prepare(p);
    juce::AudioBuffer<float> audio(2, block);
    juce::MidiBuffer midi;
    midi.ensureSize(4096);
    for (int n = 0; n < Organ::polyphony; ++n) note(midi, 30 + n, n, n % 2 + 1);
    std::vector<double> times;
    constexpr int iterations = 7500;
    times.reserve(iterations);
    float peak = 0;
    for (int n = 0; n < iterations; ++n)
    {
        const auto frames = n % 2 == 0 ? 64 : block;
        audio.setSize(2, frames, false, false, true);
        if (n > 0 && n % 93 == 0)
        {
            set(p, ranks[static_cast<std::size_t>(n / 93) % rankCount].id, n % 2 == 0 ? 8.f : 1.f);
            set(p, volumeId, n % 2 == 0 ? 1.f : .45f);
            set(p, toneId, n % 2 == 0 ? .92f : .32f);
            note(midi, 61 + (n / 93) % 21, 31);
        }
        const auto start = Clock::now();
        p.processBlock(audio, midi);
        times.push_back(std::chrono::duration<double>(Clock::now() - start).count() * rate / frames);
        for (int i = 0; i < frames; ++i)
        {
            const auto value = audio.getSample(0, i);
            require(std::isfinite(value) && std::abs(value) < 1 && value == audio.getSample(1, i),
                    "Dense automation produced invalid output");
            peak = std::max(peak, std::abs(value));
        }
        if (n > 5) require(audio.getMagnitude(0, frames) > .001f, "Polyphonic playback went silent");
    }
    std::sort(times.begin(), times.end());
    const auto p99 = times[times.size() * 99 / 100];
    std::cout << "32 voices, 48 kHz: peak " << peak << ", p99 " << p99 * 100
              << "% of deadline, max " << times.back() * 100 << "%\n";
    require(p99 < 1, "Render exceeded the real-time budget at p99");
    midi.addEvent(juce::MidiMessage::allNotesOff(1), 0);
    midi.addEvent(juce::MidiMessage::allSoundOff(2), 1);
    for (int n = 0; n < 48; ++n) p.processBlock(audio, midi);
    require(audio.getMagnitude(0, audio.getNumSamples()) < 1.0e-6f, "Stuck note after MIDI panic");
}

juce::File output(int argc, char** argv, int index)
{
    return argc > index ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[index]) : juce::File();
}

void audition(const juce::File& path)
{
    if (path == juce::File()) return;
    require(path.deleteFile(), "Could not replace audition WAV");
    std::unique_ptr<juce::OutputStream> stream = path.createOutputStream();
    juce::WavAudioFormat format;
    auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions()
        .withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
    require(writer != nullptr, "Cannot write audition WAV");

    for (int r = 0; r < static_cast<int>(registrations.size()); ++r)
    {
        Processor p;
        p.loadRegistration(r);
        prepare(p);
        juce::AudioBuffer<float> audio(2, block);
        juce::MidiBuffer sequence, midi;
        constexpr std::array chords { std::array {47, 54, 62, 69}, std::array {52, 59, 64, 68} };
        for (int chord = 0; chord < 2; ++chord)
            for (int strike = 0; strike < 3; ++strike)
                for (const auto pitch : chords[chord])
                {
                    const auto at = chord * 72000 + strike * 21000;
                    note(sequence, pitch, at);
                    sequence.addEvent(juce::MidiMessage::noteOff(1, pitch), at + (strike == 2 ? 19000 : 9000));
                }
        for (int offset = 0; offset < 4 * rate; offset += block)
        {
            midi.addEvents(sequence, offset, block, -offset);
            p.processBlock(audio, midi);
            require(writer->writeFromAudioSampleBuffer(audio, 0, block), "Audition write failed");
        }
    }
}

juce::Component* findControl(juce::Component& root, const juce::String& name)
{
    if (root.getName() == name) return &root;
    for (auto* child : root.getChildren())
        if (auto* match = findControl(*child, name)) return match;
    return nullptr;
}

void editor(const juce::File& path)
{
    Processor p;
    auto interface = std::unique_ptr<juce::AudioProcessorEditor>(p.createEditor());
    require(interface != nullptr, "Editor creation failed");
    auto* bar = findControl(*interface, "8 foot drawbar");
    require(bar != nullptr, "Drawbar control missing");
    set(p, ranks[2].id, 3);
    require(bar->getTitle().endsWith("3"), "Host value did not update the drawbar");
    require(bar->keyPressed(juce::KeyPress(juce::KeyPress::downKey)) && get(p, ranks[2].id) == 4,
            "Drawbar keyboard gesture did not update the organ");
    const auto timestamp = juce::Time::getCurrentTime();
    const auto mouse = juce::Desktop::getInstance().getMainMouseSource();
    const auto event = [&](float y, bool down, bool dragged)
    {
        return juce::MouseEvent(mouse, {37, y},
            juce::ModifierKeys(down ? juce::ModifierKeys::leftButtonModifier : 0),
            0, 0, 0, 0, 0, bar, bar, timestamp, {37, 128}, timestamp, 1, dragged);
    };
    bar->mouseDown(event(128, true, false));
    bar->mouseDrag(event(200, true, true));
    bar->mouseUp(event(200, false, true));
    require(get(p, ranks[2].id) == 8, "Pulling the drawbar did not update the parameter");
    p.loadRegistration(0);
    const auto initial = interface->getBounds();
    interface->setSize(702, 399);
    require(interface->createComponentSnapshot(interface->getLocalBounds()).isValid(), "Resize failed");
    interface->setSize(initial.getWidth(), initial.getHeight());
    if (path == juce::File()) return;
    require(path.deleteFile(), "Could not replace editor screenshot");
    const auto stream = path.createOutputStream();
    juce::PNGImageFormat png;
    require(stream && png.writeImageToStream(interface->createComponentSnapshot(interface->getLocalBounds()), *stream),
            "Editor screenshot write failed");
}
}

int main(int argc, char** argv)
{
    try
    {
        juce::ScopedJuceInitialiser_GUI initialiser;
        footage();
        smoothingAndNotes();
        state();
        stress();
        audition(output(argc, argv, 1));
        editor(output(argc, argv, 2));
        std::cout << "Drawbar Everything Organ verification passed\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
