# Lithophone-04 / SWARM

SWARM is an eight-voice synthesizer. Each voice has 16 sine-phase oscillators that can pull one another into synchronization. Start with **Crossing**, hold a chord and move **Coupling** through **1.0**. Listen for beating and stereo motion giving way to a focused tone. Try the same gesture in Pure sine, Harmonic and Saw.

The phase display follows the newest active voice, including its release. Cyan points represent oscillators in the note's rotating frame. The amber vector shows the collective phase and its length is the synchrony magnitude, from 0 to 1.

| Preset | Starting point |
| --- | --- |
| Migration | Harmonic ensemble close to the boundary. Use the wheel to pull it together. |
| Drifting Lights | Slow, dispersed pad with room for a broad wheel gesture. |
| Crossing | Saw chord near the synchronization threshold. |
| In Formation | Focused sine ensemble that locks after onset. |
| Scatter Pluck | Wide, short saw attacks that fragment after onset. |

**Coherence** organizes new notes. **Spread**, **Coupling**, **Stereo Width**, the waveform selector and **Compensate** affect held notes. Mod wheel and channel aftertouch add coupling on their own MIDI channel. Velocity always affects amplitude and can also add coupling through **Velocity Depth**. The three modulation depths are offsets in normalized coupling units. Sustain pedal and MIDI all-notes-off and all-sound-off are supported. The ADS stages follow smoothed edits, and release time is taken at note-off. The factory selector and host share the same APVTS parameter state.

## Build and install

SWARM is an independent project alongside the prior instruments. It shares their pinned JUCE 9.0.6 checkout at `654bdbc7a9db0dae90849b44abe91f339e9f0768`, APVTS state handling, plug-in build pattern and graphite/amber/cyan styling. The amplitude envelope uses the same linear-ADSR approach as Lithophone-01. The population and phase display are specific to SWARM. See the [repository README](../../README.md) for checkout setup.

On GANTRY with Visual Studio 2026 x64 tools and CMake, from this directory:

```powershell
cmake --preset windows-x64 -DJUCE_DIR=E:/dev/libs/JUCE
cmake --build --preset windows-release
ctest --test-dir build/windows -C Release --output-on-failure
& .\build\windows\Release\SwarmVerify.exe build/windows/audition
```

Copy the full `build/windows/Lithophone04_artefacts/Release/VST3/Lithophone-04 SWARM.vst3` directory to `C:\Program Files\Common Files\VST3` and rescan in the host. The standalone app is in the adjacent `Standalone` directory.

On LYRA with Xcode, CMake and the pinned JUCE checkout:

```sh
cmake --preset macos
cmake --build --preset macos-release
ctest --test-dir build/macos -C Release --output-on-failure
```

Copy the AU `.component` from `build/macos/Lithophone04_artefacts/Release/AU` to `~/Library/Audio/Plug-Ins/Components` for Logic. VST3 and standalone targets are also enabled. macOS build and host validation are pending.

## Engineering notes

- The carrier runs at MIDI pitch. Each voice integrates 16 rotating-frame offsets. Its fixed Gaussian-like quantiles are symmetric in Hz and sum to zero, including across retriggers. The highest natural offset corresponds to the Spread setting in cents. The phase pattern rotates between note-ons independently of the quantiles.
- The Cartesian mean field gives an O(N) derivative. The coupling terms sum to zero. The implementation uses cycles, Hz and the inverse sample rate. Normalized coupling is κ from 0 to 2.5. The finite-population calibration uses Kc = 1.08 times the positive frequency spread in Hz, with a 0.5 Hz floor. The floor permits attraction at zero spread. A perfectly uniform population can remain balanced at zero spread until perturbed.
- The optimized engine uses an explicit midpoint slope over up to 32 samples. The stride halves at high phase rates until the predicted excursion fits the configured bound. Phases advance every sample, and coupling and MIDI expression smooth over 10 ms. The diagnostic runner also exercises a 16-sample cap and an audio-rate midpoint reference. The reference measures short-time trajectory and order agreement. Long-term agreement around the transition is assessed with order statistics because individual phase trajectories can diverge.
- Audio reads interpolated tables. Harmonic uses four weighted partials, and saw uses up to 128 partials. Each note blends safe bands with a conservative frequency budget that allows for detuning and coupling modulation. Higher bands are excluded before Nyquist. The audio waveshape does not enter the mean-field calculation.
- Interleaved pan weights send adjacent frequency ranks to opposite sides. Each voice uses population-normalized sums and a 45 ms gain follower. Full compensation multiplies the natural sum by the requested estimated gain law relative to the coherent gain, preserving the lock point and lifting incoherent segments. The estimate follows the fundamental order statistic. Upper harmonics and stereo differences can still vary in level. The final soft ceiling is below 0.98 full scale.
- The DSP uses fixed storage and scalar arithmetic. The processor publishes an atomic scope snapshot at approximately 60 Hz, and the editor reads it at 30 Hz. No allocation, mutex, logging or filesystem work occurs in the audio callback.

## Verification

- CTest passed on GANTRY at 44.1, 48 and 96 kHz with blocks of 32, 128, 257 and 1024 samples. It covers pitch, independent zero-coupling trajectories, MIDI offsets, velocity, channel pressure, CC1, sustain, voice stealing and note release, the ADSR, waveform bandwidth, finite output, state restoration and continuous automation. The Windows VST3 also passed pluginval strictness 8 with GUI tests skipped. The suite separately instantiated and captured the live editor.
- For A3 at 30 ct, mean order was approximately 0.18 at κ=0, 0.56 at κ=0.98 and 0.98 at κ=2.5 (48 kHz). At κ=0.98 across MIDI 36–84, late-window mean order was 0.50–0.59 with standard deviation 0.09–0.16. The intermediate regime therefore contains ongoing fluctuations even at a fixed setting.
- Over 240 short-window cases per stride cap, the greatest absolute order error relative to the audio-rate reference was 0.0060. Maximum unit-circle chord distance was 0.075. Late-window mean order differed by at most 0.020 across three octaves and three regimes. The adaptive 32-sample cap was selected for the shipped engine. It takes shorter steps as pitch, spread or attraction increase.
- At 48 kHz with 128-sample blocks and eight active voices, the measured p99 callback work was around 9% (sine and harmonic) to 12% (saw) of the deadline on GANTRY's Core i5-2400. At 96 kHz the saw run was around 23% at p99. Stress peaks stayed below 0.94 full scale. These are offline processor timings.
- Across the swept waveform and width combinations, the RMS excursion per up or down sweep was 9.18–11.27 dB without compensation and 1.30–3.35 dB at full compensation. The greatest sweep test peak was 0.1695 full scale. These are physical signal levels. Perceived loudness and musical usefulness remain for audition.

The diagnostic CSVs include per-octave mean and standard deviation of synchrony, level sweeps in both directions for each waveform at widths 0, 0.5 and 1, and integration error by note, spread, coupling and sample rate. The seven WAVs include sustained chords in each waveform, a long intermediate saw chord, and a held note under slow and fast coupling gestures.

Next musical check is to hold a chord in **Crossing**, compare compensation at 0 and 1, and choose the range of intermediate behavior worth keeping before adjusting the coupling law. Cross-voice coupling is deferred. Future research can test rational-frequency locking and harmonic phase relationships between populations on different MIDI notes.

This instrument uses the repository's AGPL-3.0-only licensing convention. See [LICENSE](LICENSE).
