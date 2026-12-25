# HoloVox — ECHOSCAPE (MPC instrument plugin)

A singing vocal synth for the MPC, in the spirit of vocal-synth keyboards and Vocaloid-style voices, played like a vocal instrument such as Output Exhale. It **sings words**: every note sings the next syllable of a lyric phrase. There are no samples. The voice is synthesized live (a glottal source and breath noise through five formant filters, plus consonant noise bands), so it can sing anything you type.

Yamaha's Vocaloid voice banks and Casio's vocal samples are proprietary and can't be included. HoloVox is an original voice built from scratch.

## Modes

| Mode | What it does |
|---|---|
| **Sing Mono** | Each note sings the next syllable, legato with a springy, vocal-synth glide and delayed vibrato. Going back to a held note re-pitches without a new syllable |
| **Sing Poly** | Polyphonic. A chord (notes within 30 ms) sings one syllable together |
| **Choir** | Held vowel pads (Aah, Eh, Ee, Oh, Ooh, or Auto from the phrase) with an extra unison voice |
| **Chop** | Hold notes and the voice chops through the phrase in a tempo-synced rhythm. 12 patterns, 1/8 to 1/32, gate length, and pitch moves (octave up, octave jumps, fifths, random) |

The phrase restarts when the MPC's transport starts, when you pick another phrase, or after 2.5 seconds of silence.

## Lyrics

* **36 built-in phrases:**
  * vocal-chop staples: ooh, aah, la la la, na na, yeah yeah, hey hey…;
  * solfege: do re mi;
  * romaji: a i u e o, kira kira, suki da yo, aishiteru;
  * pop words: baby, angel, forever, starlight, sugar rush, glitter, cyber heart…
* **Your own lyrics:** put `.txt` files in **`<drive>/HoloVox/Lyrics/`**, one phrase per line. Hyphens split syllables (`you're my sug-ar high`), spaces split words, and lines starting with `#` are ignored. Up to 256 phrases total. A starter file ships in `Content/Lyrics`.
* **Spelling:** HoloVox follows common English and romaji rules. That covers the silent e in "time" and "close", diphthongs like "stay", "light", "now" and "boy", and consonant pairs like sh, ch, th and ng. If a word sounds wrong, respell it the way it sounds (`ny-oo`, `ka-wa-ii`).

## Voices and sound

* **Voices:** Angel, Pop, Kid, Boy, Deep, and Robo (a buzzy, robotic, Vocaloid-style edge). Formant (±12 st) changes the throat size without changing pitch.
* **Voice controls:** Breath, Vibrato and rate, Glide, Attack, Release, Consonants (from crisp to vowels only), Unison (1–4) and Detune.
* **FX chain:** Drive → Crush (bit and sample-rate) → Filter (LP/HP/BP) → Chorus → Delay (synced) → Reverb → Limiter.
* **Macros (Q-Links 1–4 on the PERFORM page):**
  * **Breath:** airy and close.
  * **Robot:** hard-tuned: no vibrato, instant glide, buzzier and crushed.
  * **Space:** more reverb and delay.
  * **Glitter:** octave-up doubler, chorus, sparkle.
* **Performance:** the pitch bend wheel bends ±2 semitones and the mod wheel adds vibrato.

## Programs

Pop Star · Angel Choir · Hyper Chops · Robo Idol · Kira Kira · Deep Monk Pad · Solfege Lead · Glitter Gun

## Screens

* **F1 PERFORM** (hyperpop): the lyric being sung and the phrase name, Mode buttons, Voice buttons, the four macro readouts, and a big XY pad (X = Formant, Y = Breath).
* **F2 VOICE**, **F3 CHOP**, **F4 FX**, **F5 MACRO:** themed knob pages.

## Building

```bash
cd mpc-plugin-builder-sdk
python3 tools/build.py "path/to/HoloVox" --target native --toolchain gcc   # once: writes build/params.json
python3 "path/to/HoloVox/skin/build_skins.py" --sdk .                      # writes skins/
python3 tools/build.py "path/to/HoloVox"                                   # full build (zig): arm32 + arm64 + output folder
```

Copy **`ECHOSCAPE - VST - HoloVox`** into `VST2 Plugins` and load it as a plugin instrument. Put your lyric files in `HoloVox/Lyrics` at the top of the same drive. If the MPC rejects the custom page, rebuild the skins with `--basic`.

## Tested here

* `host_sim`: passes with no warnings across seeds and buffer sizes, including state save/restore.
* All 8 programs render cleanly with no NaN or clipping.
* **Formants:** the rendered vowels show their formants in the right places. For example, "aah" peaks near 880 Hz, "eh" near 660 and 2200 Hz, and "ee" near 2860 and 3300 Hz.
* CPU is 1–4% of one desktop core: the choir with unison costs the most. Please check the load on the MPC with Unison 4 in Choir mode.
* Not tested on hardware yet: the PERFORM page buttons and the XY pad.
