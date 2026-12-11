# Changelog

## 0.2.0 — notes in (milestone 2)

- Input: Notes (your notes are the X source; Bias transposes, Spread sets its reach; shift register with a single X
  clock), X Clock: Your Notes (the firmware's clock follower), and Learn (the firmware's scale recorder, 4 Learned
  slots saved with the project). While Logic plays in the first two, your notes are used up, not passed on, and notes
  come 2 ms later.
- No new controls. Sounds made with 0.1.0 are unchanged (checked against a frozen copy of the 0.1.0 engine). One
  exception: a project where "Notes (M2)", "Your Notes (M2)" or a Learned scale had been picked from Logic's own
  controls view now acts on it.
- Tested in Logic on 2026-12-11 on the Intel Mac (Bryn: "works"; Input Notes, Your Notes clock and shift register,
  Learn into Learned 1 and kept after save/reopen, nothing left sounding after Stop). CI run 48786073813: every job
  green.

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
