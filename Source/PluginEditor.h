// PluginEditor.h — RecordVocal UI（最簡版）
// 第一畫面只能有：一個大旋鈕「唱片感」、5 個風格按鈕、即時監聽開關、
// Bypass、音量表、延遲顯示。
// 進階微調（修音、空間感、輸入/輸出、EQ/壓縮/去齒音數值、自動校準）
// 全部收進「進階」摺疊區，預設收起。
// 黑底白字、字大、按鈕大，對比清楚，不加波形、頻譜圖等裝飾。
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

class RecordVocalEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit RecordVocalEditor(RecordVocalProcessor&);
    ~RecordVocalEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void applyStylePreset(int styleIndex);
    void updateLatencyLabel();
    void updateSwitchTexts();
    void setAdvancedOpen(bool open);

    RecordVocalProcessor& processor;
    juce::AudioProcessorValueTreeState& apvts;

    // ---- 第一畫面（永遠可見）----
    juce::Label brandLabel, titleLabel, currentStyleLabel;
    juce::Slider feelSlider; // 大旋鈕「唱片感」
    juce::Label feelLabel;
    juce::TextButton styleButtons[5];
    juce::TextButton liveSwitchButton; // 即時監聽開關（開=即時監聽，關=錄音室品質）
    juce::TextButton bypassButton;
    juce::Label latencyLabel;
    juce::Label meterInLabel, meterOutLabel;
    juce::Rectangle<int> inMeterArea, outMeterArea; // paint() 用，resized() 設定

    // ---- 進階摺疊區（預設收起）----
    juce::TextButton advancedToggleButton;
    bool advancedOpen = false;
    juce::Label advancedInfoLabel; // EQ / 壓縮 / 去齒音 / 空間感唯讀數值
    juce::Slider tuneSlider, reverbSlider, inGainSlider, outGainSlider;
    juce::Label tuneLabel, reverbLabel, inGainLabel, outGainLabel;
    juce::TextButton calibrateButton;
    juce::Label calibLabel;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> feelAttach, tuneAttach,
        reverbAttach, inGainAttach, outGainAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttach;

    float inLevel = 0.0f, outLevel = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RecordVocalEditor)
};
