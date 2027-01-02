// Factory bank (new sounds made for this plugin, not Korg's). role = suggested generator part.
#pragma once
#include "Params.h"
#include "Sequencer.h"
#include "Effects.h"
#include <initializer_list>

namespace emx {
struct Preset { const char* name; int role; std::vector<std::pair<int,int>> v; };
inline Patch presetPatch(const Preset& pr) { Patch p; for (auto& kv : pr.v) p[kv.first] = kv.second; return p; }

inline const std::vector<Preset>& factoryPresets() {
  using V = std::vector<std::pair<int,int>>;
  auto join = [](std::initializer_list<V> l) { V o; for (auto& x : l) o.insert(o.end(), x.begin(), x.end()); return o; };
  auto osc = [](int t, int w, int e1, int e2) { return V{{pOscType,t},{pWave,w},{pEdit1,e1},{pEdit2,e2}}; };
  auto flt = [](int cut, int res, int eg, int time, int drive) { return V{{pCutoff,cut},{pReso,res},{pEgInt,eg},{pEgTime,time},{pDrive,drive}}; };
  auto fx  = [](int t1, int a1, int b1, int t2, int a2, int b2, int t3, int a3, int b3) {
    return V{{pFxSend,1},{pFxChain,3},{pFx1Type,t1},{pFx1A,a1},{pFx1B,b1},{pFx2Type,t2},{pFx2A,a2},{pFx2B,b2},{pFx3Type,t3},{pFx3A,a3},{pFx3B,b3}}; };
  const int kDotted = 72, kEighth = 56, kQuarter = 88;   // delay time knob positions
  const V wide  = fx(ChoFlg,25,45, BpmDelay,kDotted,55, Reverb,70,55);
  const V space = fx(Eq,58,76,      BpmDelay,kDotted,65, Reverb,90,65);
  const V hall  = fx(ChoFlg,15,50,  Reverb,105,85,       Eq,70,70);
  const V dry   = fx(Compressor,50,20, Eq,76,66,         Reverb,20,0);
  const V echo  = fx(Eq,60,70,      BpmDelay,kEighth,60, Reverb,55,40);
  const V poly6{{pVoices,6}}, poly8{{pVoices,8}};
  static const std::vector<Preset> bank = {
    // dark / psy
    {"DK Iron Rolling Bass", gen::RollingBass, join({osc(0,0,18,0), flt(34,38,40,30,62), dry, {{pSlope,1},{pSub,50},{pGrit,34},{pFat,62},{pAccent,50},{pFx1Type,Eq},{pFx1A,80},{pFx1B,74},{pFx3On,0},{pLevel,110}}})},
    {"DK Fat Kick Gap Bass", gen::RollingBass, join({osc(3,0,8,0), flt(40,26,34,34,55), dry, {{pSlope,1},{pSub,75},{pFat,85},{pGrit,20},{pAccent,35},{pPump,35},{pFx3On,0}}})},
    {"DK Metal Lead",        gen::Lead, join({osc(3,3,46,0), flt(82,58,34,44,60), echo, {{pWidth,105},{pMetal,58},{pGrit,48},{pFat,45},{pAccent,80},{pVoices,1},{pTubeGain,16},{pLevel,40}}})},
    {"DK Razor Sync",        gen::Lead, join({osc(5,0,46,41), flt(76,62,40,40,80), echo, {{pGrit,66},{pFat,50},{pAccent,90},{pGlide,22},{pModDest,4},{pModType,0},{pModSpeed,60},{pModDepth,20},{pModSync,1}}})},
    {"DK Alien FM",          gen::Lead, join({osc(7,0,74,13), flt(88,46,26,38,45), echo, {{pMetal,40},{pGrit,30},{pFat,40},{pAccent,70},{pModDest,3},{pModType,3},{pModSpeed,72},{pModDepth,22},{pModSync,1}}})},
    {"DK Squelch Acid",      gen::Acid, join({osc(0,0,40,0), flt(36,116,48,40,90), echo, {{pGrit,52},{pFat,55},{pAccent,105},{pGlide,40},{pTubeGain,22},{pLevel,42}}})},
    {"DK Nervous Square",    gen::Acid, join({osc(0,1,34,0), flt(46,100,42,34,75), echo, {{pGrit,60},{pMetal,18},{pAccent,115},{pGlide,28},{pFat,40}}})},
    {"DK Tribal Metal Pluck",gen::Pluck, join({osc(4,1,88,19), flt(58,70,48,40,65), echo, {{pAmpEg,1},{pEgTime,50},{pMetal,50},{pGrit,40},{pAccent,90},{pVoices,3},{pFat,30},{pLevel,120}}})},
    {"DK Anvil Stab",        gen::Stab, join({osc(3,3,72,0), flt(64,52,44,58,90), space, {{pAmpEg,1},{pEgTime,66},{pWidth,120},{pMetal,34},{pGrit,60},{pFat,60},{pVoices,4},{pAccent,60}}})},
    {"DK Warehouse Hoover",  gen::Stab, join({osc(3,3,100,-63), flt(72,40,20,70,80), space, {{pWidth,115},{pGrit,55},{pFat,70},{pVoices,4},{pModDest,0},{pModType,4},{pModDepth,-5},{pModSpeed,55},{pRelease,30}}})},
    {"DK Black Drone",       gen::Pad, join({osc(3,1,60,-63), flt(44,48,6,90,45), hall, {{pAttack,75},{pRelease,85},{pWidth,127},{pGrit,22},{pMetal,16},{pFat,45},{pVoices,8},{pModDest,5},{pModSpeed,4},{pModDepth,22},{pModSync,1},{pLevel,80}}})},
    {"DK Rust Texture",      gen::Pad, join({osc(10,4,120,19), flt(70,40,0,64,50), hall, {{pAttack,60},{pRelease,80},{pMetal,60},{pGrit,35},{pWidth,90},{pVoices,4},{pFilterType,2},{pModDest,4},{pModSpeed,10},{pModDepth,20},{pLevel,100}}})},
    // leads
    {"LD Anthem Supersaw", gen::Lead, join({osc(3,3,34,0), flt(104,18,10,80,0), wide, {{pWidth,115},{pSlope,0},{pRelease,45},{pVoices,4},{pPump,45},{pLevel,105}}})},
    {"LD Uplift Stack",    gen::Lead, join({osc(3,3,58,0), flt(112,10,0,64,0), space, {{pWidth,127},{pAttack,12},{pRelease,55},{pVoices,4},{pPump,60}}})},
    {"LD Euphoria Octave", gen::Lead, join({osc(3,2,30,63), flt(108,22,14,76,15), space, {{pWidth,105},{pRelease,40},{pVoices,4},{pPump,40}}})},
    {"LD Sync Screamer",   gen::Lead, join({osc(5,0,20,52), flt(100,40,18,70,45), echo, {{pGlide,35},{pModDest,4},{pModType,2},{pModDepth,12},{pModSpeed,30},{pRelease,25}}})},
    {"LD Acid Mono",       gen::Acid, join({osc(0,0,90,0),  flt(58,104,36,52,70), echo, {{pGlide,48},{pPump,30}}})},
    {"LD Hoover",          gen::Lead, join({osc(3,3,88,-63), flt(92,30,8,80,55), wide, {{pWidth,100},{pGlide,55},{pRelease,35},{pModDest,0},{pModType,4},{pModDepth,-4},{pModSpeed,50},{pLevel,80}}})},
    {"LD Square Goa",      gen::Lead, join({osc(1,6,64,47), flt(86,66,30,50,30), echo, {{pGlide,20},{pModDest,5},{pModSpeed,28},{pModDepth,14},{pModSync,1}}})},
    {"LD VPM Glass",       gen::Lead, join({osc(7,3,46,31), flt(118,8,0,70,0), space, {{pRelease,50},{pVoices,4}}})},
    {"LD Ring Metal",      gen::Lead, join({osc(4,0,60,19), flt(100,35,20,60,35), echo, {{pRelease,20}}})},
    {"LD XMod Razor",      gen::Lead, join({osc(6,0,26,47), flt(96,45,22,62,50), wide, {{pGlide,25}}})},
    // basses
    {"BS Rolling Classic", gen::RollingBass, join({osc(0,0,0,0),   flt(46,34,30,40,25), dry, {{pSlope,1},{pSub,45},{pPump,55},{pLevel,110}}})},
    {"BS Rolling Punch",   gen::RollingBass, join({osc(1,0,48,-47), flt(52,28,34,34,40), dry, {{pSlope,1},{pPump,50}}})},
    {"BS Offbeat Saw",     gen::OffbeatBass, join({osc(3,0,12,0),  flt(60,22,24,58,30), dry, {{pSub,60},{pPump,35}}})},
    {"BS Deep Sub",        gen::OffbeatBass, join({osc(0,3,0,0),   flt(70,0,0,64,20), dry, {{pSub,40},{pRelease,10}}})},
    {"BS Acid 303 Style",  gen::Acid, join({osc(0,1,6,0),   flt(40,112,40,46,55), echo, {{pGlide,42},{pPump,25}}})},
    {"BS Psy Pluck",       gen::RollingBass, join({osc(0,0,127,0), flt(34,55,52,26,45), dry, {{pSlope,1},{pAmpEg,1},{pPump,30}}})},
    {"BS FM Growl",        gen::RollingBass, join({osc(7,0,60,4),  flt(66,30,26,42,40), dry, {{pSlope,1},{pSub,30}}})},
    {"BS Reese",           gen::OffbeatBass, join({osc(3,0,40,0),  flt(54,26,6,90,60), dry, {{pWidth,40},{pSub,55},{pRelease,18},{pModDest,5},{pModSpeed,18},{pModDepth,8}}})},
    // plucks and arps
    {"PL Trance Pluck",    gen::Pluck, join({osc(3,1,30,0), flt(60,34,48,70,25), space, {{pWidth,95},{pAmpEg,1},{pEgTime,76},{pVoices,6},{pPump,25},{pLevel,127}}})},
    {"PL Crystal",         gen::Pluck, join({osc(7,3,52,23), flt(100,10,20,50,0), space, {{pAmpEg,1},{pEgTime,60},{pVoices,6}}})},
    {"PL Comb String",     gen::Pluck, join({osc(10,0,104,31), flt(110,12,18,82,40), space, {{pAmpEg,1},{pEgTime,84},{pVoices,6},{pLevel,127}}})},
    {"PL Rezz Stab",       gen::Pluck, join({osc(1,0,64,31), flt(44,80,44,42,35), echo, {{pAmpEg,1},{pEgTime,52},{pVoices,4}}})},
    {"AR Gate Runner",     gen::Arp, join({osc(3,2,26,0), flt(74,36,28,34,20), echo, {{pWidth,80},{pVoices,4},{pPump,40}}})},
    {"AR Pulse Line",      gen::Arp, join({osc(0,1,56,47), flt(70,48,30,30,0), space, {{pModDest,3},{pModSpeed,22},{pModDepth,20}}})},
    {"AR Bell Seq",        gen::Arp, join({osc(9,3,33,63), flt(120,0,0,44,0), space, {{pAmpEg,1},{pEgTime,52},{pVoices,6}}})},
    // pads
    {"PD Warm Saw",        gen::Pad, join({osc(3,1,36,0), flt(72,14,0,64,0), hall, {{pAttack,80},{pRelease,85},{pWidth,115},{pVoices,8},{pPump,40},{pLevel,85}}})},
    {"PD Breakdown Air",   gen::Pad, join({osc(3,11,52,0), flt(96,6,0,64,0), hall, {{pAttack,95},{pRelease,100},{pWidth,127},{pVoices,8},{pFilterType,3},{pLevel,80}}})},
    {"PD String Machine",  gen::Pad, join({osc(1,0,64,1), flt(80,10,0,64,0), hall, {{pAttack,70},{pRelease,78},{pVoices,8},{pLevel,80}}})},
    {"PD Choir Formant",   gen::Pad, join({osc(11,0,30,6), flt(110,0,0,64,0), hall, {{pAttack,75},{pRelease,80},{pVoices,8},{pModDest,4},{pModSpeed,20},{pModDepth,6}}})},
    {"PD Minor Sweep",     gen::OffbeatBass, join({osc(2,0,43,0), flt(40,55,0,64,10), hall, {{pAttack,60},{pRelease,80},{pWidth,100},{pModDest,5},{pModSpeed,2},{pModDepth,28},{pModSync,1},{pVoices,3},{pLevel,85}}})},
    // textures
    {"TX Noise Riser",     gen::Pad, join({osc(12,0,0,0), flt(104,50,0,64,45), space, {{pAttack,70},{pRelease,70},{pModDest,5},{pModType,0},{pModSpeed,6},{pModDepth,-26},{pModSync,1},{pWidth,0},{pVoices,4},{pLevel,127}}})},
    {"TX Granular Drift",  gen::Pad, join({osc(3,13,20,0), flt(90,20,0,64,0), fx(Grain,45,80, ModDelay,kQuarter,75, Reverb,115,90), {{pAttack,70},{pRelease,90},{pWidth,110},{pVoices,6},{pLevel,80}}})},
    {"TX Comb Wind",       gen::Pad, join({osc(10,4,122,31), flt(84,20,0,64,0), hall, {{pAttack,85},{pRelease,90},{pVoices,4},{pModDest,4},{pModSpeed,14},{pModDepth,8},{pLevel,80}}})},
    {"TX Talking Drone",   gen::Pad, join({osc(1,0,64,-47), flt(100,10,0,64,25), fx(TalkingMod,40,64, Phaser,20,90, Reverb,90,60), {{pAttack,50},{pRelease,70},{pVoices,3}}})},
    {"FX Zap Down",        gen::Pluck, join({osc(0,0,0,0), flt(90,90,40,40,30), echo, {{pModType,4},{pModDest,0},{pModDepth,63},{pModSpeed,72},{pAmpEg,1},{pEgTime,50}}})},
    {"FX Alarm Siren",     gen::Pad, join({osc(0,1,40,0), flt(100,30,0,64,20), echo, {{pModType,2},{pModDest,0},{pModDepth,14},{pModSpeed,2},{pModSync,1},{pGlide,20}}})},
    {"INIT",               gen::Lead, {}},
  };
  return bank;
}
}
