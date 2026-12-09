# Grand-mère

A free semi-modular synthesizer plugin (VST3, Windows), rebuilt after a classic analog synth. I made it
because I wanted to play that instrument without owning it, and to understand how it works.

![The Grand-mère front panel](images/facade.png)

It is monophonic, with 35 patch points you cable with the mouse, an arpeggiator, a sequencer and a
spring reverb. It is part of **Analogue Touch**, a small collection of plugins I make:
https://analogue-touch.github.io

> **This is a beta.** The sound is settled, but the front panel may still change. If something is
> wrong, please [open an issue](https://github.com/analogue-touch/grandmere/issues/new/choose).

## Download and install (Windows, 64-bit)

1. Download `Grandmere-0.1-beta-windows-x64.zip` from the
   [Releases page](https://github.com/analogue-touch/grandmere/releases) and unzip it.
2. Copy the **`Grandmere.vst3` folder** (the whole folder, not just what is inside) to one of these:
   - **No admin rights needed:** `%LOCALAPPDATA%\Programs\Common\VST3\` (paste that into the Explorer
     address bar; create the folders if they don't exist).
   - **For all users:** `C:\Program Files\Common Files\VST3\` (Windows will ask for admin rights).
3. Restart your music software, or ask it to rescan plugins. Grand-mère shows up as an instrument,
   under "Analogue Touch".

Notes:
- Many hosts scan the first folder, but not all of them. If yours doesn't, add that folder in its
  plugin settings, or use the second one.
- If your host won't let you replace the file, close it first: it locks the plugin while it is loaded.
- The plugin is not code-signed. If Windows SmartScreen or your antivirus complains, right-click the
  zip, open Properties and tick **Unblock** before unzipping. The SHA-256 of each zip is in the
  release notes, so you can check what you downloaded.
- A Mac version will come later.

## What's inside

- **Two oscillators.** Four waveforms, sync, linear frequency modulation. The sawtooth is rounded
  the way the original's is.
- **A mixer that saturates**, like the original transistor circuit: linear, then a hard stop that sits
  higher on the positive side than on the negative one.
- **A 4-pole ladder filter** built from the schematic, transistor by transistor, and checked against a
  SPICE simulation of the circuit.
- **A capacitor-based ADSR envelope and a differential-pair VCA**, both following the schematics of
  the modules the instrument descends from.
- **A spring reverb**, an LFO with sample-and-hold, a high-pass filter, an attenuator and a multiple.
- **All 35 jacks of the panel**, cabled with the mouse. Click a plugged input to pick the cable up
  again; double-click to remove it.
- **An arpeggiator and a sequencer** that follow the host tempo, with three 256-step sequences saved
  in your project.
- **Presets.** Ten come with it, and you can save your own with all the knobs and cables.

All the research is written up in [docs/](docs/README.md): the circuits, the measurements, the choices
I made by ear, and what is still uncertain.

## Presets

Click the **PRÉRÉGLAGES** (presets) tape on the panel, in the left-hand section:

- **Enregistrer le patch…** saves every knob and cable under the name you choose;
- **Mes préréglages** lists yours;
- **Ouvrir le dossier** opens `Documents\Analogue Touch\Grand-mère\Préréglages`.

A preset is a small readable text file ending in `.grandmere`, and you can share it. The arpeggiator
and sequencer steps, and the PLAY and HOLD keys, are not part of it: they stay in the project.

## Build from source

You need CMake 3.22 or newer and a C++17 compiler. On Windows, that means the Visual Studio 2022
Build Tools.

```
git clone --recursive https://github.com/analogue-touch/grandmere.git
cd grandmere
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target Grandmere_VST3 GrandmereRender
```

JUCE 8.0.4 comes as a submodule, in `JUCE/`. The plugin ends up under
`build\Grandmere_artefacts\Release\VST3\`.

### Tools

- **`GrandmereRender <folder>`** plays the plugin without a host. It writes a series of scenarios as
  WAV files (bass, resonance, sync, spring, arpeggio…) and screenshots of the panel. Two variants:
  - `GrandmereRender --prereglages <folder>` renders one phrase per factory preset. It also checks that
    a saved patch comes back identical, and that booby-trapped files, a runaway patch loop and a
    damaged project don't break anything;
  - `GrandmereRender --calage` checks the filter against the simulated circuit.
- **`GrandmereBancUI`** (target `GrandmereBancUI`) times how long the panel takes to draw.
- **`docs/spice/`** holds the SPICE simulations of the original circuits (ngspice 47).

## Report a problem

[Open an issue](https://github.com/analogue-touch/grandmere/issues/new/choose). The form asks for the
plugin version, your host and Windows version, and what you did. A short audio clip or a saved preset
helps a lot. Questions and ideas are welcome there too.

## License

Grand-mère is free software under the **GNU AGPL v3** ([LICENSE](LICENSE)): you can use it, study it,
change it and share it, as long as what you share stays under the same license, with its source. It is
built with [JUCE](https://juce.com), used here under that same license.

The panel font is **Silkscreen**, by Jason Kottke, under the SIL Open Font License 1.1 (see
[ressources/Silkscreen-OFL.txt](ressources/Silkscreen-OFL.txt)).

Brand names quoted in the research paper belong to their owners. Grand-mère is not affiliated with
those makers and not endorsed by them.

## Support

Grand-mère is free, with no strings attached. If you'd like to give something back, you can leave a
tip on my Ko-fi page, "Touf - Analogue-touch". Nothing is locked behind it.

## Credits

Made by Touf. The code and the research were written with the help of an AI (Claude, by Anthropic); I
decided every sound choice by ear.

*Lire en français : [README.fr.md](README.fr.md)*
