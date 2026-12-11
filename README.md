# Zwerven

A random rhythm and melody MIDI effect for Logic Pro (AU, with a VST3 alongside). Three random gate streams (t1, t2,
t3) play three random voltages (X1, X2, X3) as notes; a slow random value (Y, and optionally X1-X3) goes out as 14-bit
MIDI CC; Deja Vu recycles or locks the random choices. Locked to Logic's transport.

It is a port of the open-source firmware of **Mutable Instruments Marbles**, a random sampler by **Emilie Gillet**
(github.com/pichenettes/eurorack, folder `marbles`, with the stmlib library; MIT licence, "Copyright 2015 Emilie
Gillet"). **The code has been changed** (see "What was changed"). Zwerven is **not affiliated with Mutable
Instruments** and does not use their names, logo or artwork.

Status: **version 0.2.0 (milestone 2 of 2, notes in) is finished: tested in Logic on 2026-12-11.** Both milestones are
done; the plugin is complete as planned.

Milestone 2 test result (Bryn, 2026-12-11, Intel Mac, macOS 12.7.8, Logic Pro 10.7.8): "works". The eight steps: Input
Notes follows the keys played and the keys are not heard; Your Notes clock with the shift register (voice 1 the last
note, voice 2 the one before, voice 3 the one before that); Input Random changes X only when a key is played; Learn
counts keys, silences the pitched voices and fills Learned 1, which then plays only the learned notes; the Learned scale
survives save, close and reopen; nothing hangs after Stop with a key held.
CI (run 48786073813): engine tests 4,400 checks; firmware comparison 9,195,940 checks (1,536 runs, free clock) and
3,357,559 checks (558 runs, song-position clock), 0 failures, also on Apple silicon; unchanged since 0.1.0: 164,471 MIDI
events, 0 differences; stuck-note fuzz 216,000 blocks; mapper tests 14,070 checks; engine CPU 0.348 % of one core
(limit 1 %); plugin-layer check 167,275 checks, 0 failures; auval succeeded; pluginval level 5 passed (AU and VST3).

Milestone 1 test result (Bryn, 2026-12-11; the test list asked for both Macs, the M4 Mac mini with Logic 11.2.2 and the
Intel Mac with Logic 10.7.8): "everything works as described". The eight steps: installs and loads in a MIDI FX slot
with the panel as approved; an eighth-note melody from bar 1 with the lamps, the last 16 ticks and the note names
moving; the same start of the melody on every play from bar 1; X Deja Vu Lock with a 4-step loop plays a repeating
figure that comes back the same after stop and after saving, closing and reopening the project; Cycle Repeat gives the
same pass every time and Evolve changing passes; nothing keeps sounding after Stop or bypass; Zoom 150 % and back.
CI (run 48778109548): engine tests 3,395 checks; firmware comparison 4,882,796 checks (816 runs, free clock) and
2,413,246 checks (408 runs, song-position clock), 0 failures, also on Apple silicon; mapper tests 14,070 checks; engine
CPU 0.28 % of one core (limit 1 %); plugin-layer check 170,349 checks, 0 failures; auval succeeded (aumi Zwrv Pdot);
pluginval level 5 passed (AU and VST3).

## The licence in plain words

The firmware is MIT-licensed: anyone may copy, change, share and sell the code, as long as the copyright line and the
permission notice stay with it, and it comes with no warranty. Zwerven does the same: the whole repo is MIT
(`LICENSE`, which also carries Emilie Gillet's notice). Every file taken or adapted from the firmware keeps its notice
at the top, with a line saying what was changed for Zwerven. The fonts are under the SIL Open Font License.

## Install

Take `Zwerven-macOS` from the newest green run on the Actions page, unzip, and double-click
`Install-Unofficial-Plugin.command` (installs the Audio Unit). In Logic: on a Software Instrument track, MIDI FX slot >
Audio Units > particledots > Zwerven. Press play: a random eighth-note melody in C major, C3 to C5. Apple Silicon and
Intel Macs, macOS 11 or newer.

## The panel

The gold sections look of Anamnesis 0.3.1 (`plugin/Source/Style.h` copied unchanged, by way of TrigMatrix; only the
panel size and the title area are Zwerven's). Black panel, gold hairline frames, cream knob caps in gold arcs, blue
lamps as the only colour (on / chosen), Space Grotesk, the title in Marcellus between two ornament lines. 874 x 668 at
100 %, Zoom menu 75 to 200 % (saved with the project).

Sections: **t · Random gates**, **Deja Vu**, **X · Random voltages**, **Live** (the three gate lamps, the last 16 ticks
of t2 for each lane, the note each voice played last), **Y · Slow random** (with its level), **Notes out**,
**CC out · 14-bit**, **Seed · Cycle**. Gold flow lines only draw true connections: t and X into the lanes, the lanes to
the notes, Deja Vu to a section only while it is On or Locked, X2's clock to Y (from whichever t output clocks X2), Y
to CC out only while Y CC is on. Controls that do nothing at the moment are dimmed (the drum note of a voice playing
pitches, a switched-off voice's settings, the Deja Vu knob when no section is On, Key and Octave when no voice plays
pitches, CC channel when no CC is on, Y's controls when Y CC is off, X Range while your notes are the source). While
Learn is on its button carries a blue lamp and counts the notes played. With your notes as the source, the values
under Spread and Bias show how far Bias reaches and how far it is transposing.

Drawing: the fixed artwork is drawn once into a stored picture (again only when the window opens or is zoomed); 30 times
a second only the live parts are redrawn; nothing is drawn while the window is closed.

## How the module maps to the plugin

| Module | Zwerven |
|---|---|
| RATE, RANGE | **Rate** and **Range** (÷4 / ×1 / ×4). **Clock: Sync** (default): Rate picks the firmware's own 9 clock ratios (its external-clock table) times Range: at ×1, whole note to 1/16 note, with dotted and triplet values. **Clock: Free**: the internal clock, 120 BPM at 12 o'clock, ±5 octaves. |
| BIAS, JITTER | the same |
| Model button (3 models; long press: 3 more) | **Model** menu: Coin Toss, Ratios, Drums, Two Coins (independent coin tosses), Fixed Ratio, Three States, and **Balanced** (the firmware's "Markov" model, in the code but left out of the module's menu) |
| Model button held + BIAS / JITTER | **Length** and **Vary** (gate length of t1 and t3, and its randomness) |
| Deja Vu t and X buttons (long press: lock), knob, LENGTH | **t** and **X**: Off / On / Lock; **Amount** (with the notch at 12 o'clock); **Loop**: 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14 or 16 steps (every length the knob reaches) |
| SPREAD, BIAS, STEPS, Mode button, Range button | the same; **Mode** Same / Bump / Tilt; **Range** 2 oct / 5 oct / ±5 (0-2 V, 0-5 V, ±5 V at 1 V per octave; **Octave** is the note at 0 V, default C3) |
| Range button held (scales) | **Scale** (the 6 firmware scales, the 28 particledots scales, 4 Learned slots) and **Key** |
| Mode button held + knobs | **Y Rate** (1/64 to 1 of X2's clock), **Y Spread**, **Y Bias**, **Y Steps** |
| t1, t2, t3, X1, X2, X3 | **voice 1** = t1 plays X1's pitch, **voice 2** = t2 with X2, **voice 3** = t3 with X3. Each voice: On, Plays Pitch or Drum (a fixed note: C1, F#1, D1 by default, which suits the Drums model), MIDI channel (default 1 for all, so one instrument plays everything; give each its own channel for a multi-timbral instrument). Velocity is one setting. |
| Y (and X) outputs | 14-bit CC on channel 6: Y CC 20/52 (on), X1 21/53, X2 22/54, X3 23/55 (off). The Zwerven Mapper (Scripter) turns them into knob movements. |
| t CLOCK input | Logic's transport (Clock: Sync) |
| X CLOCK input | **Clock**: t1 · t2 · t3 (normal), All from t1, All from t2, All from t3 (what patching a t output into it does), Your Notes |
| CV inputs | automation; every continuous control is smoothed with the firmware's own knob filter |
| EXT button, scale recording | **Input: Notes** and **Learn**: your notes become the X source / teach a scale by playing |
| Explicit reset mode | play start (see below) |

Left out: calibration, firmware update, the LED colour-blind mode, the output test mode.

## Notes, CC and the transport

- The module's random section runs at its own **32,000 ticks a second** whatever rate Logic runs at; each tick is
  placed at its own sample. Its gates are delayed 2 ticks after its voltages, as in the firmware.
- A t gate rising starts its voice's note, its falling edge ends it. A t1 / t3 gate can last a whole t2 period (the
  firmware does this when the next coin toss goes to the other output). Notes outside 0-127 move by octaves.
- **Pitch**: Octave + Key + the X voltage at 12 notes per volt, rounded to the nearest semitone. With Steps left of
  12 o'clock (smooth) the note is the value picked at the gate; the smooth curve itself only goes out on CC.
- **Play start**, a **jump**, and the cycle wrap with **Cycle: Repeat** start the random section afresh from **Seed**
  (the module's clock restart: the first decision comes at once). In Sync it starts at the first tick of its own rate at
  or after the play position. **Cycle: Evolve** (default) carries on at the wrap; only the clock lines up again.
- **Stop**, a jump, the wrap, bypass, a reset and All Notes Off end every note Zwerven sent. Nothing plays while
  stopped; Y's CC holds.
- **Settings changed while a note sounds**: the note finishes its length. Switching a voice off or changing its
  channel or Plays ends its note at once. Seed changed while playing: new random numbers from then on.
- **A bounce is identical every time**: same Seed, settings, automation and play start position give the same MIDI at
  any buffer size and sample rate (tested). Starting from another bar gives another (equally repeatable) result from
  that bar, because play start is where the random draws begin.
- **Locked loops**: while t or X Deja Vu is locked (Lock, or On with the knob in the notch), its loop is saved with the
  project and put back at every play start, from its first step.
- **Your MIDI**: everything passes on unchanged, except notes in the two cases under "Your notes". Notes on the same channel and pitch as Zwerven's are counted together
  (a second note-on ends the sounding one first; the note-off goes out when the last of them ends), so nothing hangs.
- **CC**: each output is sent only when it moved at least 0.2 % of its range, or after 100 ms, at most every 6 ms;
  coarse before fine. **Smooth**: Y with Y Steps left of 12 o'clock, X with Steps left of 12 o'clock. **Steps**: the
  rest (Y Steps right of 12 o'clock goes in whole volts, X in scale notes).
- **Channels**: Zwerven's CC uses channel 6 (the other particledots plugins: 16 Ogdoad and Envra ASDR, 15 Strange
  Drift, 14 Func Tione, 13 Tyche RVG, 12 Tetrad, 11 Dichotomy Tree, 10 TrigMatrix, 9 Tides, 8 Stages, 7 Peaks, 1
  Wanderline's notes). **Two plugins on one track must be set to different channels.** None of CC 0, 6, 7, 10, 11, 32,
  38, 64, 98-101, 120-127 is used.

## Your notes (0.2.0)

All MIDI channels are listened to. The last key pressed counts and is held after you let go; keys struck at exactly the
same instant count as one, the highest. Before you have played anything the input sits at the Key's note in Octave.

- **Input: Notes** (the module's external processing): the note you play is the X source. **Octave** transposes it
  (C3 = as played). **Bias** transposes it too, and **Spread** sets how far Bias reaches (±1 octave at 12 o'clock, up to
  ±2). Range does nothing and is dimmed. **Steps** snaps your notes to the Scale (at 12 o'clock your exact notes
  stay; right of it, snapped; further right, only the important notes of the scale).
- **Shift register**: with X Clock on All from t1, t2 or t3, or Your Notes, and Mode on Same, voice 2 plays the note
  before voice 1's and voice 3 the one before that. Voices 2 and 3 stay silent after play start until there is a note
  for them (the module would play a very low one).
- **X Clock: Your Notes**: each new key clocks X, through the firmware's own clock follower (a held key keeps its clock
  input high). With Input on Random, X changes when you play and only then. The rhythm still comes from the t gates:
  your keys choose pitches, they do not fire notes.
- **Used up or passed on**: while Logic is playing with Input: Notes or X Clock: Your Notes, your notes are used up (the
  instrument does not hear them). Stopped, during Learn, and in every other setting they pass on. Controllers and other
  MIDI always pass.
- In those two modes the t gates, and so all notes, come 2 ms later, so a key played on the beat counts for that beat.
- **Learn**: press the button, play, press it again. It fills the Learned slot shown in Scale; with another scale shown
  it first moves Scale to the first empty slot (Learned 1 if all four are full). It needs at least two different notes,
  otherwise the slot stays as it was (an empty slot plays C major). The notes played most are the ones Steps keeps
  longest. The scale is kept relative to Key. While Learn is on, pitched voices are silent (drum voices carry on). The
  4 slots are saved with the project. It uses the firmware's own scale recorder.

## Scales and Steps

Turning Steps right of 12 o'clock keeps the notes whose weight is at least 0, 16, 32, 64, 128, 192, 255: all 12 notes,
then the scale, then fewer, down to the root. The 6 firmware scales keep their own weights. For the 28 particledots
scales the weights follow one rule: root 255; 5th 192 (if missing, b5 in a scale with a minor 3rd, #5 with a major
3rd); 3rd and 7th 128 (if missing, the nearest scale note stands in; the whole-half octatonic gets its diminished
chord); in a 5-note scale the other notes 64; otherwise the scale's colour note (a note not in the nearer of major and
natural minor; if none, the 2nd) 96, a note a semitone above a chord note 24, the rest 48; notes outside the scale 8.
`tools/gen/scales.py` prints the table. On MIDI, Pelog plays C D Eb F# G Ab B and the two raags lose their small
(up to about 15 cents) tuning differences. In C, after the notes outside the scale, notes leave left to right:

| Scale | Order |
|---|---|
| Major (Ionian) | F · A · D · E B · G · C |
| Dorian | D F · A · Eb Bb · G · C |
| Phrygian | Ab · F · Db · Eb Bb · G · C |
| Lydian | D A · F# · E B · G · C |
| Mixolydian | F · A · D · E Bb · G · C |
| Aeolian (Natural Minor) | Ab · F · D · Eb Bb · G · C |
| Locrian | F Ab · Db · Eb Bb · F# · C |
| Harmonic Minor | Ab · F · D · Eb B · G · C |
| Melodic Minor | F A · D · Eb B · G · C |
| Harmonic Major | F · D · Ab · E B · G · C |
| Hungarian Minor | Ab · D · F# · Eb B · G · C |
| Phrygian Dominant | F · Ab · Db · E Bb · G · C |
| Double Harmonic (Byzantine) | F · Ab · Db · E B · G · C |
| Neapolitan Minor | Ab · F · Db · Eb B · G · C |
| Neapolitan Major | F A · Db · Eb B · G · C |
| Enigmatic | B · F# · Db · E Bb · Ab · C |
| Major Pentatonic | D · E A · G · C |
| Minor Pentatonic | F · Eb Bb · G · C |
| Blues | F · F# · Eb Bb · G · C |
| Hirajoshi | D · Eb Ab · G · C |
| In Sen | Db · F Bb · G · C |
| Kumoi | D · Eb A · G · C |
| Iwato | Db · F Bb · F# · C |
| Whole Tone | D · F# · E Bb · Ab · C |
| Octatonic (Whole-Half) | B · D F · Ab · Eb A · F# · C |
| Octatonic (Half-Whole) | A · Eb F# · Db · E Bb · G · C |
| Prometheus | A · D · E Bb · F# · C |
| Chromatic | Db Eb Ab Bb · D F A · E B · G · C |


## The controls (fixed from 0.1.0)

Ids, order, ranges and menus never change; anything new is added at the end. `check/golden/` holds the list and a
saved project of every version; every build checks they all load. Later versions are compared with a frozen copy of
the earlier engine, so old sounds stay the same.

| # | Control | Range | Default | Works from |
|---|---|---|---|---|
| 1 | t Clock | Sync, Free | Sync | 0.1.0 |
| 2 | t Rate | knob | 1/8 note (Sync) | 0.1.0 |
| 3 | t Range | ÷4, ×1, ×4 | ×1 | 0.1.0 |
| 4 | t Model | 7 models | Coin Toss | 0.1.0 |
| 5-8 | t Bias, t Jitter, Gate Length, Gate Vary | knobs | 50 %, 0 %, 50 %, 0 % | 0.1.0 |
| 9 | Deja Vu | knob | about 10 o'clock (22 % new) | 0.1.0 |
| 10 | Loop Length | 1 to 16 (12 lengths) | 8 | 0.1.0 |
| 11-12 | t Deja Vu, X Deja Vu | Off, On, Lock | Off | 0.1.0 |
| 13-15 | X Spread, X Bias, X Steps | knobs | 50 %, 50 %, scale (7 notes) | 0.1.0 |
| 16 | X Mode | Same, Bump, Tilt | Same | 0.1.0 |
| 17 | X Range | 2 / 5 / ±5 octaves | 2 octaves | 0.1.0 |
| 18 | X Clock | t1 · t2 · t3, All from t1/t2/t3, Your Notes | t1 · t2 · t3 | 0.1.0 (Your Notes: 0.2.0) |
| 19 | Scale | 38 scales | C major (firmware 1) | 0.1.0 (Learned 1-4: 0.2.0) |
| 20 | Key | C to B | C | 0.1.0 |
| 21 | Octave | C-1 to C6 (the note at 0 V) | C3 | 0.1.0 |
| 22 | X Input | Random, Notes | Random | Notes: 0.2.0 |
| 23 | Y Rate | 1/64 to 1/1 of X2's clock | 1/8 | 0.1.0 |
| 24-26 | Y Spread, Y Bias, Y Steps | knobs | 50 %, 50 %, smooth | 0.1.0 |
| 27-29 | Voice 1-3 On | on/off | on, off, on | 0.1.0 |
| 30-32 | Voice 1-3 Plays | Pitch, Drum | Pitch | 0.1.0 |
| 33-35 | Voice 1-3 Drum Note | 0-127 | C1, F#1, D1 | 0.1.0 |
| 36-38 | Voice 1-3 Channel | 1-16 | 1 | 0.1.0 |
| 39 | Velocity | 1-127 | 100 | 0.1.0 |
| 40 | CC Channel | 1-16 | 6 | 0.1.0 |
| 41-44 | Y CC, X1 CC, X2 CC, X3 CC | on/off | on, off, off, off | 0.1.0 |
| 45 | Seed | 1-9999 | 1 | 0.1.0 |
| 46 | Cycle | Evolve, Repeat | Evolve | 0.1.0 |

New Seed and Learn are buttons, not controls. Some names in the list end in "(M2)" (Logic's own controls view shows
them); they stay because nothing in the list is renamed. Plugin code **Zwrv**, manufacturer **Pdot** (the shared
particledots code): the pair is used by no other particledots plugin.

## What was changed from the firmware

The random section (`marbles/random`, `marbles/ramp`, the lookup tables and the stmlib parts they use) is in
`engine/fw/` with its notices; namespaces and include paths are renamed so it can be compiled next to the unchanged
firmware in the tests. Changes inside, each marked "Zwerven:": 38 scale slots instead of 6; the ratio lookup of the t
clock moved into its own function and, in Sync, the clock ramp comes from Logic's song position instead of the clock
follower; the Deja Vu loop can be saved and put back; read-outs for the panel and the notes; at the end of a ramp the
lag curve takes the curve's end value where the firmware reads one entry past its table (its result there depends on
whatever is stored after the table); when a random value is exactly 1.0 the inverse-cdf tables are read one
entry past their end, and Zwerven reads that entry from the next table explicitly (as the tables lie in memory in
resources.cc order), so the result is the same on every computer; Y's quantizer keeps whole volts
where the firmware reads past the end of an array (garbage on the module). Everything around it (controls, transport,
notes, CC, scales beyond the firmware's 6, the panel) is new code.

## Checks (on every push; a failure makes the build red)

- **Firmware comparison**: the unchanged firmware files (eurorack commit f4cfa76, stmlib e3bd7c9) are compiled next to
  the engine; both get the same seeds, settings and changes of settings while running, over 2,094 runs (every model,
  range, Deja Vu state and length, all 34 scales, every mode, clock source and Y setting, free and song-position
  clock). Every gate and voltage of every tick must be bit-for-bit equal (a run where the
  unchanged firmware reads past its lag table, which happens in the Mac build, is compared up to that tick and reported). The firmware's own clock follower fed with a
  steady clock lands within 3 ms of Zwerven's song-position clock. External processing (the shift register), the X
  clock input (the firmware's follower fed with keys of every length) and the scale recorder are compared the same way.
- **Unchanged since 0.1.0**: a frozen copy of the 0.1.0 engine (`engine/tests/frozen-0.1.0/`) runs next to this one
  with the same settings, transport and incoming MIDI; every note and CC must match.
- **Engine tests**: the default melody (notes, channel, scale, grid), the same MIDI at any buffer size, the same notes
  at 32 to 192 kHz, Seed, start positions, stop, jumps, Cycle Evolve and Repeat, locked loops across stop and save,
  drums, voice and channel changes while a note sounds, CC rules and numbers, the scale rankings, a stuck-note fuzz
  (random settings, transport, bypass, resets, All Notes Off, incoming notes, every new mode and Learn), your notes
  (source, shift register, clock, passed on or used up, Learn), and a **CPU limit: the engine must use
  under 1 % of one core** (10 minutes of music with every output on and settings moving all the time).
- **Mapper test**: the real Scripter mapper run on the engine's real MIDI, alone and chained with the Tetrad and
  Hillside mappers.
- **Plugin-layer check** (`check/`): the golden control list and saved projects, the MIDI path through the real plugin
  (the same as the engine alone; other MIDI passed on; stop, bypass, reset, All Notes Off), a stuck-note fuzz through
  the plugin, saved state including a locked loop, and the panel: the title inside its ornaments at five sizes (in the
  drawn pixels), every text fits and none touches another or a control, no controls overlap, every control is on the
  panel, the lanes show what plays, dimming, and the live update much lighter than drawing the whole panel.
- **macOS**: universal binary (Apple Silicon and Intel), macOS 11, ad-hoc signed, Apple's auval (red if it fails),
  pluginval level 5 (AU and VST3), the engine tests again on Apple silicon, the package contents.

## Later (not planned; only built if asked)

A "new loop" button for Deja Vu (the manual's double press, not in the public firmware code); velocity from Y or per
voice; microtonal pitch for Pelog and the raags (pitch bend); glide for smooth X (pitch bend); the t gates as CC;
"same bar, same notes" re-seeding per bar; a reset on a bar or marker (the explicit reset mode); your keys firing the
voices (rhythm from your playing, not from the t gates).

## Folders

| Folder | What it is |
|---|---|
| `engine/` | The engine. Plain C++, no plugin code. `fw/`: Zwerven's copy of the firmware's random section. `Machine`: drives it as the firmware's main loop does. `Engine`: transport, tick placement, notes, CC, locked loops. `Scales`, `CcStream` (from Tetrad). `tests/`: engine, firmware comparison (with the unchanged firmware in `tests/firmware/`), mapper. |
| `plugin/` | The plugin wrapper: what Logic sees (an AU MIDI effect), the controls (`Parameters`), the panel (`PluginEditor`, `Controls`, `Style`). |
| `check/` | `ZwervenCheck`: the host-less test of the plugin layer; `golden/` holds the control list and a saved project of each version. |
| `tools/install/` | The same installer as the other particledots plugins (unchanged). |
| `tools/mapper/` | The Scripter mapper. |
| `tools/gen/` | The script that prints the scale rankings. |
| `.github/workflows/` | The automatic build. |

Reused from other particledots repos: the repo layout, workflow, check program, README style and installer (Continuo
and TrigMatrix; the stricter auval / pluginval steps and the transport handling from TrigMatrix), the CC sender and
mapper (Tetrad), the panel look (Anamnesis 0.3.1).
