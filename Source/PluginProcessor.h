#pragma once
#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Params.h"
#include "P5Core.h"

class P5Processor : public juce::AudioProcessor {
public:
    P5Processor();
    ~P5Processor() override;
    const juce::String getName() const override { return "Prophet-5 mini"; }
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout& l) const override { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // ---- 画面（メッセージスレッド）から使う
    juce::AudioProcessorValueTreeState apvts;
    std::vector<p5::Patch> bank;                       // 読み込んだ音色の一覧
    int bankIndex = -1;
    int loadSyx(const juce::File& f);                  // 読めた音数（0なら失敗）
    void applyPatch(const p5::Patch& p);               // 音色をまるごと切り替える
    void setPatchName(const juce::String& n);
    p5::Patch currentPatch();                          // いまのつまみの状態を音色として取り出す
    juce::String currentName() const { return juce::String(nameCopy); }
    std::function<void()> onPatchChanged;
    int slotIndex() const { return slot; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();
    p5::Patch buildRaw();                              // つまみの値を fullRaw に重ねる
    void setParamsFrom(const p5::Patch& p);
    void generate(float* out, int n);
    void pullChunk();

    int slot = -1; double hostSR = 44100;
    p5::Patch fullRaw = p5::initPatch(); std::string nameCopy = "INIT PROPHET";
    juce::SpinLock lock; std::atomic<bool> pending{ true };
    std::array<int, 128> shadow{}; std::array<std::atomic<float>*, 128> prm{};
    std::atomic<float>* master = nullptr; std::atomic<float>* poly8 = nullptr; int lastPoly = -1;
    int32_t chunk32[256]; float chunk[128]; int chunkPos = 128;
    std::vector<float> inQ; juce::LagrangeInterpolator interp;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(P5Processor)
};
