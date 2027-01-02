#include "../Source/dsp/Engine.h"
#include "../Source/dsp/Presets.h"
#include <cstdio>
#include <memory>
#include <set>
#include <string>
using namespace emx;
static int fails = 0, total = 0;
#define CHECK(c, m) do { ++total; if (!(c)) { ++fails; std::printf("FAIL %s\n", std::string(m).c_str()); } } while (0)
using Buf = std::vector<float>;
static void render(Engine& e, Buf& l, Buf& r, double secs, double bpm = 138) {
  size_t at = l.size(), n = (size_t)(secs * 44100); l.resize(at + n); r.resize(at + n);
  e.process(nullptr, nullptr, l.data() + at, r.data() + at, (int)n, bpm); }
static double rms(const Buf& b, size_t a, size_t z) { double s = 0; for (size_t i = a; i < z; ++i) s += (double)b[i]*b[i]; return std::sqrt(s / (z - a)); }
static double crossings(const Buf& b, size_t a, size_t z) { int c = 0; for (size_t i = a+1; i < z; ++i) c += b[i-1] < 0 && b[i] >= 0; return c * 44100.0 / (z - a); }
static std::unique_ptr<Engine> make(const Patch& p) { auto e = std::make_unique<Engine>(); e->patch = p; e->prepare(44100); return e; }

int main() {
  // generator: every note in the chosen scale, sensible register, repeatable
  for (int role = 0; role < gen::kRoles; ++role) for (int s = 0; s < scale::kCount; ++s) for (int root = 0; root < 12; ++root) for (uint32_t seed = 0; seed < 20; ++seed) {
    const Pattern p = gen::generate(role, root, s, 4, seed); int notes = 0; bool inScale = true, range = true, fits = true;
    for (int i = 0; i < p.length; ++i) for (int k = 0; k < p.step[i].n; ++k) { const int n = p.step[i].note[k]; ++notes;
      inScale = inScale && scale::contains(n, root, s);
      const bool bass = role == gen::RollingBass || role == gen::OffbeatBass;
      range = range && (bass ? n >= 16 && n <= 55 : n >= 31 && n <= 100);
      fits = fits && p.step[i].dur > 0 && p.step[i].dur <= 1600; }
    const std::string id = std::string(gen::name(role)) + " " + scale::name(s) + " root " + std::to_string(root) + " seed " + std::to_string(seed);
    CHECK(notes >= 4, "enough notes " + id); CHECK(inScale, "in scale " + id); CHECK(range, "register " + id); CHECK(fits, "lengths " + id);
    if (role == gen::RollingBass) { bool kickFree = true; for (int i = 0; i < p.length; i += 4) kickFree = kickFree && p.step[i].n == 0; CHECK(kickFree, "bass leaves the kick free " + id); }
  }
  { auto a = gen::generate(gen::Lead, 9, 0, 4, 7), b = gen::generate(gen::Lead, 9, 0, 4, 7), c = gen::generate(gen::Lead, 9, 0, 4, 8);
    bool same = true, other = false; for (int i = 0; i < 64; ++i) { same = same && a.step[i].n == b.step[i].n && a.step[i].note[0] == b.step[i].note[0];
      other = other || a.step[i].n != c.step[i].n || a.step[i].note[0] != c.step[i].note[0]; }
    CHECK(same, "seed repeats"); CHECK(other, "seed varies"); }
  for (int n = 0; n < 128; ++n) CHECK(scale::contains(scale::snap(n, 9, 0), 9, 0), "snap");

  // glide: legato slides, detached notes do not
  { Patch p; p[pOscType] = 0; p[pWave] = 3; p[pGlide] = 110; p[pValveOn] = 0;
    auto e = make(p); Buf l, r; e->noteOn(45, 1); render(*e, l, r, 0.3); e->noteOn(69, 1); render(*e, l, r, 0.1);
    const double early = crossings(l, 13500, 15000); render(*e, l, r, 1.5); const double late = crossings(l, l.size() - 8000, l.size());
    CHECK(early < 300 && std::abs(late - 440) < 8, "glide " + std::to_string(early) + " > " + std::to_string(late));
    e->noteOff(69); e->noteOff(45); render(*e, l, r, 0.3); size_t at = l.size(); e->noteOn(57, 1); render(*e, l, r, 0.2);
    CHECK(std::abs(crossings(l, at + 500, l.size()) - 220) < 12, "no glide on a detached note"); }
  // sequencer
  { Patch p; p[pSeqOn] = 1; p[pOscType] = 0; p[pWave] = 3; p[pValveOn] = 0; auto e = make(p);
    e->pattern.length = 4; gen::put(e->pattern.step[0], 69, 100, 50); gen::put(e->pattern.step[2], 81, 100, 50);
    Buf l, r; render(*e, l, r, 0.4); CHECK(rms(l, 0, l.size()) < 1e-6, "waits for a key");
    const size_t at = l.size(); e->keyOn(60, 1); render(*e, l, r, 1.0);
    const size_t st = (size_t)(44100 * 60.0 / 138 / 4);
    CHECK(rms(l, at, at + st/2) > 0.05 && rms(l, at + st + 500, at + 2*st - 100) < 0.01, "step gating");
    CHECK(std::abs(crossings(l, at + 300, at + st/2) - 440) < 30 && std::abs(crossings(l, at + 2*st + 300, at + 2*st + st/2) - 880) < 60, "step pitches");
    e->keyOff(60); const size_t off = l.size(); render(*e, l, r, 0.4); CHECK(rms(l, off + 2000, l.size()) < 1e-3, "stops on release");
    const size_t tr = l.size(); e->keyOn(72, 1); render(*e, l, r, 0.1); CHECK(std::abs(crossings(l, tr + 300, tr + st/2) - 880) < 60, "key transposes"); }
  { Patch p; p[pSeqOn] = 1; p[pSeqMode] = 1; auto e = make(p); e->pattern = gen::generate(gen::Arp, 9, 0, 1, 1); Buf l, r;
    e->setTransport(false, 0); render(*e, l, r, 0.3); CHECK(rms(l, 0, l.size()) < 1e-6, "DAW stopped: silent");
    const size_t at = l.size(); e->setTransport(true, 8.0); render(*e, l, r, 0.3); CHECK(rms(l, at, l.size()) > 0.02, "follows DAW");
    const size_t s2 = l.size(); e->setTransport(false, 0); render(*e, l, r, 0.4); CHECK(rms(l, s2 + 4000, l.size()) < 1e-3, "no hanging note"); }

  // envelope additions and stereo
  { Patch p; p[pAttack] = 90; p[pRelease] = 90; auto e = make(p); Buf l, r; e->noteOn(57, 1); render(*e, l, r, 1.5);
    CHECK(rms(l, 0, 2000) < 0.3 * rms(l, 50000, 60000), "attack ramps"); e->noteOff(57); const size_t at = l.size(); render(*e, l, r, 0.3);
    CHECK(rms(l, at + 4000, l.size()) > 0.02, "release rings"); }
  { Patch p; for (auto& x : factoryPresets()) if (std::string(x.name) == "LD Anthem Supersaw") p = presetPatch(x); p[pFxSend] = 0; auto e = make(p); Buf l, r; e->noteOn(57, 1); render(*e, l, r, 1.0);
    double d = 0; for (size_t i = 0; i < l.size(); ++i) d += std::pow(l[i] - r[i], 2); CHECK(std::sqrt(d / l.size()) > 0.02, "unison is stereo"); }

  // every preset: audible, no NaN, no clipping, playing its own generated pattern
  std::set<std::string> names;
  for (auto& pr : factoryPresets()) {
    CHECK(names.insert(pr.name).second, "unique name");
    for (auto& kv : pr.v) CHECK(kv.second >= kParams[kv.first].lo && kv.second <= kParams[kv.first].hi, std::string("range ") + pr.name + " " + kParams[kv.first].id);
    Patch p = presetPatch(pr); p[pSeqOn] = 1; p[pSeqMode] = 2; auto e = make(p); e->pattern = gen::generate(pr.role, 9, 0, 2, 3);
    Buf l, r; render(*e, l, r, 3.5);
    double pk = 0; bool ok = true; for (size_t i = 0; i < l.size(); ++i) { ok = ok && std::isfinite(l[i]) && std::isfinite(r[i]); pk = std::max<double>(pk, std::max(std::abs(l[i]), std::abs(r[i]))); }
    const double db = 20 * std::log10(rms(l, 0, l.size()) + 1e-12), pkdb = 20 * std::log10(pk + 1e-12);
    std::printf("  %-22s rms %6.1f dB  peak %6.1f dB\n", pr.name, db, pkdb);
    CHECK(ok && db > -34 && pkdb < 0.0, std::string("level ") + pr.name);
  }
  std::printf("%d/%d music checks passed\n", total - fails, total);
  return fails ? 1 : 0;
}
