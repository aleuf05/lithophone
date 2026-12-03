# Lithophone-03 / Drawbar Everything Organ

Phase A is a playable tonewheel-style organ with nine drawbars, 32 voices, six factory registrations, master volume and master tone. Pull a drawbar down toward **8** to add its rank. The **Jazz Trio** registration starts at `888000000`. Try **Eight Foot** for a single sine rank or **Full Organ** for all nine. A focused drawbar also responds to the up/down arrows.

## Framework and scope

JUCE 9.0.6 is pinned to `654bdbc7a9db0dae90849b44abe91f339e9f0768` in `E:\dev\libs\JUCE`. It gives this project the same CMake, APVTS, GUI, standalone and VST3 workflow as Lithophone-01 and -02. iPlug2 offers a viable multi-format route with its own graphics framework. The direct Steinberg SDK provides native VST3 building blocks. Both would require additional integration for this workspace. [JUCE](https://github.com/juce-framework/JUCE/tree/9.0.6) / [iPlug2](https://github.com/iPlug2/iPlug2) / [Steinberg VST3 SDK examples](https://steinbergmedia.github.io/vst3_dev_portal/pages/What%2Bis%2Bthe%2BVST%2B3%2BSDK/Plug-in%2BExamples.html)

Phase A ships sine ranks. Phase B can extend the rank descriptors and per-voice oscillators to configure ratios, spectra and independent envelopes. The existing drawbar IDs can remain stable. Percussion, speaker simulation and the advanced rank panel are later phases. The platform target is Windows x64, with VST3 and standalone. CMake also admits Linux VST3 and a macOS AU build for future verification.

## Build on GANTRY

From Developer PowerShell for Visual Studio 2026:

```powershell
Set-Location E:\dev\projects\lithophone-03
cmake --preset windows-x64
cmake --build --preset windows-release
cmake --build build/windows --config Release --target OrganVerify --parallel 4
ctest --test-dir build/windows -C Release --output-on-failure
& .\build\windows\Release\OrganVerify.exe build/windows/DEO-Audition.wav build/windows/DEO-Editor.png
```

The VS 2026 CMake tools are at `E:\VisualStudio\2026\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin`. GANTRY uses MSVC 19.52 and Windows SDK 10.0.26100.

- VST3 bundle is at `build/windows/Lithophone03_artefacts/Release/VST3/Lithophone-03.vst3`.
- Standalone is at `build/windows/Lithophone03_artefacts/Release/Standalone/Lithophone-03.exe`. Pick the output device and MIDI input in **Options > Audio/MIDI Settings**.
- The audition WAV plays the same phrase for each registration in dropdown order, four seconds per registration.

FL Studio can discover the VST3 bundle in `C:\Program Files\Common Files\VST3`. For local development use a one-time directory junction from that folder to the built bundle. Reload the plug-in after rebuilding. Close an instance first if Windows has its module open. In FL Studio run **Options > Manage plugins > Find installed plugins** with **Verify plugins** enabled, then add **Lithophone-03** as a Channel Rack generator.

## Engine

Ranks at 16, 5 1/3, 8, 4, 2 2/3, 2, 1 3/5, 1 1/3 and 1 feet use frequency ratios 0.5, 1.5, 1, 2, 3, 4, 5, 6 and 8. Each rank has stable parameter IDs and independent oscillator phase. A sine lookup table uses linear interpolation. Frequencies near Nyquist fade out. MIDI timestamps are handled at sample offsets using a fixed pool. The attack is 4.5 ms and the release is 22 ms at full note level. Drawbars use roughly 3 dB per step and smooth over 18 ms. Master controls also smooth. CC64 sustains held voices and MIDI all-notes-off and all-sound-off are supported. Phase A uses organ-style fixed note amplitude. A new note can steal a voice with a short fade for its displaced sample.

The effect-free output is dual mono on a stereo bus. Master Tone is a one-pole low-pass. A soft ceiling protects full registrations and dense chords. The audio callback uses fixed storage and atomic APVTS reads and leaves allocation, UI, and state serialization outside the callback. The instrument operates locally. There is no network or embedded agent runtime.

## Verification

- CTest passed. Coverage includes footage ratios and Nyquist behavior at 44.1, 48 and 96 kHz, note timing, sustain and release, drawbar changes during a held note, editor input and resize, all six registrations and bit-identical rendering after state recall.
- A 32-voice automated stress run at 48 kHz used 9.0% of the block deadline at the 99th percentile and 20.7% at maximum on GANTRY. Peak output was 0.989 full scale. These are offline processor timings.
- pluginval passed at strictness 8 with its GUI tests skipped. The Phase A test suite exercised the editor separately.
- FL Studio Producer Edition 24.1.2 scanned the Windows x64 VST3 successfully and opened its editor in a fresh project. A live preview note via the MIDI bridge registered -16.6 dBFS at the master with no clip indication.
- The initial Windows build took about 290 seconds. Hardware keyboard play, FLP save and reopen, standalone device playback and final musical audition are pending.

## License

This project is licensed under AGPL-3.0-only, using JUCE's AGPLv3 option. See [LICENSE](LICENSE) and the [JUCE license and dependency notices](https://github.com/juce-framework/JUCE/blob/9.0.6/LICENSE.md).
