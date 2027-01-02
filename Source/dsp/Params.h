// Logical parameter model. All values are integers, as on the hardware panel.
#pragma once
#include <array>
#include <cmath>
#include <algorithm>

namespace emx {

//      id        name            min   max  default
#define EMX_PARAMS(X) \
 X(OscType,   "Osc Type",     0, 15, 0)   X(Wave,      "Wave",         0, 75, 0)   \
 X(Edit1,     "OSC Edit 1",   0,127, 0)   X(Edit2,     "OSC Edit 2", -63,127, 0)   \
 X(FilterType,"Filter Type",  0,  3, 0)   X(Cutoff,    "Cutoff",       0,127,127)  \
 X(Reso,      "Resonance",    0,127, 0)   X(EgInt,     "EG Int",     -63, 63, 0)   \
 X(Drive,     "Drive",        0,127, 0)   X(EgTime,    "EG Time",      0,127, 64)  \
 X(AmpEg,     "Amp EG Decay", 0,  1, 0)   X(ModSpeed,  "Mod Speed",    0,127, 40)  \
 X(ModDepth,  "Mod Depth",  -63, 63, 0)   X(ModType,   "Mod Type",     0,  4, 2)   \
 X(ModDest,   "Mod Dest",     0,  5, 0)   X(ModSync,   "BPM Sync",     0,  1, 0)   \
 X(Level,     "Level",        0,127,100)  X(Pan,       "Pan",        -63, 63, 0)   \
 X(Voices,    "Voices",       1,  8, 1)                                            \
 X(FxSend,    "FX Send",      0,  1, 0)   X(FxSelect,  "FX Select",    0,  2, 0)   \
 X(FxChain,   "FX Chain",     0,  3, 0)                                            \
 X(Fx1On,  "FX1 On",0,1,1) X(Fx1Type,"FX1 Type",0,15,0) X(Fx1A,"FX1 Edit 1",0,127,64) X(Fx1B,"FX1 Edit 2",0,127,64) \
 X(Fx2On,  "FX2 On",0,1,1) X(Fx2Type,"FX2 Type",0,15,1) X(Fx2A,"FX2 Edit 1",0,127,64) X(Fx2B,"FX2 Edit 2",0,127,64) \
 X(Fx3On,  "FX3 On",0,1,1) X(Fx3Type,"FX3 Type",0,15,5) X(Fx3A,"FX3 Edit 1",0,127,40) X(Fx3B,"FX3 Edit 2",0,127,64) \
 X(ValveOn,"Valve On",0,1,1) X(TubeGain,"Tube Gain",0,127,0) X(OutLevel,"Output Level",0,127,100) \
 X(Glide,"Glide",0,127,0) X(Attack,"Attack",0,127,0) X(Release,"Release",0,127,0) X(Width,"Stereo Width",0,127,0) \
 X(Sub,"Sub Osc",0,127,0) X(Slope,"24 dB Filter",0,1,0) X(Pump,"Pump",0,127,0) \
 X(SeqOn,"Seq On",0,1,0) X(SeqMode,"Seq Run",0,2,0) X(SeqRoot,"Root Note",0,11,6) X(SeqScale,"Scale",0,6,2) X(KeyLock,"Lock Keys",0,1,0) \
 X(Grit,"Grit",0,127,0) X(Metal,"Metal",0,127,0) X(Fat,"Fat",0,127,0) X(Accent,"Accent",0,127,0)

enum ParamId {
#define X(id,n,lo,hi,d) p##id,
  EMX_PARAMS(X)
#undef X
  kNumParams };

struct ParamInfo { const char* id; const char* name; int lo, hi, def; };
inline constexpr ParamInfo kParams[kNumParams] = {
#define X(id,n,lo,hi,d) {#id, n, lo, hi, d},
  EMX_PARAMS(X)
#undef X
};

struct Patch {
  std::array<int, kNumParams> v{};
  Patch() { for (int i = 0; i < kNumParams; ++i) v[i] = kParams[i].def; }
  int  operator[](int i) const { return v[i]; }
  int& operator[](int i)       { return v[i]; }
};
}
