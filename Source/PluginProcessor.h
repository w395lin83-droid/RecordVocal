// PluginProcessor.h — RecordVocal（一鍵唱片人聲）VST3 / AU 插件
#pragma once
// 注意：<string.h> 必須放在 JUCE 標頭之前。JUCE 的 juce_core / juce_graphics
// 會直接用未限定的 memset（juce_Memory.h、juce_RenderingHelpers.h），
// MinGW 的 <cstring> 只把 memset 放進 std::，不會放進全域 ::memset，
// 所以光加 <cstring> 不夠，要加 C 版的 <string.h> 才會宣告 ::memset。
// （2026-12-11 MinGW 交叉編譯實測：<cstring> 修完仍有同類錯誤，改 <string.h> 後再測）
#include <string.h>
#include <cstring>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "DSP/DspCore.h"
#include "Presets.h"

class RecordVocalProcessor : public juce::AudioProcessor {
public:
    RecordVocalProcessor();
    ~RecordVocalProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const juce::AudioProcessor::BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "RecordVocal"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // 宿主查詢的延遲：誠實回報，不謊報 0。修音關閉時 0 samples，開啟時 64 samples。
    // 注意：JUCE 的 AudioProcessor::getLatencySamples() 不是 virtual，
    // 不能 override；正確做法是呼叫 setLatencySamples()（見 .cpp 第 101–103 行），
    // 宿主再用基底的 getLatencySamples() 讀回。之前寫成 override
    // 會在所有平台（包含 MSVC）編譯失敗，2026-12-11 已修正。

    juce::AudioProcessorValueTreeState apvts;

    // ---- 即時監聽 / 校準（由 Editor 呼叫，UI 執行緒）----
    void startCalibration();                 // 開始 10 秒自動校準
    bool isCalibrating() const { return calibrating.load(); }
    float calibrationProgress() const;       // 0..1
    juce::String calibrationStatus() const;  // 顯示給主播看的狀態文字
    float getInputPeak() const { return inputPeak.load(); }
    float getOutputPeak() const { return outputPeak.load(); }
    // 目前插件本身的延遲（ms，依目前取樣率換算）
    double currentLatencyMs() const;
    // 宿主 Buffer（prepareToPlay / processBlock 的 samplesPerBlock）
    int getHostBufferSamples() const { return hostBufferSamples.load(); }
    // 完整延遲預算：以目前取樣率 + 宿主 Buffer + 插件延遲 + 介面 1.5 ms 計算
    recordvocal::LatencyBudget getLatencyBudget() const;
    // 進階區唯讀顯示：目前鏈的 EQ / 壓縮 / 去齒音 / 空間感數值
    juce::String getAdvancedInfo() const;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    // 每聲道一條鏈（立體聲輸入時左右聲道獨立處理，避免串音）
    std::vector<recordvocal::VocalChain> chains;
    std::atomic<int> reportedLatencySamples{0};
    std::atomic<int> hostBufferSamples{128};
    std::atomic<float> inputPeak{0.0f}, outputPeak{0.0f};
    std::atomic<bool> calibrating{false};
    std::atomic<int> calibSamplesCollected{0};
    int calibTargetSamples = 0;
    // 校準統計（音訊執行緒寫入、UI 讀取；用預先配置的固定陣列，process 內不配置）
    static constexpr int kMaxCalibPitches = 4096;
    std::vector<float> calibPitches; // 已 reserve，process 內只寫入
    std::atomic<int> calibPitchCount{0};
    double calibSumSq = 0.0;
    int calibCount = 0;

    void syncParamsToChains();
    void finishCalibration();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RecordVocalProcessor)
};
