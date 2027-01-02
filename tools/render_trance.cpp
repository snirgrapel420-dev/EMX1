// 16 bars at 138 BPM: four engines playing generated parts, plus a plain synthetic kick for context.
#include "../Source/dsp/Engine.h"
#include "../Source/dsp/Presets.h"
#include <cstdio>
#include <memory>
#include <string>
using namespace emx;
int main() {
  const int sr = 44100; const double bpm = 138, bar = 240.0 / bpm; const int N = (int)(sr * bar * 16.5), block = 64;
  std::vector<float> L((size_t)N), R((size_t)N), l(block), r(block);
  struct Part { const char* preset; int from, to; float gain; uint32_t seed; };
  const Part parts[] = {{"PD Warm Saw",0,16,0.45f,2},{"BS Rolling Classic",4,16,0.8f,2},{"PL Trance Pluck",2,10,0.8f,4},{"LD Anthem Supersaw",8,16,0.6f,2}};
  for (auto& part : parts) {
    const Preset* pr = nullptr; for (auto& x : factoryPresets()) if (std::string(x.name) == part.preset) pr = &x;
    auto e = std::make_unique<Engine>(); e->patch = presetPatch(*pr); e->patch[pSeqOn] = 1; e->patch[pSeqMode] = 1; e->prepare(sr);
    e->pattern = gen::generate(pr->role, 9, 0, 4, part.seed);
    for (int i = 0; i < N; i += block) { const int n = std::min(block, N - i); const double beat = i / (double)sr * bpm / 60.0;
      e->setTransport(beat >= part.from * 4 && beat < part.to * 4, beat); e->process(nullptr, nullptr, l.data(), r.data(), n, bpm);
      for (int k = 0; k < n; ++k) { L[(size_t)(i+k)] += part.gain * l[(size_t)k]; R[(size_t)(i+k)] += part.gain * r[(size_t)k]; } }
  }
  const double beatLen = 60.0 / bpm;
  for (int i = (int)(sr * bar * 4); i < (int)(sr * bar * 16); ++i) { const double t = std::fmod(i / (double)sr, beatLen);
    const float k = (float)(0.5 * std::exp(-t * 14) * std::sin(2 * kPi * (48 * t + 3.2 * (1 - std::exp(-t * 35))))); L[(size_t)i] += k; R[(size_t)i] += k; }
  float pk = 0; for (int i = 0; i < N; ++i) pk = std::max(pk, std::max(std::abs(L[(size_t)i]), std::abs(R[(size_t)i])));
  FILE* f = std::fopen("emx_trance_demo.wav", "wb");
  auto u32 = [&](uint32_t v){ std::fwrite(&v,4,1,f); }; auto u16 = [&](uint16_t v){ std::fwrite(&v,2,1,f); };
  std::fwrite("RIFF",1,4,f); u32(36 + N*4); std::fwrite("WAVEfmt ",1,8,f); u32(16); u16(1); u16(2); u32(sr); u32(sr*4); u16(4); u16(16); std::fwrite("data",1,4,f); u32(N*4);
  for (int i = 0; i < N; ++i) for (float x : {L[(size_t)i], R[(size_t)i]}) u16((uint16_t)(int16_t)std::lround(x / pk * 0.89f * 32767));
  std::fclose(f); std::printf("%.1f s, raw peak %.2f\n", N / (double)sr, pk);
}
