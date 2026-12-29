#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "../dsp/Engine.h"
#include <atomic>
#include <memory>
using namespace emx;

namespace txt {
const juce::StringArray osc { "01 Wave Form","02 Dual OSC","03 Chord OSC","04 Unison OSC","05 Ring Mod","06 OSC Sync","07 Cross Mod","08 VPM",
  "09 WS","10 Additive","11 Comb","12 Formant","13 Noise","14 PCM+Comb","15 PCM+WS","16 Audio In+Comb" };
const juce::StringArray fx { "Reverb","BPM Sync Delay","Short Delay","Mod Delay","Grain Shifter","Chorus/Flanger","Phaser","Ring Mod",
  "Talking Mod","Pitch Shifter","Compressor","Distortion","Decimator","EQ","LPF","HPF" };
const char* fxEdit[16][2] = {{"Time","Level"},{"Time","Depth"},{"Time","Depth"},{"Time","Depth"},{"Speed","Balance"},{"Speed","Depth"},
  {"Speed","Depth"},{"OSC Freq","Balance"},{"Formant","Offset"},{"Pitch","Balance"},{"Sens","Attack"},{"Gain","Level"},
  {"Freq","Bit"},{"Low Gain","High Gain"},{"Cutoff","Resonance"},{"Cutoff","Resonance"}};
const char* oscEdit[16][2] = {{"Wave Shape","OSC2 Pitch"},{"Balance","OSC2 Pitch"},{"Chord","Voicing"},{"Detune","OSC1 Pitch"},
  {"Mod Depth","Mod Pitch"},{"Wave Shape","Mod Pitch"},{"Mod Depth","Mod Pitch"},{"Mod Depth","Mod Harm"},{"Wave Shape","OSC2 Pitch"},
  {"OSC2 Harm","OSC3 Harm"},{"Feedback","Comb Pitch"},{"Formant Width","Formant Offset"},{"Rate","Color"},{"Feedback","Comb Pitch"},
  {"Wave Shape","Character"},{"Feedback","Comb Pitch"}};
const juce::StringArray chords { "Major","6th","7th","M7","m7(b5)","Minor","m6","m7","mMaj7","dim","dim7","aug","aug7","sus4","sus7" };

// {min, max} of each OSC EDIT knob for a model
static std::pair<int,int> editRange(int t, int which) {
  if (which == 0) return {0,127};
  if (t == 2) return {-3,3};
  if (t == 5 || t == 9 || t == 10 || t == 13 || t == 14 || t == 15) return {0,127};
  return {-63,63};
}
static juce::StringArray waves(int t) {
  const juce::StringArray four {"Saw","Square","Tri","Sine"}, pulse {"Saw","Pulse","Tri","Sine"};
  juce::StringArray a;
  switch (t) {
    case 0: case 5: return pulse;
    case 1: case 4: case 6: for (auto x : four) for (auto y : {"Saw","Square","Tri","Sine","Noise"}) a.add(x + " / " + y); return a;
    case 2: case 7: case 9: return four;
    case 3: for (auto x : {"Saw","Squ","Tri","Sin"}) for (int n = 3; n <= 6; ++n) a.add(juce::String(n) + x); return a;
    case 8: return {"Type 1","Type 2"};
    case 10: a = four; a.add("Noise"); return a;
    case 13: case 14: for (int i = 1; i <= 76; ++i) a.add("PCM " + juce::String(i).paddedLeft('0', 3)); return a;
    default: return {};
  }
}
}

class EmxProcessor : public juce::AudioProcessor {
public:
  juce::AudioProcessorValueTreeState state;
  std::unique_ptr<Engine> engine = std::make_unique<Engine>();
  std::atomic<float>* raw[kNumParams];
  std::atomic<int> learnTarget { -1 };
  std::array<std::atomic<int>, 128> ccMap;
  static constexpr int kScope = 2048;
  std::array<std::atomic<float>, kScope> scope {}; std::atomic<int> scopePos { 0 };
  std::atomic<float> lfoValue { 0 };

  static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (auto& p : kParams) l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{p.id, 1}, p.name, p.lo, p.hi, p.def));
    return l;
  }
  EmxProcessor() : AudioProcessor(BusesProperties().withInput("Audio In", juce::AudioChannelSet::stereo(), true)
                                                   .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
                   state(*this, nullptr, "EMX", layout()) {
    for (int i = 0; i < kNumParams; ++i) raw[i] = state.getRawParameterValue(kParams[i].id);
    for (auto& c : ccMap) c = -1;
  }
  const juce::String getName() const override { return "EMX Recon"; }
  bool isBusesLayoutSupported(const BusesLayout& l) const override {
    auto in = l.getMainInputChannelSet();
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && (in.isDisabled() || in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
  }
  void prepareToPlay(double sr, int) override { engine->prepare(sr); }
  void releaseResources() override {}
  void processBlock(juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi) override {
    juce::ScopedNoDenormals nd;
    for (int i = 0; i < kNumParams; ++i) engine->patch[i] = juce::roundToInt(raw[i]->load());
    double bpm = 120.0;
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto b = pos->getBpm()) bpm = *b;
    const int n = buf.getNumSamples(), ins = getTotalNumInputChannels();
    if (buf.getNumChannels() < 2) return;
    float* L = buf.getWritePointer(0); float* R = buf.getWritePointer(1);
    int done = 0;
    auto renderTo = [&](int end) {
      if (end > done) engine->process(ins > 0 ? L + done : nullptr, ins > 1 ? R + done : (ins > 0 ? L + done : nullptr), L + done, R + done, end - done, bpm);
      done = std::max(done, end); };
    for (const auto meta : midi) {
      renderTo(juce::jlimit(0, n, meta.samplePosition));
      const auto m = meta.getMessage();
      if (m.isNoteOn()) engine->noteOn(m.getNoteNumber(), m.getFloatVelocity());
      else if (m.isNoteOff()) engine->noteOff(m.getNoteNumber());
      else if (m.isAllNotesOff() || m.isAllSoundOff()) engine->allNotesOff();
      else if (m.isController()) {
        const int cc = m.getControllerNumber();
        const int learn = learnTarget.exchange(-1);
        if (learn >= 0) ccMap[(size_t)cc] = learn;
        const int target = ccMap[(size_t)cc].load();
        if (target >= 0) if (auto* p = state.getParameter(kParams[target].id)) p->setValueNotifyingHost(m.getControllerValue() / 127.0f);
      }
    }
    renderTo(n);
    int w = scopePos.load();
    for (int i = 0; i < n; ++i) { scope[(size_t)w] = 0.5f * (L[i] + R[i]); w = (w + 1) % kScope; }
    scopePos = w; lfoValue = (float)engine->lastLfo();
  }
  // Load a WAV over one of the 76 PCM slots. Call from the message thread.
  bool loadPcm(int slot, const juce::File& f) {
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r(fm.createReaderFor(f));
    if (!r || r->lengthInSamples < 2) return false;
    const int len = (int)std::min<juce::int64>(r->lengthInSamples, (juce::int64)(r->sampleRate * 10));
    juce::AudioBuffer<float> b((int)r->numChannels, len); r->read(&b, 0, len, 0, true, true);
    PcmWave w; w.data.assign(b.getReadPointer(0), b.getReadPointer(0) + len); w.rate = r->sampleRate; w.rootHz = 261.6256; // root = C4
    suspendProcessing(true);
    { const juce::ScopedLock sl(getCallbackLock()); std::swap(engine->pcm.w[(size_t)slot], w); }
    suspendProcessing(false);
    state.state.setProperty("pcm" + juce::String(slot), f.getFullPathName(), nullptr);
    return true;
  }
  juce::ValueTree snapshot() {
    auto t = state.copyState(); juce::String cc;
    for (auto& c : ccMap) cc << c.load() << " ";
    t.setProperty("cc", cc, nullptr); return t;
  }
  void restore(const juce::ValueTree& t) {
    if (!t.isValid() || !t.hasType(state.state.getType())) return;
    state.replaceState(t);
    auto cc = juce::StringArray::fromTokens(t.getProperty("cc").toString(), " ", "");
    for (int i = 0; i < 128 && i < cc.size(); ++i) ccMap[(size_t)i] = juce::jlimit(-1, kNumParams - 1, cc[i].getIntValue());
    for (int s = 0; s < 76; ++s) { auto path = t.getProperty("pcm" + juce::String(s)).toString();
      if (path.isNotEmpty() && juce::File(path).existsAsFile()) loadPcm(s, juce::File(path)); }
  }
  void getStateInformation(juce::MemoryBlock& d) override { if (auto x = snapshot().createXml()) copyXmlToBinary(*x, d); }
  void setStateInformation(const void* d, int n) override { if (auto x = getXmlFromBinary(d, n)) restore(juce::ValueTree::fromXml(*x)); }
  juce::AudioProcessorEditor* createEditor() override;
  bool hasEditor() const override { return true; }
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 8.0; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const juce::String getProgramName(int) override { return {}; }
  void changeProgramName(int, const juce::String&) override {}
};

// ---------------------------------------------------------------- editor
namespace ui {
const juce::Colour blueTop {0xff2f5f9e}, blueBot {0xff16315a}, well {0xff0e1826}, silver {0xffd9dee6}, amber {0xffffa53d}, red {0xffff4a3d};
static juce::Font font(float h, bool bold = false) { return juce::Font(juce::FontOptions(h, bold ? juce::Font::bold : juce::Font::plain)); }

struct Look : juce::LookAndFeel_V4 {
  Look() {
    setColour(juce::ComboBox::backgroundColourId, well); setColour(juce::ComboBox::textColourId, amber);
    setColour(juce::ComboBox::outlineColourId, silver.withAlpha(0.35f)); setColour(juce::ComboBox::arrowColourId, silver);
    setColour(juce::PopupMenu::backgroundColourId, well); setColour(juce::PopupMenu::textColourId, silver);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, amber); setColour(juce::PopupMenu::highlightedTextColourId, well);
    setColour(juce::Slider::textBoxTextColourId, juce::Colours::white); setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::TextButton::buttonColourId, well); setColour(juce::TextButton::textColourOffId, silver);
  }
  juce::Font getComboBoxFont(juce::ComboBox&) override { return font(15.0f); }
  juce::Font getPopupMenuFont() override { return font(15.0f); }
  juce::Label* createSliderTextBox(juce::Slider& s) override { auto* l = LookAndFeel_V4::createSliderTextBox(s); l->setFont(font(13.0f)); return l; }
  void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override {
    const float d = (float)std::min(w, h) - 4.0f, r = d * 0.5f, cx = x + w * 0.5f, cy = y + h * 0.5f, a = a0 + pos * (a1 - a0);
    const bool centred = s.getMinimum() < 0 && s.getMaximum() > 0;
    const float from = centred ? a0 + (float)s.valueToProportionOfLength(0.0) * (a1 - a0) : a0;
    juce::Path track, value;
    track.addCentredArc(cx, cy, r, r, 0, a0, a1, true); value.addCentredArc(cx, cy, r, r, 0, std::min(from, a), std::max(from, a), true);
    g.setColour(well); g.strokePath(track, juce::PathStrokeType(3.5f)); g.setColour(amber); g.strokePath(value, juce::PathStrokeType(3.5f));
    const float k = r - 5.0f;
    g.setColour(juce::Colours::black.withAlpha(0.4f)); g.fillEllipse(cx - k, cy - k + 2.5f, k * 2, k * 2);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff2f4f7), cx - k, cy - k, juce::Colour(0xff6d7785), cx + k, cy + k, false));
    g.fillEllipse(cx - k, cy - k, k * 2, k * 2);
    g.setColour(juce::Colour(0xff2a303a)); g.fillEllipse(cx - k * 0.72f, cy - k * 0.72f, k * 1.44f, k * 1.44f);
    juce::Path mark; mark.addRoundedRectangle(-1.6f, -k, 3.2f, k * 0.62f, 1.5f);
    g.setColour(juce::Colours::white); g.fillPath(mark, juce::AffineTransform::rotation(a).translated(cx, cy));
  }
  // lit pad with an LED, used for switches and the model selector
  void drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override {
    auto r = b.getLocalBounds().toFloat().reduced(1.5f); const bool on = b.getToggleState();
    g.setGradientFill(juce::ColourGradient(juce::Colour(over ? 0xff4a5566 : 0xff3a4454), r.getX(), r.getY(), juce::Colour(0xff1b212b), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(on ? red : silver.withAlpha(0.25f)); g.drawRoundedRectangle(r, 5.0f, on ? 2.0f : 1.0f);
    auto led = juce::Rectangle<float>(7, 7).withCentre({ r.getCentreX(), r.getY() + 8.0f });
    if (on) { g.setColour(red.withAlpha(0.35f)); g.fillEllipse(led.expanded(4)); }
    g.setColour(on ? red : juce::Colour(0xff4a1d1d)); g.fillEllipse(led);
    g.setColour(on ? juce::Colours::white : silver); g.setFont(font(12.0f, true));
    g.drawFittedText(b.getButtonText(), r.withTrimmedTop(13).toNearestInt(), juce::Justification::centred, 2, 0.85f);
  }
};
}

struct Control : juce::Component {
  enum Kind { Knob, Menu, Switch };
  EmxProcessor& proc; int id; Kind kind; juce::Label name; juce::Slider slider; juce::ComboBox box; juce::ToggleButton button;
  std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
  std::function<void(const juce::String&, const juce::String&)> onShow;
  Control(EmxProcessor& p, int paramId, Kind k, const juce::String& label, juce::StringArray items = {}) : proc(p), id(paramId), kind(k) {
    name.setText(label, juce::dontSendNotification); name.setJustificationType(juce::Justification::centred);
    name.setFont(ui::font(13.0f, true)); name.setColour(juce::Label::textColourId, ui::silver); name.setMinimumHorizontalScale(0.8f);
    if (kind != Switch) addAndMakeVisible(name);
    if (kind == Menu) { addAndMakeVisible(box); setItems(items);
      box.onChange = [this] { set(box.getSelectedId() - 1 + kParams[id].lo); show(box.getText()); }; }
    if (kind == Switch) { addAndMakeVisible(button); button.setButtonText(label);
      button.onClick = [this] { set(button.getToggleState() ? 1 : 0); show(button.getToggleState() ? "On" : "Off"); }; }
    if (kind == Knob) { slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
      slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 76, 17); addAndMakeVisible(slider);
      att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.state, kParams[id].id, slider);
      slider.onValueChange = [this] { if (slider.isMouseOverOrDragging(true)) show(slider.getTextFromValue(slider.getValue())); }; }
    slider.addMouseListener(this, true); box.addMouseListener(this, true); button.addMouseListener(this, false); name.addMouseListener(this, false);
  }
  void set(int v) { if (auto* p = proc.state.getParameter(kParams[id].id)) p->setValueNotifyingHost(p->convertTo0to1((float)v)); }
  void show(const juce::String& v) { if (onShow) onShow(name.getText(), v); }
  void setItems(const juce::StringArray& items) { box.clear(juce::dontSendNotification); box.addItemList(items, 1); sync(); }
  void sync() {
    const int v = juce::roundToInt(proc.raw[id]->load());
    if (kind == Menu) box.setSelectedId(v - kParams[id].lo + 1, juce::dontSendNotification);
    if (kind == Switch) button.setToggleState(v != 0, juce::dontSendNotification);
  }
  void mouseDown(const juce::MouseEvent& e) override {   // right-click = MIDI learn
    if (!e.mods.isPopupMenu()) return;
    juce::PopupMenu m; m.addItem(1, "MIDI Learn: move a controller"); m.addItem(2, "Clear MIDI mapping");
    m.showMenuAsync({}, [this](int r) { if (r == 1) proc.learnTarget = id;
      if (r == 2) for (auto& c : proc.ccMap) if (c == id) c = -1; });
  }
  void resized() override {
    auto a = getLocalBounds();
    if (kind == Switch) { button.setBounds(a); return; }
    name.setBounds(a.removeFromTop(17));
    if (kind == Menu) box.setBounds(a.withSizeKeepingCentre(a.getWidth(), 28)); else slider.setBounds(a);
  }
};

struct Views : juce::Component {
  EmxProcessor& proc; juce::dsp::FFT fft { 11 };
  Views(EmxProcessor& p) : proc(p) {}
  void paint(juce::Graphics& g) override {
    auto area = getLocalBounds().toFloat();
    const float w = area.getWidth() / 4.0f;
    auto panel = [&](const char* title) { auto r = area.removeFromLeft(w).reduced(4); g.setColour(juce::Colour(0xff0e1826)); g.fillRoundedRectangle(r, 4);
      g.setColour(juce::Colours::grey); g.setFont(ui::font(12.0f, true)); g.drawText(title, r.reduced(4), juce::Justification::topLeft); return r.reduced(4).withTrimmedTop(12); };
    float data[4096] = {}; const int pos = proc.scopePos.load();
    for (int i = 0; i < 2048; ++i) data[i] = proc.scope[(size_t)((pos + i) % 2048)].load();
    auto plot = [&](juce::Rectangle<float> r, int n, auto value) { juce::Path path;
      for (int i = 0; i < n; ++i) { float x = r.getX() + r.getWidth() * i / (n - 1), y = r.getBottom() - r.getHeight() * juce::jlimit(0.0f, 1.0f, (float)value(i));
        if (i == 0) path.startNewSubPath(x, y); else path.lineTo(x, y); }
      g.setColour(juce::Colour(0xffffa53d)); g.strokePath(path, juce::PathStrokeType(1.3f)); };
    auto r1 = panel("Waveform (output)");
    int start = 0; for (int i = 1; i < 1024; ++i) if (data[i-1] < 0 && data[i] >= 0) { start = i; break; }
    plot(r1, 600, [&](int i) { return 0.5f + data[start + i]; });
    auto r2 = panel("Spectrum");
    float f[4096] = {}; for (int i = 0; i < 2048; ++i) f[i] = data[i] * (0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * i / 2047));
    fft.performFrequencyOnlyForwardTransform(f);
    plot(r2, 200, [&](int i) { int bin = (int)std::pow(1023.0, i / 199.0); return (juce::Decibels::gainToDecibels(f[bin] / 512.0f, -90.0f) + 90.0f) / 90.0f; });
    auto r3 = panel("Filter response");
    const double fc = map::cutoffHz(proc.raw[pCutoff]->load()), k = 2.0 * std::pow(1.0 - proc.raw[pReso]->load() / 127.0, 1.5) + 0.015;
    const int type = (int)proc.raw[pFilterType]->load();
    plot(r3, 200, [&](int i) { double x = 20.0 * std::pow(1000.0, i / 199.0) / fc; std::complex<double> s(0, x), den = s*s + k*s + 1.0;
      std::complex<double> h = type == 0 ? 1.0/den : type == 1 ? s*s/den : type == 2 ? s/den : 0.6 * (1.0 + s/den);
      return (juce::Decibels::gainToDecibels(std::abs(h), -48.0) + 48.0) / 84.0; });
    auto r4 = panel("Modulation / FX routing");
    auto top = r4.removeFromTop(r4.getHeight() * 0.5f);
    const int mt = (int)proc.raw[pModType]->load();
    plot(top, 100, [&](int i) { double p = i / 50.0, q = p - std::floor(p); double y = mt == 0 ? 1 - 2*q : mt == 1 ? (q < .5 ? 1 : -1) : mt == 2 ? tri(q)
      : mt == 3 ? std::sin(std::floor(p * 4) * 12.9898) : std::exp(-3 * p); return 0.5 + 0.45 * y; });
    const int chain = (int)proc.raw[pFxChain]->load(), sel = (int)proc.raw[pFxSelect]->load(); const bool send = proc.raw[pFxSend]->load() > 0.5f;
    juce::Rectangle<float> box[3];
    for (int i = 0; i < 3; ++i) { box[i] = { r4.getX() + i * r4.getWidth() / 3 + 6, r4.getCentreY() - 2, r4.getWidth() / 3 - 18, 18 };
      g.setColour(send && i == sel ? juce::Colour(0xffffa53d) : juce::Colours::grey); g.drawRect(box[i]); g.drawText("FX" + juce::String(i+1), box[i], juce::Justification::centred); }
    g.setColour(juce::Colours::white);
    for (int a = 0; a < 3; ++a) for (int b = a + 1; b < 3; ++b) if (FxRack::linked(chain, a, b)) {
      float y = b - a == 1 ? box[a].getCentreY() : box[a].getBottom() + 8;
      if (b - a == 1) g.drawArrow({ box[a].getRight(), y, box[b].getX(), y }, 1.5f, 6, 5);
      else { g.drawLine(box[a].getCentreX(), box[a].getBottom(), box[a].getCentreX(), y); g.drawLine(box[a].getCentreX(), y, box[b].getCentreX(), y);
             g.drawArrow({ box[b].getCentreX(), y, box[b].getCentreX(), box[b].getBottom() }, 1.0f, 5, 4); } }
  }
};

// Fixed 1100x770 layout; the editor scales it to any window size.
struct Panel : juce::Component {
  EmxProcessor& proc; Views views; std::vector<std::unique_ptr<Control>> c;
  juce::ToggleButton models[16]; juce::TextButton save { "SAVE" }, load { "LOAD" }, pcm { "LOAD PCM WAV" };
  std::unique_ptr<juce::FileChooser> chooser; int lastType = -1, lastFx[3] = {-1,-1,-1};
  juce::String lcdName, lcdValue; int lcdTicks = 0;
  struct Section { const char* title; juce::Rectangle<int> r; };
  const Section sections[10] {
    {"OSCILLATOR", {12,152,360,150}}, {"FILTER", {380,152,450,150}}, {"EG / AMP", {838,152,250,150}},
    {"MODULATION", {12,310,540,140}}, {"TUBE OUTPUT", {560,310,528,140}},
    {"FX 1", {12,458,306,164}}, {"FX 2", {324,458,306,164}}, {"FX 3", {636,458,306,164}}, {"ROUTING", {948,458,140,164}}, {"", {12,630,1076,132}} };

  Control& add(int id, Control::Kind k, const char* label, juce::Rectangle<int> r, juce::StringArray items = {}) {
    c.push_back(std::make_unique<Control>(proc, id, k, label, items)); auto& x = *c.back(); x.setBounds(r); addAndMakeVisible(x);
    x.onShow = [this](const juce::String& n, const juce::String& v) { lcdName = n; lcdValue = v; lcdTicks = 50; repaint(0, 0, getWidth(), 80); };
    return x;
  }
  Control& ctl(int id) { for (auto& x : c) if (x->id == id) return *x; jassertfalse; return *c[0]; }

  Panel(EmxProcessor& p) : proc(p), views(p) {
    using C = Control;
    static const char* shortNames[16] = {"WAVE","DUAL","CHORD","UNISON","RING","SYNC","XMOD","VPM","WSHAPE","ADDIT","COMB","FORMNT","NOISE","PCM+CB","PCM+WS","AUDIO"};
    for (int i = 0; i < 16; ++i) { auto& b = models[i]; b.setButtonText(juce::String(i + 1) + " " + shortNames[i]); b.setTooltip(txt::osc[i]);
      b.setBounds(12 + i * 1076 / 16, 92, 1076 / 16, 50); addAndMakeVisible(b);
      b.onClick = [this, i] { auto* q = proc.state.getParameter(kParams[pOscType].id); q->setValueNotifyingHost(q->convertTo0to1((float)i)); refresh(); }; }
    add(pWave, C::Menu, "WAVE", {22,190,132,50}, {"-"});
    add(pEdit1, C::Knob, "EDIT 1", {158,176,104,118}); add(pEdit2, C::Knob, "EDIT 2", {262,176,104,118});
    add(pVoices, C::Menu, "VOICES", {52,244,72,48}, {"1","2","3","4","5","6","7","8"});
    add(pFilterType, C::Menu, "TYPE", {390,200,86,50}, {"LPF","HPF","BPF","BPF+"});
    add(pCutoff, C::Knob, "CUTOFF", {480,172,106,124}); add(pReso, C::Knob, "RESONANCE", {588,184,80,106});
    add(pEgInt, C::Knob, "EG INT", {668,184,80,106}); add(pDrive, C::Knob, "DRIVE", {746,184,80,106});
    add(pEgTime, C::Knob, "EG TIME", {846,174,78,94}); add(pLevel, C::Knob, "LEVEL", {924,174,78,94}); add(pPan, C::Knob, "PAN", {1002,174,78,94});
    add(pAmpEg, C::Switch, "AMP DECAY", {850,268,226,30});
    add(pModType, C::Menu, "TYPE", {24,358,110,50}, {"Saw","Square","Triangle","S&H","EG"});
    add(pModDest, C::Menu, "DESTINATION", {142,358,140,50}, {"Pitch","Amp","Pan","OSC Edit 1","OSC Edit 2","Cutoff"});
    add(pModSpeed, C::Knob, "SPEED", {290,336,90,108}); add(pModDepth, C::Knob, "DEPTH", {380,336,90,108});
    add(pModSync, C::Switch, "BPM SYNC", {472,358,70,54});
    add(pValveOn, C::Switch, "TUBES", {790,354,70,60});
    add(pTubeGain, C::Knob, "TUBE GAIN", {870,332,104,114}); add(pOutLevel, C::Knob, "OUTPUT", {976,332,104,114});
    const int type[3] = {pFx1Type, pFx2Type, pFx3Type};
    for (int n = 0; n < 3; ++n) { const int x = 12 + n * 312, base = type[n] - 1;
      add(base, C::Switch, "ON", {x + 244, 462, 54, 40});
      add(type[n], C::Menu, "EFFECT", {x + 10, 484, 226, 46}, txt::fx);
      add(type[n] + 1, C::Knob, "EDIT 1", {x + 28, 534, 110, 86}); add(type[n] + 2, C::Knob, "EDIT 2", {x + 168, 534, 110, 86}); }
    add(pFxSend, C::Switch, "FX SEND", {958,484,120,36});
    add(pFxSelect, C::Menu, "SEND TO", {958,522,120,46}, {"FX 1","FX 2","FX 3"});
    add(pFxChain, C::Menu, "CHAIN", {958,570,120,46}, {"Parallel","1 > 2","2 > 3","1 > 2 > 3","1 > 3"});
    views.setBounds(16, 632, 1068, 128); addAndMakeVisible(views);
    save.setBounds(880, 24, 100, 34); load.setBounds(988, 24, 100, 34); pcm.setBounds(748, 24, 124, 34);
    addAndMakeVisible(save); addAndMakeVisible(load); addChildComponent(pcm);
    save.onClick = [this] { chooser = std::make_unique<juce::FileChooser>("Save preset", juce::File(), "*.emxpreset");
      chooser->launchAsync(juce::FileBrowserComponent::saveMode, [this](const juce::FileChooser& fc) {
        auto f = fc.getResult(); if (f != juce::File()) if (auto x = proc.snapshot().createXml()) x->writeTo(f.withFileExtension("emxpreset")); }); };
    load.onClick = [this] { chooser = std::make_unique<juce::FileChooser>("Load preset", juce::File(), "*.emxpreset");
      chooser->launchAsync(juce::FileBrowserComponent::openMode, [this](const juce::FileChooser& fc) {
        if (auto x = juce::XmlDocument::parse(fc.getResult())) { proc.restore(juce::ValueTree::fromXml(*x)); lastType = -1; } }); };
    pcm.onClick = [this] { chooser = std::make_unique<juce::FileChooser>("Load WAV into the selected PCM slot", juce::File(), "*.wav;*.aif;*.aiff");
      chooser->launchAsync(juce::FileBrowserComponent::openMode, [this](const juce::FileChooser& fc) {
        if (fc.getResult().existsAsFile()) proc.loadPcm((int)proc.raw[pWave]->load(), fc.getResult()); }); };
    setSize(1100, 770); refresh();
  }
  void refresh() {
    const int t = (int)proc.raw[pOscType]->load();
    if (t != lastType) {
      lastType = t;
      auto w = txt::waves(t); ctl(pWave).setVisible(!w.isEmpty()); if (!w.isEmpty()) ctl(pWave).setItems(w);
      for (int k = 0; k < 2; ++k) {
        auto& s = ctl(k ? pEdit2 : pEdit1); s.name.setText(juce::String(txt::oscEdit[t][k]).toUpperCase(), juce::dontSendNotification);
        const auto range = txt::editRange(t, k);
        s.slider.textFromValueFunction = [t, k, range](double v) -> juce::String {
          int i = juce::jlimit(range.first, range.second, (int)v);
          if (t == 2 && k == 0) return txt::chords[i * 15 / 128];
          if ((t == 7 && k == 1) || t == 9) return juce::String(map::harmonic(i), 2);
          return juce::String(i); };
        // the host parameter is shared by all models, so restrict what the knob can reach
        s.slider.setRange(range.first, range.second, 1);
        s.slider.setValue(proc.raw[k ? pEdit2 : pEdit1]->load(), juce::dontSendNotification); s.slider.updateText();
      }
      pcm.setVisible(t == 13 || t == 14);
      for (int i = 0; i < 16; ++i) models[i].setToggleState(i == t, juce::dontSendNotification);
      repaint(0, 0, getWidth(), 80);
    }
    const int ids[3] = {pFx1Type, pFx2Type, pFx3Type};
    for (int n = 0; n < 3; ++n) {
      const int f = (int)proc.raw[ids[n]]->load(); if (f == lastFx[n]) continue; lastFx[n] = f;
      for (int k = 0; k < 2; ++k) {
        auto& s = ctl(ids[n] + 1 + k); s.name.setText(juce::String(txt::fxEdit[f][k]).toUpperCase(), juce::dontSendNotification);
        s.slider.textFromValueFunction = [f, k](double v) -> juce::String {
          const int i = (int)v;
          if (k == 0 && (f == BpmDelay || f == ModDelay)) return juce::String(map::delayBeats(i) / 4.0, 4) + " bar";
          if (k == 0 && f == PitchShift) return juce::String((int)map::shiftCents(i)) + " cent";
          if ((k == 1 && f == TalkingMod) || f == Eq) return juce::String(map::signed63(i));
          if (k == 0 && f == Grain) return juce::String(std::max(1, i));
          return juce::String(i); };
        s.slider.updateText();
      }
    }
    for (auto& x : c) if (x->kind != Control::Knob && !x->box.isPopupActive()) x->sync();
  }
  void tick() {
    refresh(); views.repaint(); repaint(560, 310, 220, 140);
    if (lcdTicks > 0 && --lcdTicks == 0) repaint(0, 0, getWidth(), 80);
  }
  void paint(juce::Graphics& g) override {
    g.setGradientFill(juce::ColourGradient(ui::blueTop, 0, 0, ui::blueBot, 0, (float)getHeight(), false)); g.fillAll();
    for (int y = 0; y < getHeight(); y += 3) { g.setColour(juce::Colours::white.withAlpha(y % 9 == 0 ? 0.035f : 0.015f)); g.drawHorizontalLine(y, 0.0f, (float)getWidth()); }
    g.setColour(ui::silver); g.setFont(juce::Font(juce::FontOptions(34.0f, juce::Font::bold | juce::Font::italic))); g.drawText("EMX RECON", 18, 14, 260, 38, juce::Justification::left);
    g.setFont(ui::font(12.0f, true)); g.drawText("16 MODEL SYNTHESIZER", 20, 54, 260, 16, juce::Justification::left);
    juce::Rectangle<float> lcd(300, 12, 424, 64);
    g.setColour(juce::Colours::black); g.fillRoundedRectangle(lcd, 7); g.setColour(ui::silver.withAlpha(0.5f)); g.drawRoundedRectangle(lcd, 7, 1.5f);
    g.setColour(ui::amber); g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 22.0f, juce::Font::bold)));
    const int t = (int)proc.raw[pOscType]->load();
    g.drawText(lcdTicks > 0 ? lcdName.toUpperCase() : "MODEL", lcd.reduced(14, 6).removeFromTop(24), juce::Justification::left);
    g.drawText(lcdTicks > 0 ? lcdValue : txt::osc[t], lcd.reduced(14, 6).removeFromBottom(26), juce::Justification::right);
    for (auto& s : sections) { auto r = s.r.toFloat();
      g.setColour(juce::Colours::black.withAlpha(0.22f)); g.fillRoundedRectangle(r, 8);
      g.setColour(ui::silver.withAlpha(0.3f)); g.drawRoundedRectangle(r, 8, 1.0f);
      g.setColour(ui::amber); g.setFont(ui::font(14.0f, true)); g.drawText(s.title, s.r.reduced(10, 4).removeFromTop(18), juce::Justification::left); }
    // two tubes; the glow follows Tube Gain
    const bool on = proc.raw[pValveOn]->load() > 0.5f; const float glow = on ? 0.3f + 0.7f * proc.raw[pTubeGain]->load() / 127.0f : 0.0f;
    g.setColour(juce::Colour(0xff05070b)); g.fillRoundedRectangle(575, 334, 200, 104, 8);
    for (float x : {625.0f, 725.0f}) {
      if (on) { g.setGradientFill(juce::ColourGradient(juce::Colour(0xffff8a20).withAlpha(glow), x, 392, juce::Colours::transparentBlack, x + 48, 392, true)); g.fillEllipse(x - 48, 344, 96, 96); }
      juce::Path tube; tube.addRoundedRectangle(x - 19, 344, 38, 76, 19, 26, true, true, false, false);
      g.setColour(juce::Colours::white.withAlpha(0.08f)); g.fillPath(tube); g.setColour(ui::silver.withAlpha(0.6f)); g.strokePath(tube, juce::PathStrokeType(1.2f));
      g.setColour(juce::Colour(0xff555d68)); g.fillRoundedRectangle(x - 13, 366, 26, 40, 3);
      g.setColour(on ? juce::Colour(0xffffc060) : juce::Colour(0xff39251a)); g.fillRoundedRectangle(x - 3, 372, 6, 30, 3);
      g.setColour(ui::silver); g.fillRect(x - 22, 420.0f, 44.0f, 10.0f); }
  }
};

class EmxEditor : public juce::AudioProcessorEditor, juce::Timer {
  ui::Look look; Panel panel; juce::TooltipWindow tips { this, 400 };
  void timerCallback() override { panel.tick(); }
public:
  EmxEditor(EmxProcessor& p) : AudioProcessorEditor(p), panel(p) {
    setLookAndFeel(&look); addAndMakeVisible(panel);
    setResizable(true, true); setResizeLimits(825, 578, 1650, 1155); getConstrainer()->setFixedAspectRatio(1100.0 / 770.0);
    setSize(1100, 770); startTimerHz(25);
  }
  ~EmxEditor() override { setLookAndFeel(nullptr); }
  void resized() override { panel.setTransform(juce::AffineTransform::scale(getWidth() / 1100.0f)); }
};
juce::AudioProcessorEditor* EmxProcessor::createEditor() { return new EmxEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EmxProcessor(); }
