// Voice: oscillator -> filter (with drive) -> amp -> pan -> FX -> Valve stage.
#pragma once
#include "Params.h"
#include "Effects.h"
#include "Valve.h"
#include "Sequencer.h"
#include <cstring>

namespace emx {

struct Lfo {
  double ph = 0, held = 0, eg = 1; Rng rng;
  void trigger() { ph = 0; held = rng.next(); eg = 1; }
  double tick(int type, double hz, double sr) {      // -1..1 (EG type: 1 -> 0)
    double y;
    switch (type) { case 0: y = 1 - 2 * ph; break; case 1: y = ph < 0.5 ? 1 : -1; break;
                    case 2: y = tri(ph); break;    case 3: y = held; break; default: y = eg; }
    ph += hz / sr; if (ph >= 1) { ph -= std::floor(ph); held = rng.next(); }
    eg *= std::exp(-6.9 * hz / sr);
    return y;
  }
};

struct Voice {
  Oscillator osc; Svf filt, filt2, filtS, filtS2; Lfo lfo; double pitch = -1, subPh = 0, metalPh = 0, dcX = 0, dcY = 0; Comb ring;
  int note = -1; bool gate = false; double vel = 1, eg = 0, amp = 0, ampEg = 1; uint64_t age = 0;
  void start(bool spread) {
    if (amp < 0.01) { osc.trigger(); if (spread) osc.spreadPhases(); filt.reset(); filt2.reset(); filtS.reset(); filtS2.reset(); ring.reset(); subPh = metalPh = dcX = dcY = 0; amp = 0; }
    lfo.trigger(); eg = 1; ampEg = 1; rising = true; env = amp;
  }
  bool rising = false; double env = 0;
  bool active() const { return gate || amp > 1e-4; }
};

struct Halfband {
  static constexpr int N = 63; double h[N] = {}, z[N] = {}; int w = 0;
  void design() { double s = 0; for (int i = 0; i < N; ++i) { int n = i - N/2;
      double sinc = n == 0 ? 0.5 : std::sin(kPi * n * 0.5) / (kPi * n);
      double win = 0.42 - 0.5*std::cos(2*kPi*i/(N-1)) + 0.08*std::cos(4*kPi*i/(N-1));
      h[i] = sinc * win; s += h[i]; } for (auto& c : h) c /= s; }
  void push(double x) { z[w] = x; w = (w + 1) % N; }
  double out() const { double y = 0; int j = w; for (int i = 0; i < N; ++i) { y += h[i] * z[j]; if (++j == N) j = 0; } return y; }
};

class Engine {
public:
  static constexpr int kMaxVoices = 8;
  Patch patch; PcmBank pcm; Pattern pattern;

  // Call once per block, before process().
  void setTransport(bool playing, double ppq) { hostPlaying = playing; if (playing) beat = ppq; }
  int currentStep() const { return seqStep; }
  // MIDI from the host. With the sequencer on, keys transpose it (C4 = as written).
  void keyOn(int note, float vel) {
    if (!patch[pSeqOn]) { noteOn(locked(note), vel); noteMap[note & 127] = locked(note); return; }
    removeKey(note); if (nKeys < 16) keys[nKeys++] = note;
    if (nKeys == 1 && patch[pSeqMode] == 0 && !hostPlaying) { beat = 0; seqStep = -1; }
  }
  void keyOff(int note) {
    removeKey(note);
    if (noteMap[note & 127] >= 0) { noteOff(noteMap[note & 127]); noteMap[note & 127] = -1; }
  }

  static constexpr double kCoreRate = 44100.0;   // 22.5792 MHz crystal / 512
  void prepare(double hostRate) {
    host = hostRate; sr = kCoreRate; direct = std::abs(host - sr) < 0.5;
    rack.prepare(sr); hbL.design(); hbR.design();
    for (auto* h : {&upL, &upR, &downL, &downR}) { *h = Halfband(); h->design(); }
    for (auto& v : voices) v = Voice();
    smooth = 1.0 - std::exp(-1.0 / (0.004 * sr));
    first = true; triode.build(); tubeL = tubeR = TubeChannel();
    const double fc = 0.45 * std::min(1.0, host / sr) * 2.0;     // resampler cutoff, x Nyquist of the core
    for (int p = 0; p <= kPhases; ++p) { double sum = 0;
      for (int i = 0; i < kTaps; ++i) { double x = i - (kTaps/2 - 1) - (double)p / kPhases;
        double sinc = std::abs(x) < 1e-9 ? fc : std::sin(kPi * fc * x) / (kPi * x);
        double win = 0.5 + 0.5 * std::cos(2.0 * kPi * x / kTaps);
        sinc *= win; fir[p][i] = sinc; sum += sinc; }
      for (int i = 0; i < kTaps; ++i) fir[p][i] /= sum; }
    for (int i = 0; i < kRing; ++i) ringL[i] = ringR[i] = ringIn[i] = 0;
    made = 0; readPos = 0; inCount = 0; beat = 0; seqStep = -1; allNotesOff();
  }
  void noteOn(int note, float velocity) {
    const int n = patch[pVoices];
    if (n == 1) {                                    // mono part: overlapping notes are legato (CONFIRMED)
      Voice& v = voices[0];
      pushHeld(note);
      bool legato = v.gate;
      v.note = note; v.gate = true; v.vel = velocity;
      if (!legato) { v.start(patch[pWidth] > 0); v.pitch = note; }
      return;
    }
    Voice* best = &voices[0];
    for (int i = 0; i < n; ++i) { Voice& v = voices[i];
      if (!v.active()) { best = &v; break; }
      if (v.age < best->age) best = &v; }
    best->note = note; best->gate = true; best->vel = velocity; best->age = ++clock; best->pitch = note; best->start(patch[pWidth] > 0);
  }
  void noteOff(int note) {
    if (patch[pVoices] == 1) {
      popHeld(note);
      for (int i = 1; i < kMaxVoices; ++i) if (voices[i].note == note) voices[i].gate = false; // left over from poly mode
      if (nHeld > 0) voices[0].note = held[nHeld - 1];
      else voices[0].gate = false;
      return;
    }
    for (auto& v : voices) if (v.note == note) v.gate = false;
  }
  void allNotesOff() { nHeld = 0; nKeys = 0; nSeq = 0; for (auto& m : noteMap) m = -1; for (auto& v : voices) v.gate = false; }
  double lastLfo() const { return lfoView; }

  // inL/inR may be null. Buffers may alias. The DSP runs at 44.1 kHz and is resampled to the host.
  void process(const float* inL, const float* inR, float* outL, float* outR, int n, double bpm) {
    const Patch p = patch;
    for (int s = 0; s < n; ++s) {
      const float ext = 0.5f * ((inL ? inL[s] : 0.f) + (inR ? inR[s] : 0.f));   // hardware input is mono
      double L = 0, R = 0;
      if (direct) core(p, ext, bpm, L, R);
      else {
        ringIn[inCount++ & (kRing - 1)] = ext;
        const long long i0 = (long long)readPos;
        while (made <= i0 + kTaps/2) {
          const double t = std::max(0.0, made * host / sr - 32.0);              // input latency
          const long long j = (long long)t; const double f = t - j;
          const double x = ringIn[j & (kRing-1)] * (1 - f) + ringIn[(j+1) & (kRing-1)] * f;
          double cl, cr; core(p, x, bpm, cl, cr);
          ringL[made & (kRing-1)] = (float)cl; ringR[made & (kRing-1)] = (float)cr; ++made;
        }
        const double ph = (readPos - i0) * kPhases; const int k = (int)ph; const double w = ph - k;
        for (int i = 0; i < kTaps; ++i) {
          const long long at = i0 - (kTaps/2 - 1) + i; if (at < 0) continue;
          const double c = fir[k][i] * (1 - w) + fir[k+1][i] * w;
          L += c * ringL[at & (kRing-1)]; R += c * ringR[at & (kRing-1)];
        }
        readPos += sr / host;
      }
      outL[s] = (float)L; outR[s] = (float)R;
    }
  }
private:
  double beat = 0, offAt = 0; bool hostPlaying = false, slideOut = false;
  int keys[16] = {}, nKeys = 0, seqNote[4] = {}, nSeq = 0, seqStep = -1;
  std::array<int, 128> noteMap = [] { std::array<int, 128> a; a.fill(-1); return a; }();
  void removeKey(int n) { for (int i = 0; i < nKeys; ++i) if (keys[i] == n) { for (int j = i; j < nKeys-1; ++j) keys[j] = keys[j+1]; --nKeys; return; } }
  int locked(int note) const { return patch[pKeyLock] ? scale::snap(note, patch[pSeqRoot], patch[pSeqScale]) : note; }
  void releaseSeq() { for (int i = 0; i < nSeq; ++i) noteOff(seqNote[i]); nSeq = 0; }
  void sequence(const Patch& p, double bpm) {
    const int mode = p[pSeqMode];          // 0: while a key is held, 1: follow the DAW, 2: free run
    const bool run = p[pSeqOn] && (mode == 0 ? nKeys > 0 : mode == 1 ? hostPlaying : true);
    if (!run) { releaseSeq(); seqStep = -1; }
    else {
      if (nSeq && beat >= offAt) releaseSeq();
      const long long abs = (long long)std::floor(beat * 4.0 + 1e-9);
      const int len = std::clamp(pattern.length, 1, Pattern::kMax), idx = (int)(((abs % len) + len) % len);
      if (idx != seqStep) {
        seqStep = idx; const Step& st = pattern.step[idx];
        if (st.n > 0) {
          const int shift = nKeys > 0 ? keys[nKeys - 1] - 60 : 0;
          int next[4]; const int nn = std::min<int>(st.n, patch[pVoices] > 1 ? 4 : 1);
          for (int i = 0; i < nn; ++i) { int x = std::clamp(st.note[i] + shift, 0, 127);
            next[i] = p[pKeyLock] ? scale::snap(x, p[pSeqRoot], p[pSeqScale]) : x; }
          const bool tie = slideOut && patch[pVoices] == 1 && nSeq == 1 && next[0] != seqNote[0];
          if (tie) { noteOn(next[0], st.vel / 127.f); noteOff(seqNote[0]); }
          else { releaseSeq(); for (int i = 0; i < nn; ++i) noteOn(next[i], st.vel / 127.f); }
          for (int i = 0; i < nn; ++i) seqNote[i] = next[i];
          nSeq = nn; slideOut = st.slide; offAt = abs * 0.25 + st.dur * 0.0025;
        }
      }
    }
  }
  double sr = 48000, smooth = 0.01, lfoView = 0;
  TriodeTable triode; TubeChannel tubeL, tubeR;
  double sm[7] = {}; bool first = true; uint64_t clock = 0;
  int held[16] = {}, nHeld = 0;
  Voice voices[kMaxVoices];
  struct Rack : FxRack { void prepare_reset() { for (auto& f : fx) f.reset(); } } rack;
  Halfband hbL, hbR, upL, upR, downL, downR;
  static constexpr int kTaps = 16, kPhases = 256, kRing = 256;
  double pumpGain = 1, low[2] = {};
  double host = 48000, readPos = 0, fir[kPhases + 1][kTaps] = {};
  float ringL[kRing] = {}, ringR[kRing] = {}, ringIn[kRing] = {};
  long long made = 0, inCount = 0; bool direct = false;

  void pushHeld(int n) { popHeld(n); if (nHeld == 16) popHeld(held[0]); held[nHeld++] = n; }
  void popHeld(int n) { for (int i = 0; i < nHeld; ++i) if (held[i] == n) {
      for (int j = i; j < nHeld - 1; ++j) held[j] = held[j+1]; --nHeld; return; } }
  void glide(const Patch& p) {
    const double t[7] = { (double)p[pEdit1], (double)p[pEdit2], (double)p[pCutoff], (double)p[pReso],
                          (double)p[pDrive], std::pow(p[pOutLevel] / 100.0, 2), p[pLevel] / 127.0 };
    for (int i = 0; i < 7; ++i) sm[i] = first ? t[i] : sm[i] + smooth * (t[i] - sm[i]);
    first = false;
  }
  void core(const Patch& p, double ext, double bpm, double& outL, double& outR) {
    const double osr = 2.0 * sr;
    glide(p);
    sequence(p, bpm);
    for (int os = 0; os < 2; ++os) {
      double L = 0, R = 0;
      for (auto& v : voices) if (v.active()) voice(v, p, ext, bpm, osr, L, R);
      hbL.push(L); hbR.push(R);
    }
    double L = hbL.out(), R = hbR.out(), oL = 0, oR = 0, sL = 0, sR = 0;
    if (p[pFxSend]) { sL = L; sR = R; } else { oL = L; oR = R; }
    rack.process(p, bpm, sL, sR, oL, oR);
    if (p[pFat]) {                                        // low-shelf weight and soft glue
      const double f = p[pFat] / 127.0, c = 1.0 - std::exp(-2.0 * kPi * 160.0 / sr), gn = 1.0 + 2.2 * f;
      double* o[2] = { &oL, &oR };
      for (int ch = 0; ch < 2; ++ch) { low[ch] += c * (*o[ch] - low[ch]);
        const double u = *o[ch] + 2.0 * f * low[ch]; *o[ch] = std::tanh(u * gn) / (1.0 + 1.1 * f); } }
    if (p[pValveOn]) { const double k = p[pTubeGain] / 127.0;
      oL = tube(tubeL, upL, downL, oL, k); oR = tube(tubeR, upR, downR, oR, k); }
    if (p[pPump]) {                                       // tempo ducking, as if side-chained to a kick
      const double x = std::min(1.0, (beat - std::floor(beat)) / 0.65), d = p[pPump] / 127.0;
      pumpGain += 0.02 * ((1.0 - d * (1.0 - x * x * (3 - 2 * x))) - pumpGain); oL *= pumpGain; oR *= pumpGain; }
    oL *= sm[5]; oR *= sm[5];                             // master volume sits after the tubes
    if (!std::isfinite(oL) || !std::isfinite(oR)) { oL = oR = 0; rack.prepare_reset(); }
    outL = std::clamp(oL, -4.0, 4.0); outR = std::clamp(oR, -4.0, 4.0);
    beat += bpm / 60.0 / sr;
  }
  double tube(TubeChannel& c, Halfband& up, Halfband& down, double x, double knob) {
    for (int i = 0; i < 2; ++i) { up.push(i == 0 ? 2.0 * x : 0.0); down.push(c.process(triode, up.out(), knob, 2.0 * sr)); }
    return down.out();
  }
  void voice(Voice& v, const Patch& p, double ext, double bpm, double osr, double& L, double& R) {
    double hz = p[pModSync] ? (bpm / 60.0) / map::lfoSyncBeats(p[pModSpeed]) : map::lfoHz(p[pModSpeed]);
    double mod = v.lfo.tick(p[pModType], hz, osr) * p[pModDepth] / 63.0;
    lfoView = mod;
    const int dest = p[pModDest];
    // GLIDE: legato notes only; time follows the tempo (CONFIRMED). Curve INFERRED.
    const double gt = std::pow(p[pGlide] / 127.0, 2) * 2.0 * 60.0 / std::max(bpm, 20.0);
    if (gt <= 0 || v.pitch < 0) v.pitch = v.note; else v.pitch += (v.note - v.pitch) * (1.0 - std::exp(-4.0 / (gt * osr)));
    double e1 = sm[0], e2 = sm[1], cut = sm[2], semis = v.pitch - 69;
    if (dest == 0) semis += 24.0 * mod;
    if (dest == 3) e1 = std::clamp(e1 + 127.0 * mod, 0.0, 127.0);
    if (dest == 4) e2 = std::clamp(e2 + 127.0 * mod, -63.0, 127.0);
    if (dest == 5) cut += 127.0 * mod;
    OscIn in { p[pOscType], p[pWave], e1, e2, (int)std::lround(e1), (int)std::lround(e2),
               440.0 * std::pow(2.0, semis / 12.0), osr, ext, &pcm, p[pWidth] / 127.0 };
    double x = v.osc.render(in), side = v.osc.side;
    if (p[pSub]) { x += 0.8 * p[pSub] / 127.0 * sine(v.subPh); v.subPh = wrap(v.subPh + 0.5 * in.freq / osr); }

    if (p[pMetal]) {        // inharmonic ring modulation into a short tuned resonator
      const double m = p[pMetal] / 127.0, car = sine(v.metalPh);
      v.metalPh = wrap(v.metalPh + in.freq * 2.756 / osr);
      const double r = x * car * 1.6;
      x = (1 - m) * x + m * (0.55 * r + 0.65 * v.ring.process(r, std::min(in.freq * 3.41, 9000.0), 0.82 * m, osr));
    }
    const double decay = std::exp(-6.9 / (map::egSeconds(p[pEgTime]) * osr));
    // Accent: harder steps open the filter, mostly at the start of the note
    const double acc = p[pAccent] / 127.0 * std::clamp((v.vel - 0.68) / 0.32, -0.5, 1.0);
    cut += acc * (14.0 + 40.0 * v.eg);
    cut += v.eg * p[pEgInt] / 63.0 * 127.0;
    v.eg *= decay;
    const double drive = sm[4] / 127.0, res = sm[3] / 127.0;
    const double pre = 1.0 + 14.0 * drive * drive, k = 2.0 * std::pow(1.0 - res, 1.5) + 0.015, fc = map::cutoffHz(cut);
    auto shape = [&](double in0, Svf& f1, Svf& f2) {
      const double driven = drive > 0 ? std::tanh(in0 * pre) / std::tanh(std::max(1.0, pre * 0.7)) : in0;
      auto pick = [&](double x0, Svf& sv, double damping) { auto f = sv.process(x0, fc, damping, osr, true);
        switch (p[pFilterType]) { case 0: return f.lp; case 1: return f.hp; case 2: return f.bp; default: return 0.6 * (x0 + f.bp); } };
      double y = pick(driven, f1, k);
      if (p[pSlope]) y = pick(y, f2, 1.6);                   // extra 12 dB stage (not on the EMX-1)
      if (drive > 0) y = (1 - drive) * y + drive * std::tanh(y * (1.0 + 2.0 * drive));
      return y;
    };
    double y = shape(x, v.filt, v.filt2), ys = p[pWidth] ? shape(side, v.filtS, v.filtS2) : 0.0;
    if (p[pGrit]) {          // asymmetric clipping folding back on itself at high settings
      const double k2 = p[pGrit] / 127.0, gn = 1.0 + 22.0 * k2 * k2;
      double z = std::tanh(gn * y + 0.35 * k2) - std::tanh(0.35 * k2);
      z = (1 - 0.6 * k2) * z + 0.6 * k2 * std::sin(2.6 * z * (1.0 + k2));
      const double hp = z - v.dcX + 0.999 * v.dcY; v.dcX = z; v.dcY = hp;
      y = (1 - k2) * y + k2 * 0.62 * hp; ys *= 1.0 + k2;
    }

    if (p[pAmpEg]) v.ampEg *= decay; else v.ampEg = 1;
    // Attack/Release are additions; at 0 the behaviour is the hardware-style 2 ms edge.
    double target = v.gate ? v.ampEg : 0.0, t = 0.002;
    if (v.gate && v.rising) { if (p[pAttack]) { t = 0.002 + 2.0 * std::pow(p[pAttack] / 127.0, 3); target = v.ampEg * 1.2; } if (v.amp >= 0.95 * v.ampEg || !p[pAttack]) v.rising = false; }
    if (!v.gate && p[pRelease]) t = 0.002 + 1.5 * std::pow(p[pRelease] / 127.0, 3);
    v.amp += (target - v.amp) * (1.0 - std::exp(-1.0 / (t * osr)));
    double g = v.amp * v.vel * sm[6] * 0.5;
    if (dest == 1) g *= std::clamp(1.0 + mod, 0.0, 2.0);
    double pan = p[pPan] / 63.0; if (dest == 2) pan = std::clamp(pan + mod, -1.0, 1.0);
    double a = (pan + 1.0) * kPi * 0.25;
    L += (y + ys) * g * std::cos(a) * 1.414; R += (y - ys) * g * std::sin(a) * 1.414;
  }
};
}
