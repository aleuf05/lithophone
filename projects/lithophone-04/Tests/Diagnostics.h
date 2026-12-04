#pragma once
#include "Swarm.h"
#include <fstream>
#include <juce_audio_formats/juce_audio_formats.h>

namespace diagnostics
{
using namespace swarm;

struct Observation
{
    float order = 0, orderDeviation = 0, rms = 0, peak = 0;
};

inline Observation measure(Engine& engine, int samples, int skip)
{
    double order = 0, squaredOrder = 0, energy = 0;
    float peak = 0;
    int count = 0;
    for (int i = 0; i < samples; ++i)
    {
        const auto point = engine.next();
        if (i < skip) continue;
        if (!std::isfinite(point.x) || !std::isfinite(point.y))
            throw std::runtime_error("Nonfinite diagnostic sample");
        energy += .5 * (point.x * point.x + point.y * point.y);
        peak = std::max({ peak, std::abs(point.x), std::abs(point.y) });
        if (i % 240 == 0)
        {
            Frame frame;
            engine.publish();
            if (!engine.scope().read(frame)) throw std::runtime_error("Diagnostic snapshot unavailable");
            order += frame.order;
            squaredOrder += frame.order * frame.order;
            ++count;
        }
    }
    const auto mean = order / count;
    return { static_cast<float>(mean), static_cast<float>(std::sqrt(std::max(0., squaredOrder / count - mean * mean))),
             static_cast<float>(std::sqrt(energy / (samples - skip))), peak };
}

inline Values auditionValues()
{
    auto values = defaults;
    values[coherence] = .03f;
    values[spread] = 30;
    values[attack] = .065f;
    values[decay] = .35f;
    values[sustain] = .9f;
    values[release] = .6f;
    values[gain] = -8;
    values[compensation] = 1;
    return values;
}

inline void matrix(const juce::File& file, const juce::File& orderFile)
{
    std::ofstream levels(file.getFullPathName().toStdString());
    std::ofstream orders(orderFile.getFullPathName().toStdString());
    if (!levels || !orders) throw std::runtime_error("Could not create diagnostic tables");
    levels << "wave,width,compensation,direction,kappa,mean_r,sd_r,rms,peak\n";
    orders << "midi_note,spread_cents,kappa,mean_r,sd_r\n";
    auto v = auditionValues();
    constexpr int rate = 48000;
    Engine engine;
    for (const auto note : { 36, 48, 60, 72, 84 })
        for (const auto k : { 0.f, .70f, .84f, .92f, .98f, 1.f, 1.04f, 1.12f, 1.4f, 2.5f })
        {
            v[coupling] = k;
            v[waveform] = 0;
            engine.prepare(rate, v);
            engine.noteOn(0, note, .8f);
            // Use a longer window for bass notes so that settling is comparable over octaves.
            const auto seconds = note == 36 ? 9 : note == 48 ? 6 : 4;
            const auto m = measure(engine, seconds * rate, (seconds - 2) * rate);
            orders << note << ',' << v[spread] << ',' << k << ',' << m.order << ',' << m.orderDeviation << '\n';
        }

    constexpr std::array sweep { 0.f, .6f, .9f, 1.f, 1.15f, 1.5f, 2.5f };
    for (int wave = 0; wave < 3; ++wave)
        for (const auto stereo : { 0.f, .5f, 1.f })
            for (const auto strength : { 0.f, 1.f })
            {
                v[waveform] = static_cast<float>(wave);
                v[width] = stereo;
                v[compensation] = strength;
                v[coupling] = 0;
                engine.prepare(rate, v);
                engine.noteOn(0, 57, .8f);
                for (const auto sign : { 1, -1 })
                    for (std::size_t i = 0; i < sweep.size(); ++i)
                    {
                        v[coupling] = sign > 0 ? sweep[i] : sweep[sweep.size() - 1 - i];
                        engine.setTargets(v);
                        const auto m = measure(engine, rate * 2, rate);
                        levels << wave << ',' << stereo << ',' << strength << ',' << sign << ',' << v[coupling]
                               << ',' << m.order << ',' << m.orderDeviation << ',' << m.rms << ',' << m.peak << '\n';
                    }
            }
}

enum class Gesture { staticChord, slowSweep, fastSweep, intermediate };

inline void bounce(const juce::File& file, int wave, float setting, Gesture gesture)
{
    constexpr int rate = 48000, block = 128;
    auto values = auditionValues();
    values[coupling] = setting;
    values[waveform] = static_cast<float>(wave);
    Engine engine;
    engine.prepare(rate, values);
    const auto seconds = gesture == Gesture::intermediate ? 24 : gesture == Gesture::slowSweep ? 18 : 8;
    const auto chord = gesture == Gesture::staticChord || gesture == Gesture::intermediate;
    constexpr std::array notes { 45, 52, 57, 60 };
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    juce::WavAudioFormat format;
    auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions()
        .withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
    if (writer == nullptr) throw std::runtime_error("Could not create render");
    juce::AudioBuffer<float> audio(2, block);
    for (int start = 0; start < seconds * rate; start += block)
    {
        const auto t = static_cast<float>(start) / rate;
        if (gesture == Gesture::slowSweep)
            values[coupling] = std::clamp(std::min((t - 1.f) / 5.f, (16.f - t) / 5.f), 0.f, 1.f) * 2.5f;
        else if (gesture == Gesture::fastSweep)
            values[coupling] = t >= 2.f && t < 5.f ? 2.5f : 0.f;
        engine.setTargets(values);
        for (int j = 0; j < block; ++j)
        {
            const auto i = start + j;
            if (chord)
                for (std::size_t n = 0; n < notes.size(); ++n)
                {
                    if (i == rate / 4 + static_cast<int>(n) * rate / 13) engine.noteOn(0, notes[n], .82f);
                    if (i == (seconds - 1) * rate) engine.noteOff(0, notes[n]);
                }
            else
            {
                if (i == rate / 4) engine.noteOn(0, 57, .82f);
                if (i == (seconds - 1) * rate) engine.noteOff(0, 57);
            }
            const auto sample = engine.next();
            audio.setSample(0, j, sample.x);
            audio.setSample(1, j, sample.y);
        }
        if (!writer->writeFromAudioSampleBuffer(audio, 0, block))
            throw std::runtime_error("Could not write render");
    }
}

inline void render(const juce::File& directory)
{
    using G = Gesture;
    bounce(directory.getChildFile("01-Dispersed-Harmonic.wav"), 1, 0, G::staticChord);
    bounce(directory.getChildFile("02-Intermediate-Saw.wav"), 2, .98f, G::intermediate);
    bounce(directory.getChildFile("03-Synchronized-Harmonic.wav"), 1, 2.5f, G::staticChord);
    bounce(directory.getChildFile("04-Held-Slow-Sweep.wav"), 1, 0, G::slowSweep);
    bounce(directory.getChildFile("05-Held-Fast-Gestures.wav"), 2, 0, G::fastSweep);
    bounce(directory.getChildFile("06-Sustained-Sine.wav"), 0, 2.5f, G::staticChord);
    bounce(directory.getChildFile("07-Sustained-Saw.wav"), 2, 2.5f, G::staticChord);
    matrix(directory.getChildFile("levels.csv"), directory.getChildFile("order-by-octave.csv"));
}
}
