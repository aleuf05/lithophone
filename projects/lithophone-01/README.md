# Lithophone-01

An eight-voice subtractive synthesizer for GANTRY. The Windows x64 targets are a VST3 instrument for FL Studio and a standalone application. Both use the same processor, effects, editor and factory presets.

## Build on GANTRY

Open a **Developer PowerShell for VS 2026**, then run:

```powershell
Set-Location E:\dev\projects\lithophone-01
cmake --preset windows-x64
cmake --build --preset windows-release
cmake --build build/windows --config Release --target LithophoneVerify --parallel 4
ctest --test-dir build/windows -C Release --output-on-failure
```

GANTRY's Visual Studio CMake executable is at
`E:\VisualStudio\2026\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`.
Use that full path if `cmake` is absent from the shell's PATH.

| Dependency | Version or requirement |
| --- | --- |
| JUCE | 9.0.6 at `654bdbc7a9db0dae90849b44abe91f339e9f0768` |
| CMake | 3.22 minimum for the project, 4.3.1-msvc1 on GANTRY |
| MSVC | Visual Studio 2026 x64, compiler 19.52.37029.0 on GANTRY |
| Windows SDK | 10.0.26100.0 on GANTRY |
| Git | Required at configure time to verify the JUCE checkout |
| VST3 SDK | Bundled with the pinned JUCE checkout |
| pluginval | 1.0.4 for optional binary validation |

CMake defaults to the sibling `E:\dev\libs\JUCE` checkout. For another machine, clone [JUCE](https://github.com/juce-framework/JUCE/releases/tag/9.0.6) at tag `9.0.6` and pass `-DJUCE_DIR=/path/to/JUCE` at configure time. Keep the plug-in and manufacturer IDs stable when rebuilding existing sessions.

## Artifacts

Paths are relative to the project directory.

| Artifact | Location |
| --- | --- |
| Standalone | `build/windows/Lithophone01_artefacts/Release/Standalone/Lithophone-01.exe` |
| VST3 bundle | `build/windows/Lithophone01_artefacts/Release/VST3/Lithophone-01.vst3` |
| Verification runner | `build/windows/Release/LithophoneVerify.exe` |
| Audition WAV | `build/windows/Lithophone-01-Audition.wav` |
| Editor preview | `build/windows/Lithophone-01-Editor.png` |
| Binary validator report | `build/windows/pluginval.log` |

Generate the audition and editor preview from the project directory:

```powershell
& .\build\windows\Release\LithophoneVerify.exe build/windows/Lithophone-01-Audition.wav build/windows/Lithophone-01-Editor.png
```

The 36-second WAV follows the factory preset menu order. Each of the six factory sounds gets six seconds of playing and tail decay.

## Play and install

For standalone use, launch the executable, open **Options > Audio/MIDI Settings**, choose your output device, and enable your MIDI keyboard. The **Factory Preset** selector offers Fat Analog Bass, Warm Poly, Velvet Pad, Acid Sequence, Glass Keys and Space Lead, plus a dry single-saw **Init Patch** for sound design. Drag a knob to adjust it and double-click to return it to its default. The patch name changes to **Custom patch** after edits.

For FL Studio, copy the complete `Lithophone-01.vst3` bundle folder into `C:\Program Files\Common Files\VST3`. Initial installation and subsequent copies to that folder generally require administrator rights. From an elevated PowerShell:

```powershell
Set-Location E:\dev\projects\lithophone-01
$bundle = 'build/windows/Lithophone01_artefacts/Release/VST3/Lithophone-01.vst3'
$installed = Join-Path $env:CommonProgramFiles 'VST3/Lithophone-01.vst3'
robocopy $bundle $installed /E /R:1 /W:1
if ($LASTEXITCODE -ge 8) { throw "VST3 copy failed with exit code $LASTEXITCODE" }
```

Open **Options > Manage plugins** in FL Studio, enable **Verify plugins**, then run **Find installed plugins**. Add **Lithophone-01** as a Channel Rack generator. To audition a rebuild, close any host instance using the old binary, build with `windows-release`, run the same copy command, and reopen the host. [FL Studio plugin installation guide](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/basics_externalplugins.htm)

### Envelope graphs

Drag the rise, settle or fade handle horizontally to change its time. Drag the hold handle vertically to change the level while the key is down. Focus a handle and use the matching arrow keys for small changes, or hold Shift for finer steps. The rotary controls adjust the same parameters and highlight the corresponding graph segment. Hover a knob or a handle for a contextual explanation.

The graphs show the linear attack, decay and release ramps for a note held through decay. The dashed section marks an indefinite hold. Note-off can occur earlier during playing, in which case release begins from the current envelope level. Horizontal spacing expands short stages for readability. The numbers show the actual durations and levels.

## Architecture

- **Parameters and state:** Thirty APVTS parameters with stable IDs and descriptive host names. The editor attaches directly to APVTS. Factory patches set the same parameters through host notifications. Session state serializes the full parameter tree. Active notes, effect tails and meters are runtime data.
- **Voice engine:** Eight fixed voices. Sample-offset MIDI note handling, velocity, sustain pedal and two-semitone pitch bend. Additive wavetables are created during construction, then selected and crossfaded according to pitch. Each voice runs separate amplitude and filter envelopes plus a JUCE TPT resonant low-pass filter. Stealing prefers released keys and fades the displaced voice's final sample over a few milliseconds.
- **Signal path:** Two oscillators per voice -> mixer -> resonant low-pass -> amplitude envelope -> summed voices -> soft saturation -> cross-fed stereo delay -> JUCE reverb -> master gain -> soft output ceiling and stereo peaks. Delay buffers are allocated in preparation. Processing uses preallocated voices, lock-free parameter and meter access, and denormal suppression. Continuous controls are smoothed, with filter coefficients updated every eight samples.
- **Editor:** Resizable single-screen hardware-style panel with amber synthesis controls and cyan effects controls. Meter polling runs on the UI timer.

## Other platforms

On Linux, the CMake project selects VST3 and standalone. On macOS it also adds an AU target for Logic Pro. Build on each OS with its native toolchain and the pinned JUCE checkout. Windows presets are host-conditional. See [JUCE's Linux dependency list](https://github.com/juce-framework/JUCE/blob/9.0.6/docs/Linux%20Dependencies.md) for native packages.

```sh
cmake -S . -B build/native -DCMAKE_BUILD_TYPE=Release -DJUCE_DIR=/path/to/JUCE
cmake --build build/native --config Release --target Lithophone01_VST3 Lithophone01_Standalone
# macOS only
cmake --build build/native --config Release --target Lithophone01_AU
```

## Verification

- **Envelope UI:** Mouse drags send one host gesture per edit. Automated UI checks covered both graphs, rotary synchronization in both directions, knob highlighting, host automation, factory preset recall, and all eight envelope parameters at minimum and maximum across three editor sizes. Deterministic MIDI renders before and after had identical SHA-256 hashes.

- **Windows build:** The bring-up commit and final instrument both built x64 VST3 and standalone. The standalone process launched with a responsive, titled window. The editor was rendered and visually checked at its default 1056 x 600 dimensions.
- **VST3 binary:** Tracktion pluginval 1.0.4 passed at strictness 8 with GUI tests disabled. The validator independently scanned and opened the bundle and ran audio, automation, parameter thread-safety, fuzzing and state restoration checks. Steinberg's separate validator was not configured. [pluginval](https://github.com/Tracktion/pluginval/releases/tag/v1.0.4)
- **Audio regression:** CTest passed. The runner checks MIDI note offsets, A4 tuning and velocity at 44.1, 48 and 96 kHz, sustain and release, automation smoothing, all six factory patches, stereo effects, and bit-identical offline render after a complete parameter-state round trip.
- **Stress:** On GANTRY's Core i5-2400, a 48 kHz test processed 60 seconds of eight-voice audio with over-capacity note input and parameter changes, then 78 seconds of tail and idle. The run used varying 64-, 96- and 128-sample blocks. Active peak was 0.990 full scale with no non-finite samples or silent sustain blocks. Active processing used 11.6% of the block deadline at the 99th percentile and 4.4% for tail and idle. Rare wall-clock outliers exceeded a block deadline. Offline timing cannot establish dropout-free playback with an audio driver.
- **Incremental builds:** A preset-only rebuild took 21.25 s for VST3 and standalone. An effects-source update rebuilt both Windows targets in 20.5 s. A shared-library relink rebuilt both wrappers in 9.1 s. The first configure built JUCE's helper and took 141 s. Times are wall-clock observations on GANTRY.
- **FL Studio acceptance:** The standard VST3 install directory rejected the non-elevated copy. Desktop verification was stopped, so FL Studio discovery, physical MIDI keyboard playback, FLP save/reopen and FL Studio offline export still need an in-host pass. No changes were made to the open project.

## Known limitations

- Windows x64 is the verified build. Linux VST3 and macOS AU still require builds and host checks on their respective platforms.
- Delay uses milliseconds and is free-running. Sweeping delay time changes echo pitch.
- Oscillator tables limit harmonics before sampling. Saturation uses a lightweight soft transfer without oversampling.
- Host automation targets are read per audio block, with internal smoothing. Factory presets are selected in the editor and their parameter values are saved in the host state.
