#include "Engine.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <vector>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace
{
using namespace mobius;
constexpr double tau = 2 * std::numbers::pi;

void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

float db(double value) { return static_cast<float>(20 * std::log10(std::max(1.e-12, value))); }

struct Metrics
{
    double power = 0, lPower = 0, rPower = 0, midPower = 0, cross = 0;
    long long count = 0;
    float peak = 0;
    void add(Stereo s)
    {
        require(std::isfinite(s.l) && std::isfinite(s.r), "Nonfinite audio");
        lPower += s.l * s.l;
        rPower += s.r * s.r;
        power += .5 * (s.l * s.l + s.r * s.r);
        const double mono = .5 * (s.l + s.r);
        midPower += mono * mono;
        cross += s.l * s.r;
        peak = std::max({ peak, std::abs(s.l), std::abs(s.r) });
        ++count;
    }
    double rms() const { return std::sqrt(power / count); }
    double correlation() const { return cross / std::max(1.e-10, std::sqrt(lPower * rPower)); }
    double monoRms() const { return std::sqrt(midPower / count); }
};

void verifyMathematics()
{
    for (const auto order : { 1., 1.75, 4., 16. })
        for (const auto centre : { .25, 1., 8., 27. })
        {
            const auto rho = centre / (centre + order);
            double a = 1., sum = 0., moment = 0.;
            for (int k = 0; k < 2048; ++k)
            {
                sum += a;
                moment += a * k;
                a *= rho * (order + k) / (k + 1.);
            }
            require(std::abs(moment / sum - centre) < 1.e-9, "Centroid identity");
        }
    for (const auto rho : { 0., .2, .55, .85, .95 })
        for (int i = 0; i < 128; ++i)
        {
            const auto z = std::polar(1., tau * i / 128.);
            const auto u = rationalReference(z, rho);
            require(std::abs(std::abs(u - rho) - 1.) < 1.e-13, "Reference does not preserve the disk boundary");
            const auto q = rho * z;
            const auto finite = (1. - rho * rho) * z * (1. - std::pow(q, 256)) / (1. - q);
            require(std::abs(u - finite) < 5.e-6, "Direct and finite reference disagree");
            if (rho > 0)
            {
                const auto s = spectrum(static_cast<float>(rho / (1. - rho)), 1, 0, 110, 110, 96000);
                for (int k = 1; k < std::min(s.count, 10); ++k)
                    require(std::abs(std::abs(s.weights[k] / s.weights[0]) - std::pow(rho, k)) < 1.e-6,
                            "Möbius harmonic decay");
            }
        }
    for (const auto centre : { .25f, 3.f, 27.f })
        for (const auto order : { 1.f, 2.5f, 16.f })
            for (const auto beta : { 0.f, .025f, .12f, .4f })
            {
                const auto a = spectrum(centre, order, beta, 220, 0, 48000);
                const auto b = spectrum(centre, order, 0, 220, 0, 48000);
                require(a.count == b.count, "Dispersion altered partial count");
                double energy = 0;
                for (int k = 0; k < a.count; ++k)
                {
                    require(std::abs(std::abs(a.weights[k]) - std::abs(b.weights[k])) < 1.e-6f,
                            "Dispersion changed spectral magnitude");
                    const auto predicted = std::polar(static_cast<double>(b.weights[k].real()),
                        static_cast<double>(beta) * k * k);
                    require(std::abs(std::complex<double>(a.weights[k]) - predicted) < 1.e-6,
                            "Dispersion phase is inaccurate");
                    energy += std::norm(a.weights[k]);
                }
                require(std::abs(energy - 1.) < 1.e-5, "Coefficient energy normalization");
                const auto initial = horner(a, std::polar(1.f, static_cast<float>(tau * initialBeat(a))));
                require(std::abs(std::abs(initial) - 1.f) < .005f, "Zero-spacing start level");
            }
}

void verifyAudio(double rate, std::ostream& csv)
{
    for (const int midi : { 45, 57, 69, 81, 93, 105 })
    {
        const auto f = 440.f * std::exp2(static_cast<float>(midi - 69) / 12.f);
        auto p = defaults;
        p[center] = 27;
        p[focus] = 1;
        p[mode] = 1;
        p[absolute] = 193;
        p[width] = 1;
        const auto weights = spectrum(p[center], p[focus], 0, f, p[absolute], static_cast<float>(rate));
        Engine e;
        e.prepare(rate, p);
        e.noteOn(0, midi, 1);
        Metrics metrics;
        double residual = 0;
        int compared = 0;
        for (int i = 0; i < static_cast<int>(rate); ++i)
        {
            const auto s = e.next();
            if (i < rate * .1) continue;
            metrics.add(s);
            if (i % 23 != 0) continue;
            std::complex<double> expected {};
            for (int k = 0; k < weights.count; ++k)
            {
                const double hz = f + k * 193.;
                require(hz < .5 * rate, "Retained partial above Nyquist");
                expected += std::complex<double>(weights.weights[k]) *
                    std::polar(1., tau * (hz * i / rate + 1. / 17.));
            }
            const auto left = nominalRms * (expected.real() + expected.imag());
            const auto right = nominalRms * (expected.real() - expected.imag());
            residual += .5 * (std::pow(s.l - left, 2.) + std::pow(s.r - right, 2.));
            ++compared;
        }
        const auto errorDb = db(std::sqrt(residual / compared) / metrics.rms());
        require(errorDb < -49, "Static audio residual");
        require(std::abs(db(metrics.rms()) + 24) < .2, "Unexpected sustained RMS");
        require(std::abs(metrics.correlation()) < .015, "Quadrature correlation");
        require(std::abs(db(metrics.monoRms() / metrics.rms()) + 3.0103) < .12, "Mono fold-down gain");
        csv << rate << ',' << midi << ',' << weights.count << ',' << db(metrics.rms()) << ','
            << db(metrics.peak) << ',' << metrics.correlation() << ',' << db(metrics.monoRms()) << ',' << errorDb << '\n';
    }
}

void verifyDynamics(double rate, int block, std::ostream& csv, int limit = defaultPartials)
{
    Engine engine(limit);
    auto p = defaults;
    p[center] = 27;
    p[focus] = 1;
    p[mode] = 1;
    p[absolute] = 0;
    p[gain] = 6;
    engine.prepare(rate, p);
    const auto time = static_cast<int>(rate * 3);
    for (int i = 0; i < polyphony; ++i) engine.noteOn(i, 45 + 4 * i, 1);
    std::vector<double> times;
    times.reserve(static_cast<std::size_t>(time / block + 1));
    Metrics metrics;
    Stereo previous {};
    float largestStep = 0;
    std::vector<Stereo> output(static_cast<std::size_t>(block));
    for (int start = 0; start < time; start += block)
    {
        const auto phase = static_cast<float>(start) / time;
        p[absolute] = phase < .4f ? .35f : phase < .6f ? 46.f : phase < .8f ? 500.f : 0.f;
        p[dispersion] = phase < .4f ? 0.f : .08f * phase;
        p[focus] = phase < .4f ? 1.f : 1.f + 15.f * phase;
        p[width] = phase;
        engine.set(p);
        engine.pitchBend(0, static_cast<int>(8192 + 8191 * std::sin(phase * tau * 3)));
        const auto stamp = std::chrono::steady_clock::now();
        for (auto& s : output) s = engine.next();
        times.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - stamp).count() * 100 * rate / block);
        for (const auto s : output)
        {
            metrics.add(s);
            largestStep = std::max({ largestStep, std::abs(s.l - previous.l), std::abs(s.r - previous.r) });
            previous = s;
        }
    }
    std::sort(times.begin(), times.end());
    const auto worstSpectrum = spectrum(27, 1, 0, 110, 0, static_cast<float>(rate), limit);
    require(metrics.peak < .98f && metrics.peak > .15f, "Headroom stress");
    csv << rate << ',' << block << ',' << worstSpectrum.count << ',' << times[times.size() / 2] << ','
        << times[99 * times.size() / 100] << ',' << times.back() << ',' << db(metrics.rms()) << ','
        << db(metrics.peak) << ',' << largestStep << '\n';
    for (int i = 0; i < polyphony; ++i) engine.controller(i, 123, 0);
    Metrics release;
    for (int i = 0; i < static_cast<int>(rate * .4); ++i) release.add(engine.next());
    require(release.peak > 0 && std::abs(engine.next().l) == 0, "Voice could not release");
}

void verifyDispersionCost(std::ostream& csv)
{
    constexpr int rate = 48000, block = 128, blocks = 500;
    csv << "beta,partials,p50_deadline_pct,p99_deadline_pct,rms_dbfs,crest_db\n";
    auto p = defaults;
    p[center] = 27;
    p[focus] = 1;
    p[mode] = 1;
    p[absolute] = 73;
    for (const auto beta : { 0.f, .045f, .20f })
    {
        p[dispersion] = beta;
        Engine engine;
        engine.prepare(rate, p);
        for (int i = 0; i < polyphony; ++i) engine.noteOn(0, 45 + 3 * i, .55f);
        std::array<Stereo, block> samples {};
        std::array<double, blocks> times {};
        Metrics metrics;
        for (int i = 0; i < blocks; ++i)
        {
            const auto t = std::chrono::steady_clock::now();
            for (auto& s : samples) s = engine.next();
            times[static_cast<std::size_t>(i)] = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count()
                                                * 100 * rate / block;
            if (i > 40) for (const auto s : samples) metrics.add(s);
        }
        std::sort(times.begin(), times.end());
        csv << beta << ',' << spectrum(27, 1, beta, 110, 73, rate).count << ',' << times[blocks / 2] << ','
            << times[blocks * 99 / 100] << ',' << db(metrics.rms()) << ',' << db(metrics.peak / metrics.rms()) << '\n';
    }
}


void verifyGate()
{
    Engine e;
    auto p = defaults;
    p[center] = 12;
    p[focus] = 8;
    p[mode] = 1;
    p[absolute] = 0;
    p[width] = 1;
    e.prepare(48000, p);
    e.noteOn(0, 57, 1);
    Metrics hold;
    for (int i = 0; i < 48000; ++i)
    {
        const auto sample = e.next();
        if (i > 12000) hold.add(sample);
    }
    require(std::abs(db(hold.rms()) + 24) < .1, "Zero spacing amplitude");
    auto measureTransition = [&](float hz)
    {
        p[absolute] = hz;
        e.set(p);
        Stereo prior = e.next();
        double largest = 0;
        for (int i = 0; i < 48000; ++i)
        {
            auto sample = e.next();
            largest = std::max(largest, static_cast<double>(std::abs(sample.l - prior.l)));
            prior = sample;
        }
        require(largest < .06, "Low spacing transition introduces a large discontinuity");
    };
    measureTransition(12);
    measureTransition(0);
    measureTransition(20);
}

void verifyModulationSidebands(std::ostream& csv)
{
    constexpr int rate = 48000;
    auto p = defaults;
    p[center] = 5;
    p[focus] = 3;
    p[mode] = 1;
    p[absolute] = 200;
    p[width] = 0;
    const auto analyse = [&](bool moving)
    {
        Engine e;
        e.prepare(rate, p);
        e.noteOn(0, 69, 1);
        std::array<std::complex<double>, 3> bins {};
        constexpr std::array hz { 1235., 1240., 1245. };
        for (int i = 0; i < rate * 3; ++i)
        {
            if (moving && i % 32 == 0)
            {
                const auto time = static_cast<double>(i) / rate;
                auto automated = p;
                automated[center] += 2.f * static_cast<float>(std::sin(tau * 5. * time));
                e.set(automated);
            }
            const auto current = e.next().l;
            if (i < rate) continue;
            for (std::size_t k = 0; k < bins.size(); ++k)
                bins[k] += static_cast<double>(current) * std::polar(1., -tau * hz[k] * i / rate);
        }
        return db((std::abs(bins[0]) + std::abs(bins[2])) / (2 * std::abs(bins[1])));
    };
    const auto stationary = analyse(false), automated = analyse(true);
    require(stationary < -65 && automated > stationary + 25, "Expected modulation sidebands");
    csv << "center_modulation_hz,partial_hz,mean_adjacent_sideband_dbc\n";
    csv << "0,1240," << stationary << '\n' << "5,1240," << automated << '\n';
}


void verifyExtended()
{
    Engine engine;
    auto p = defaults;
    p[center] = 27;
    p[focus] = 1;
    p[mode] = 1;
    p[absolute] = 1.2f;
    p[dispersion] = .4f;
    p[width] = 1;
    engine.prepare(96000, p);
    engine.noteOn(0, 81, 1);
    Metrics metrics;
    for (int i = 0; i < 96000 * 30; ++i)
    {
        if (i % 257 == 0)
        {
            const auto progress = static_cast<float>(i) / (96000 * 30);
            p[center] = 14.f + 13.f * std::cos(progress * static_cast<float>(tau) * 4.f);
            p[absolute] = 250.f * (1.f - std::cos(progress * static_cast<float>(tau) * 7.f));
            engine.set(p);
        }
        metrics.add(engine.next());
    }
    require(metrics.peak < .98f && metrics.rms() > .02, "30-second sustained automation");
}


void verifyHost()
{
    std::unique_ptr<juce::AudioProcessor> first(createPluginFilter());
    std::unique_ptr<juce::AudioProcessor> second(createPluginFilter());
    first->getParameters()[0]->setValueNotifyingHost(.85f);
    juce::MemoryBlock state;
    first->getStateInformation(state);
    second->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    first->prepareToPlay(48000, 257);
    second->prepareToPlay(48000, 257);
    juce::AudioBuffer<float> a(2, 257), b(2, 257);
    juce::MidiBuffer midi, copy;
    midi.addEvent(juce::MidiMessage::noteOn(1, 57, 1.f), 31);
    midi.addEvent(juce::MidiMessage::pitchWheel(1, 12345), 176);
    copy = midi;
    first->processBlock(a, midi);
    second->processBlock(b, copy);
    require(a.getMagnitude(0, 31) == 0 && a.getMagnitude(31, 226) > .002f, "MIDI sample offset");
    for (int channel = 0; channel != 2; ++channel)
        for (int i = 0; i != 257; ++i)
            require(a.getSample(channel, i) == b.getSample(channel, i), "Host state round-trip mismatch");
}

struct Example
{
    const char* name;
    float centre, order, spacing;
    bool inHz;
    float stereo, beta;
    int gesture = 0;
};

void render(const juce::File& directory)
{
    constexpr int rate = 48000, duration = 8;
    const std::array examples {
        Example { "01-Mobius-Reference", 1.22f, 1, 1, false, 0, 0 },
        Example { "02-Conventional-Harmonics", 4.5f, 1, 1, false, .35f, 0 },
        Example { "03-Formant-Concentration", 14, 13, 1, false, .55f, 0 },
        Example { "04-Rational-Three-Halves", 8, 7, 1.5f, false, .6f, 0 },
        Example { "05-Inharmonic-173Hz", 8, 7, 173, true, .6f, 0 },
        Example { "06-Gate-to-Zero", 12, 8, 8, true, .65f, 0, 1 },
        Example { "07-Zero-Spacing", 12, 8, 0, true, .65f, 0 },
        Example { "08-Dispersion-Off", 16, 13, 110, true, .7f, 0 },
        Example { "09-Dispersion-Moderate", 16, 13, 110, true, .7f, .045f },
        Example { "10-Dispersion-Strong", 16, 13, 110, true, .7f, .20f },
        Example { "11-Mono-Projection", 7, 4, 1.5f, false, 0, .045f },
        Example { "12-Stereo-Projection", 7, 4, 1.5f, false, 1, .045f },
        Example { "13-Dynamic-Coherence", 3, 2, 1, false, .7f, 0, 2 }
    };
    std::ofstream csv(directory.getChildFile("render-levels.csv").getFullPathName().toStdString());
    require(csv.good(), "Cannot open render metrics");
    csv << "render,rms_dbfs,peak_dbfs,crest_db,correlation,fold_down_dbfs\n";
    for (const auto& example : examples)
    {
        auto p = defaults;
        p[center] = example.centre;
        p[focus] = example.order;
        p[mode] = example.inHz ? 1.f : 0.f;
        p[absolute] = p[ratio] = example.spacing;
        p[width] = example.stereo;
        p[dispersion] = example.beta;
        Engine e;
        e.prepare(rate, p);
        juce::AudioBuffer<float> audio(2, rate * duration);
        Metrics raw;
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            if (example.gesture == 1 && i % 128 == 0)
            {
                const auto t = static_cast<float>(i) / rate;
                p[absolute] = t < 2.f ? 8.f : t < 4.f ? 0.f : t < 6.f ? 24.f : 6.f;
                e.set(p);
            }
            if (example.gesture == 2 && i % 128 == 0)
            {
                const auto angle = tau * i / (4. * rate);
                const auto motion = .5f + .5f * static_cast<float>(std::sin(angle));
                p[center] = .35f + 22.f * motion;
                p[focus] = 1.f + 14.f * (1.f - motion);
                p[ratio] = .35f + 1.45f * motion;
                p[width] = motion;
                e.set(p);
                e.pitchBend(0, static_cast<int>(8192 + 3600 * std::sin(angle)));
            }
            if (i == rate / 5) e.noteOn(0, 57, 1.f);
            if (example.gesture != 1 && i == rate * 3)
            {
                e.noteOff(0, 57);
                for (const auto note : { 45, 52, 59, 60 }) e.noteOn(0, note, .63f);
            }
            if (i == rate * 7) e.controller(0, 123, 0);
            const auto s = e.next();
            audio.setSample(0, i, s.l);
            audio.setSample(1, i, s.r);
            if (i >= rate / 2 && i < rate * 7) raw.add(s);
        }
        const auto gainFactor = static_cast<float>(std::min(nominalRms / raw.rms(), .89 / raw.peak));
        audio.applyGain(gainFactor);
        auto path = directory.getChildFile(juce::String(example.name) + ".wav");
        path.deleteFile();
        std::unique_ptr<juce::OutputStream> out = path.createOutputStream();
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor(out, juce::AudioFormatWriterOptions()
            .withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
        require(writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()), "WAV write failed");
        csv << example.name << ',' << db(raw.rms() * gainFactor) << ',' << db(raw.peak * gainFactor)
            << ',' << db(raw.peak / raw.rms()) << ',' << raw.correlation()
            << ',' << db(raw.monoRms() * gainFactor) << '\n';
    }
}
}

int main(int argc, char** argv)
{
    try
    {
        verifyMathematics();
        verifyGate();
        verifyHost();
        verifyExtended();
        auto directory = juce::File::getCurrentWorkingDirectory();
        std::ofstream staticCsv, cpuCsv;
        if (argc > 1)
        {
            directory = directory.getChildFile(argv[1]);
            require(directory.createDirectory().wasOk(), "Output directory could not be created");
            staticCsv.open(directory.getChildFile("static-verification.csv").getFullPathName().toStdString());
            cpuCsv.open(directory.getChildFile("cpu-and-stress.csv").getFullPathName().toStdString());
            require(staticCsv.good() && cpuCsv.good(), "Could not create verification tables");
        }
        auto& staticOut = argc > 1 ? static_cast<std::ostream&>(staticCsv) : std::cout;
        auto& cpuOut = argc > 1 ? static_cast<std::ostream&>(cpuCsv) : std::cout;
        staticOut << "sample_rate,midi,partials,rms_dbfs,peak_dbfs,correlation,fold_down_dbfs,reference_residual_dbc\n";
        cpuOut << "sample_rate,block,max_partials,p50_deadline_pct,p99_deadline_pct,max_deadline_pct,rms_dbfs,peak_dbfs,largest_sample_step\n";
        for (const auto rate : { 44100., 48000., 96000. })
        {
            verifyAudio(rate, staticOut);
            for (const auto block : { 32, 128, 257, 1024 }) verifyDynamics(rate, block, cpuOut);
        }
        if (argc > 1)
        {
            std::ofstream dispersionCsv(directory.getChildFile("dispersion.csv").getFullPathName().toStdString());
            require(dispersionCsv.good(), "Could not create dispersion table");
            verifyDynamics(48000, 128, cpuOut, capacity);
            verifyDynamics(96000, 128, cpuOut, capacity);
            verifyDispersionCost(dispersionCsv);
            std::ofstream sidebandCsv(directory.getChildFile("modulation-sidebands.csv").getFullPathName().toStdString());
            require(sidebandCsv.good(), "Could not create sideband table");
            verifyModulationSidebands(sidebandCsv);
            render(directory);
        }
        std::cout << "MOBIUS Stage One verification passed\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
