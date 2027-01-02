// 16 bars at 145 BPM, F# phrygian. The kick is a plain synthetic one, for context only.
#include "../Source/dsp/Engine.h"
#include "../Source/dsp/Presets.h"
#include <cstdio>
#include <memory>
#include <string>
using namespace emx;
int main() {
  const int sr = 44100; const double bpm = 145, bar = 240.0 / bpm; const int N = (int)(sr * bar * 16.5), block = 64;
  std::vector<float> L((size_t)N), R((size_t)N), l(block), r(block);
  struct Part { const char* preset; int from, to; float level; uint32_t seed; };   // level = target RMS while playing
  const Part parts[] = {{"DK Black Drone",0,4,0.07f,2},{"DK Iron Rolling Bass",2,16,0.17f,5},{"DK Metal Lead",4,12,0.11f,3},
                        {"DK Anvil Stab",8,16,0.08f,4},{"DK Squelch Acid",12,16,0.11f,6},{"DK Black Drone",12,16,0.04f,2}};
  for (auto& part : parts) {
    const Preset* pr = nullptr; for (auto& x : factoryPresets()) if (std::string(x.name) == part.preset) pr = &x;
    auto e = std::make_unique<Engine>(); e->patch = presetPatch(*pr); e->patch[pSeqOn] = 1; e->patch[pSeqMode] = 1; e->prepare(sr);
    e->pattern = gen::generate(pr->role, 6, 2, 4, part.seed);
    std::vector<float> tl((size_t)N), tr((size_t)N); double sum = 0; long count = 0;
    for (int i = 0; i < N; i += block) { const int n = std::min(block, N - i); const double beat = i / (double)sr * bpm / 60.0;
      const bool on = beat >= part.from * 4 && beat < part.to * 4;
      e->setTransport(on, beat); e->process(nullptr, nullptr, l.data(), r.data(), n, bpm);
      for (int k = 0; k < n; ++k) { tl[(size_t)(i+k)] = l[(size_t)k]; tr[(size_t)(i+k)] = r[(size_t)k]; if (on) { sum += l[(size_t)k]*l[(size_t)k]; ++count; } } }
    const float g = part.level / (float)std::sqrt(sum / count + 1e-12);
    for (int i = 0; i < N; ++i) { L[(size_t)i] += g * tl[(size_t)i]; R[(size_t)i] += g * tr[(size_t)i]; }
  }
  const double beatLen = 60.0 / bpm;
  for (int i = (int)(sr * bar * 2); i < (int)(sr * bar * 16); ++i) { const double t = std::fmod(i / (double)sr, beatLen);
    const float k = (float)(0.55 * std::tanh(2.2 * std::exp(-t * 11) * std::sin(2 * kPi * (46 * t + 3.4 * (1 - std::exp(-t * 38))))));
    L[(size_t)i] += k; R[(size_t)i] += k; }
  float pk = 0; for (int i = 0; i < N; ++i) { L[(size_t)i] = std::tanh(1.2f * L[(size_t)i]); R[(size_t)i] = std::tanh(1.2f * R[(size_t)i]); pk = std::max(pk, std::max(std::abs(L[(size_t)i]), std::abs(R[(size_t)i]))); }
  FILE* f = std::fopen("emx_dark_demo.wav", "wb");
  auto u32 = [&](uint32_t v){ std::fwrite(&v,4,1,f); }; auto u16 = [&](uint16_t v){ std::fwrite(&v,2,1,f); };
  std::fwrite("RIFF",1,4,f); u32(36 + N*4); std::fwrite("WAVEfmt ",1,8,f); u32(16); u16(1); u16(2); u32(sr); u32(sr*4); u16(4); u16(16); std::fwrite("data",1,4,f); u32(N*4);
  for (int i = 0; i < N; ++i) for (float x : {L[(size_t)i], R[(size_t)i]}) u16((uint16_t)(int16_t)std::lround(x / pk * 0.94f * 32767));
  std::fclose(f); std::printf("%.1f s, peak %.2f\n", N / (double)sr, pk);
}
