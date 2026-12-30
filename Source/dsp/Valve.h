// Tube stage after Korg EMX-1 service manual, drawings KOD-A30541 (tube PCB), -A30537 (jack PCB),
// -A30538 (panel PCB). One 12AX7 per channel as a long-tailed pair between the -9 V rail and ~0 V.
// Triode equation: Norman Koren's 12AX7 model (not fitted to such low plate voltages).
#pragma once
#include <algorithm>
#include <cmath>

namespace emx {
namespace circuit {
  // from the drawings
  constexpr double kRail = 9.0, kPlateR = 3.3e3, kFeedbackR = 330e3;
  constexpr double kGainFixedR = 10e3, kGainPotR = 50e3, kGainInR = 33e3;  // pot value identified from the parts list
  constexpr double kDiffAmp = 10.0 / 22.0, kOutAmp = 33.0 / 47.0;
  constexpr double kDacPeak = 1.5;          // AK4527B full scale, typical (datasheet value from memory)
  // ASSUMED: set by a JFET current source whose current is not printed
  constexpr double kTailAmps = 0.5e-3;
}
struct TriodeTable {
  static constexpr int N = 2048; static constexpr double lo = -4.0, hi = 4.0;
  double out[N] = {}, gain = 1; bool built = false;
  static double current(double vp, double vg) {
    const double mu = 100, ex = 1.4, kg1 = 1060, kp = 600, kvb = 300;
    if (vp <= 0) return 0;
    if (vg > 0.5) vg = 0.5 + (vg - 0.5) / (1.0 + (vg - 0.5));     // grid conduction (ASSUMED shape)
    double a = kp * (1.0 / mu + vg / std::sqrt(kvb + vp * vp));
    double e1 = vp / kp * (a > 30 ? a : std::log1p(std::exp(a)));
    return e1 > 0 ? 2.0 * std::pow(e1, ex) / kg1 : 0;
  }
  // Differential output (volts) for a signal on grid A, both grids resting on the -9 V rail.
  static double solve(double in) {
    using namespace circuit;
    const double half = 0.5 * kTailAmps;
    const double qa = kRail, qb = kRail - half * kPlateR;          // resting plate voltages above the rail
    double lov = -12, hiv = 12;                                    // plate A swing
    for (int i = 0; i < 32; ++i) {
      const double v = 0.5 * (lov + hiv);
      double a = -12, b = 12;                                      // shared cathode voltage
      for (int j = 0; j < 32; ++j) { const double k = 0.5 * (a + b);
        if (current(qb - v - k, -k) > half + v / kFeedbackR) a = k; else b = k; }
      const double k = 0.5 * (a + b);
      if (current(qa + v - k, in - k) > half - v / kFeedbackR) hiv = v; else lov = v;
    }
    return lov + hiv;                                              // 2 * v
  }
  void build() {
    if (built) return;
    const double q = solve(0.0);
    for (int i = 0; i < N; ++i) out[i] = solve(lo + (hi - lo) * i / (N - 1)) - q;
    gain = std::abs(at(0.02) - at(-0.02)) / 0.04; built = true;
  }
  double at(double v) const {
    double x = (std::clamp(v, lo, hi) - lo) / (hi - lo) * (N - 1); int i = std::min((int)x, N - 2);
    return out[i] + (x - i) * (out[i + 1] - out[i]);
  }
};
struct TubeChannel {
  double x1 = 0, h1 = 0;
  // in: digital signal (1.0 = DAC full scale), knob: Tube Gain 0..1. Unity for small signals at knob 0.
  double process(const TriodeTable& t, double in, double knob, double sr) {
    using namespace circuit;
    const double pre = (kGainFixedR + knob * kGainPotR) / kGainInR;          // linear (B) pot
    const double unity = kDacPeak * (kGainFixedR / kGainInR) * t.gain * kDiffAmp * kOutAmp;
    const double y = t.at(-in * kDacPeak * pre) * kDiffAmp * kOutAmp / unity; // inverting gain op-amp, then inverting tube pair
    const double r = std::exp(-6.283185307179586 * 0.6 / sr);                // coupling capacitors
    h1 = r * (h1 + y - x1); x1 = y; return h1;
  }
};
}
