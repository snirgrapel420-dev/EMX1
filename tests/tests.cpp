#include "../Source/dsp/Engine.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <string>
using namespace emx;

static bool counting = false; static long allocs = 0;
void* operator new(std::size_t n) { if (counting) ++allocs; void* p = std::malloc(n ? n : 1); if (!p) throw std::bad_alloc(); return p; }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

static int fails = 0, total = 0;
#define CHECK(c, msg) do { ++total; if (!(c)) { ++fails; std::printf("FAIL %s\n", std::string(msg).c_str()); } } while (0)

using Buf = std::vector<float>;
struct Render { Buf l, r; };
static Render run(const Patch& p, double sr = 48000, double secs = 0.5, int note = 57, const Buf* in = nullptr) {
  auto e = std::make_unique<Engine>(); e->patch = p; e->prepare(sr); e->noteOn(note, 1.f);
  int n = (int)(sr * secs); Render o { Buf((size_t)n), Buf((size_t)n) };
  for (int i = 0; i < n; i += 256) { int c = std::min(256, n - i);
    const float* x = in ? in->data() + i : nullptr;
    counting = true; e->process(x, x, o.l.data() + i, o.r.data() + i, c, 120); counting = false; }
  return o;
}
static double rms(const Buf& b, size_t a = 0, size_t z = 0) { if (!z) z = b.size(); double s = 0;
  for (size_t i = a; i < z; ++i) s += (double)b[i] * b[i]; return std::sqrt(s / (double)(z - a)); }
static double diff(const Buf& a, const Buf& b) { double s = 0; for (size_t i = 0; i < a.size(); ++i) s += std::pow(a[i] - b[i], 2);
  return std::sqrt(s / (double)a.size()); }
static bool finite(const Buf& b) { for (float x : b) if (!std::isfinite(x)) return false; return true; }
// amplitude of one frequency (Hann-windowed DFT)
static double tone(const Buf& b, double hz, double sr) { double re = 0, im = 0, ws = 0; size_t n = b.size();
  for (size_t i = 0; i < n; ++i) { double w = 0.5 - 0.5 * std::cos(2*kPi*i/n); re += w*b[i]*std::cos(2*kPi*hz*i/sr); im += w*b[i]*std::sin(2*kPi*hz*i/sr); ws += w; }
  return 2 * std::hypot(re, im) / ws; }
static Patch osc(int type, int wave, int e1, int e2) { Patch p; p[pOscType]=type; p[pWave]=wave; p[pEdit1]=e1; p[pEdit2]=e2; return p; }

int main() {
  const int waves[16] = {4,20,4,16,20,4,20,4,2,4,5,1,1,76,76,1};
  Buf ext(48000); Rng r; for (auto& x : ext) x = (float)(0.3 * r.next());
  for (int t = 0; t < 16; ++t) {
    for (int w = 0; w < waves[t]; ++w) {
      auto o = run(osc(t, w, 40, 20), 48000, 0.15, 57, &ext);
      CHECK(finite(o.l) && rms(o.l) > 0.003 && rms(o.l) < 2.0, "osc " + std::to_string(t+1) + " wave " + std::to_string(w));
    }
    // each edit knob must change the sound
    int w = t == 2 ? 0 : 0;
    auto base = run(osc(t, w, 20, 1), 48000, 0.3, 57, &ext);
    CHECK(diff(base.l, run(osc(t, w, 90, 1), 48000, 0.3, 57, &ext).l) > 0.002, "edit1 osc " + std::to_string(t+1));
    CHECK(diff(base.l, run(osc(t, w, 20, t == 2 ? 3 : 55), 48000, 0.3, 57, &ext).l) > 0.002, "edit2 osc " + std::to_string(t+1));
    for (double sr : {44100.0, 88200.0, 96000.0}) { auto o = run(osc(t, 0, 127, 63), sr, 0.1, 96, &ext); CHECK(finite(o.l), "rate osc " + std::to_string(t+1)); }
  }
  // pitch and ratios
  { auto o = run(osc(1, 18, 0, 0), 48000, 1.0, 69);  CHECK(tone(o.l, 440, 48000) > 0.3, "A4 = 440 Hz"); }
  CHECK(std::abs(map::pitchOffsetSemis(47) - 12) < 1e-9 && std::abs(map::pitchOffsetSemis(-63) + 24) < 1e-9, "osc2 pitch anchors");
  for (int i = 0; i < 4; ++i) CHECK(std::abs(map::octaves0to127(31 + 32*i) - (i+1)) < 1e-9, "comb pitch anchors");
  CHECK(map::harmonic(0) == 0.25 && map::harmonic(127) == 32.0, "harmonic range");
  CHECK(map::grainSteps(1) == 128 && map::grainSteps(60) == 1 && std::abs(map::grainSteps(127) - 0.1) < 1e-9, "grain table");
  { auto o = run(osc(2, 3, 0, 0), 48000, 1.0, 57);   // A major, sine
    for (int s : {0,4,7,12}) CHECK(tone(o.l, 220*std::pow(2, s/12.0), 48000) > 0.05, "chord note " + std::to_string(s));
    CHECK(tone(o.l, 220*std::pow(2, 3/12.0), 48000) < 0.01, "no minor third"); }
  { auto o = run(osc(1, 18, 64, 63), 48000, 1.0, 57); CHECK(tone(o.l, 880, 48000) > 0.15, "osc2 +2 octaves"); }
  { auto p = osc(3, 12, 0, 0); CHECK(diff(run(p).l, run(p).l) == 0.0, "unison deterministic"); }
  { auto lo = run(osc(12,0,0,-63), 48000, 1, 45), hi = run(osc(12,0,0,63), 48000, 1, 45);
    CHECK(tone(lo.l, 6000, 48000) < tone(hi.l, 6000, 48000) * 0.3, "noise colour LPF vs HPF"); }
  // filters on a 110 Hz saw
  { auto p = osc(1, 0, 0, 0); p[pCutoff] = 60;
    double h = 110 * 30, l = 110;
    auto open = run(osc(1,0,0,0), 48000, 1, 45).l;
    auto f = [&](int t) { auto q = p; q[pFilterType] = t; return run(q, 48000, 1, 45).l; };
    CHECK(tone(f(0), h, 48000) < 0.2 * tone(open, h, 48000), "LPF cuts highs");
    CHECK(tone(f(1), l, 48000) < 0.3 * tone(open, l, 48000), "HPF cuts lows");
    CHECK(tone(f(2), l, 48000) < 0.5 * tone(open, l, 48000) && tone(f(2), h, 48000) < 0.5 * tone(open, h, 48000), "BPF cuts both");
    CHECK(tone(f(3), l, 48000) > 2 * tone(f(2), l, 48000), "BPF+ keeps the dry signal");
    for (int t = 0; t < 4; ++t) { auto q = p; q[pFilterType] = t; q[pReso] = 127; q[pDrive] = 127;
      for (int c : {0, 64, 127}) { q[pCutoff] = c; auto o = run(q); CHECK(finite(o.l) && rms(o.l) < 3.0, "filter extreme"); } }
    auto d = p; d[pDrive] = 100; CHECK(diff(run(d).l, run(p).l) > 0.01, "drive acts"); }
  // EG / amp EG
  { auto p = osc(1, 0, 0, 0); p[pAmpEg] = 1; p[pEgTime] = 30; auto o = run(p, 48000, 1.0);
    CHECK(rms(o.l, 40000, 48000) < 0.02 * rms(o.l, 0, 4000), "amp EG decays");
    p[pAmpEg] = 0; o = run(p, 48000, 1.0); CHECK(rms(o.l, 40000, 48000) > 0.8 * rms(o.l, 2000, 6000), "non-decay holds");
    p[pCutoff] = 30; p[pEgInt] = 50; auto a = run(p); p[pEgInt] = -50; CHECK(diff(a.l, run(p).l) > 0.01, "EG int sign"); }
  // every modulation type x destination, free and synced
  for (int t = 0; t < 5; ++t) for (int d = 0; d < 6; ++d) for (int sync = 0; sync < 2; ++sync) {
    auto p = osc(1, 0, 40, 10); p[pModType]=t; p[pModDest]=d; p[pModSync]=sync; p[pModSpeed]=90; p[pCutoff]=80;
    auto base = run(p); p[pModDepth] = 50; auto o = run(p);
    CHECK(finite(o.l) && (diff(o.l, base.l) + diff(o.r, base.r)) > 1e-4, "mod " + std::to_string(t) + "/" + std::to_string(d)); }
  // mono legato
  { auto e = std::make_unique<Engine>(); e->patch[pAmpEg] = 1; e->patch[pEgTime] = 30; e->prepare(48000);
    Buf l(48000), rr(48000); e->noteOn(57, 1); e->process(nullptr, nullptr, l.data(), rr.data(), 24000, 120);
    e->noteOn(64, 1); e->process(nullptr, nullptr, l.data() + 24000, rr.data() + 24000, 24000, 120);
    CHECK(rms(l, 24000, 30000) < 0.02 * rms(l, 0, 4000), "legato does not retrigger"); }
  // effects: each type in each processor, extremes
  for (int slot = 0; slot < 3; ++slot) for (int t = 0; t < 16; ++t) {
    Patch p; p[pFxSend] = 1; p[pFxSelect] = slot; int b = pFx1On + slot * 4; p[b+1] = t;
    p[b+2] = 40; p[b+3] = 90;
    auto dry = run(Patch(), 48000, 1.0); auto o = run(p, 48000, 1.0);
    CHECK(finite(o.l) && rms(o.l) > 0.001 && diff(o.l, dry.l) + diff(o.r, dry.r) > 0.001, "fx " + std::to_string(t+1) + " slot " + std::to_string(slot+1));
    for (int v : {0, 127}) { p[b+2] = v; p[b+3] = v; auto x = run(p, 48000, 0.4); CHECK(finite(x.l) && rms(x.l) < 3.0, "fx extreme " + std::to_string(t+1)); } }
  // routing: which processors the signal passes, independent of algorithms
  {     CHECK(FxRack::linked(3,0,1) && FxRack::linked(3,1,2) && !FxRack::linked(3,0,2), "chain 1>2>3");
    CHECK(!FxRack::linked(0,0,1) && !FxRack::linked(0,1,2), "parallel");
    Patch p; p[pFxSend] = 1; p[pFx1Type] = Lpf; p[pFx1A] = 127; p[pFx2Type] = Decimator; p[pFx2A] = 127; p[pFx2B] = 127;
    auto a = run(p); p[pFxChain] = 1; CHECK(diff(a.l, run(p).l) > 0.01, "chaining changes path"); }
  { Effect c; c.prepare(48000); double l = 0, rr = 0;
    for (int i = 0; i < 48000; ++i) { l = 0.9 * std::sin(i * 0.05); rr = 0.05 * std::sin(i * 0.05); c.process(Compressor, 127, 0, 120, l, rr); }
    CHECK(std::abs(l / rr - 18.0) < 0.01, "compressor gain linked L/R"); }
  { Patch p; p[pTubeGain] = 127; auto o = run(p); CHECK(finite(o.l) && diff(o.l, run(Patch()).l) > 0.01, "valve"); }
  { auto t = std::make_unique<TriodeTable>(); t->build();
    std::printf("tube pair small-signal gain %.1f\n", t->gain);
    CHECK(t->gain > 5 && t->gain < 100, "tube gain plausible");
    bool mono = true; for (int i = 1; i < TriodeTable::N; ++i) mono = mono && t->out[i] <= t->out[i-1] + 1e-6;
    CHECK(mono, "transfer curve monotonic");
    auto h = [&](double amp, double knob, double f) { TubeChannel c; Buf o(96000);
      for (int i = 0; i < 96000; ++i) o[(size_t)i] = (float)c.process(*t, amp * std::sin(2*kPi*500*i/48000.0), knob, 48000);
      return tone(Buf(o.begin() + 48000, o.end()), f, 48000); };
    CHECK(std::abs(h(0.02, 0, 500) - 0.02) < 0.002, "unity for small signals at minimum");
    CHECK(h(0.02, 1, 500) / h(0.02, 0, 500) > 4, "knob raises level");
    { TubeChannel c; CHECK(c.process(*t, 0.1, 0, 48000) > 0, "stage does not invert overall"); }
    for (double host : {44100.0, 48000.0, 96000.0}) { auto o = run(osc(1, 18, 0, 0), host, 1.0, 69);
      CHECK(std::abs(tone(o.l, 440, host) / tone(run(osc(1,18,0,0), 44100, 1.0, 69).l, 440, 44100) - 1) < 0.02, "pitch and level survive resampling"); }
    auto thd = [&](double k) { return std::hypot(h(0.5, k, 1000), h(0.5, k, 1500)) / h(0.5, k, 500); };
    std::printf("tube distortion at -6 dBFS: min %.3f max %.3f\n", thd(0), thd(1));
    CHECK(thd(1) > thd(0) && thd(1) > 0.05, "distortion rises with gain"); }
  { Patch p; p[pVoices] = 8; auto o = run(p); CHECK(finite(o.l) && rms(o.l) > 0.01, "poly mode"); }
  CHECK(allocs == 0, "no allocation in audio callback: " + std::to_string(allocs));
  std::printf("%d/%d checks passed\n", total - fails, total);
  return fails ? 1 : 0;
}
