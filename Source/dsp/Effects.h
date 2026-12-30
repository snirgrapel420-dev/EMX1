// Three identical processors, 16 algorithms each. prepare() allocates; process() never does.
#pragma once
#include "Oscillators.h"

namespace emx {
enum FxType { Reverb, BpmDelay, ShortDelay, ModDelay, Grain, ChoFlg, Phaser, RingModFx,
              TalkingMod, PitchShift, Compressor, Distortion, Decimator, Eq, Lpf, Hpf };

struct Line {
  std::vector<float> b; int w = 0;
  void prepare(int n) { b.assign((size_t)n, 0.f); w = 0; }
  void clear() { std::fill(b.begin(), b.end(), 0.f); }
  void push(double x) { // 16-bit external SRAM (INFERRED word format)
    b[(size_t)w] = (float)(std::nearbyint(std::clamp(x, -4.0, 4.0) * 8192.0) / 8192.0); if (++w >= (int)b.size()) w = 0; }
  double read(double d) const {
    int n = (int)b.size(); d = std::clamp(d, 1.0, (double)n - 2);
    double rp = w - d; if (rp < 0) rp += n;
    int i = (int)rp; if (i >= n) i = 0; double f = rp - (int)rp; int j = i + 1 < n ? i + 1 : 0;
    return b[(size_t)i] * (1 - f) + b[(size_t)j] * f;
  }
};

class Effect {
public:
  void prepare(double sampleRate) {
    sr = sampleRate;
    l.prepare((int)(sr * 3.0)); r.prepare((int)(sr * 3.0));
    for (int i = 0; i < 8; ++i) fdn[i].prepare((int)(sr * 0.12));
    grain.assign((size_t)(sr * 0.25), 0.f); reset();
  }
  void reset() {
    l.clear(); r.clear(); for (auto& d : fdn) d.clear(); std::fill(grain.begin(), grain.end(), 0.f);
    for (auto& s : svf) s.reset(); for (auto& z : ap) z = 0; for (auto& z : damp) z = 0;
    lfo = 0; osc = 0; env = 0; hold = 1; hl = hr = 0; gpos = 0; gsample = 0; fbL = fbR = 0; dt = -1; shiftPh = 0;
  }
  // a, b are the raw 0..127 knobs
  void process(int type, int a, int b, double bpm, double& L, double& R) {
    if (type != current) { current = type; reset(); }
    const double inL = L, inR = R, m = 0.5 * (L + R), A = a / 127.0, B = b / 127.0;
    switch (type) {
      case Reverb:     reverb(m, A, B, L, R); break;
      case BpmDelay:   crossDelay(beatsToSamples(map::delayBeats(a), bpm, 1.48), B, inL, inR, L, R); break;
      case ShortDelay: crossDelay(sr * (0.001 + 0.25 * A * A), B, inL, inR, L, R); break;
      case ModDelay: {
        double target = beatsToSamples(map::delayBeats(a), bpm, 2.9); glide(target);
        lfo = wrap(lfo + 0.6 / sr);
        double y = l.read(dt + sr * 0.003 * (1.0 + sine(lfo)));
        l.push(m + y * 0.85 * B); L = inL + y * B; R = inR + y * B; } break;
      case Grain:      grainShift(std::max(a, 1), B, bpm, m, inL, inR, L, R); break;
      case ChoFlg: {
        lfo = wrap(lfo + (a == 0 ? 0.0 : 0.05 * std::pow(160.0, A)) / sr);
        double base = 0.015 * std::pow(0.08, B), swing = base * 0.8, fb = 0.75 * B * B;
        double yl = l.read(sr * (base + swing * sine(lfo))), yr = r.read(sr * (base + swing * sine(wrap(lfo + 0.25))));
        l.push(inL + fb * yl); r.push(inR + fb * yr);
        L = 0.7 * (inL + yl); R = 0.7 * (inR + yr); } break;
      case Phaser: {
        lfo = wrap(lfo + (a == 0 ? 0.0 : 0.05 * std::pow(160.0, A)) / sr);
        L = phase(0, inL, sine(lfo), B, fbL); R = phase(6, inR, sine(wrap(lfo + 0.25)), B, fbR); } break;
      case RingModFx: {
        osc = wrap(osc + 20.0 * std::pow(250.0, A) / sr); double c = sine(osc);
        L = inL * (1 - B) + inL * c * B; R = inR * (1 - B) + inR * c * B; } break;
      case TalkingMod: talking(A, map::signed63(b), m, L, R); break;
      case PitchShift: {
        double ratio = std::pow(2.0, map::shiftCents(a) / 1200.0), win = sr * 0.05;
        l.push(m);
        shiftPh = wrap(shiftPh + (1.0 - ratio) / win);
        double p2 = wrap(shiftPh + 0.5);
        double y = l.read(2 + shiftPh * win) * std::pow(std::sin(kPi * shiftPh), 2)
                 + l.read(2 + p2 * win)      * std::pow(std::sin(kPi * p2), 2);
        L = inL * (1 - B) + y * B; R = inR * (1 - B) + y * B; } break;
      case Compressor: {
        double peak = std::max(std::abs(inL), std::abs(inR));             // linked, louder side (CONFIRMED)
        double atk = 0.0005 * std::pow(400.0, B), c = std::exp(-1.0 / (sr * (peak > env ? atk : 0.15)));
        env = c * env + (1 - c) * peak;
        double th = std::pow(10.0, -(6.0 + 34.0 * A) / 20.0);
        double g = env > th ? std::pow(env / th, -0.75) : 1.0;
        g *= std::pow(th, -0.4);
        L = inL * g; R = inR * g; } break;
      case Distortion: {
        double g = std::pow(10.0, 2.2 * A), y = std::tanh(g * m + 0.2) - std::tanh(0.2);
        damp[0] += 0.0008 * (y - damp[0]); y = (y - damp[0]) * B;
        L = R = y; } break;
      case Decimator: {
        hold += std::min(1.0, 48000.0 * std::pow(0.012, A) / sr);
        if (hold >= 1.0) { hold -= 1.0; double q = std::pow(2.0, 15.0 - 13.0 * B);
          hl = std::trunc(inL * q) / q; hr = std::trunc(inR * q) / q; }
        L = hl; R = hr; } break;
      case Eq: {
        double gl = std::pow(10.0, map::signed63(a) / 63.0 * 12.0 / 20.0);
        double gh = std::pow(10.0, map::signed63(b) / 63.0 * 12.0 / 20.0);
        L = shelves(0, inL, gl, gh); R = shelves(1, inR, gl, gh); } break;
      case Lpf: case Hpf: {
        double hz = map::cutoffHz(a), k = 2.0 - 1.9 * B;
        auto ol = svf[0].process(inL, hz, k, sr, true), orr = svf[1].process(inR, hz, k, sr, true);
        L = type == Lpf ? ol.lp : ol.hp; R = type == Lpf ? orr.lp : orr.hp; } break;
      default: break;
    }
  }
private:
  double sr = 48000, lfo = 0, osc = 0, env = 0, hold = 1, hl = 0, hr = 0, gsample = 0, fbL = 0, fbR = 0, dt = -1, shiftPh = 0;
  int current = -1, gpos = 0;
  Line l, r, fdn[8]; std::vector<float> grain; Svf svf[4]; double ap[12] = {}, damp[8] = {};

  double beatsToSamples(double beats, double bpm, double maxSeconds) const {
    double s = beats * 60.0 / std::max(bpm, 20.0);
    while (s > maxSeconds) s *= 0.5;          // manual: unavailable times are halved/doubled
    while (s < 0.002) s *= 2.0;
    return s * sr;
  }
  void glide(double target) { if (dt < 0) dt = target; dt += (target - dt) * 0.0005; }
  void crossDelay(double target, double depth, double inL, double inR, double& L, double& R) {
    glide(target);
    double yl = l.read(dt), yr = r.read(dt), fb = 0.88 * depth;
    l.push(inL + fb * yr); r.push(inR + fb * yl);        // feedback crosses sides
    L = inL + depth * yr; R = inR + depth * yl;
  }
  void reverb(double m, double time, double level, double& L, double& R) {
    static const double ms[8] = {29.7,37.1,41.1,43.7,53.3,61.7,71.9,83.3};
    double rt = 0.3 * std::pow(20.0, time), y[8], sum = 0;
    for (int i = 0; i < 8; ++i) { y[i] = fdn[i].read(ms[i] * 0.001 * sr); damp[i] += 0.55 * (y[i] - damp[i]); sum += damp[i]; }
    for (int i = 0; i < 8; ++i) {                        // Householder feedback network
      double g = std::pow(10.0, -3.0 * ms[i] * 0.001 / rt);
      fdn[i].push(m * 0.35 + g * (damp[i] - 0.25 * sum));
    }
    L += level * 0.7 * (y[0] - y[2] + y[4] - y[6]); R += level * 0.7 * (y[1] - y[3] + y[5] - y[7]);
  }
  void grainShift(int speed, double bal, double bpm, double m, double inL, double inR, double& L, double& R) {
    double interval = std::max(32.0, map::grainSteps(speed) * 15.0 / std::max(bpm, 20.0) * sr);
    double len = std::min(interval, sr * (0.12 * std::pow(0.08, speed / 127.0)));
    len = std::min(len, (double)grain.size() - 1);
    if (gsample >= interval) { gsample = 0; gpos = 0; }
    if (gsample < len) grain[(size_t)gsample] = (float)m;          // capture a new slice
    double n = std::floor(len);
    double y = grain[(size_t)gpos];
    double edge = std::min(1.0, std::min<double>(gpos, n - gpos) / (0.002 * sr));
    if (gsample < len) edge = 0; // nothing to repeat until the slice is captured
    y *= std::max(0.0, edge);
    if (++gpos >= (int)n) gpos = 0;
    gsample += 1;
    L = inL * (1 - bal) + y * bal; R = inR * (1 - bal) + y * bal;
  }
  double phase(int o, double x, double mod, double depth, double& fb) {
    double hz = 700.0 * std::pow(2.0, 2.5 * depth * mod), t = std::tan(kPi * std::min(hz, sr * 0.45) / sr);
    double c = (t - 1) / (t + 1), y = x + 0.5 * depth * fb;
    for (int i = o; i < o + 6; ++i) { double out = c * y + ap[i]; ap[i] = y - c * out; y = out; }
    fb = y; return 0.6 * (x + y);
  }
  void talking(double pos, int offset, double m, double& L, double& R) {
    static const double v[5][3] = {{800,1150,2900},{400,1700,2600},{300,2200,3000},{450,800,2830},{325,700,2530}}; // a e i o u
    double x = pos * 4.0; int i = std::min((int)x, 3); double f = x - i, shift = std::pow(2.0, offset / 63.0), y = 0;
    static const double g[3] = {1.0, 0.6, 0.35};
    for (int k = 0; k < 3; ++k)
      y += g[k] * 0.14 * svf[k].process(m, (v[i][k] * (1 - f) + v[i+1][k] * f) * shift, 0.14, sr, false).bp * 2.0;
    L = R = y;
  }
  double shelves(int ch, double x, double gl, double gh) {
    double lo = damp[ch], hiS = damp[ch + 2];
    lo  += (1 - std::exp(-2*kPi*250.0/sr))  * (x - lo);
    hiS += (1 - std::exp(-2*kPi*4000.0/sr)) * (x - hiS);
    damp[ch] = lo; damp[ch + 2] = hiS;
    return x + (gl - 1) * lo + (gh - 1) * (x - hiS);
  }
};

// Routing: FxChain 0 parallel, 1 1>2, 2 2>3, 3 1>2>3 (two panel LEDs)
struct FxRack {
  Effect fx[3];
  static bool linked(int chain, int from, int to) {
    if (from == 0 && to == 1) return chain == 1 || chain == 3;
    if (from == 1 && to == 2) return chain == 2 || chain == 3;
    return false;
  }
  void prepare(double sr) { for (auto& f : fx) f.prepare(sr); }
  void process(const Patch& p, double bpm, double sendL, double sendR, double& outL, double& outR) {
    double inL[3] = {}, inR[3] = {};
    inL[p[pFxSelect]] = sendL; inR[p[pFxSelect]] = sendR;
    for (int i = 0; i < 3; ++i) {
      int base = pFx1On + i * 4; double L = inL[i], R = inR[i];
      if (p[base]) fx[i].process(p[base + 1], p[base + 2], p[base + 3], bpm, L, R);
      bool fed = false;
      for (int j = i + 1; j < 3; ++j) if (linked(p[pFxChain], i, j)) { inL[j] += L; inR[j] += R; fed = true; }
      if (!fed) { outL += L; outR += R; }
    }
  }
};
}
