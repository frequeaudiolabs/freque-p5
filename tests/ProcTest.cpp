// 画面なしで、プラグイン本体（P5Processor）を動かして確かめる試験。
// 使い方: ProcTest <ref_init.bin: C版が書いた整数出力> [ファクトリー.syx]
#include <fstream>
#include "../Source/PluginProcessor.h"
static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { ++fails; std::printf("  NG: %s\n", msg); } else std::printf("  OK: %s\n", msg); } while (0)

static void setParam(P5Processor& p, const char* id, float real) {
    auto* par = p.apvts.getParameter(id); par->setValueNotifyingHost(par->convertTo0to1(real));
}
// n サンプルを 128 ずつ処理して mono を返す。noteOn/Off は「サンプル位置」で指定
static std::vector<float> run(P5Processor& p, int n, const std::vector<std::pair<int, juce::MidiMessage>>& ev, int block = 128) {
    std::vector<float> out; juce::AudioBuffer<float> b(2, block);
    for (int pos = 0; pos < n; pos += block) {
        juce::MidiBuffer mb;
        for (auto& e : ev) if (e.first >= pos && e.first < pos + block) mb.addEvent(e.second, e.first - pos);
        b.clear(); p.processBlock(b, mb);
        for (int i = 0; i < block; ++i) out.push_back(b.getSample(0, i));
    }
    return out;
}
static float peak(const std::vector<float>& v, size_t a = 0, size_t z = SIZE_MAX) { float m = 0; for (size_t i = a; i < std::min(z, v.size()); ++i) m = std::max(m, std::abs(v[i])); return m; }

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI init;
    std::printf("[1] C版（本物）と1サンプルずつ比べる（44.1kHz）\n");
    {
        P5Processor p; p.setRateAndBufferSizeDetails(44100, 128); p.prepareToPlay(44100, 128); setParam(p, "MASTER", 1.0f);
        auto out = run(p, 44100, { { 0, juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100) }, { 20000, juce::MidiMessage::noteOff(1, 60) } });
        std::ifstream f(argv[1], std::ios::binary); std::vector<int32_t> ref(2 * 44100); f.read((char*) ref.data(), (std::streamsize) ref.size() * 4);
        int diff = 0; int maxd = 0; for (int i = 0; i < 44100; ++i) { int d = std::abs((int) std::lround(out[(size_t) i] * 32768.f) - ref[(size_t) (2 * i)]); if (d) ++diff; maxd = std::max(maxd, d); }
        std::printf("  違うサンプル数=%d 最大の差=%d 最大の音=%.0f\n", diff, maxd, peak(out) * 32768);
        CHECK(diff == 0, "C版と完全に同じ整数の音が出る");
    }
    std::printf("[2] 2つ同時に立ち上げても混ざらない\n");
    {
        P5Processor a, b; for (auto* p : { &a, &b }) { p->setRateAndBufferSizeDetails(44100, 128); p->prepareToPlay(44100, 128); setParam(*p, "MASTER", 1.0f); }
        CHECK(a.slotIndex() != b.slotIndex() && a.slotIndex() >= 0 && b.slotIndex() >= 0, "別々の枠がもらえる");
        auto oa = run(a, 20000, { { 0, juce::MidiMessage::noteOn(1, 64, (juce::uint8) 90) } }); auto ob = run(b, 20000, {});
        CHECK(peak(oa) > 0.05f && peak(ob) == 0.f, "片方だけ鳴らす→もう片方は無音");
        P5Processor c; c.setRateAndBufferSizeDetails(44100, 128); c.prepareToPlay(44100, 128); setParam(c, "MASTER", 1.0f);
        auto oc = run(c, 20000, { { 0, juce::MidiMessage::noteOn(1, 64, (juce::uint8) 90) } });
        CHECK(oa == oc, "同じ演奏なら、何個目でも同じ音");
    }
    std::printf("[3] 48kHz / 96kHz で動く\n");
    for (double sr : { 48000.0, 96000.0 }) {
        P5Processor p; p.setRateAndBufferSizeDetails(sr, 512); p.prepareToPlay(sr, 512); setParam(p, "MASTER", 1.0f);
        auto out = run(p, (int) sr, { { 0, juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100) }, { (int) sr / 2, juce::MidiMessage::noteOff(1, 60) } }, 512);
        char m[100]; std::snprintf(m, sizeof m, "%.0fHz: 音が出て、割れない（ピーク%.2f）", sr, peak(out)); CHECK(peak(out) > 0.1f && peak(out) < 1.0f, m);
    }
    std::printf("[4] つまみで音が変わる / 保存と復元\n");
    {
        P5Processor p; p.setRateAndBufferSizeDetails(44100, 128); p.prepareToPlay(44100, 128); setParam(p, "MASTER", 1.0f);
        auto bright = run(p, 20000, { { 0, juce::MidiMessage::noteOn(1, 72, (juce::uint8) 100) } });
        P5Processor q; q.setRateAndBufferSizeDetails(44100, 128); q.prepareToPlay(44100, 128); setParam(q, "MASTER", 1.0f); setParam(q, "CUTOFF", 20);
        auto dark = run(q, 20000, { { 0, juce::MidiMessage::noteOn(1, 72, (juce::uint8) 100) } });
        CHECK(peak(dark, 5000) < 0.5f * peak(bright, 5000), "CUTOFFを下げると音が小さくなる（ローパス）");
        juce::MemoryBlock mb; q.getStateInformation(mb);
        P5Processor r; r.setStateInformation(mb.getData(), (int) mb.getSize()); r.setRateAndBufferSizeDetails(44100, 128); r.prepareToPlay(44100, 128); setParam(r, "MASTER", 1.0f);
        auto again = run(r, 20000, { { 0, juce::MidiMessage::noteOn(1, 72, (juce::uint8) 100) } });
        CHECK(again == dark, "保存→復元で、同じ音になる");
    }
    if (argc > 2) {
        std::printf("[5] syx読み込み（ファクトリー200音）\n");
        P5Processor p; p.setRateAndBufferSizeDetails(44100, 128); p.prepareToPlay(44100, 128); setParam(p, "MASTER", 1.0f);
        const int n = p.loadSyx(juce::File(argv[2]));
        CHECK(n == 200, "200音読めた"); std::printf("  1音目=\"%s\" 2音目=\"%s\"\n", p.bank[0].name().c_str(), p.bank[1].name().c_str());
        p.applyPatch(p.bank[1]); auto out = run(p, 30000, { { 0, juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100) } });
        CHECK(p.currentName() == juce::String(p.bank[1].name()) && peak(out) > 0.05f, "音色を切り替えて鳴らせる");
        auto cur = p.currentPatch(); bool same = true; for (int i = 0; i < 133; ++i) same &= cur.raw[(size_t) i] == p.bank[1].raw[(size_t) i];
        CHECK(same, "切り替え後に取り出した音色が、読んだものと同じ（133バイト全部）");
        // 200音ぜんぶ切り替えて鳴らし、割れや無音がないか
        int silent = 0, loud = 0;
        for (size_t i = 0; i < p.bank.size(); ++i) {
            P5Processor q; q.setRateAndBufferSizeDetails(48000, 256); q.prepareToPlay(48000, 256); setParam(q, "MASTER", 1.0f); q.applyPatch(p.bank[i]);
            auto o = run(q, 24000, { { 0, juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100) }, { 12000, juce::MidiMessage::noteOff(1, 60) } }, 256);
            if (peak(o) < 1e-4f) ++silent; if (peak(o) > 1.0f) ++loud;
        }
        std::printf("  200音: 無音=%d 音割れ(>1.0)=%d\n", silent, loud); CHECK(loud == 0, "200音のどれも1.0を超えない");
    }
    std::printf(fails ? "失敗 %d 件\n" : "すべて合格\n", fails);
    return fails ? 1 : 0;
}
