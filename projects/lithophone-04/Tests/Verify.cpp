#include "Processor.h"
#include "Diagnostics.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
using namespace swarm;
constexpr double tau = 2. * std::numbers::pi_v<double>;

void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

Values testValues()
{
    auto values = defaults;
    values[attack] = .01f;
    values[decay] = .03f;
    values[sustain] = .55f;
    values[release] = .05f;
    values[gain] = 0.f;
    values[waveform] = values[compensation] = 0.f;
    return values;
}

double meanOrder(double rate, float strength, float widthInCents = 30.f)
{
    auto values = testValues();
    values[coupling] = strength;
    values[spread] = widthInCents;
    values[coherence] = 0;
    Engine engine;
    engine.prepare(rate, values);
    engine.noteOn(0, 57, .9f);
    double total = 0;
    int count = 0;
    for (int i = 0; i < static_cast<int>(rate * 4.); ++i)
    {
        const auto s = engine.next();
        check(std::isfinite(s.x) && std::isfinite(s.y), "Nonfinite output");
        if (i % 311 == 0 && static_cast<double>(i) > rate * 1.5)
        {
            Frame frame;
            engine.publish();
            check(engine.scope().read(frame) && frame.note == 57, "Invalid scope note");
            check(frame.order >= 0 && frame.order <= 1, "Order out of bounds");
            check(std::abs(std::hypot(frame.mean.x, frame.mean.y) - frame.order) < 1.e-5f, "Invalid mean");
            total += frame.order;
            ++count;
        }
    }
    return total / count;
}

void verifyFreeMotion(double rate)
{
    auto values = testValues();
    values[coupling] = values[coherence] = 0;
    values[spread] = 30;
    Engine engine;
    engine.prepare(rate, values);
    engine.noteOn(0, 69, 1);
    Frame first, later;
    engine.publish();
    check(engine.scope().read(first), "Initial scope read failed");
    const auto samples = static_cast<int>(rate * .014);
    for (int i = 0; i < samples; ++i) engine.next();
    engine.publish();
    check(engine.scope().read(later), "Second scope read failed");
    const auto detune = 440. * std::expm1(30. * std::numbers::ln2_v<double> / 1200.);
    for (int i = 0; i < population; ++i)
    {
        const auto a = first.points[i], b = later.points[i];
        const auto actual = std::atan2(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y);
        const auto expected = tau * detune * quantiles[i] * samples / rate;
        check(std::abs(actual - expected) < .001, "Zero-coupling natural frequency mismatch");
    }
}

void verifyPitchAndEnvelope(double rate)
{
    auto values = testValues();
    values[coupling] = values[spread] = values[width] = 0;
    values[coherence] = 1;
    Engine engine;
    engine.prepare(rate, values);
    engine.noteOn(0, 69, .5f);
    int crossings = 0;
    float previous = 0;
    float early = 0, attackPeak = 0, heldPeak = 0;
    for (int i = 0; i < static_cast<int>(rate * 1.1); ++i)
    {
        const auto s = engine.next().x;
        const auto t = i / rate;
        if (t < .002) early = std::max(early, std::abs(s));
        if (t > .009 && t < .014) attackPeak = std::max(attackPeak, std::abs(s));
        if (t >= .1)
        {
            if (previous < 0 && s >= 0) ++crossings;
            heldPeak = std::max(heldPeak, std::abs(s));
        }
        previous = s;
    }
    check(std::abs(crossings - 440) <= 1, "A4 frequency mismatch");
    check(early < .045f && attackPeak > .15f && std::abs(heldPeak - .09625f) < .003f,
          "Attack, decay, sustain or velocity mismatch");
    engine.control(0, 64, 127);
    engine.noteOff(0, 69);
    for (int i = 0; i < static_cast<int>(rate * .08); ++i) engine.next();
    engine.publish();
    Frame frame;
    check(engine.scope().read(frame) && frame.note == 69, "Pedal failed to sustain");
    engine.control(0, 64, 0);
    for (int i = 0; i < static_cast<int>(rate * .04); ++i) engine.next();
    engine.publish();
    check(engine.scope().read(frame) && frame.note == 69, "Release ended too early");
    for (int i = 0; i < static_cast<int>(rate * .02); ++i) engine.next();
    engine.publish();
    check(engine.scope().read(frame) && frame.note < 0 && engine.next().x == 0, "Release stuck");
}

void set(Processor& processor, Parameter index, float value)
{
    auto* param = processor.state.getParameter(controls[index].id);
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

float stress(double rate, int block, int wave, bool report)
{
    Processor processor;
    set(processor, waveform, static_cast<float>(wave));
    set(processor, gain, 0);
    set(processor, attack, .003f);
    processor.prepareToPlay(rate, block);
    juce::AudioBuffer<float> audio(2, block);
    juce::MidiBuffer midi;
    midi.ensureSize(512);
    for (int i = 0; i < polyphony; ++i)
        midi.addEvent(juce::MidiMessage::noteOn(1, 55 + i * 3, .95f), i % block);
    processor.processBlock(audio, midi);
    std::vector<double> times;
    const auto blocks = static_cast<int>(std::ceil(1.4 * rate / block));
    times.reserve(static_cast<std::size_t>(blocks));
    float peak = 0;
    for (int j = 0; j < blocks; ++j)
    {
        const auto phase = static_cast<float>(j) / static_cast<float>(blocks);
        set(processor, coupling, 1.25f - 1.25f * std::cos(phase * static_cast<float>(tau) * 3));
        set(processor, spread, 60 * phase);
        set(processor, width, 1 - phase);
        midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, j % 128), block / 2);
        // Exercise stealing while all voices are occupied.
        if (j == blocks / 3)
            midi.addEvent(juce::MidiMessage::noteOn(1, 100, .95f), block / 2);
        const auto start = std::chrono::steady_clock::now();
        processor.processBlock(audio, midi);
        times.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < block; ++i)
            {
                const auto sample = audio.getSample(ch, i);
                check(std::isfinite(sample), "Nonfinite block sample");
                peak = std::max(peak, std::abs(sample));
            }
    }
    check(peak > .08f && peak < .98f, "Stress peak outside safe range");
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 123, 0), 0);
    processor.processBlock(audio, midi);
    for (int i = 0; i <= static_cast<int>(rate * .4 / block); ++i) processor.processBlock(audio, midi);
    check(audio.getMagnitude(0, block) == 0, "Stuck voice after all notes off");
    if (report)
    {
        std::sort(times.begin(), times.end());
        const auto deadline = rate * 100. / block;
        std::cout << rate << " Hz / " << block << " samples / 8 voices / wave " << wave << ": p50 "
                  << times[times.size() / 2] * deadline << "%, p99 "
                  << times[times.size() * 99 / 100] * deadline << "%, max "
                  << times.back() * deadline << "%, peak " << peak << '\n';
    }
    return peak;
}

void verifyHostStateAndTiming()
{
    Processor original, restored;
    for (int i = 0; i < static_cast<int>(presets.size()); ++i)
    {
        original.loadPreset(i);
        check(original.matchingPreset() == i, "Factory patch does not round-trip");
    }
    set(original, gain, -4.5f);
    juce::MemoryBlock blob;
    original.getStateInformation(blob);
    restored.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    check(restored.matchingPreset() == -1, "Custom patch identified as factory patch");
    original.prepareToPlay(48000, 257);
    restored.prepareToPlay(48000, 257);
    juce::AudioBuffer<float> a(2, 257), b(2, 257);
    juce::MidiBuffer m, n;
    m.addEvent(juce::MidiMessage::noteOn(1, 60, .9f), 64);
    n = m;
    original.processBlock(a, m);
    restored.processBlock(b, n);
    check(a.getMagnitude(0, 64) == 0 && a.getMagnitude(64, 193) > 0, "Sample position ignored");
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 257; ++i)
            check(a.getSample(ch, i) == b.getSample(ch, i), "State did not restore sample exactly");
}

void verifyPolyphony()
{
    constexpr int rate = 48000;
    constexpr int notes[] { 48, 52, 55, 59, 62, 65, 69, 74, 79 };
    auto values = testValues();
    values[coupling] = values[spread] = values[width] = 0;
    values[coherence] = values[sustain] = 1;
    values[gain] = -16;
    Engine engine;
    engine.prepare(rate, values);
    for (int i = 0; i < polyphony; ++i) engine.noteOn(0, notes[i], .75f);
    const auto analyse = [&]
    {
        std::array<double, std::size(notes)> real {}, imag {};
        for (int i = 0; i < rate / 5; ++i) engine.next();
        for (int i = 0; i < rate; ++i)
        {
            const auto sample = engine.next().x;
            for (std::size_t n = 0; n < std::size(notes); ++n)
            {
                const auto angle = tau * 440. * std::exp2((notes[n] - 69) / 12.) * i / rate;
                real[n] += std::cos(angle) * sample;
                imag[n] += std::sin(angle) * sample;
            }
        }
        std::array<double, std::size(notes)> result {};
        for (std::size_t n = 0; n < result.size(); ++n)
            result[n] = 2. * std::hypot(real[n], imag[n]) / rate;
        return result;
    };
    const auto held = analyse();
    for (int i = 0; i < polyphony; ++i)
        check(held[static_cast<std::size_t>(i)] > .04, "A polyphonic pitch is missing");
    check(held.back() < .003, "Unexpected pitch before voice steal");
    engine.noteOn(0, notes[polyphony], .75f);
    const auto stolen = analyse();
    check(stolen.front() < .003 && stolen.back() > .04, "Voice stealing did not replace oldest note");
    engine.noteOff(0, notes[1]);
    const auto released = analyse();
    check(released[1] < .003 && released[2] > .04, "Individual note-off disturbed another voice");
}

void verifyWheel()
{
    auto values = testValues();
    values[coupling] = values[coherence] = 0;
    values[spread] = 30;
    values[wheelDepth] = 1.5f;
    Engine engine;
    engine.prepare(48000, values);
    engine.noteOn(0, 57, 1);
    for (int i = 0; i < 48000; ++i) engine.next();
    engine.control(0, 1, 127);
    for (int i = 0; i < 96000; ++i) engine.next();
    engine.publish();
    Frame frame;
    check(engine.scope().read(frame) && frame.order > .88f, "CC1 failed to lock an already held note");
    engine.control(0, 1, 0);
    double unlocked = 0;
    for (int sample = 0; sample < 96000; ++sample)
    {
        engine.next();
        if (sample >= 48000 && sample % 480 == 0)
        {
            engine.publish();
            check(engine.scope().read(frame), "Missing scope frame after wheel sweep");
            unlocked += frame.order;
        }
    }
    check(unlocked / 100 < .55, "Returning CC1 failed to unlock a held note");
}

void verifySweep(double rate)
{
    auto values = testValues();
    values[coupling] = values[coherence] = 0;
    values[spread] = 32;
    Engine engine;
    engine.prepare(rate, values);
    engine.noteOn(0, 57, 1);
    const auto length = static_cast<int>(rate * 6);
    Point previous {};
    Frame frame;
    for (int i = 0; i < length; ++i)
    {
        if (i % 47 == 0)
        {
            const auto fraction = static_cast<float>(i) / static_cast<float>(length);
            values[coupling] = std::min(2.5f, 3.5f * fraction);
            engine.setTargets(values);
        }
        const auto point = engine.next();
        check(std::abs(point.x - previous.x) < .04f && std::abs(point.y - previous.y) < .04f,
              "Excessive sample discontinuity in held sweep");
        previous = point;
    }
    engine.publish();
    check(engine.scope().read(frame) && frame.note == 57 && frame.order > .93f, "Held sweep failed to lock");
}

void verifyReference(const juce::File* destination)
{
    std::ofstream csv;
    if (destination != nullptr)
    {
        csv.open(destination->getFullPathName().toStdString());
        check(csv.good(), "Could not open integration diagnostics");
        csv << "rate,note,spread,kappa,stride,mean_order_error,max_order_error,max_phase_chord_error\n";
    }
    Engine reference(1), optimized16(16), optimized32(32);
    auto v = testValues();
    v[coherence] = .13f;
    float largestError = 0;
    for (const auto rate : { 44100., 48000., 96000. })
        for (const auto note : { 24, 57, 84, 108, 127 })
            for (const auto spreadCents : { 0.f, 7.f, 30.f, 60.f })
                for (const auto kappa : { 0.f, .95f, 1.10f, 2.5f })
                {
                    v[coupling] = kappa;
                    v[spread] = spreadCents;
                    for (auto* engine : { &reference, &optimized16, &optimized32 })
                    {
                        engine->prepare(rate, v);
                        engine->noteOn(0, note, .85f);
                    }
                    std::array<float, 2> total {}, maximum {}, phaseMaximum {};
                    const auto samples = static_cast<int>(rate * .065);
                    int frames = 0;
                    for (int i = 0; i < samples; ++i)
                    {
                        reference.next();
                        optimized16.next();
                        optimized32.next();
                        if (i % 64 != 0) continue;
                        Frame ref;
                        reference.publish();
                        check(reference.scope().read(ref), "Reference snapshot unavailable");
                        const std::array engines { &optimized16, &optimized32 };
                        for (std::size_t n = 0; n < engines.size(); ++n)
                        {
                            Frame opt;
                            engines[n]->publish();
                            check(engines[n]->scope().read(opt), "Optimized snapshot unavailable");
                            const auto error = std::abs(ref.order - opt.order);
                            total[n] += error;
                            maximum[n] = std::max(maximum[n], error);
                            for (int phase = 0; phase < population; ++phase)
                                phaseMaximum[n] = std::max(phaseMaximum[n], std::hypot(
                                    ref.points[phase].x - opt.points[phase].x,
                                    ref.points[phase].y - opt.points[phase].y));
                        }
                        ++frames;
                    }
                    largestError = std::max(largestError, maximum[1]);
                    if (maximum[1] >= .055f || phaseMaximum[1] >= .45f)
                        std::cerr << rate << " Hz, note " << note << ", spread " << spreadCents
                                  << ", coupling " << kappa << ", order error " << maximum[1]
                                  << ", chord distance " << phaseMaximum[1] << '\n';
                    check(maximum[1] < .055f && phaseMaximum[1] < .45f, "Integration reference mismatch");
                    if (csv)
                        for (std::size_t n = 0; n < total.size(); ++n)
                            csv << rate << ',' << note << ',' << spreadCents << ',' << kappa << ',' << (n + 1) * 16
                                << ',' << total[n] / frames << ',' << maximum[n] << ',' << phaseMaximum[n] << '\n';
                }
    std::cout << "Maximum short-window order error vs audio-rate reference: " << largestError << '\n';
}

void verifyReferenceSteady(const juce::File& destination)
{
    std::ofstream csv(destination.getFullPathName().toStdString());
    check(csv.good(), "Could not open steady-state integration diagnostics");
    csv << "note,kappa,reference_mean_r,reference_sd_r,optimized_mean_r,optimized_sd_r\n";
    Engine reference(1), optimized;
    auto values = diagnostics::auditionValues();
    for (const auto note : { 36, 57, 84 })
        for (const auto setting : { 0.f, .98f, 2.5f })
        {
            values[coupling] = setting;
            for (auto* engine : { &reference, &optimized })
            {
                engine->prepare(48000, values);
                engine->noteOn(0, note, .8f);
            }
            const int seconds = note == 36 ? 9 : 6;
            const auto expected = diagnostics::measure(reference, 48000 * seconds, 48000 * (seconds - 3));
            const auto actual = diagnostics::measure(optimized, 48000 * seconds, 48000 * (seconds - 3));
            check(std::abs(expected.order - actual.order) < .13f, "Steady-state reference order mismatch");
            csv << note << ',' << setting << ',' << expected.order << ',' << expected.orderDeviation << ','
                << actual.order << ',' << actual.orderDeviation << '\n';
        }
}

void verifyExpressionAndWaves()
{
    auto v = testValues();
    v[coupling] = 0;
    v[spread] = 30;
    v[coherence] = 0;
    v[pressureDepth] = 1.5f;
    Engine baseline, expressed;
    for (auto* engine : { &baseline, &expressed })
    {
        engine->prepare(48000, v);
        engine->noteOn(0, 57, 1);
    }
    expressed.pressure(0, 127);
    const auto free = diagnostics::measure(baseline, 144000, 96000);
    const auto pressed = diagnostics::measure(expressed, 144000, 96000);
    check(pressed.order > .88f && free.order < .35f, "Channel pressure failed to control synchronization");

    v[velocityDepth] = 1.5f;
    expressed.prepare(48000, v);
    expressed.noteOn(1, 57, 1);
    const auto velocity = diagnostics::measure(expressed, 144000, 96000);
    check(velocity.order > .88f, "Velocity failed to control synchronization");

    baseline.prepare(48000, v);
    expressed.prepare(48000, v);
    baseline.noteOn(0, 57, .9f);
    expressed.noteOn(0, 57, .9f);
    v[waveform] = 2;
    expressed.setTargets(v);
    float difference = 0;
    for (int i = 0; i < 48000; ++i)
        difference += std::abs(baseline.next().x - expressed.next().x);
    Frame sineFrame, sawFrame;
    baseline.publish();
    expressed.publish();
    check(baseline.scope().read(sineFrame) && expressed.scope().read(sawFrame)
          && sineFrame.order == sawFrame.order && difference > 10.f, "Waveform altered coupling or failed to change audio");

    v[waveform] = 0;
    v[spread] = 0;
    v[coherence] = .1f;
    v[coupling] = 2.5f;
    v[velocityDepth] = 0;
    expressed.prepare(48000, v);
    expressed.noteOn(0, 57, 1);
    check(diagnostics::measure(expressed, 240000, 192000).order > .95f, "Zero-spread phase lock failed");
}

void verifyWaveBandwidth()
{
    const auto measurePartial = [](int mode, int note)
    {
        auto v = testValues();
        v[attack] = .005f;
        v[sustain] = v[coherence] = 1;
        v[coupling] = v[spread] = v[width] = 0;
        v[waveform] = static_cast<float>(mode);
        Engine engine;
        engine.prepare(48000, v);
        engine.noteOn(0, note, 1);
        const auto hz = 440. * std::exp2((note - 69) / 12.);
        double real = 0, imag = 0;
        for (int i = 0; i < 24000; ++i)
        {
            const auto sample = engine.next().x;
            if (i < 4800) continue;
            const auto window = .5 * (1. - std::cos(tau * (i - 4800) / 19200.));
            const auto angle = tau * 2. * hz * i / 48000.;
            real += std::cos(angle) * sample * window;
            imag += std::sin(angle) * sample * window;
        }
        return std::hypot(real, imag) / 4800.;
    };
    for (const auto mode : { 1, 2 })
    {
        check(measurePartial(mode, 69) > .04, "Rich waveform lost the second harmonic");
        check(measurePartial(mode, 127) < .001, "Second harmonic aliased above Nyquist");
    }
}


}

int main(int argc, char** argv)
{
    try
    {
        for (const auto rate : { 44100., 48000., 96000. })
        {
            verifyPitchAndEnvelope(rate);
            verifyFreeMotion(rate);
            verifySweep(rate);
            const auto free = meanOrder(rate, 0.f);
            const auto crossing = meanOrder(rate, .98f);
            const auto locked = meanOrder(rate, 2.5f);
            check(free < .35 && locked > .93 && crossing > free + .08 && crossing < locked - .08,
                  "Three synchronization regimes were not distinct");
            std::cout << rate << " Hz A3 mean order: " << free << " / " << crossing << " / " << locked << '\n';
            for (const auto block : { 32, 128, 257, 1024 })
                stress(rate, block, 2, block == 128 || block == 32);
        }
        verifyHostStateAndTiming();
        verifyWheel();
        verifyPolyphony();
        verifyExpressionAndWaves();
        verifyWaveBandwidth();
        stress(48000, 128, 0, true);
        stress(48000, 128, 1, true);
        if (argc > 1)
        {
            const auto directory = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);
            check(directory.createDirectory().wasOk(), "Could not create render directory");
            auto reference = directory.getChildFile("integration-error.csv");
            verifyReference(&reference);
            verifyReferenceSteady(directory.getChildFile("integration-steady.csv"));
            diagnostics::render(directory);
            juce::ScopedJuceInitialiser_GUI juce;
            Processor processor;
            processor.loadPreset(2);
            std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
            check(editor != nullptr && editor->getWidth() >= 780, "Editor failed to initialize");
            editor->setSize(900, 620);
            processor.prepareToPlay(48000, 512);
            juce::AudioBuffer<float> audio(2, 512);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 57, .85f), 0);
            for (int i = 0; i < 50; ++i) processor.processBlock(audio, midi);
            juce::Thread::sleep(160);
            juce::Timer::callPendingTimersSynchronously();
            const auto snapshot = editor->createComponentSnapshot(editor->getLocalBounds());
            auto image = directory.getChildFile("SWARM-Editor.png");
            image.deleteFile();
            auto output = image.createOutputStream();
            check(output != nullptr && juce::PNGImageFormat().writeImageToStream(snapshot, *output),
                  "Could not save editor preview");
        }
        if (argc <= 1) verifyReference(nullptr);
        std::cout << "SWARM verification passed\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
