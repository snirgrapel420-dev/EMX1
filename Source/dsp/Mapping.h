// Every knob-to-physical-value conversion lives here. See docs/RESEARCH.md for confidence levels.
#pragma once
#include <algorithm>
#include <cmath>

namespace emx::map {
constexpr double kPi = 3.14159265358979323846;
inline double clamp01(double x) { return std::clamp(x, 0.0, 1.0); }

// OSC2/ModPitch -63..+63. CONFIRMED anchors: 47 = 1 oct, 63 = 2 oct. INFERRED: points between.
inline double pitchOffsetSemis(double v) {
  double a = std::min(std::abs(v), 63.0), s;
  if      (a <= 16) s = a / 16.0;
  else if (a <= 47) s = 1.0 + (a - 16.0) / 31.0 * 11.0;
  else              s = 12.0 + (a - 47.0) / 16.0 * 12.0;
  return v < 0 ? -s : s;
}
// CombPitch / Sync ModPitch 0..127. CONFIRMED: 31,63,95,127 = +1,+2,+3,+4 oct.
inline double octaves0to127(double v) {
  v = std::clamp(v, 0.0, 127.0);
  return v <= 31 ? v / 31.0 : 1.0 + (v - 31.0) / 32.0;
}
// Harmonic ratio. CONFIRMED range 0.25..32. INFERRED step table.
inline double harmonic(int v) {
  int i = std::clamp((v * 55 + 63) / 127, 0, 55);
  if (i < 16) return 0.25 * (i + 1);
  if (i < 40) return 4.0 + 0.5 * (i - 15);
  return 16.0 + (i - 39);
}
inline double cutoffHz(double v)   { return 20.0 * std::pow(900.0, clamp01(v / 127.0)); }         // INFERRED
inline double egSeconds(double v)  { return 0.008 * std::pow(1500.0, clamp01(v / 127.0)); }       // INFERRED
inline double lfoHz(double v)      { return 0.05 * std::pow(1000.0, clamp01(v / 127.0)); }        // INFERRED
// Synced LFO period in quarter notes, 8/1 .. 1/64 (range CONFIRMED by spec, step list INFERRED).
inline double lfoSyncBeats(int v) {
  static const double n[] = {8,4,2,1,.75,.5,.375,1./3,.25,.1875,1./6,.125,1./12,.0625,1./24,.03125,.015625};
  return 4.0 * n[std::clamp(v * 17 / 128, 0, 16)];
}
// Delay time 1/64..1/1 as quarter notes. INFERRED step list.
inline double delayBeats(int v) {
  static const double n[] = {1./64,1./48,1./32,1./24,1./16,1./12,3./32,1./8,1./6,3./16,1./4,1./3,3./8,1./2,3./4,1.};
  return 4.0 * n[std::clamp(v / 8, 0, 15)];
}
// Grain shifter interval in 16th-note steps. CONFIRMED (manual table).
inline double grainSteps(int v) {
  v = std::clamp(v, 1, 127);
  struct R { int hi; double s; };
  static const R t[] = {{1,128},{5,32},{9,16},{13,12},{21,8},{25,6},{33,4},{37,3},{41,8./3},{49,2},{53,4./3},{83,1}};
  for (auto& r : t) if (v <= r.hi) return r.s;
  return 0.9 - 0.04 * ((v - 84) * 21 / 44); // 9/10 .. 1/10 in 21 steps
}
inline int signed63(int knob)     { return std::clamp(knob - 64, -63, 63); }
inline double shiftCents(int knob){ return signed63(knob) / 63.0 * 2400.0; }
}
