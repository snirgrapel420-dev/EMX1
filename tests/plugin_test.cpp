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
  ed.reset();
  // sequencer through the real processor, presets and pattern persistence
  a.applyPreset(0); set(a, pSeqOn, 1); set(a, pSeqMode, 2); m.addEvent(juce::MidiMessage::allNotesOff(1), 0);
  float pk = 0; for (int i = 0; i < 4; ++i) pk = std::max(pk, block(a, m)); CHECK(pk > 0.05f, "free-run sequencer sounds");
  set(a, pSeqOn, 0); m.addEvent(juce::MidiMessage::allNotesOff(1), 0); for (int i = 0; i < 40; ++i) block(a, m);
  a.setPattern(gen::generate(gen::Acid, 4, 2, 2, 99)); juce::MemoryBlock st; a.getStateInformation(st);
  EmxProcessor c2; c2.setStateInformation(st.getData(), (int)st.getSize());
  CHECK(c2.patternText() == a.patternText() && c2.preset == 0, "pattern and preset persist");
  auto mid = juce::File::createTempFile("mid"); CHECK(a.exportMidi(mid), "MIDI export writes");
  { juce::FileInputStream in(mid); juce::MidiFile f; CHECK(f.readFrom(in) && f.getNumTracks() == 1 && f.getTrack(0)->getNumEvents() > 8, "MIDI file has notes"); }
  if (argc > 2) { a.applyPreset(0); a.setPattern(gen::generate(gen::Lead, 9, 0, 4, 5));
    std::unique_ptr<juce::AudioProcessorEditor> e2(a.createEditor()); auto shot = [&](const char* path) { auto img = e2->createComponentSnapshot(e2->getLocalBounds());
      juce::File f(path); f.deleteFile(); juce::FileOutputStream os(f); juce::PNGImageFormat().writeImageToStream(img, os); };
    shot(argv[1]); static_cast<EmxEditor*>(e2.get())->showSequencer(); shot(argv[2]); }
  return fails ? 1 : 0;
}
