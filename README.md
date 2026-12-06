# Buzz Revival Suite

**A Modern Re-imagining of Classic Buzz Machines using AI assistance.**

[![Vibe Coded](https://img.shields.io/badge/Vibe%20Coded-100%25-blueviolet)](https://github.com/gimmeapill/buzz-revival-suite)
[![Format: CLAP](https://img.shields.io/badge/Format-CLAP-orange)](https://cleveraudio.org/)

## Overview

**Buzz Revival Suite** is a project dedicated to porting and revitalizing classic DSP plugins from the legendary [Buzz Tracker](http://jeskola.net/buzz/) era.

The goal is to preserve the unique character and sound of these vintage machines while making them available as modern, cross-platform plugins (starting with CLAP) for today's DAWs (Bitwig Studio, Reaper, etc.).

## "Vibe Coding" & Authorship

This project is a collaboration between human curation and AI implementation.

* **Concept & Curation**: `gimmeapill`
* **Implementation**: AI-assisted C++17 / CLAP SDK codebase, guided by iterative refinement and audio testing.

## Credits & Acknowledgements

We stand on the shoulders of giants. All credit for the original DSP concepts and machine designs goes to the original Buzz machine authors.

- **Original Buzz Machines Source Reference:** [Buzztrax/buzzmachines](https://github.com/Buzztrax/buzzmachines)

### Ported Machines

| Machine Name | Original Author | Description | Status |
| :--- | :--- | :--- | :--- |
| **FSM KickXP Revival** | **FSM** | Dedicated kick drum synthesizer with pitch envelope and drive. Refined with extended range and clean transient handling. | ✅ Ready |
| **PrimiFun Revival** | **Geonik (George Nicolaidis)** | Pulse synth with amplitude-driven resonant low-pass filter and bus saturation. Features 4-voice dynamic polyphony (1–8), sample-rate-invariant filter scaling (44.1–96 kHz+), Buzz Hold Mode (ignore MIDI Note-Off), MIDI Program Change, and optional user JSON preset bank (`~/.config/PrimiFun/presets.json`). | ✅ Ready |
| **Aggressor 303 Revival** | **Oomek** | TB-303 acid bassline synthesizer with bandlimited saw/square oscillators, 3-pole resonant low-pass filter with Oomek's original Q compensation curve, acid clipper, mono legato slide (~60 ms), velocity-triggered accents, 96 kHz sample-rate calibration, MIDI Program Change, and optional user JSON preset bank (`~/.config/Aggressor/presets.json`). | ✅ Ready |

## User Preset Banks (Optional)

Both **PrimiFun** (`~/.config/PrimiFun/presets.json`) and **Aggressor** (`~/.config/Aggressor/presets.json`) ship with 5 built-in factory presets and can be extended or overridden with a plain JSON file. Presets can be recalled via the **`Preset Bank`** CLAP parameter (`1..N`) or standard **MIDI Program Change (`PC 0..N-1`)**.

### PrimiFun Example (`~/.config/PrimiFun/presets.json`)

PrimiFun ships with 5 built-in factory presets (`Buzz Default`, `Feedback Growl`, `Acid Pluck`, `Resonant Lead`, `Deep Drone`).  
You can override or extend them by placing a plain JSON file at `~/.config/PrimiFun/presets.json`:

```json
{
  "presets": [
    {
      "name": "My Feedback Patch",
      "attack": 0,
      "decay": 42,
      "sustain": 76,
      "release": 100,
      "pulse": 93,
      "fenv": 5,
      "res": 128
    }
  ]
}
```

Presets can be recalled via the **`Preset Bank`** CLAP parameter (`1..N`) or standard **MIDI Program Change (`PC 0..N-1`)**.

## Contributing

* **Format Ports**: VST3 / AU ports are welcome (clean C++17 codebase).
* **New Machines**: Suggestions for the next machine to revive are open.

## License

[MIT License](LICENSE)
