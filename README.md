# Lithophone

JUCE instruments with separate CMake builds.

- [Lithophone-01](projects/lithophone-01) is a subtractive synthesizer.
- [Lithophone-02](projects/lithophone-02) is a modal synthesizer.
- [Lithophone-03](projects/lithophone-03) is a drawbar organ.
- [Lithophone-04 SWARM](projects/lithophone-04) is a coupled-oscillator synthesizer.
- [Lithophone-05 MÖBIUS](projects/lithophone-05) is a generalized rational oscillator audition harness.

Add future instruments under `projects/`. Each project keeps its own build directory, targets, and README.

## Shared JUCE checkout

From the repository root:

```sh
git clone https://github.com/juce-framework/JUCE.git libs/JUCE
git -C libs/JUCE checkout --detach 654bdbc7a9db0dae90849b44abe91f339e9f0768
```

GANTRY can also reuse its existing checkout by passing `-DJUCE_DIR=E:/dev/libs/JUCE` when configuring.

## First macOS build

With Xcode and CMake installed, run these commands from the repository root:

```sh
cd projects/lithophone-03
cmake -S . -B build/macos -G Xcode
cmake --build build/macos --config Release --target Lithophone03_Standalone Lithophone03_AU
```

The Release artifacts are under `build/macos/Lithophone03_artefacts/Release`. Try the standalone app first, then copy the AU component to `~/Library/Audio/Plug-Ins/Components` and validate it in Logic Pro. See each instrument's README for Windows commands and verification results.
