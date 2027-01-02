// The 16 oscillator models. Each has its own render function.
#pragma once
#include "Mapping.h"
#include <cstdint>
#include <vector>

namespace emx {
using map::kPi;
enum Shape { Saw, Square, Tri, Sine, Noise };

struct Rng { uint32_t s = 0x1234567u;
  double next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (double)s / 2147483648.0 - 1.0; } };

inline double wrap(double p) { return p - std::floor(p); }
inline double polyBlep(double t, double dt) {
  dt = std::min(std::abs(dt), 0.5);
  if (dt <= 0) return 0;
  if (t < dt)       { t /= dt;             return t + t - t * t - 1.0; }
  if (t > 1.0 - dt) { t = (t - 1.0) / dt;  return t * t + t + t + 1.0; }
  return 0;
}
inline double saw(double p, double dt)   { return 2.0 * p - 1.0 - polyBlep(p, dt); }
inline double pulse(double p, double dt, double w) {
  if (w <= 0.0) return 0.0;
  return (p < w ? 1.0 : -1.0) + polyBlep(p, dt) - polyBlep(wrap(p - w), dt) - (2.0 * w - 1.0);
}
inline double tri(double p)  { return 1.0 - 4.0 * std::abs(wrap(p + 0.25) - 0.5); }
inline double sine(double p) { return std::sin(2.0 * kPi * p); }
inline double basic(int shape, double p, double dt, Rng& r) {
  switch (shape) { case Saw: return saw(p, dt); case Square: return pulse(p, dt, 0.5);
                   case Tri: return tri(p);     case Sine: return sine(p); default: return r.next(); }
}
// WAVE FORM / SYNC shaping. shape order here: Saw, Pulse, Tri, Sine.
inline double morph(int shape, double p, double dt, double k) {
  switch (shape) {
    case 0:  return saw(p, dt) - k * saw(wrap(p + 0.5), dt);                 // saw -> square
    case 1:  return pulse(p, dt, 0.5 * (1.0 - k));                           // narrows to silence
    case 2:  return (1.0 - k) * tri(p) + k * tri(wrap(3.0 * p));             // -> oct + 5th
    default: return std::sin(0.5 * kPi * (1.0 + 3.0 * k) * sine(p));         // adds overtones (INFERRED)
  }
}

struct PcmWave { std::vector<float> data; double rootHz = 261.6256, rate = 48000.0; int loopStart = 0; };
// Korg's samples are not included. These are synthetic stand-ins; load your own WAVs over them.
struct PcmBank {
  std::array<PcmWave, 76> w;
  PcmBank() {
    for (int i = 0; i < 76; ++i) {
      Rng r; r.s = 0x9E3779B9u * (uint32_t)(i + 1);
      auto& x = w[i]; x.rate = 48000.0; x.data.resize(4096); x.rootHz = 48000.0 / 256.0;
      double amp[24]; for (int h = 0; h < 24; ++h) amp[h] = (r.next() + 1.0) * 0.5 / (1.0 + h * (0.2 + (i % 7) * 0.15));
      double pk = 1e-9;
      for (int n = 0; n < 4096; ++n) { double s = 0; for (int h = 0; h < 24; ++h) s += amp[h] * std::sin(2*kPi*(h+1)*n/256.0);
        x.data[(size_t)n] = (float)s; pk = std::max(pk, std::abs(s)); }
      for (auto& s : x.data) s /= (float)pk;
    }
  }
};

struct Comb {
  static constexpr int N = 1 << 15;
  std::vector<float> buf = std::vector<float>(N, 0.f); int w = 0;
  void reset() { std::fill(buf.begin(), buf.end(), 0.f); w = 0; }
  double process(double x, double freq, double fb, double sr) {
    double d = std::clamp(sr / freq, 2.0, (double)N - 4), rp = (double)w - d;
    if (rp < 0) rp += N;
    int i = (int)rp; double f = rp - i;
    double y = x + fb * ((1 - f) * buf[(size_t)(i & (N-1))] + f * buf[(size_t)((i+1) & (N-1))]);
    buf[(size_t)w] = (float)y; w = (w + 1) & (N - 1);
    return std::tanh(y * (1.0 - 0.75 * fb));
  }
};

struct Svf { // TPT state variable filter
  double a = 0, b = 0;
  struct Out { double lp, bp, hp; };
  Out process(double x, double hz, double k, double sr, bool sat) {
    double g = std::tan(kPi * std::min(hz, sr * 0.45) / sr);
    double hp = (x - (k + g) * a - b) / (1.0 + g * (g + k));
    double v1 = g * hp, bp = v1 + a; a = bp + v1;
    double v2 = g * bp, lp = v2 + b; b = lp + v2;
    if (sat) a = 4.0 * std::tanh(a * 0.25);
    return { lp, bp, hp };
  }
  void reset() { a = b = 0; }
};

struct OscIn { int type, wave; double e1, e2; int e1i, e2i; double freq, sr, ext; const PcmBank* pcm; double width = 0; };

class Oscillator {
public:
  static constexpr int kChordCount = 15;
  static const int* chord(int i) {
    static const int t[kChordCount][4] = {
      {0,4,7,12},{0,4,7,9},{0,4,7,10},{0,4,7,11},{0,3,6,10},   // Maj 6 7 M7 m7b5
      {0,3,7,12},{0,3,7,9},{0,3,7,10},{0,3,7,11},              // min m6 m7 mM7
      {0,3,6,12},{0,3,6,9},{0,4,8,12},{0,4,8,10},{0,5,7,12},{0,5,7,10} }; // dim dim7 aug aug7 sus4 sus7
    return t[std::clamp(i, 0, kChordCount - 1)];
  }
  static void voicing(const int* c, int v, int out[4]) {       // INFERRED: successive inversions
    for (int i = 0; i < 4; ++i) out[i] = c[i];
    for (; v > 0; --v) { auto m = std::min_element(out, out + 4); *m += 12; }
    for (; v < 0; ++v) { auto m = std::max_element(out, out + 4); *m -= 12; }
  }
  void trigger() {
    for (int i = 0; i < 6; ++i) ph[i] = 0.0;
    pcmPos = 0; comb.reset(); f1.reset(); f2.reset(); held = 0; holdPhase = 1.0; prev = 0;
  }
  void spreadPhases() { for (int i = 0; i < 6; ++i) ph[i] = wrap(i * 0.381966); } // fixed, not random
  double side = 0;                                    // L-R part for unison and chord
  double render(const OscIn& in) {
    side = 0;
    switch (in.type) {
      case 0: return waveForm(in);  case 1: return dual(in);      case 2: return chordOsc(in);
      case 3: return unison(in);    case 4: return ringMod(in);   case 5: return sync(in);
      case 6: return crossMod(in);  case 7: return vpm(in);       case 8: return waveShape(in);
      case 9: return additive(in);  case 10: return combOsc(in);  case 11: return formant(in);
      case 12: return noise(in);    case 13: return pcmComb(in);  case 14: return pcmWs(in);
      default: return audioIn(in);
    }
  }
private:
  double ph[6] = {}; Rng rng; Comb comb; Svf f1, f2; double pcmPos = 0, held = 0, holdPhase = 1, prev = 0;

  double step(int i, double f, double sr) { double p = ph[i]; ph[i] = wrap(p + f / sr); return p; }
  static double detuned(double f, double semis) { return f * std::pow(2.0, semis / 12.0); }
  // 20 combinations: osc1 in {saw,squ,tri,sin} x osc2 in {saw,squ,tri,sin,noise}
  void pair(const OscIn& in, double f2hz, double& a, double& b) {
    int c = std::clamp(in.wave, 0, 19);
    double p1 = step(0, in.freq, in.sr), p2 = step(1, f2hz, in.sr);
    a = basic(c / 5, p1, in.freq / in.sr, rng); b = basic(c % 5, p2, f2hz / in.sr, rng);
  }
  double waveForm(const OscIn& in) {
    int s = std::clamp(in.wave, 0, 3); double k = in.e1 / 127.0;
    double f2hz = detuned(in.freq, map::pitchOffsetSemis(in.e2));
    double a = morph(s, step(0, in.freq, in.sr), in.freq / in.sr, k);
    double b = morph(s, step(1, f2hz, in.sr), f2hz / in.sr, k);
    return 0.5 * (a + b);
  }
  double dual(const OscIn& in) {
    double a, b; pair(in, detuned(in.freq, map::pitchOffsetSemis(in.e2)), a, b);
    double m = in.e1 / 127.0; return (1 - m) * a + m * b;
  }
  double chordOsc(const OscIn& in) {
    int n[4]; voicing(chord(in.e1i * kChordCount / 128), std::clamp(in.e2i, -3, 3), n);
    double s = 0; static const double pos[4] = {-0.5, 0.5, -1.0, 1.0};
    for (int i = 0; i < 4; ++i) { double f = detuned(in.freq, n[i]);
      const double y = basic(std::clamp(in.wave, 0, 3), step(i, f, in.sr), f / in.sr, rng); s += y; side += 0.3 * in.width * pos[i] * y; }
    return 0.3 * s;
  }
  double unison(const OscIn& in) {
    static const double spread[6] = {0.0, 1.0, -0.87, 0.61, -0.53, 0.29}; // fixed, deterministic
    int w = std::clamp(in.wave, 0, 15), shape = w / 4, count = 3 + w % 4;
    double cents = 2.0 + 48.0 * in.e1 / 127.0, s = 0;          // never exactly zero (CONFIRMED)
    for (int i = 0; i < count; ++i) {
      double semi = spread[i] * cents / 100.0 + (i == 0 ? map::pitchOffsetSemis(in.e2) : 0.0);
      double f = detuned(in.freq, semi);
      static const double pos[6] = {0.0, -1.0, 1.0, -0.6, 0.6, 0.25};
      const double y = basic(shape, step(i, f, in.sr), f / in.sr, rng); s += y;
      side += 0.6 / std::sqrt((double)count) * in.width * pos[i] * y;
    }
    return s / std::sqrt((double)count) * 0.6;
  }
  double ringMod(const OscIn& in) {
    double a, b; pair(in, detuned(in.freq, map::pitchOffsetSemis(in.e2)), a, b);
    double d = in.e1 / 127.0; return (1 - d) * a + d * a * b;
  }
  double sync(const OscIn& in) {
    int s = std::clamp(in.wave, 0, 3); double k = in.e1 / 127.0;
    double fs = in.freq * std::pow(2.0, map::octaves0to127(in.e2));
    double mdt = in.freq / in.sr, sdt = fs / in.sr;
    double cur = morph(s, ph[1], sdt, k);
    ph[0] += mdt; ph[1] = wrap(ph[1] + sdt);
    double fix = 0;
    if (ph[0] >= 1.0) {                       // master wraps: hard-reset slave, sub-sample accurate
      ph[0] -= 1.0;
      double after = ph[0] / mdt;             // fraction of a sample since the reset
      double before = wrap(ph[1] - after * sdt);
      double jump = morph(s, 0.0, 0.0, k) - morph(s, before, 0.0, k);
      ph[1] = wrap(after * sdt);
      cur += jump * 0.5 * after * after;
      fix = -jump * 0.5 * (1 - after) * (1 - after);
    }
    double out = prev; prev = cur + fix; return out;   // one sample delay for the BLEP
  }
  double crossMod(const OscIn& in) {
    int c = std::clamp(in.wave, 0, 19);
    double f2hz = detuned(in.freq, map::pitchOffsetSemis(in.e2));
    double m = basic(c % 5, step(1, f2hz, in.sr), f2hz / in.sr, rng);
    double d = in.e1 / 127.0, f1hz = in.freq * (1.0 + 4.0 * d * d * m);
    return basic(c / 5, step(0, f1hz, in.sr), f1hz / in.sr, rng);
  }
  double vpm(const OscIn& in) {
    double fm = in.freq * map::harmonic(in.e2i), d = in.e1 / 127.0;
    double m = sine(step(1, fm, in.sr));
    double p = wrap(step(0, in.freq, in.sr) + 2.0 * d * d * m);
    return basic(std::clamp(in.wave, 0, 3), p, in.freq / in.sr, rng);
  }
  double waveShape(const OscIn& in) {
    double f2hz = detuned(in.freq, map::pitchOffsetSemis(in.e2));
    double x = 0.5 * (sine(step(0, in.freq, in.sr)) + sine(step(1, f2hz, in.sr)));
    double k = in.e1 / 127.0;
    if (in.wave == 0) return (1 - k) * x + k * std::sin(0.5 * kPi * x * (1.0 + 7.0 * k));
    return (1 - k) * x + k * std::sin(2.0 * kPi * x * x * (1.0 + 3.0 * k) + kPi * x);
  }
  double additive(const OscIn& in) {
    const double f[3] = { in.freq, in.freq * map::harmonic(in.e1i), in.freq * map::harmonic(in.e2i) };
    double s = 0;
    for (int i = 0; i < 3; ++i) { double p = step(i, f[i], in.sr);
      if (f[i] < in.sr * 0.45) s += basic(std::clamp(in.wave, 0, 3), p, f[i] / in.sr, rng); }
    return s / 3.0;
  }
  double combStage(double x, const OscIn& in) {
    return comb.process(x, in.freq * std::pow(2.0, map::octaves0to127(in.e2)), 0.99 * in.e1 / 127.0, in.sr);
  }
  double combOsc(const OscIn& in) {
    double p = step(0, in.freq, in.sr);
    return combStage(basic(std::clamp(in.wave, 0, 4), p, in.freq / in.sr, rng), in);
  }
  double formant(const OscIn& in) {          // pitch-synchronous damped sinusoid pairs (INFERRED)
    double p = step(0, in.freq, in.sr), t = p / in.freq;
    double F1 = 600.0 * std::pow(2.0, in.e2 / 42.0);
    double F2 = F1 * (1.15 + 3.0 * in.e1 / 127.0);
    double fade = 0.5 - 0.5 * std::cos(2 * kPi * std::min(1.0, (1.0 - p) * 8.0) * 0.5);
    return fade * (0.7 * std::exp(-t * 2 * kPi * 90.0) * std::sin(2*kPi*F1*t)
                 + 0.5 * std::exp(-t * 2 * kPi * 140.0) * std::sin(2*kPi*F2*t));
  }
  double noise(const OscIn& in) {
    double rate = 48000.0 * std::pow(2.0, -10.0 * in.e1 / 127.0);   // higher = slower (CONFIRMED)
    holdPhase += rate / in.sr;
    if (holdPhase >= 1.0) { holdPhase -= std::floor(holdPhase); held = rng.next(); }
    double lp = f1.process(held, in.freq, 0.25, in.sr, false).lp;
    double hp = f2.process(held, in.freq, 0.25, in.sr, false).hp;
    double c = (std::clamp(in.e2, -63.0, 63.0) + 63.0) / 126.0;
    return std::tanh(0.45 * ((1 - c) * lp + c * hp));
  }
  double pcmRead(const OscIn& in) {
    const PcmWave& w = in.pcm->w[(size_t)std::clamp(in.wave, 0, 75)];
    int n = (int)w.data.size(); if (n < 2) return 0;
    int loop = std::clamp(w.loopStart, 0, n - 2);
    while (pcmPos >= n) pcmPos -= (n - loop);
    int i = (int)pcmPos, j = i + 1 < n ? i + 1 : loop; double f = pcmPos - i;
    double y = w.data[(size_t)i] * (1 - f) + w.data[(size_t)j] * f;
    pcmPos += in.freq / w.rootHz * w.rate / in.sr;
    return y;
  }
  double pcmComb(const OscIn& in) { return combStage(pcmRead(in), in); }
  double pcmWs(const OscIn& in) {
    double x = pcmRead(in), k = in.e1 / 127.0, c = in.e2 / 127.0;
    double fold = std::sin(0.5 * kPi * x * (1.0 + 6.0 * k));
    double asym = std::sin(kPi * x * x * (1.0 + 3.0 * k)) * 0.8;
    return (1 - k) * x + k * ((1 - c) * fold + c * asym);
  }
  double audioIn(const OscIn& in) { return combStage(in.ext, in); }
};
}
