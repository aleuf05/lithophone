# Lithophone-02 - Resonant Matter

An eight-voice modal synthesizer for Windows x64, built as a VST3 instrument and a standalone application. Strike, Pluck, Bow and Air drive 32 damped modes per voice. Move **Matter Morphing** while a note rings to change the existing resonance. Right makes the material more rigid. Up makes the modes more irregular.

## Build and test

From Developer PowerShell for Visual Studio 2026:

```powershell
Set-Location E:\dev\projects\lithophone-02
cmake --preset windows-x64
cmake --build --preset windows-release
cmake --build build/windows --config Release --target ModalLab MatterVerify --parallel 4
ctest --test-dir build/windows -C Release --output-on-failure
```

On GANTRY, Visual Studio's CMake and CTest executables are under `E:\VisualStudio\2026\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin`. Use those full paths if the shell does not find them.

The build uses C++20, MSVC 19.52, Windows SDK 10.0.26100.0 and CMake 4.3.1-msvc1 on GANTRY. The build pins JUCE 9.0.6 to commit `654bdbc7a9db0dae90849b44abe91f339e9f0768` and uses its bundled VST3 SDK. The default checkout is `E:\dev\libs\JUCE`. For a different workspace, check out the same commit and pass `-DJUCE_DIR=path/to/JUCE`. [JUCE release](https://github.com/juce-framework/JUCE/releases/tag/9.0.6)

## Play and install

- Launch `build/windows/Lithophone02_artefacts/Release/Standalone/Lithophone-02.exe`. Enable the MIDI keyboard and pick the output device under **Options > Audio/MIDI Settings**.
- In FL Studio, install the complete `build/windows/Lithophone02_artefacts/Release/VST3/Lithophone-02.vst3` bundle to `C:\Program Files\Common Files\VST3`. Open **Options > Manage plugins**, enable **Verify plugins**, and select **Find installed plugins**. Add Lithophone-02 as a generator. [FL Studio plugin guide](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/basics_externalplugins.htm)
- For local development, create a one-time directory junction using an elevated PowerShell. Rebuild with the old plugin instance closed so Windows can replace the binary.

```powershell
$build = 'E:\dev\projects\lithophone-02\build\windows\Lithophone02_artefacts\Release\VST3\Lithophone-02.vst3'
$installed = Join-Path $env:CommonProgramFiles 'VST3\Lithophone-02.vst3'
New-Item -ItemType Junction -Path $installed -Target $build
```

Try **Rosewood** for struck wood, **Cathedral Bells** for a long ring to morph, **Alien Dulcimer** for plucked strings, **Singing Steel** for bowed tones, and **Frozen Rain** or **Dark Matter** for sustained air excitation. The remaining factory patches are Glass Garden, Hammered Bronze, Broken Music Box and Impossible Membrane. Drag a knob to change it and double-click to reset it. The Matter pad also accepts arrow keys when focused. Hold Shift for smaller steps.

## Signal path and control

1. Sample-offset MIDI drives eight fixed voices with velocity, sustain and pitch bend. Strike and Pluck let the body ring after note-off. Bow and Air stop driving the body as the exciter gate fades on release.
2. Each voice has 32 complex poles. Four Matter archetypes establish the primary modal ratios. The selected structure, geometry, inharmonicity and deterministic disorder reshape them. Contact position chooses how strongly the excitation drives each mode. Material, brightness and decay affect the spectral balance and damping.
3. The XY targets are automated and stored as separate APVTS parameters. A 40 ms control smoother updates the active voices on a 128-sample cadence. The poles interpolate as complex coefficients, preserving the existing mode state. Pole radii stay inside the unit circle. Coupling is a bounded convex blend of adjacent modes before damping. For impacts, the pickup applies the extra soft-corner damping separately from the pole. Moving toward a rigid corner can reveal upper-mode energy from the original strike while it still exists inside the body.
4. Soft saturation runs on the sum and dispersion signals before they become left and right. Cross-fed stereo delay, reverb, master level, a soft output ceiling and stereo metering follow. Stereo dispersion pans the individual mode contributions. A stolen voice fades its final sample.
5. The audio thread publishes the strongest voice's current pole frequencies and pickup energies to fixed lock-free atomics at roughly 23 Hz at 48 kHz. The editor reads snapshots on its 30 Hz timer and displays a log-frequency plot. APVTS state stores all 24 parameters, including both Matter coordinates. Active resonances and effect tails are runtime state.

The processor, synthesis engine, effects and editor are separate files. The audio callback uses preallocated storage, raw APVTS atomics and denormal suppression.

## Radical Matter Morphing

| Corner | Character |
| --- | --- |
| Soft / Ordered | Narrow, warm and predominantly harmonic, with sparse upper modes and a rounded transient |
| Rigid / Ordered | Bright, nearly harmonic and sustained, with widely spread upper modes |
| Soft / Irregular | Hollow, unevenly spaced resonances that dissipate quickly |
| Rigid / Irregular | Dense, widely dispersed and sustained inharmonic metal |

The surface interpolates frequency ratios and decay times logarithmically, and excitation, pickup density and pan linearly. The fundamental stays at the played pitch. Body controls remain active as modifiers. Coupling and Dispersion can each be turned off at their respective knobs. Parameter IDs and the state format are unchanged. Saved XY values and factory presets sound different with the revised surface.

To render the comparison, run this from the repository:

```powershell
& .\build\windows\Release\MatterVerify.exe --morph build/windows/Matter-Morph-Auditions
```

The nine-position WAV has four corners, center, then four edge midpoints. Across the four corners, the first-note spectral centroid ranged from 117 to 875 Hz and early RMS varied by 4.7 dB. The closest pair had a Hellinger spectral distance of 0.58 on a 0-to-1 scale. The rigid-irregular corner retained 52 dB more relative tail level than soft-irregular in the measured window. Each segment uses the same dry MIDI phrase and levels are not normalized after rendering. Separate sweep files traverse the perimeter on one ringing strike or one held bow note.

## Verification and artifacts

Generate a 50-second factory audition WAV and a PNG of the editor while a note rings:

```powershell
& .\build\windows\Release\MatterVerify.exe build/windows/Resonant-Matter-Audition.wav build/windows/Resonant-Matter-Editor.png
```

- **Resonance lab:** Passed frequency and decay checks at 440 Hz and -60 dB after one second. A 32-mode bank stayed contractive during extreme pole changes and coupling with the exciter off.
- **Instrument tests:** All three CTest targets passed in 7.41 seconds. Coverage includes MIDI sample offsets, velocity, state recall, bit-identical offline rendering after recall, ten audible factory patches, stereo output and extreme automation with eight voices. A note-off morph shifted a measured upper mode by up to 394.4 Hz while the same voice continued ringing.
- **GANTRY performance:** Eight-voice stress used 64- and 128-sample blocks at 44.1, 48 and 96 kHz. The final run used 11.4%, 12.1% and 25.1% of the block deadline at the 99th percentile, respectively. Peak was 0.998 full scale or lower. The slowest measured block in this run used 64.3% of its deadline. This offline benchmark does not establish dropout-free playback with the physical audio driver.
- **VST3:** pluginval 1.0.4 passed at strictness 8 with GUI tests disabled. FL Studio 24.1.2 reported OK for the installed 64-bit VST3, and the Channel Rack instance exposed all 24 named controls, including Matter X and Y.
- **Local install:** GANTRY already has the development junction described above. The incremental rebuild of both Windows targets took 20.23 seconds.
- **Remaining audition:** Physical keyboard playback, saved FLP reopen, real-time driver performance and musical acceptance still require a hands-on pass. FL Studio appends display units to some parameter values that already include units. The instrument editor shows a single unit.

## License

This project is licensed under AGPL-3.0-only. See [LICENSE](LICENSE). JUCE is used under its AGPLv3 option. Effects, state handling and control styling are adapted from the local Lithophone-01 project. [JUCE license and dependency notices](https://github.com/juce-framework/JUCE/blob/9.0.6/LICENSE.md)
