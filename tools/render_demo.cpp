// Renders one short phrase per oscillator model, then an FX example.
#include "../Source/dsp/Engine.h"
#include <cstdio>
#include <memory>
#include <chrono>
using namespace emx;
int main() {
  const int sr = 48000; std::vector<float> out;
  auto e = std::make_unique<Engine>(); e->prepare(sr);
  auto play = [&](int note, double on, double off) {
    std::vector<float> l((size_t)(sr * (on + off))), r(l.size()); int a = (int)(sr * on);
    e->noteOn(note, 1.f); e->process(nullptr, nullptr, l.data(), r.data(), a, 125);
    e->noteOff(note);     e->process(nullptr, nullptr, l.data() + a, r.data() + a, (int)l.size() - a, 125);
    for (size_t i = 0; i < l.size(); ++i) { out.push_back(l[i]); out.push_back(r[i]); } };
  auto t0 = std::chrono::steady_clock::now();
  //                 type wave e1  e2
  const int d[15][4] = {{0,0,70,3},{1,1,64,47},{2,0,40,1},{3,3,35,0},{4,3,110,19},{5,0,30,45},{6,15,60,7},{7,3,70,20},
                        {8,0,90,8},{9,3,28,60},{10,0,115,31},{11,0,50,0},{12,0,10,-20},{13,5,100,31},{14,9,80,30}};
  for (auto& x : d) {
    Patch p; p[pOscType]=x[0]; p[pWave]=x[1]; p[pEdit1]=x[2]; p[pEdit2]=x[3]; p[pCutoff]=95; p[pReso]=50;
    p[pEgInt]=25; p[pEgTime]=60; p[pModDest]=3; p[pModDepth]=15; p[pModSpeed]=45; e->patch = p;
    for (int n : {45, 45, 57, 48}) play(n, 0.22, 0.02);
    play(52, 0.6, 0.35);
  }
  Patch p; p[pOscType]=3; p[pWave]=12; p[pEdit1]=30; p[pCutoff]=70; p[pReso]=90; p[pEgInt]=45; p[pDrive]=60; p[pEgTime]=55;
  p[pFxSend]=1; p[pFxChain]=3; p[pFx1Type]=ChoFlg; p[pFx1A]=30; p[pFx1B]=60; p[pFx2Type]=BpmDelay; p[pFx2A]=72; p[pFx2B]=70;
  p[pFx3Type]=Reverb; p[pFx3A]=60; p[pFx3B]=50; p[pValveOn]=1; p[pTubeGain]=50; e->patch = p;
  for (int n : {33,33,45,36,33,40,43,45}) play(n, 0.18, 0.06);
  play(33, 0.5, 2.5);
  double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  float pk = 0; for (float x : out) pk = std::max(pk, std::abs(x));
  FILE* f = std::fopen("emx_demo.wav", "wb");
  auto u32 = [&](uint32_t v){ std::fwrite(&v,4,1,f); }; auto u16 = [&](uint16_t v){ std::fwrite(&v,2,1,f); };
  uint32_t bytes = (uint32_t)out.size() * 2;
  std::fwrite("RIFF",1,4,f); u32(36 + bytes); std::fwrite("WAVEfmt ",1,8,f); u32(16); u16(1); u16(2); u32(sr); u32(sr*4); u16(4); u16(16);
  std::fwrite("data",1,4,f); u32(bytes);
  for (float x : out) u16((uint16_t)(int16_t)std::lround(x / pk * 0.89f * 32767));
  std::fclose(f);
  std::printf("%.1f s audio, rendered in %.1f s, raw peak %.2f\n", out.size() / 2.0 / sr, secs, pk);
}
