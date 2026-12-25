# HoloVox by ECHOSCAPE

HoloVox: a singing vocal synth that sings your lyrics. Sing, choir and tempo-synced chop modes, six voices, built-in FX and macros.

![HoloVox](previews/HoloVox_PERFORM.png)

| | |
|---|---|
| ![VOICE](previews/HoloVox_VOICE.png) | ![CHOP](previews/HoloVox_CHOP.png) |
| ![FX](previews/HoloVox_FX.png) | ![MACRO](previews/HoloVox_MACRO.png) |

## Downloads (version 1.0.0)

- [`ECHOSCAPE-HoloVox-v1.0.0-MPC-Gen1.zip`](dist/ECHOSCAPE-HoloVox-v1.0.0-MPC-Gen1.zip): MPC Live, Live II, One, One+, X, X SE, Key 61/37, Force (32-bit)
- [`ECHOSCAPE-HoloVox-v1.0.0-MPC-Gen2.zip`](dist/ECHOSCAPE-HoloVox-v1.0.0-MPC-Gen2.zip): MPC Live III, MPC XL and later (64-bit); effects also load on the MPC Sample
- [`ECHOSCAPE-HoloVox-v1.0.0-Windows-CLAP.zip`](dist/ECHOSCAPE-HoloVox-v1.0.0-Windows-CLAP.zip): Windows 64-bit CLAP
- [`ECHOSCAPE-HoloVox-v1.0.0-Windows-VST3.zip`](dist/ECHOSCAPE-HoloVox-v1.0.0-Windows-VST3.zip): Windows 64-bit VST3

The same zips can be attached to a GitHub release.

## Install on the MPC

Needs MPC OS 3.10.1 or later with External Plugin Support turned on:
Preferences > Enhancements (Beta) > Enable Enhancements and External Plugin Support.

  1. Unzip.
  2. Copy the folder "ECHOSCAPE - VST - HoloVox" into a folder named "VST2 Plugins"
     at the top of your MPC's drive (internal drive, SD card or USB stick). Create the folder if needed.
  3. Restart the MPC, then load HoloVox as a plugin instrument.

Each zip also has an INSTALL.txt.

## Source

Full MPC Plugin SDK project: `src/` (engine and plugin), `skin/` (skin builder), `skins/` (built skin), `ui.json`, `plugin.json`, plus the original notes in `PLUGIN-NOTES.md`. Build with `python3 tools/build.py "plugins/HoloVox" --target all` from the SDK.

*Screens above are rendered with the MPC Plugin SDK previewer; XY pads and live meters are drawn by the MPC itself.*

---
ECHOSCAPE · [thumpermusic.us](https://www.thumpermusic.us) · [Bandcamp](https://thumper1.bandcamp.com/) · [Ko-fi](https://ko-fi.com/jamiestarrmusic)
