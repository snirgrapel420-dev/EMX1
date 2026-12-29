# EMX Recon: research log, parameter mapping, limitations

Levels: CONFIRMED (Korg manual), OBSERVED (measured on hardware: **none so far**), INFERRED, UNKNOWN.

## Sources
- M: KORG EMX-1 Owner's Manual, https://cdn.korg.com/us/support/download/files/e2eb4fe383a49b45cc7a4b5e593d5b10.pdf (read as extracted text; block diagrams were not visually inspected)
- R: Sound On Sound review, https://www.soundonsound.com/reviews/korg-electribe-emx1
- Not done: service manual, schematics, teardown, DSP papers, MS2000/Z1 comparison, hardware recordings.

## Findings
| Topic | Finding | Level | Implementation | Open |
|---|---|---|---|---|
| Wave Form (M p.34) | Saw>square, pulse narrows to silence, tri>tri an octave+fifth up, sine gains overtones | CONFIRMED | `morph()` | curves, sine shaper |
| OSC2/Mod Pitch | 47 = 1 oct, 63 = 2 oct | CONFIRMED | piecewise; 0..16 = 1 semitone | points between anchors |
| Comb/Sync pitch | 31/63/95/127 = +1..+4 oct | CONFIRMED | `octaves0to127` | |
| Harm ratio | 0.25..32 | CONFIRMED range | 56 step table (INFERRED) | real steps |
| Chords (M p.35) | 15 names; extracted table listed 16 entries with m7(5) twice | CONFIRMED names | standard intervals, sus7 = 7sus4 (INFERRED) | check p.35 by eye |
| Chord voicing | -3..+3 | CONFIRMED range | inversions (INFERRED) | real table |
| Unison | 6 oscillators, 3..6 voices, never exactly in tune | CONFIRMED | fixed offsets, 2..50 cent | offsets UNKNOWN |
| Ring, Cross, VPM, Additive | method and ranges | CONFIRMED | depth curves INFERRED | scaling |
| WS | two types, sum of two oscillators | CONFIRMED | sine sources, two folding curves (INFERRED) | curves UNKNOWN |
| Formant | two formants, spacing + offset | CONFIRMED | pitch-synchronous damped sines | UNKNOWN internals |
| Noise | higher Rate = slower; -63 LPF only, +63 HPF only; can ring at pitch | CONFIRMED | sample-and-hold into two resonant filters | rate curve |
| PCM | 76 waves; 66-72 chords, 73-76 drum sets | CONFIRMED | **Korg samples NOT included**; synthetic stand-ins, WAV loader (whole file loops, root C4) | looping, splits |
| Filter | LPF/HPF/BPF/BPF+; BPF+ = band-pass added to dry | CONFIRMED | 12 dB/oct TPT SVF | slope, resonance, drive order UNKNOWN |
| EG | one decay EG; filter has no own envelope (M p.32, R) | CONFIRMED | exponential 8 ms..12 s | times, curve; how EG Time acts when Amp EG is non-decay and EG Int = 0 |
| Legato | overlapping gate does not retrigger osc/EG/mod | CONFIRMED | mono mode (default) | |
| Modulation | 5 types, 6 destinations, BPM sync | CONFIRMED | key-synced phase (INFERRED) | speed table, depth scaling |
| SMOOTH / TRIG HOLD | settings of **motion sequences**, not of the LFO | CONFIRMED | not implemented: motion sequencing is out of scope | |
| FX groups | stereo / mono-mix / stereo-cross | CONFIRMED | per algorithm | exact cross paths (diagrams) |
| FX assignment | each part sends to one processor, chosen by FX Select | CONFIRMED | same | |
| FX chain | FX CHAIN key cycles connections | CONFIRMED | parallel, 1>2, 2>3, 1>2>3, 1>3 (INFERRED) | real list |
| Grain Shifter | interval table in steps; slice shortens with speed | CONFIRMED table | exact table; slice 120..10 ms (INFERRED) | slice length |
| Compressor | detector uses louder of L/R | CONFIRMED | linked detector | curve, ratio |
| Other FX | parameter names and ranges | CONFIRMED | textbook algorithms, reverb = 8-line FDN | all voicing UNKNOWN |
| Valve Force | analog tube stage | CONFIRMED | two asymmetric stages (INFERRED voicing) | no circuit data |

All curves not anchored above are in `Source/dsp/Mapping.h` or next to the algorithm, and are guesses until measured.

## Engine choices and known limits
- Voice runs at 2x rate with polyBLEP; triangle, FM, PM and waveshaping can still alias. FX and Valve run at 1x.
- `Voices` 2..8 (polyphony) is an addition; 1 is the authentic behaviour of one synth part.
- Smoothed: Edit 1/2, cutoff, resonance, drive, level, output. Other parameters can step.
- MIDI Learn writes parameters from the audio thread through the host API.
- Changing an FX type clears that processor (buffers are preallocated; this takes a moment of CPU).
- UI visualisations are approximations (filter plot ignores drive and EG).

## Feature matrix
| Module | Researched | Implemented | Tested (automated) | Hardware validated |
|---|---|---|---|---|
| 16 oscillators | manual only | yes (14/15 without Korg PCM) | yes | no |
| Filter + Drive | manual only | yes | yes | no |
| EG + modulation | manual only | yes | yes | no |
| 16 FX, 3 processors, routing | manual only | yes | yes (behaviour, not sound) | no |
| Valve stage | no | voicing only | smoke test | no |
| VST3 + UI | n/a | yes | processor test; not tried in a DAW | n/a |

## Hardware capture plan (next step toward accuracy)
Record dry 48 kHz/24-bit, note C3, effects off, cutoff 127. For each knob capture 0, 16, 31, 47, 63, 95, 127.
Priority: 1) filter sweeps with noise (cutoff, resonance, drive) 2) EG Time and Mod Speed timing
3) Unison at Detune 0 (measure the offsets) 4) WS, Formant, Noise 5) effects with an impulse and a sine sweep.
