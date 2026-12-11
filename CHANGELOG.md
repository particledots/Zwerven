# Changelog

## 0.1.0 — first build (milestone 1)

- A random rhythm and melody MIDI effect ported from the open-source firmware of Mutable Instruments Marbles by Emilie
  Gillet (MIT licence), changed; not affiliated.
- The t section with all 7 models (Balanced is the firmware's hidden one), Rate / Range in Sync (Logic's tempo and
  position) or Free, Bias, Jitter, gate Length and Vary; the X section (Spread, Bias, Steps, Mode, Range, Clock) with
  the 6 firmware scales and 28 particledots scales, Key and Octave; Y; Deja Vu for t and X with Amount, Loop length
  and Lock (a locked loop is saved with the project).
- Three voices (t1/X1, t2/X2, t3/X3) as notes (pitch or a drum note, own channel); Y and X1-X3 as 14-bit CC on
  channel 6, with the Zwerven Mapper for Scripter.
- The complete control list (46 controls, including milestone 2's, dimmed). Panel in the gold sections look, Zoom 75
  to 200 %.
- Tested in Logic on 2026-12-11 (Bryn: "everything works as described"; install, panel, default melody, same start on
  every play, locked loop kept across stop and save/reopen, Cycle Repeat and Evolve, nothing left sounding after Stop
  or bypass, Zoom). CI run 48778109548: every job green.
