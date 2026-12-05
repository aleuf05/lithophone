# Lithophone-05 / MÖBIUS

This is the Stage One oscillator audition harness. It uses the production candidate from Engineering Directive 002 and a small JUCE parameter panel. Stage Two requires the Admiral's musical approval.

## Audition

Start at **Center 3.5**, **Focus 2**, and **Spacing Ratio 1**. Hold A3, move Center up, and vary Focus at a fixed Center. Then try ratios **1**, **3/2**, and **2** with the ratio detent menu. For an inharmonic texture, choose **Absolute Hz** and set it to **173 Hz**. Relative and absolute spacing have separate retained settings.

Try **8 Hz** for slow beating and then **0 Hz** to freeze the spacing phase. The 0–20 Hz region is labeled on the harness. It is an audition range for beating and gate-like rhythms. An exact zero causes all partials to coincide at the MIDI carrier. Width ranges from mono to a symmetric 90-degree projection. Dispersion is experimental.

## Build and run

The JUCE checkout is pinned to `654bdbc7a9db0dae90849b44abe91f339e9f0768`, shared with the previous instruments. Run these commands from `projects/lithophone-05` on GANTRY:

```powershell
cmake --preset windows-x64 -DJUCE_DIR=E:/dev/libs/JUCE
cmake --build --preset windows-release
ctest --test-dir build/windows -C Release --output-on-failure
& .\build\windows\Release\MobiusVerify.exe build/windows/audition
```

The Windows x64 VST3 directory is `build/windows/Lithophone05_artefacts/Release/VST3/Lithophone-05 MOBIUS.vst3`. Copy the entire bundle to the standard VST3 location and scan from the host. The standalone is under `Release/Standalone`.

On macOS with the shared JUCE checkout under `libs/JUCE` and Xcode installed:

```sh
cmake --preset macos
cmake --build --preset macos-release
ctest --test-dir build/macos -C Release --output-on-failure
```

The macOS preset includes AU, VST3 and standalone. macOS build and host compatibility require validation on LYRA.

## Implementation decisions

- Each voice has independent double-precision carrier and spacing phases, fixed storage for up to 256 coefficients, and a short fixed audition envelope. The AU/VST3 wrapper provides eight MIDI voices, velocity, sample-offset events, ±2-semitone channel pitch bend, sustain, voice stealing and automation/state via APVTS. The generic JUCE controls keep Stage One small.
- Center is the mean index of the **untruncated amplitude** distribution. It is logarithmically mapped, and Focus is exponential. The audible centroid changes when spectral boundaries or the partial budget remove upper energy. No frequency-tracked Center mode was added.
- A recurrence computes coefficient magnitudes; a complex second-difference rotation produces the quadratic phase. The audio path evaluates the retained polynomial with complex Horner. Pitch and spacing are smoothed per sample. A rise-rate guard gives upper partials time to fade when spacing increases sharply. Spectral changes are calculated at 32-sample intervals and interpolated to the next coefficient set. Static coefficients use a separate, cheaper path. The taper begins at 82% of Nyquist and reaches zero at 98%. Coefficient tail pruning and the 128-partial harness cap bound work. The verifier retains a 256-partial comparison. The cap matters most at low spacing and Focus near 1.
- The normalization uses the squared retained, tapered coefficients to target −24 dBFS RMS per voice at full velocity and zero output gain for separated partials. At zero spacing, coefficients sum coherently. For note-ons in the gating region, a bounded phase search chooses a beat phase where the magnitude is near one. Held notes keep their current beat phase when spacing changes, so entering zero can freeze at a higher or lower level than a fresh zero-spacing note. The packet did not specify an exact initialization algorithm, so this is the Stage One policy.
- The equal-power projection puts the real component in mid and the imaginary component in side. At maximum width, their weights are both `1/sqrt(2)`, and symmetric left/right projections are 90 degrees apart. The fold-down cancels the side and attenuates the mid by 3 dB relative to Width 0. A final soft ceiling protects headroom for dense notes and large crest factors.
- The direct first-order Möbius reference is available to tests. With Focus 1, spacing equal to the carrier, and zero dispersion, the normalized spectral engine reproduces the DC-removed reference shape up to taper, truncation and gain. There is no original per-note XY control or complex-circle editor in this harness.

## Verification and next decision

- The mathematical checks reproduced the negative-binomial centroid, disk-automorphism identity and finite-series agreement, retained-coefficient energy, and the quadratic harmonic phase law. Zero-spacing note-on amplitude and held-note transitions were exercised separately. State restoration returned identical sample-offset playback after a pitch-wheel event.
- Across 44.1, 48 and 96 kHz and MIDI 45–105, static output differed from an independent retained-partial sum by at most −106.7 dBc RMS. This residual includes reconstruction error. A separate 5 Hz Center modulation test generated adjacent sidebands at −33.4 dBc around the 1240 Hz partial. This confirms modulation-generated sidebands and leaves wideband dynamic alias rejection for further characterization.
- Width 1 produced near-zero stereo correlation with a measured −3.01 dB mono fold-down relative to stereo RMS. The sustained automation test ran 30 seconds at 96 kHz. Eight-voice stress at +6 dB stayed below full scale, but peak limiting engaged under that extreme condition.
- All 13 renders matched −24 dBFS RMS over the active comparison window. On the matched dispersion render, crest factor moved from 21.2 dB (off) to 17.7 dB (moderate) and 12.2 dB (strong). Coefficient magnitudes were unchanged and the static CPU medians were similar. Musical usefulness of dispersion remains an audition decision.
- GANTRY's Core i5-2400 timing at 48 kHz / 128 samples with eight voices and dynamic controls was 23.5% of the deadline at median and 85.4% at p99 with 128 partials, versus 30.4% and 127.7% with 256. The 128-partial harness still had occasional missed deadlines at 48 kHz and exceeded the deadline at p99 at 96 kHz under stress. Audition at 44.1 or 48 kHz with larger buffers. CPU figures are from the offline callback-work benchmark and include scheduler delays.
- CTest and Windows pluginval strictness 8 passed. The pluginval GUI suite was skipped. FL Studio and Logic playback remain for host audition.

The audition directory contains RMS-matched examples, including a held spacing gesture through 8, 0, 24 and 6 Hz, and three otherwise identical dispersion passes. Audio is 48 kHz, 24-bit stereo. The dynamic example sweeps Center, Focus, spacing, width and bend. Compare the level-matched files before deciding whether the inharmonic and gating regions justify a production interface.

Comparison data supplied by Claude can be added when available. The checks here were reproduced independently. Asymmetric multipole synthesis, performance modulation, a dedicated spectral display and production presets remain outside Stage One.

[License](LICENSE)
