// Step sequencer data, scales and a rule-based pattern generator (an addition, not an EMX-1 model).
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace emx {

struct Step { uint8_t n = 0, vel = 100; int8_t note[4] = {0,0,0,0}; uint16_t dur = 60; bool slide = false; }; // dur: % of a 16th
struct Pattern { static constexpr int kMax = 64; int length = 16; Step step[kMax]; };

namespace scale {
inline constexpr int kCount = 7;
inline const char* name(int s) { static const char* n[kCount] = {"Minor","Harmonic Minor","Phrygian","Phrygian Dom","Dorian","Major","Minor Penta"}; return n[std::clamp(s,0,kCount-1)]; }
inline const std::vector<int>& steps(int s) {
  static const std::vector<int> t[kCount] = {{0,2,3,5,7,8,10},{0,2,3,5,7,8,11},{0,1,3,5,7,8,10},{0,1,4,5,7,8,10},{0,2,3,5,7,9,10},{0,2,4,5,7,9,11},{0,3,5,7,10}};
  return t[std::clamp(s,0,kCount-1)];
}
inline bool contains(int note, int root, int s) { int pc = ((note - root) % 12 + 12) % 12; auto& t = steps(s); return std::find(t.begin(), t.end(), pc) != t.end(); }
inline int snap(int note, int root, int s) { for (int d = 0; d < 7; ++d) { if (contains(note - d, root, s)) return note - d; if (contains(note + d, root, s)) return note + d; } return note; }
// note for a scale degree; degree 0 = root in the octave starting at base
inline int degree(int d, int base, int s) { auto& t = steps(s); int n = (int)t.size(), o = d >= 0 ? d / n : -((-d + n - 1) / n); return base + 12 * o + t[(size_t)(d - o * n)]; }
}

namespace gen {
enum Role { RollingBass, OffbeatBass, Acid, Lead, Arp, Pluck, Pad, Stab, kRoles };
inline const char* name(int r) { static const char* n[kRoles] = {"Rolling Bass","Offbeat Bass","Acid Line","Dark Lead","Arpeggio","Riff Pluck","Dark Pad","Metal Stab"}; return n[std::clamp(r,0,(int)kRoles-1)]; }

struct Rand { uint32_t s; explicit Rand(uint32_t seed) : s(seed * 2654435761u + 1u) { next(); next(); }
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  int range(int n) { return (int)(next() % (uint32_t)n); } bool chance(int pct) { return range(100) < pct; } };

// Hand-written one-bar cells in scale degrees (0 root, 1 second, 4 fifth, 7 octave in 7-note scales).
// "." rest, digits = degree, a-c = degree 10-12, "-" holds the previous note. Accents: "!" under a step.
struct Cell { const char* notes; const char* accent; };
inline const Cell leadCells[][2] = {
  {{"0.01.0..70.10.4.", "!..!....!.....!."}, {"0.01.0..70.54.10", "!..!....!..!..!."}},
  {{"007.0.1.007.0.54", "!.!...!.!.!...!."}, {"007.0.1.b87.5410", "!.!...!.!!!....."}},
  {{"7.70..71..70.10.", "!......!.....!.."}, {"7.70..71..8-7-10", "!......!..!....."}},
  {{".00.100..40.100.", "....!....!..!..."}, {".00.100.7.81.104", "....!...!.!....!"}},
  {{"0-..1-0.4-..5410", "!...!...!...!..."}, {"0-..1-0.7-..8710", "!...!...!...!..."}},
  {{"04104.1007104.10", "!..!..!.!..!..!."}, {"04104.1008107410", "!..!..!.!..!...."}},
};
inline const Cell acidCells[][2] = {
  {{"00.700.10.00.70.", "...!...!.....!.."}, {"00.700.10.817010", "...!...!..!....."}},
  {{"0.070.10.0.07.40", "..!...!......!.."}, {"0.070.10.7187410", "..!...!.!..!...."}},
  {{"007100.700104700", "!.!....!....!..."}, {"007100.781078410", "!.!....!.!..!..."}},
};
inline const Cell stabCells[][2] = {
  {{"......0.........", "......!........."}, {"......0....1....", "......!....!...."}},
  {{"...0......0.....", "...!............"}, {"...0......1..0..", "...!......!....."}},
  {{"..........7.7...", "..........!....."}, {"..1.......7.8...", "..!.........!..."}},
};

inline void put(Step& st, int note, int vel, int dur, bool slide = false) { st.n = 1; st.note[0] = (int8_t)std::clamp(note, 0, 127); st.vel = (uint8_t)vel; st.dur = (uint16_t)dur; st.slide = slide; }

inline Pattern generate(int role, int root, int s, int bars, uint32_t seed) {
  Pattern p; bars = std::clamp(bars, 1, 4); p.length = 16 * bars;
  Rand r(seed + 101u * (uint32_t)role);
  const int size = (int)scale::steps(s).size();
  // cells are written for seven-note scales; map onto shorter ones
  auto deg = [&](int d, int octave) { if (size != 7) d = (d * size + 3) / 7; return scale::degree(d, 12 * (octave + 1) + root, s); };
  auto value = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'c' ? 10 + c - 'a' : -1; };

  const int kind = role == Acid ? 1 : role == Stab ? 2 : 0;
  const int count = kind == 1 ? 3 : kind == 2 ? 3 : 6;
  const auto* cells = kind == 1 ? acidCells : kind == 2 ? stabCells : leadCells;
  const int pick = r.range(count), other = (pick + 1 + r.range(count - 1)) % count;
  const int bassFill = r.range(3), arpShape = r.range(3), padShape = r.range(3);
  const int flip = r.range(16), flip2 = r.range(16);             // two octave jumps vary each seed
  const int slideAt = r.range(16);

  for (int i = 0; i < p.length; ++i) {
    const int bar = i / 16, k = i % 16, beatPos = k % 4; const bool last = bars > 1 && bar == bars - 1; Step& st = p.step[i];
    switch (role) {
      case RollingBass: {                                     // one root, three 16ths between kicks
        if (beatPos == 0) break;
        int d = 0, oct = 0;
        if (last && k >= 12) d = bassFill == 0 ? (beatPos == 3 ? 1 : 0) : bassFill == 1 ? 0 : (beatPos == 1 ? 0 : 1);
        if ((bassFill == 1 && last && beatPos == 3 && k >= 12) || (bassFill == 2 && k == 15)) oct = 1;
        put(st, deg(d, 1) + 12 * oct, beatPos == 1 ? 120 : beatPos == 2 ? 96 : 108, 48); } break;
      case OffbeatBass: if (beatPos == 2) put(st, deg(last && k == 14 ? 1 : 0, 1), 118, 140); break;
      case Lead: case Pluck: case Acid: case Stab: {
        const Cell& c = cells[last ? other : pick][(bar % 2 == 1) ? 1 : 0];
        const int d = value(c.notes[k]); if (d < 0) break;
        const bool accent = c.accent[k] == '!';
        const int octave = role == Acid ? 2 : role == Stab ? 3 : role == Pluck ? 3 : 4;
        int n = deg(d, octave);
        if (role != Stab && d == 0 && (k == flip || k == flip2)) n += 12;
        int len = 1; while (k + len < 16 && c.notes[k + len] == '-') ++len;
        const bool slide = role == Acid && (k == slideAt || (accent && k % 8 == 7)) && k < 15;
        put(st, n, accent ? 127 : 84, slide ? 110 : len > 1 ? 100 * len - 15 : role == Stab ? 90 : role == Pluck ? 45 : 60, slide);
        if (role == Stab) { st.n = 3; st.note[1] = (int8_t)deg(d + 1, octave); st.note[2] = (int8_t)deg(d + 4, octave); }
      } break;
      case Arp: {
        static const int a[3][8] = {{0,4,7,8,7,4,1,4}, {0,7,1,8,0,7,4,11}, {0,1,4,7,0,1,5,8}};
        const int d = a[arpShape][i % (arpShape == 2 ? 6 : 8)];
        put(st, deg(d, 3), beatPos == 0 ? 122 : i % 3 == 0 ? 105 : 78, 45); } break;
      case Pad:
        if (k == 0) {                                          // drone on the root, tension chords against it
          static const int move[3][4] = {{0,0,1,0}, {0,1,0,6}, {0,0,5,1}};
          const int d = move[padShape][bar % 4] > 3 ? move[padShape][bar % 4] - 7 : move[padShape][bar % 4];
          st.n = 4; st.vel = 88; st.dur = 1595; st.slide = false;
          const int n[4] = {deg(0, 2), deg(d, 3), deg(d + 4, 3), deg(d + 8, 3)};
          for (int v = 0; v < 4; ++v) st.note[v] = (int8_t)n[v]; } break;
      default: break;
    }
  }
  return p;
}
}
}
