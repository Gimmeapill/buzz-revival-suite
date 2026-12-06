# Buzz Revival Suite

**Modern, Standalone CLAP Revivals of Classic Jeskola Buzz Machines.**

[![Vibe Coded](https://img.shields.io/badge/Vibe%20Coded-100%25-blueviolet)](https://github.com/Gimmeapill/buzz-revival-suite)
[![Format: CLAP](https://img.shields.io/badge/Format-CLAP-orange)](https://cleveraudio.org/)
[![Zero Wrappers](https://img.shields.io/badge/Dependencies-Standalone%20C%2B%2B17-brightgreen)](#architecture)

## Overview

**Buzz Revival Suite** revitalizes classic synthesizers, drum machines, and audio effects from the legendary [Jeskola Buzz](http://jeskola.net/buzz/) era as native, cross-platform **CLAP** plugins for modern DAWs (Bitwig Studio, REAPER, Ardour, Studio One, FL Studio, etc.).

## Architecture

- **100% Standalone — No `buzzlib`, No Wrappers, No Wine:** None of the plugins in this repository link against `buzzlib`, wrap legacy Windows DLLs, or require Wine. Every machine is compiled directly as a native C++17 CLAP shared library.
- **Zero OS / GUI Dependencies:** All plugins use standard C++17 + the MIT-licensed CLAP SDK with no X11, GTK, Cocoa, or Win32 GUI dependencies, ensuring full portability across Linux (X11 & Wayland), macOS, and Windows. Every CLAP host renders its own native parameter UI automatically.
- **High Sample-Rate Ready:** DSP filters, envelopes, and control-rate timers are calibrated to behave consistently from 44.1 kHz through 96 kHz+.

## "Vibe Coding" & Authorship

This project is a collaboration between human curation and AI implementation.

* **Concept & Curation**: `gimmeapill`
* **Implementation**: AI-assisted C++17 / CLAP codebase, guided by iterative audio testing and refinement.

## Credits & Acknowledgements

We stand on the shoulders of giants. All credit for the original DSP concepts and machine designs goes to the original Buzz machine authors.

- **Original Buzz Machines Source Reference:** [Buzztrax/buzzmachines](https://github.com/Buzztrax/buzzmachines)

### Ported & Reimplemented Machines

| Machine Name | Original Author | Type | Description | Status |
| :--- | :--- | :--- | :--- | :--- |
| **FSM KickXP Revival** | **FSM** | DSP Port | Dedicated kick drum synthesizer with pitch envelope, buzz/click/punch stages, and drive. | ✅ Ready |
| **PrimiFun Revival** | **Geonik (George Nicolaidis)** | DSP Port | Pulse synth with amplitude-driven resonant low-pass filter and bus saturation. Features 4-voice dynamic polyphony (1–8), 96 kHz filter calibration, Buzz Hold Mode, and Preset Bank. | ✅ Ready |
| **Aggressor 303 Revival** | **Oomek** | DSP Port | TB-303 acid bassline synth with bandlimited saw/square oscillators, 3-pole resonant LP filter with Oomek's original Q compensation curve, acid clipper, mono legato slide (~60 ms), accents, and Preset Bank. | ✅ Ready |
| **FSM Infector Revival** | **FSM** | DSP Port | Dual bandlimited oscillator + sub-oscillator synth with 18 original 6th-order filter modes, dual LFOs (17 shapes), Buzz Hold Mode, dynamic polyphony (1–8), and Preset Bank. | ✅ Ready |
| **WoodOne Revival** | **Bigyo** | **Clean-Sheet Reimplementation** | Clean-sheet physical-modeling reimplementation inspired by Bigyo Wood One (original source unavailable). Combines a noise/pulse + pick-position comb exciter, fractional-delay Karplus-Strong waveguide string with 2-stage all-pass piano dispersion (`Inharmonicity`), and a tunable wooden body resonator. | ✅ Ready |
| **FSM PhatMan Revival** | **FSM** | DSP Port | Stereo flanger/chorus audio effect with all 8 original LFO wavetables (including `Phat` bi-parabolic arch and `Weirdo 1–3`), mono-summed cross-feedback (`-100%` to `+100%` with `0.995` limiter), stereo phasing (`-180°..+180°`), host-synced LFO rates, anti-click delay smoothing, and Preset Bank. | ✅ Ready |
| **PizzaBuffer Revival** | **DedaCode (Lustri Daniele)** | **Clean-Sheet Reimplementation** | Clean-sheet reimplementation of DedaCode PizzaBuffer v2.0 (original source unavailable). Tempo-synced stereo beat-repeat/stutter effect (`1/8`–`4` ticks), `0–16` repeats, Reverse (`No Rev./All/Even/Odd`), Silent (`No Silent/Even/Odd`), Fade, `Dry Thru` pause/continuous modes, live roll slicing, and Preset Bank. | ✅ Ready |
| **FSM PanzerDelay Revival** | **FSM** | DSP Port | Stereo tempo-synced delay (`Ticks`, `Ticks/256`, `Samples`, `ms`) with independent L/R delay lengths, constant-power Dry/Wet panning, `FB PingPong`, `FB Spread`, 96 kHz-calibrated RBJ LP/HP/BP feedback filter, feedback limiter, and Preset Bank. | ✅ Ready |
| **rIDMa Revival** | **LarsHaKa (Lars Hamre / waka x)** | **Clean-Sheet Reimplementation** | Clean-sheet reimplementation of LarsHaKa rIDMa (original source unavailable). Double-buffered reverse delay and randomizing buffer dizzyficator (`Length`, `Count 1–16`, `Reverse %`, `Crossfade %`, `Repeat %`, `Silence %`, optional `Tempo Sync`, `Wet/Dry Mix`, and Preset Bank). | ✅ Ready |

## Shared Preset Bank & Live Snapshots (`common/PresetBank.h`)

**PrimiFun**, **Aggressor**, **Infector**, **WoodOne**, **PhatMan**, **PizzaBuffer**, **PanzerDelay**, and **rIDMa** share a lightweight, zero-dependency JSON preset bank (`common/PresetBank.h`) with built-in factory presets and live snapshot controls exposed as standard CLAP parameters:

- **`Preset Bank` (`0 = Manual`, `1–64`)** & **MIDI Program Change (`PC 0–63`)** — recall any preset and update host UI knobs.
- **`Save Overwrite`** — overwrite the active preset slot on disk with current parameters.
- **`Save As New`** — append current parameters as a new `"Snapshot NN"` preset.
- **`Reload Bank`** — hot-reload `presets.json` from disk without restarting the DAW.

User preset bank locations (auto-created on save):
- **Linux:** `~/.config/<PluginName>/presets.json`
- **macOS:** `~/Library/Application Support/BuzzRevival/<PluginName>/presets.json`
- **Windows:** `%APPDATA%\BuzzRevival\<PluginName>\presets.json`

## Contributing

* **Format Ports**: VST3 / AU ports are welcome (clean C++17 codebase).
* **New Machines**: Suggestions for the next machine to revive are open.

## License

[MIT License](LICENSE)
