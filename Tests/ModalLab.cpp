#include "Modal.h"
#include <cstdlib>
#include <iostream>

void require(bool success, const char* message)
{
    if (!success) { std::cerr << message << '\n'; std::exit(1); }
}

int main()
{
    using namespace matter;
    constexpr float rate = 48000;
    ModalBank single;
    single.tune(0, {coefficient(440, 1, rate), 1, 1}, 0);
    single.process(1, 0);
    int crossings = 0;
    float previous = 1;
    for (int sample = 0; sample < 48000; ++sample)
    {
        const auto out = single.process(0, 0).x;
        if (out > 0 && previous <= 0) ++crossings;
        previous = out;
    }
    const auto end = single.modes[0].state;
    require(std::abs(crossings - 440) <= 1, "Frequency response is not centred at 440 Hz");
    require(std::abs(std::hypot(end.x, end.y) - .001f) < .00001f, "T60 decay is inaccurate");

    ModalBank bank;
    bank.modes[0].state.x = 1;
    float previousEnergy = 1;
    for (int frame = 0; frame < 48000; ++frame)
    {
        if (frame % 64 == 0)
        {
            Body body;
            body.shape = static_cast<Shape>((frame / 64) % 7);
            body.x = frame % 128 == 0 ? 1.0f : 0.0f;
            body.y = 1 - body.x;
            body.decay = 12;
            body.inharmonicity = body.disorder = 1;
            for (int i = 0; i < modeLimit; ++i)
                bank.tune(i, tuneProfile(designProfile(body, i, rate), (frame % 128 == 0 ? 65.0f : 1500.0f) / rate, true), 64);
        }
        const auto out = bank.process(0, .0013f);
        require(std::isfinite(out.x) && std::isfinite(out.y), "Morph produced non-finite output");
        float energy = 0;
        for (const auto& mode : bank.modes)
            energy += mode.state.x * mode.state.x + mode.state.y * mode.state.y;
        require(energy <= previousEnergy + .0000002f, "Unforced modal energy increased");
        previousEnergy = energy;
    }
    std::cout << "Resonance lab passed: 440 Hz, -60 dB at 1 s, contractive morph and coupling.\n";
}

