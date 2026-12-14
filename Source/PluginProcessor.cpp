#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace {
struct CoreFns { void (*init)(int); void (*setPoly)(int); void (*ev)(int, int, int); int (*patch)(const uint8_t*, int); void (*render)(int32_t*, uint32_t); };
#define P5_ENTRY(k) { p5s##k##_init, p5s##k##_set_poly, p5s##k##_ev, p5s##k##_patch, p5s##k##_render },
const CoreFns kCores[16] = { P5_SLOT_LIST(P5_ENTRY) };
std::atomic<uint32_t> usedSlots{ 0 };
int acquireSlot() {
    for (int k = 0; k < 16; ++k) { uint32_t m = usedSlots.load(); while (!(m & (1u << k))) if (usedSlots.compare_exchange_weak(m, m | (1u << k))) return k; }
    return -1;
}
}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout P5Processor::makeLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout L; const auto init = p5::initPatch();
    for (auto& d : p5::defs()) {
        ParameterID pid{ d.id, 1 }; const int def = init.raw[(size_t) d.idx];
        if (d.kind == p5::kBool) L.add(std::make_unique<AudioParameterBool>(pid, d.id, def != 0));
        else if (d.kind == p5::kChoice) L.add(std::make_unique<AudioParameterChoice>(pid, d.id, p5::choicesFor(d.id), def));
        else L.add(std::make_unique<AudioParameterInt>(pid, d.id, 0, d.max, std::min(def, d.max)));
    }
    L.add(std::make_unique<AudioParameterFloat>(ParameterID{ "MASTER", 1 }, "MASTER", NormalisableRange<float>(0.f, 1.f), 0.8f));
    L.add(std::make_unique<AudioParameterBool>(ParameterID{ "POLY8", 1 }, "8 VOICES", false));
    return L;
}

P5Processor::P5Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "STATE", makeLayout()) {
    for (auto& d : p5::defs()) prm[(size_t) d.idx] = apvts.getRawParameterValue(d.id);
    master = apvts.getRawParameterValue("MASTER"); poly8 = apvts.getRawParameterValue("POLY8");
    slot = acquireSlot();
    if (slot >= 0) kCores[slot].init(0);
    inQ.reserve(16384);
}
P5Processor::~P5Processor() { if (slot >= 0) usedSlots.fetch_and(~(1u << slot)); }

void P5Processor::prepareToPlay(double sr, int) { hostSR = sr; interp.reset(); inQ.clear(); chunkPos = 128; }

// ---- 音色の受け渡し
void P5Processor::setParamsFrom(const p5::Patch& p) {
    for (auto& d : p5::defs()) {
        int v = std::min<int>(p.raw[(size_t) d.idx], d.max);
        if (auto* par = apvts.getParameter(d.id)) par->setValueNotifyingHost(par->convertTo0to1((float) v));
    }
}
p5::Patch P5Processor::buildRaw() {                  // fullRaw に、いまのつまみの値を重ねた物
    p5::Patch p; { juce::SpinLock::ScopedLockType l(lock); p = fullRaw; }
    for (auto& d : p5::defs()) {
        int v = juce::roundToInt(prm[(size_t) d.idx]->load()), orig = p.raw[(size_t) d.idx];
        if (std::min(orig, d.max) != v) p.raw[(size_t) d.idx] = (uint8_t) v;     // 元の値が範囲外でも、つまみに触れていなければそのまま残す
    }
    return p;
}
p5::Patch P5Processor::currentPatch() { return buildRaw(); }
void P5Processor::applyPatch(const p5::Patch& p) {
    setParamsFrom(p);                                // 先につまみ → あとから音色の合図（音の側で食い違いが出ないように）
    { juce::SpinLock::ScopedLockType l(lock); fullRaw = p; fullRaw.command = 2; nameCopy = p.name(); }
    pending = true;
    if (onPatchChanged) onPatchChanged();
}
int P5Processor::loadSyx(const juce::File& f) {
    juce::MemoryBlock mb; if (!f.loadFileAsData(mb)) return 0;
    auto ps = p5::parse((const uint8_t*) mb.getData(), mb.getSize());
    if (ps.empty()) return 0;
    bank = std::move(ps); bankIndex = 0; return (int) bank.size();
}

// ---- 音を作る
void P5Processor::pullChunk() {
    kCores[slot].render(chunk32, 128);
    for (int i = 0; i < 128; ++i) chunk[i] = (float) chunk32[2 * i] * (1.0f / 32768.0f);
    chunkPos = 0;
}
void P5Processor::generate(float* out, int n) {
    if (std::abs(hostSR - 44100.0) < 0.5) {          // エンジンは44.1kHz。同じ周波数ならそのまま
        for (int i = 0; i < n; ++i) { if (chunkPos >= 128) pullChunk(); out[i] = chunk[chunkPos++]; }
        return;
    }
    const double ratio = 44100.0 / hostSR; const int need = (int) std::ceil(n * ratio) + 8;
    while ((int) inQ.size() < need) { pullChunk(); inQ.insert(inQ.end(), chunk, chunk + 128); }
    const int used = interp.process(ratio, inQ.data(), out, n, (int) inQ.size(), 0);
    inQ.erase(inQ.begin(), inQ.begin() + std::min<int>(used, (int) inQ.size()));
}
void P5Processor::processBlock(juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals nd; buf.clear();
    if (slot < 0) return;
    const auto& core = kCores[slot];
    if (pending.load()) {                            // 音色まるごと
        juce::SpinLock::ScopedTryLockType l(lock);
        if (l.isLocked()) {
            p5::Patch p = fullRaw; uint8_t frame[200];
            for (auto& d : p5::defs()) { int v = juce::roundToInt(prm[(size_t) d.idx]->load()); if (std::min<int>(p.raw[(size_t) d.idx], d.max) != v) p.raw[(size_t) d.idx] = (uint8_t) v; }
            core.patch(frame, p5::encodeTo(p, 0, 0, frame));
            for (auto& d : p5::defs()) shadow[(size_t) d.idx] = juce::roundToInt(prm[(size_t) d.idx]->load());
            pending = false;
        }
    }
    const int pv = poly8->load() > 0.5f ? 1 : 0; if (pv != lastPoly) { core.setPoly(pv); lastPoly = pv; }
    for (auto& d : p5::defs()) {                     // つまみが動いたぶんだけ、エンジンに伝える
        int v = juce::roundToInt(prm[(size_t) d.idx]->load());
        if (v != shadow[(size_t) d.idx]) { core.ev(P5EV_EDIT, d.idx, v); shadow[(size_t) d.idx] = v; }
    }
    const float gain = master->load(); const int N = buf.getNumSamples(); float* L = buf.getWritePointer(0); float* R = buf.getWritePointer(1);
    int pos = 0;
    auto run = [&](int to) { if (to > pos) { generate(L + pos, to - pos); pos = to; } };
    for (const auto meta : midi) {
        run(juce::jlimit(0, N, meta.samplePosition));
        const auto m = meta.getMessage();
        if (m.isNoteOn()) core.ev(P5EV_ON, m.getNoteNumber(), juce::jmax(1, juce::roundToInt(m.getFloatVelocity() * 127.f)));
        else if (m.isNoteOff()) core.ev(P5EV_OFF, m.getNoteNumber(), 0);
        else if (m.isController()) core.ev(P5EV_CC, m.getControllerNumber(), m.getControllerValue());
        else if (m.isPitchWheel()) { int v = m.getPitchWheelValue(); core.ev(P5EV_BEND, v & 127, v >> 7); }
        else if (m.isChannelPressure()) core.ev(P5EV_AT, m.getChannelPressureValue(), 0);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) core.ev(P5EV_PANIC, 0, 0);
    }
    run(N);
    for (int i = 0; i < N; ++i) { L[i] *= gain; R[i] = L[i]; }
}

// ---- 保存と復元（DAWのプロジェクトに入る）
void P5Processor::getStateInformation(juce::MemoryBlock& dest) {
    auto st = apvts.copyState(); std::unique_ptr<juce::XmlElement> xml(st.createXml());
    auto p = buildRaw(); xml->setAttribute("raw", juce::Base64::toBase64(p.raw.data(), (size_t) p5::kRaw));
    xml->setAttribute("rawsize", p.size); xml->setAttribute("rawmodel", (int) p.model);
    copyXmlToBinary(*xml, dest);
}
void P5Processor::setStateInformation(const void* data, int size) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, size));
    if (!xml) return;
    p5::Patch p = p5::initPatch();
    if (xml->hasAttribute("raw")) {
        juce::MemoryOutputStream mo; juce::Base64::convertFromBase64(mo, xml->getStringAttribute("raw"));
        if (mo.getDataSize() >= (size_t) p5::kRaw) std::memcpy(p.raw.data(), mo.getData(), (size_t) p5::kRaw);
        p.size = xml->getIntAttribute("rawsize", 133); p.model = (uint8_t) xml->getIntAttribute("rawmodel", 0x32);
    }
    apvts.replaceState(juce::ValueTree::fromXml(*xml));
    { juce::SpinLock::ScopedLockType l(lock); fullRaw = p; fullRaw.command = 2; nameCopy = p.name(); }
    pending = true;
    if (onPatchChanged) onPatchChanged();
}
void P5Processor::setPatchName(const juce::String& n) {
    juce::SpinLock::ScopedLockType l(lock); fullRaw.setName(n.toStdString()); nameCopy = fullRaw.name();
}
juce::AudioProcessorEditor* P5Processor::createEditor() { return new P5Editor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new P5Processor(); }
