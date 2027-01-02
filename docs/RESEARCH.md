# EMX Recon: research log, parameter mapping, limitations

Levels: CONFIRMED (Korg manual), OBSERVED (measured on hardware: **none so far**), INFERRED, UNKNOWN.

## Sources
- M: KORG EMX-1 Owner's Manual, https://cdn.korg.com/us/support/download/files/e2eb4fe383a49b45cc7a4b5e593d5b10.pdf (read as extracted text; block diagrams were not visually inspected)
- R: Sound On Sound review, https://www.soundonsound.com/reviews/korg-electribe-emx1
- S: Korg EMX1 service manual, 4th ed., drawings and parts list (pages 2-11, 20-24 viewed).
- Not done: teardown, DSP papers, MS2000/Z1 comparison, hardware recordings.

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
| FX chain | FX CHAIN key cycles connections | CONFIRMED | parallel, 1>2, 2>3, 1>2>3 (two LEDs FX_CHAIN1/2 on drawing A30539, INFERRED) | real list |
| Grain Shifter | interval table in steps; slice shortens with speed | CONFIRMED table | exact table; slice 120..10 ms (INFERRED) | slice length |
| Compressor | detector uses louder of L/R | CONFIRMED | linked detector | curve, ratio |
| Other FX | parameter names and ranges | CONFIRMED | textbook algorithms, reverb = 8-line FDN | all voicing UNKNOWN |
| Tube stage (S) | per channel one 12AX7 long-tailed pair, -9 V rail, 3.3k/330k op-amp load network, gain pot before, master volume after | CONFIRMED (drawings) | static solve of the network, Koren 12AX7, at 88.2 kHz | tail current ASSUMED 0.5 mA; Koren not fitted at 9 V; grid current shape ASSUMED |
| Tube Gain pot | 50k linear, 10k..60k over 33k | INFERRED (parts list by elimination) | as such | |
| Audio rate (S) | 44.1 kHz, codec AK4527B 24-bit | CONFIRMED | core runs at 44.1 kHz, resampled to host | |
| Audio input (S) | mono on EMX-1 | CONFIRMED | summed to mono | mic/line gain switch not modelled |
| DSP (S) | uPD77213 at 120 MHz, external SRAM | CONFIRMED | none: its program is not in the manual | all oscillator/filter/FX code unknown |
| Delay memory (S) | 16-bit SRAM, about 128k words | INFERRED | delay lines quantised to 16 bit, stereo delays capped at 1.48 s | word format, sharing between processors |
| DSP frame (S) | block diagram notes 50 samples = 1.1 ms | observed on drawing | not used | whether control values step at this rate |

All curves not anchored above are in `Source/dsp/Mapping.h` or next to the algorithm, and are guesses until measured.

## Glide and the trance additions
| Item | Level | Note |
|---|---|---|
| GLIDE 0..127, legato notes only, time follows tempo (M, part common parameters) | CONFIRMED | curve and maximum (2 beats) INFERRED |
| Attack, Release, Stereo Width, Sub Osc, 24 dB, Pump | ADDITIONS | not on the EMX-1; all neutral at default |
| Step sequencer, scale lock, pattern generator, MIDI export | ADDITIONS | rule-based: fixed progressions, rhythm cells, motif repetition; not the EMX-1 sequencer |
| Factory presets | ADDITIONS | new sounds, not Korg's; checked for level and range only, not by ear |

## Engine choices and known limits
- Voice runs at 2x rate with polyBLEP; triangle, FM, PM and waveshaping can still alias. FX run at 1x of 44.1 kHz. At host rates other than 44.1 kHz a 16-tap resampler adds a small delay.
- Sequencer: one pattern per plugin instance (use several instances for several parts), up to 4 bars, 16th grid.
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
| Tube stage | service manual | circuit model | yes | no |
| VST3 + UI | n/a | yes | processor test; not tried in a DAW | n/a |

## Hardware capture plan (next step toward accuracy)
Record dry 48 kHz/24-bit, note C3, effects off, cutoff 127. For each knob capture 0, 16, 31, 47, 63, 95, 127.
Priority: 1) filter sweeps with noise (cutoff, resonance, drive) 2) EG Time and Mod Speed timing
3) Unison at Detune 0 (measure the offsets) 4) WS, Formant, Noise 5) effects with an impulse and a sine sweep.
