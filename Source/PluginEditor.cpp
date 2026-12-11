// PluginEditor.cpp — RecordVocal UI（最簡版）
// 設計：黑底白字、字大、按鈕大。第一畫面只有 6 樣東西，
// 唱歌時不用找、不會按錯。沒有波形、沒有頻譜圖、沒有多餘裝飾。
#include "PluginEditor.h"
#include "Presets.h"

namespace {
// 黑底白字，對比清楚。選中狀態用琥珀黃底黑字，一眼看懂。
juce::Colour bgColour{0xff000000};
juce::Colour panelColour{0xff1a1a1a};
juce::Colour accentColour{0xffe8b34a};
juce::Colour dangerColour{0xffe5484d};
juce::Colour textColour{0xffffffff};
juce::Colour mutedColour{0xffbdbdbd};

void styleButton(juce::TextButton& b, bool active) {
    b.setColour(juce::TextButton::buttonColourId, active ? accentColour : juce::Colour(0xff2a2a2a));
    b.setColour(juce::TextButton::textColourOffId, active ? juce::Colours::black : textColour);
    b.setColour(juce::TextButton::textColourOnId, juce::Colours::black);
}
void bigButton(juce::TextButton& b, int fontSize) {
    b.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2a2a2a));
    b.setColour(juce::TextButton::textColourOffId, textColour);
    b.setColour(juce::TextButton::textColourOnId, textColour);
    b.setColour(juce::TextButton::buttonOnColourId, accentColour);
    (void)fontSize; // JUCE 8 TextButton has no setFont; font comes from LookAndFeel
}
} // namespace

RecordVocalEditor::RecordVocalEditor(RecordVocalProcessor& p)
    : AudioProcessorEditor(&p), processor(p), apvts(p.apvts) {
    setSize(620, 700); // 進階收起時高度；打開時 setSize(620, 960)

    brandLabel.setText(juce::String::fromUTF8("利聲直播專用"), juce::dontSendNotification);
    brandLabel.setFont(juce::Font(16.0f, juce::Font::bold));
    brandLabel.setColour(juce::Label::textColourId, accentColour);
    addAndMakeVisible(brandLabel);

    titleLabel.setText(juce::String::fromUTF8("一鍵唱片人聲"), juce::dontSendNotification);
    titleLabel.setFont(juce::Font(32.0f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, textColour);
    addAndMakeVisible(titleLabel);

    currentStyleLabel.setFont(juce::Font(18.0f, juce::Font::bold));
    currentStyleLabel.setColour(juce::Label::textColourId, accentColour);
    addAndMakeVisible(currentStyleLabel);

    // 大旋鈕：唱片感
    feelSlider.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    feelSlider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 90, 32);
    feelSlider.setRange(0.0, 100.0, 0.1);
    feelSlider.setColour(juce::Slider::rotarySliderFillColourId, accentColour);
    feelSlider.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff3a3a3a));
    feelSlider.setColour(juce::Slider::textBoxTextColourId, textColour);
    feelSlider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff1a1a1a));
    addAndMakeVisible(feelSlider);
    feelLabel.setText(juce::String::fromUTF8("唱片感"), juce::dontSendNotification);
    feelLabel.setFont(juce::Font(22.0f, juce::Font::bold));
    feelLabel.setColour(juce::Label::textColourId, textColour);
    feelLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(feelLabel);

    // 5 個風格按鈕（大按鈕）
    const auto& presets = recordvocal::stylePresets();
    for (int i = 0; i < 5; ++i) {
        styleButtons[i].setButtonText(juce::String::fromUTF8(presets[i].nameZh));
        styleButtons[i].onClick = [this, i] { applyStylePreset(i); };
        addAndMakeVisible(styleButtons[i]);
    }

    // 即時監聽開關：一個大開關，開=即時監聽，關=錄音室品質
    bigButton(liveSwitchButton, 20);
    liveSwitchButton.setClickingTogglesState(true);
    liveSwitchButton.setToggleState(true, juce::dontSendNotification); // 預設即時監聽開
    liveSwitchButton.onClick = [this] {
        const bool live = liveSwitchButton.getToggleState();
        apvts.getParameter("mode")->setValueNotifyingHost(live ? 0.0f : 1.0f);
        if (live) apvts.getParameter("tune")->setValueNotifyingHost(0.0f);
        updateSwitchTexts();
        updateLatencyLabel();
    };
    addAndMakeVisible(liveSwitchButton);

    // Bypass：大按鈕，開的時候紅底白字，一眼看懂
    bigButton(bypassButton, 20);
    bypassButton.setClickingTogglesState(true);
    addAndMakeVisible(bypassButton);

    latencyLabel.setFont(juce::Font(17.0f, juce::Font::bold));
    latencyLabel.setColour(juce::Label::textColourId, accentColour);
    addAndMakeVisible(latencyLabel);

    meterInLabel.setFont(juce::Font(17.0f));
    meterOutLabel.setFont(juce::Font(17.0f));
    meterInLabel.setColour(juce::Label::textColourId, textColour);
    meterOutLabel.setColour(juce::Label::textColourId, textColour);
    addAndMakeVisible(meterInLabel);
    addAndMakeVisible(meterOutLabel);

    // ---- 進階摺疊區（預設收起）----
    advancedToggleButton.setButtonText(juce::String::fromUTF8("進階 ▸"));
    bigButton(advancedToggleButton, 18);
    advancedToggleButton.onClick = [this] { setAdvancedOpen(!advancedOpen); };
    addAndMakeVisible(advancedToggleButton);

    advancedInfoLabel.setFont(juce::Font(16.0f));
    advancedInfoLabel.setColour(juce::Label::textColourId, textColour);
    addChildComponent(advancedInfoLabel);

    auto makeAdvancedSlider = [&](juce::Slider& s, juce::Label& l, const juce::String& text) {
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 30);
        s.setColour(juce::Slider::textBoxTextColourId, textColour);
        s.setColour(juce::Slider::trackColourId, juce::Colour(0xff3a3a3a));
        s.setColour(juce::Slider::thumbColourId, accentColour);
        addChildComponent(s);
        l.setText(text, juce::dontSendNotification);
        l.setFont(juce::Font(17.0f, juce::Font::bold));
        l.setColour(juce::Label::textColourId, textColour);
        addChildComponent(l);
    };
    makeAdvancedSlider(tuneSlider, tuneLabel, juce::String::fromUTF8("修音"));
    makeAdvancedSlider(reverbSlider, reverbLabel, juce::String::fromUTF8("空間感"));
    makeAdvancedSlider(inGainSlider, inGainLabel, juce::String::fromUTF8("輸入"));
    makeAdvancedSlider(outGainSlider, outGainLabel, juce::String::fromUTF8("輸出"));
    tuneSlider.setRange(0.0, 100.0, 0.1);
    reverbSlider.setRange(0.0, 100.0, 0.1);
    inGainSlider.setRange(-12.0, 12.0, 0.1);
    outGainSlider.setRange(-12.0, 12.0, 0.1);

    calibrateButton.setButtonText(juce::String::fromUTF8("自動校準（唱 10 秒）"));
    bigButton(calibrateButton, 18);
    calibrateButton.onClick = [this] { processor.startCalibration(); };
    addChildComponent(calibrateButton);
    calibLabel.setFont(juce::Font(16.0f));
    calibLabel.setColour(juce::Label::textColourId, mutedColour);
    addChildComponent(calibLabel);

    feelAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, "recordFeel", feelSlider);
    tuneAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, "tune", tuneSlider);
    reverbAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, "reverb", reverbSlider);
    inGainAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, "inputGain", inGainSlider);
    outGainAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, "outputGain", outGainSlider);
    bypassAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, "bypass", bypassButton);

    // 初始狀態：風格 0（華語流行）亮起，即時監聽開
    for (int i = 0; i < 5; ++i)
        styleButton(styleButtons[i], i == (int)apvts.getRawParameterValue("style")->load());
    updateSwitchTexts();
    updateLatencyLabel();
    setAdvancedOpen(false);
    startTimerHz(15); // 音量表 15 Hz 更新，不佔音訊執行緒
}

RecordVocalEditor::~RecordVocalEditor() { stopTimer(); }

void RecordVocalEditor::setAdvancedOpen(bool open) {
    advancedOpen = open;
    advancedToggleButton.setButtonText(open ? juce::String::fromUTF8("進階 ▾ 收起") : juce::String::fromUTF8("進階 ▸"));
    advancedInfoLabel.setVisible(open);
    tuneSlider.setVisible(open); tuneLabel.setVisible(open);
    reverbSlider.setVisible(open); reverbLabel.setVisible(open);
    inGainSlider.setVisible(open); inGainLabel.setVisible(open);
    outGainSlider.setVisible(open); outGainLabel.setVisible(open);
    calibrateButton.setVisible(open); calibLabel.setVisible(open);
    setSize(620, open ? 960 : 700);
    resized();
}

void RecordVocalEditor::applyStylePreset(int styleIndex) {
    const auto& presets = recordvocal::stylePresets();
    if (styleIndex < 0 || styleIndex >= (int)presets.size()) return;
    apvts.getParameter("style")->setValueNotifyingHost((float)styleIndex / 4.0f);
    apvts.getParameter("recordFeel")->setValueNotifyingHost(presets[styleIndex].defaultFeel / 100.0f);
    // 注意：即時監聽下修音會增加延遲，風格預設的修音量只在
    // 錄音室品質模式完整生效；即時模式仍會被上限壓到 30%。
    // 即時監聽模式切風格不自動開修音，避免延遲 0→64 跳變造成爆音/回授
    const bool live = (int)apvts.getRawParameterValue("mode")->load() == 0;
    apvts.getParameter("tune")->setValueNotifyingHost(live ? 0.0f : presets[styleIndex].defaultTune);
    for (int i = 0; i < 5; ++i) styleButton(styleButtons[i], i == styleIndex);
    currentStyleLabel.setText(juce::String::fromUTF8("現在風格：") + juce::String::fromUTF8(presets[styleIndex].nameZh),
                              juce::dontSendNotification);
}

void RecordVocalEditor::updateSwitchTexts() {
    const bool live = liveSwitchButton.getToggleState();
    liveSwitchButton.setButtonText(live ? juce::String::fromUTF8("即時監聽：開") : juce::String::fromUTF8("即時監聽：關（錄音室品質）"));
    liveSwitchButton.setColour(juce::TextButton::buttonColourId,
                               live ? accentColour : juce::Colour(0xff2a2a2a));
    liveSwitchButton.setColour(juce::TextButton::textColourOffId,
                               live ? juce::Colours::black : textColour);
    // Bypass 開的時候紅底白字，一眼看懂現在是原聲
    const bool bypassed = bypassButton.getToggleState();
    bypassButton.setButtonText(bypassed ? juce::String::fromUTF8("Bypass：開（原聲）") : juce::String::fromUTF8("Bypass：關"));
    bypassButton.setColour(juce::TextButton::buttonColourId,
                           bypassed ? dangerColour : juce::Colour(0xff2a2a2a));
    bypassButton.setColour(juce::TextButton::textColourOffId, textColour);
    const int style = (int)apvts.getRawParameterValue("style")->load();
    const auto& presets = recordvocal::stylePresets();
    if (style >= 0 && style < (int)presets.size())
        currentStyleLabel.setText(juce::String::fromUTF8("現在風格：") + juce::String::fromUTF8(presets[style].nameZh),
                                  juce::dontSendNotification);
}

void RecordVocalEditor::updateLatencyLabel() {
    const auto budget = processor.getLatencyBudget();
    juce::String mode = apvts.getRawParameterValue("mode")->load() < 0.5f
                            ? juce::String::fromUTF8("即時監聽")
                            : juce::String::fromUTF8("錄音室品質");
    // 44.1k/128：總約 7.3 ms（插件 0 samples 時）— 上限邊緣，可接受
    // 44.1k/256：總約 13.1 ms — 只建議混音，不建議邊唱邊聽
    // 48k/64：總約 4.2 ms — 更低延遲的建議設定
    juce::String text =
        juce::String::fromUTF8("插件延遲：") + juce::String(budget.pluginMs(), 2) + juce::String::fromUTF8(" ms（") +
        juce::String(processor.getLatencySamples()) + juce::String::fromUTF8(" samples）• ") + mode +
        juce::String::fromUTF8("\n目前總延遲估計約 ") + juce::String(budget.totalMs(), 1) + juce::String::fromUTF8(" ms（") +
        juce::String((int)budget.sampleRate) + " Hz / " +
        juce::String(budget.bufferSamples) + juce::String::fromUTF8(" samples，含介面約 1.5 ms）— ") +
        juce::String::fromUTF8(budget.recommendationZh());
    if (processor.getLatencySamples() > 0)
        text += juce::String::fromUTF8("\n修音已開啟，插件延遲 +") + juce::String(budget.pluginMs(), 2) +
                juce::String::fromUTF8(" ms；即時監聽請關閉修音");
    if (budget.bufferSamples >= 256 && budget.sampleRate < 80000.0)
        text += juce::String::fromUTF8("\n256 在 44.1k 壓不到 10ms 內（瓶頸是 Buffer，不是插件）。解法：改 128 samples（總約 7.3ms），或提高取樣率到 88.2k/96k（256 總約 7.3/6.8ms），或用介面 Direct Monitoring 聽乾聲");
    else if (budget.bufferSamples >= 256)
        text += juce::String::fromUTF8("\n256 samples 只建議混音用，邊唱邊聽請改 128 samples");
    latencyLabel.setText(text, juce::dontSendNotification);
}

void RecordVocalEditor::timerCallback() {
    inLevel = std::max(processor.getInputPeak(), inLevel * 0.95f);
    outLevel = std::max(processor.getOutputPeak(), outLevel * 0.95f);
    meterInLabel.setText(juce::String::fromUTF8("輸入 ") + juce::String(juce::Decibels::gainToDecibels(inLevel), 1) + " dB",
                         juce::dontSendNotification);
    meterOutLabel.setText(juce::String::fromUTF8("輸出 ") + juce::String(juce::Decibels::gainToDecibels(outLevel), 1) + " dB",
                          juce::dontSendNotification);
    calibLabel.setText(processor.calibrationStatus(), juce::dontSendNotification);
    if (advancedOpen) advancedInfoLabel.setText(processor.getAdvancedInfo(), juce::dontSendNotification);
    updateSwitchTexts();
    updateLatencyLabel();
    repaint();
}

void RecordVocalEditor::paint(juce::Graphics& g) {
    g.fillAll(bgColour);
    // 音量表：兩條大橫條（輸入、輸出），沒有波形、沒有頻譜圖。
    // 位置由 resized() 寫入 inMeterArea / outMeterArea。
    auto drawMeter = [&](juce::Rectangle<int> area, float level) {
        g.setColour(panelColour);
        g.fillRect(area);
        g.setColour(accentColour);
        g.fillRect(area.withWidth((int)(area.getWidth() * juce::jlimit(0.0f, 1.0f, level))));
        g.setColour(textColour);
        g.drawRect(area, 1);
    };
    drawMeter(inMeterArea, inLevel);
    drawMeter(outMeterArea, outLevel);
}

void RecordVocalEditor::resized() {
    auto r = getLocalBounds().reduced(24);
    brandLabel.setBounds(r.removeFromTop(22));
    titleLabel.setBounds(r.removeFromTop(40));
    currentStyleLabel.setBounds(r.removeFromTop(28));
    r.removeFromTop(6);

    // 大旋鈕置中
    auto knobArea = r.removeFromTop(210);
    const int knobSize = 150;
    feelSlider.setBounds(knobArea.withSizeKeepingCentre(knobSize, knobSize));
    feelLabel.setBounds(knobArea.removeFromBottom(30));

    // 5 個風格大按鈕：一行 5 個，每個高 52
    auto styleRow = r.removeFromTop(60);
    for (int i = 0; i < 5; ++i)
        styleButtons[i].setBounds(styleRow.removeFromLeft((getWidth() - 48) / 5).reduced(4, 4));

    // 即時監聽開關 + Bypass：一行兩個大按鈕
    auto switchRow = r.removeFromTop(60);
    liveSwitchButton.setBounds(switchRow.removeFromLeft(300).reduced(4, 4));
    bypassButton.setBounds(switchRow.reduced(4, 4));

    // 延遲顯示（大字、三行）
    latencyLabel.setBounds(r.removeFromTop(90));

    // 音量表：文字在上、橫條在下（橫條本身在 paint() 繪製）
    auto meterRow = r.removeFromTop(76);
    meterInLabel.setBounds(meterRow.removeFromTop(22));
    inMeterArea = juce::Rectangle<int>(24, meterInLabel.getBottom() + 2, getWidth() - 48, 10);
    meterRow.removeFromTop(12);
    meterOutLabel.setBounds(meterRow.removeFromTop(22));
    outMeterArea = juce::Rectangle<int>(24, meterOutLabel.getBottom() + 2, getWidth() - 48, 10);

    // 進階開關
    advancedToggleButton.setBounds(r.removeFromTop(52).reduced(0, 4));

    if (!advancedOpen) return;
    // 進階區：修音 / 空間感 / 輸入 / 輸出 + 唯讀數值 + 校準
    advancedInfoLabel.setBounds(r.removeFromTop(56));
    auto row = [&](juce::Label& l, juce::Slider& s) {
        auto rowR = r.removeFromTop(40);
        l.setBounds(rowR.removeFromLeft(90));
        s.setBounds(rowR);
    };
    row(tuneLabel, tuneSlider);
    row(reverbLabel, reverbSlider);
    row(inGainLabel, inGainSlider);
    row(outGainLabel, outGainSlider);
    auto calRow = r.removeFromTop(52);
    calibrateButton.setBounds(calRow.removeFromLeft(260).reduced(0, 4));
    calibLabel.setBounds(calRow.reduced(4));
}
