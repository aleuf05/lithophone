#include "Morph.h"
#include "Processor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace matter;
using Audio = juce::AudioBuffer<float>;
constexpr int rate = 48000, block = 128;
constexpr int fftOrder = 13, fftSize = 1 << fftOrder;
constexpr int seconds = 5;

struct Point
{
    const char* name;
    float x, y;
};

constexpr std::array positions {
    Point { "01-soft-ordered", 0, 0 }, Point { "02-rigid-ordered", 1, 0 },
    Point { "03-soft-irregular", 0, 1 }, Point { "04-rigid-irregular", 1, 1 },
    Point { "05-center", .5f, .5f }, Point { "06-ordered-edge", .5f, 0 },
    Point { "07-rigid-edge", 1, .5f }, Point { "08-irregular-edge", .5f, 1 },
    Point { "09-soft-edge", 0, .5f }
};

void require(bool success, const char* message)
{
    if (!success) throw std::runtime_error(message);
}

void set(Processor& p, Param parameter, float value)
{
    auto* control = p.parameters.getParameter(specs[parameter].id);
    control->setValueNotifyingHost(control->convertTo0to1(value));
}

void prepare(Processor& p, float kind, const Point& point, bool sweep)
{
    p.setNonRealtime(true);
    set(p, structure, 1);
    set(p, excitation, kind);
    set(p, force, .69f);
    set(p, hardness, .51f);
    set(p, position, .29f);
    set(p, duration, sweep && kind == 2 ? 68.0f : 6.0f);
    set(p, decay, sweep ? 13.0f : 2.9f);
    set(p, material, .50f);
    set(p, brightness, .50f);
    set(p, coupling, .24f);
    set(p, geometry, .50f);
    set(p, inharmonicity, .04f);
    set(p, disorder, .05f);
    set(p, dispersion, .92f);
    set(p, drive, 0);
    set(p, delayMix, 0);
    set(p, reverbMix, 0);
    set(p, master, -6);
    set(p, matterX, point.x);
    set(p, matterY, point.y);
    p.setRateAndBufferSizeDetails(rate, block);
    p.prepareToPlay(rate, block);
}

void schedule(juce::MidiBuffer& midi, int note, int velocity, float onset, float length)
{
    midi.addEvent(juce::MidiMessage::noteOn(1, note, static_cast<juce::uint8>(velocity)),
                  juce::roundToInt(onset * rate));
    midi.addEvent(juce::MidiMessage::noteOff(1, note), juce::roundToInt((onset + length) * rate));
}

Audio render(const Point& point, bool sweep = false, float kind = 0)
{
    Processor p;
    prepare(p, kind, point, sweep);
    juce::MidiBuffer sequence, midi;
    if (sweep)
        schedule(sequence, 45, 116, 0, kind == 2 ? 4.7f : .05f);
    else
    {
        schedule(sequence, 45, 108, 0, .11f);
        schedule(sequence, 52, 92, .90f, .09f);
        schedule(sequence, 57, 110, 1.25f, .09f);
        schedule(sequence, 60, 92, 1.60f, .09f);
        schedule(sequence, 45, 104, 2.12f, .10f);
        schedule(sequence, 57, 94, 2.12f, .10f);
        schedule(sequence, 64, 80, 2.12f, .10f);
    }

    Audio chunk(2, block), result(2, rate * seconds);
    constexpr std::array path {
        Point { "", 0, 0 }, Point { "", 1, 0 }, Point { "", 1, 1 },
        Point { "", 0, 1 }, Point { "", 0, 0 }
    };
    for (int offset = 0; offset < result.getNumSamples(); offset += block)
    {
        if (sweep)
        {
            // Traverse the entire perimeter. Hold each corner briefly for the ear.
            const auto phase = std::clamp((static_cast<float>(offset) / rate - .22f) / 1.04f, 0.0f, 4.0f);
            const auto segment = std::min(static_cast<int>(phase), 3);
            const auto progress = std::clamp((phase - static_cast<float>(segment) - .10f) / .78f, 0.0f, 1.0f);
            const auto shape = progress * progress * (3 - 2 * progress);
            set(p, matterX, std::lerp(path[segment].x, path[segment + 1].x, shape));
            set(p, matterY, std::lerp(path[segment].y, path[segment + 1].y, shape));
        }
        midi.addEvents(sequence, offset, block, -offset);
        p.processBlock(chunk, midi);
        for (int channel = 0; channel < 2; ++channel)
            result.copyFrom(channel, offset, chunk, channel, 0, block);
    }
    ModalFrame frame;
    if (!sweep)
    {
        // The first rendered note is representative. Inspect the fundamental on a
        // fresh trigger with the same body settings, independently of output levels.
        p.reset();
        midi.addEvent(juce::MidiMessage::noteOn(1, 45, static_cast<juce::uint8>(103)), 0);
        for (int i = 0; i < 10; ++i) p.processBlock(chunk, midi);
        require(p.visualisation().read(frame) && frame.note == 45
                && std::abs(frame.frequency[0] - 110) < .02f, "Matter changed the pitch anchor");
    }
    return result;
}

float rms(const Audio& audio, float start, float length)
{
    const int offset = juce::roundToInt(start * rate);
    const int frames = juce::roundToInt(length * rate);
    return std::sqrt((std::pow(audio.getRMSLevel(0, offset, frames), 2.0f)
                    + std::pow(audio.getRMSLevel(1, offset, frames), 2.0f)) * .5f);
}

struct Spectrum
{
    std::array<float, fftSize / 2> bins {};
    float centroid = 0, earlyDb = 0, tailDb = 0, sideDb = 0;
};

Spectrum measure(const Audio& audio)
{
    juce::dsp::FFT fft(fftOrder);
    std::array<float, fftSize * 2> samples {};
    constexpr int start = 320;
    for (int i = 0; i < fftSize; ++i)
    {
        const auto window = .5f - .5f * std::cos(2 * pi * static_cast<float>(i) / fftSize);
        samples[i] = .5f * (audio.getSample(0, i + start) + audio.getSample(1, i + start)) * window;
    }
    fft.performFrequencyOnlyForwardTransform(samples.data(), true);
    Spectrum stats;
    double total = 0;
    for (int i = 1; i < fftSize / 2; ++i)
    {
        stats.bins[i] = samples[i] * samples[i];
        total += stats.bins[i];
    }
    require(total > 0, "Empty spectrum in audition");
    for (int i = 1; i < fftSize / 2; ++i)
    {
        stats.bins[i] = static_cast<float>(stats.bins[i] / total);
        stats.centroid += stats.bins[i] * static_cast<float>(i) * rate / fftSize;
    }
    const auto early = rms(audio, .006f, .16f);
    stats.earlyDb = juce::Decibels::gainToDecibels(early, -120.0f);
    stats.tailDb = juce::Decibels::gainToDecibels(rms(audio, .48f, .27f) / early, -120.0f);
    double side = 0, mid = 0;
    for (int i = start; i < start + fftSize; ++i)
    {
        const auto a = audio.getSample(0, i), b = audio.getSample(1, i);
        side += (a - b) * (a - b);
        mid += (a + b) * (a + b);
    }
    stats.sideDb = 10 * std::log10(static_cast<float>(side / mid) + 1.0e-12f);
    return stats;
}

float spectralDistance(const Spectrum& first, const Spectrum& second)
{
    // Hellinger distance of power-normalized FFT bins, 0 identical and 1 disjoint.
    float distance = 0;
    for (std::size_t i = 0; i < first.bins.size(); ++i)
    {
        const auto difference = std::sqrt(first.bins[i]) - std::sqrt(second.bins[i]);
        distance += difference * difference;
    }
    return std::sqrt(.5f * distance);
}

void append(juce::AudioFormatWriter& writer, const Audio& audio)
{
    require(writer.writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()), "Could not write audition audio");
}

std::unique_ptr<juce::AudioFormatWriter> wav(const juce::File& path)
{
    require(path.deleteFile(), "Could not replace the generated WAV");
    std::unique_ptr<juce::OutputStream> stream = path.createOutputStream();
    juce::WavAudioFormat format;
    auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions()
        .withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
    require(writer != nullptr, "Could not open audition WAV");
    return writer;
}
}

void verifyMatterSurface(const juce::File& directory)
{
    std::unique_ptr<juce::AudioFormatWriter> sequence;
    if (directory != juce::File())
    {
        require(directory.createDirectory().wasOk(), "Could not create audition directory");
        sequence = wav(directory.getChildFile("Matter-nine-positions.wav"));
    }

    std::array<Spectrum, positions.size()> stats;
    float quietest = 100, loudest = -100;
    for (std::size_t i = 0; i < positions.size(); ++i)
    {
        const auto& point = positions[i];
        const auto audio = render(point);
        const auto& s = stats[i] = measure(audio);
        quietest = std::min(quietest, s.earlyDb);
        loudest = std::max(loudest, s.earlyDb);
        std::cout << point.name << " centroid=" << s.centroid << "Hz early=" << s.earlyDb
                  << "dBFS tail/early=" << s.tailDb << "dB side/mid=" << s.sideDb << "dB\n";
        if (sequence)
        {
            append(*sequence, audio);
            append(*wav(directory.getChildFile(juce::String(point.name) + ".wav")), audio);
        }
    }

    float closest = 1;
    for (int a = 0; a < 4; ++a)
        for (int b = a + 1; b < 4; ++b)
        {
            const auto distance = spectralDistance(stats[a], stats[b]);
            closest = std::min(closest, distance);
            std::cout << "Corner " << a + 1 << " vs " << b + 1 << ": spectral distance " << distance << '\n';
        }
    require(closest > .45f, "Two corners are too similar");
    require(loudest - quietest < 6.0f, "Corner loudness spread is too large");
    require(stats[1].tailDb > stats[0].tailDb + 6 && stats[3].tailDb > stats[2].tailDb + 12,
            "The rigid and soft corners do not ring differently enough");
    require(stats[3].sideDb > stats[0].sideDb + 14, "Dispersion does not follow the surface");

    const auto strike = render(positions[0], true), bow = render(positions[0], true, 2);
    for (const auto* audio : { &strike, &bow })
        for (int channel = 0; channel < 2; ++channel)
        {
            const auto* signal = audio->getReadPointer(channel);
            for (int i = 1; i < audio->getNumSamples(); ++i)
                require(std::isfinite(signal[i]) && std::abs(signal[i]) <= 1
                        && std::abs(signal[i] - signal[i - 1]) < .45f, "Unstable or discontinuous sweep");
        }
    require(rms(strike, .90f, .12f) > .0006f && rms(bow, 3.8f, .2f) > .001f,
            "A sweep silenced a ringing or held note");
    if (sequence)
    {
        append(*wav(directory.getChildFile("Matter-sweep-ringing-strike.wav")), strike);
        append(*wav(directory.getChildFile("Matter-sweep-held-bow.wav")), bow);
    }
}
