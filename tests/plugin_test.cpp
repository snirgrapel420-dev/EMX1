// Drives the real AudioProcessor: MIDI, host automation, state round trip, external input, editor.
#include "../Source/plugin/Plugin.cpp"
#include <cstdio>
static int fails = 0;
#define CHECK(c, m) do { bool ok = (c); std::printf("%s %s\n", ok ? "ok  " : "FAIL", m); if (!ok) ++fails; } while (0)
static float block(EmxProcessor& p, juce::MidiBuffer& midi, float input = 0.0f) {
  juce::AudioBuffer<float> b(2, 512); float pk = 0; juce::Random rnd(1);
  for (int k = 0; k < 8; ++k) {
    for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample(c, i, input * (rnd.nextFloat() - 0.5f));
    p.processBlock(b, midi); midi.clear(); pk = std::max(pk, b.getMagnitude(0, 512)); }
  return pk;
}
static void set(EmxProcessor& p, int id, int v) { auto* x = p.state.getParameter(kParams[id].id); x->setValueNotifyingHost(x->convertTo0to1((float)v)); }
int main(int argc, char** argv) {
  juce::ScopedJuceInitialiser_GUI init;
  EmxProcessor a; a.setRateAndBufferSizeDetails(48000, 512); a.prepareToPlay(48000, 512);
  juce::MidiBuffer m;
  CHECK(block(a, m) < 1e-6f, "silent without a note");
  m.addEvent(juce::MidiMessage::noteOn(1, 57, 0.9f), 100); CHECK(block(a, m) > 0.05f, "MIDI note sounds");
  m.addEvent(juce::MidiMessage::noteOff(1, 57), 0); block(a, m); CHECK(block(a, m) < 1e-3f, "note off releases");
  set(a, pOscType, 15); m.addEvent(juce::MidiMessage::noteOn(1, 48, 0.9f), 0); CHECK(block(a, m, 0.8f) > 0.02f, "external audio input");
  a.learnTarget = pCutoff; m.addEvent(juce::MidiMessage::controllerEvent(1, 74, 64), 0); block(a, m);
  CHECK(std::abs(a.raw[pCutoff]->load() - 64.0f) <= 1.0f, "MIDI learn");
  set(a, pOscType, 2); set(a, pEdit2, -2); set(a, pFx2Type, 9);
  juce::MemoryBlock mb; a.getStateInformation(mb);
  EmxProcessor b; b.setStateInformation(mb.getData(), (int)mb.getSize());
  bool same = true; for (int i = 0; i < kNumParams; ++i) same = same && a.raw[i]->load() == b.raw[i]->load();
  CHECK(same, "state round trip"); CHECK(b.ccMap[74] == pCutoff, "CC map persists");
  set(a, pOscType, 3); set(a, pWave, 14); set(a, pEdit1, 40); set(a, pEdit2, 0); set(a, pCutoff, 75); set(a, pReso, 70);
  set(a, pFxSend, 1); set(a, pFxChain, 3); set(a, pModDepth, 20);
  m.addEvent(juce::MidiMessage::noteOn(1, 45, 0.9f), 0); block(a, m);
  std::unique_ptr<juce::AudioProcessorEditor> ed(a.createEditor());
  if (argc > 1) { auto img = ed->createComponentSnapshot(ed->getLocalBounds()); juce::File f(argv[1]); f.deleteFile();
    juce::FileOutputStream os(f); juce::PNGImageFormat().writeImageToStream(img, os); }
  CHECK(a.raw[pEdit2]->load() == 0.0f, "editor does not overwrite parameters");
  return fails ? 1 : 0;
}
