// PluginProcessor.cpp — RecordVocal
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr const char* kParamFeel = "recordFeel";
constexpr const char* kParamStyle = "style";
constexpr const char* kParamMode = "mode";
constexpr const char* kParamTune = "tune";
constexpr const char* kParamReverb = "reverb";
constexpr const char* kParamInGain = "inputGain";
constexpr const char* kParamOutGain = "outputGain";
constexpr const char* kParamBypass = "bypass";
} // namespace

RecordVocalProcessor::RecordVocalProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "RecordVocalParams", createParameterLayout()) {
    calibPitches.reserve(kMaxCalibPitches);
}

RecordVocalProcessor::~RecordVocalProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout RecordVocalProcessor::createParameterLayout() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        kParamFeel, juce::String::fromUTF8("唱片感"), juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 60.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        kParamStyle, juce::String::fromUTF8("風格"),
        juce::StringArray{juce::String::fromUTF8("華語流行"), juce::String::fromUTF8("抒情慢歌"), juce::String::fromUTF8("R&B"), juce::String::fromUTF8("電音"), juce::String::fromUTF8("民謠清唱")}, 0));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        kParamMode, juce::String::fromUTF8("模式"), juce::StringArray{juce::String::fromUTF8("即時監聽"), juce::String::fromUTF8("錄音室品質")}, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        kParamTune, juce::String::fromUTF8("修音"), juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    // 預設 0%：即時監聽（44.1 kHz / 128 samples）時插件本身必須是
    // 0 samples 延遲；修音開啟會增加 64 samples，總延遲約 +1.45 ms。
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        kParamReverb, juce::String::fromUTF8("空間感"), juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 25.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        kParamInGain, juce::String::fromUTF8("輸入音量"), juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        kParamOutGain, juce::String::fromUTF8("輸出音量"), juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));
    params.push_back(std::make_unique<juce::AudioParameterBool>(kParamBypass, "Bypass", false));
    return {params.begin(), params.end()};
}

void RecordVocalProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    hostBufferSamples.store(samplesPerBlock);
    const int numCh = std::max(1, getTotalNumInputChannels());
    chains.assign((size_t)numCh, recordvocal::VocalChain{});
    for (auto& c : chains) c.prepare((float)sampleRate);
    calibTargetSamples = (int)(sampleRate * 10.0); // 10 秒校準
    calibPitches.assign(kMaxCalibPitches, 0.0f);
    reportedLatencySamples.store(0);
    updateHostDisplay();
}

void RecordVocalProcessor::releaseResources() {}

bool RecordVocalProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono() &&
        layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
    return true;
}

void RecordVocalProcessor::syncParamsToChains() {
    auto* feel = apvts.getRawParameterValue(kParamFeel);
    auto* style = apvts.getRawParameterValue(kParamStyle);
    auto* mode = apvts.getRawParameterValue(kParamMode);
    auto* tune = apvts.getRawParameterValue(kParamTune);
    auto* reverb = apvts.getRawParameterValue(kParamReverb);
    auto* inG = apvts.getRawParameterValue(kParamInGain);
    auto* outG = apvts.getRawParameterValue(kParamOutGain);
    if (!feel || !style || !mode || !tune || !reverb || !inG || !outG) return;
    for (auto& c : chains) {
        c.recordFeel = feel->load();
        c.style = (int)style->load();
        c.liveMode = ((int)mode->load() == 0);
        c.tuneAmount = tune->load() / 100.0f;
        c.tuneOn = c.tuneAmount > 0.001f;
        c.inputGainDb = inG->load();
        c.outputGainDb = outG->load();
        c.updateEq();
        // Reverb 混合：風格推導值 × 使用者「空間感」微調（0..100% → 0..1.5 倍）
        c.reverbMix = recordvocal::clampf(c.reverbMix * (reverb->load() / 25.0f), 0.0f, 0.6f);
    }
    // 延遲如實回報：修音開 → 64 samples，關 → 0
    const int wantLatency = chains.empty() ? 0 : chains[0].latencySamples();
    if (wantLatency != reportedLatencySamples.load()) {
        reportedLatencySamples.store(wantLatency);
        setLatencySamples(wantLatency);
        updateHostDisplay();
    }
}

void RecordVocalProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    hostBufferSamples.store(numSamples);
    const int numCh = buffer.getNumChannels();
    if (chains.size() != (size_t)numCh) {
        chains.assign((size_t)std::max(1, numCh), recordvocal::VocalChain{});
        for (auto& c : chains) c.prepare((float)getSampleRate());
    }
    syncParamsToChains();

    const bool bypass = apvts.getRawParameterValue(kParamBypass)->load() > 0.5f;
    if (bypass) {
        inputPeak.store(0.0f); outputPeak.store(0.0f);
        return; // Bypass：完全不處理，乾聲直通，延遲 0
    }

    // 校準收集（只看左聲道乾聲）
    const bool doCalib = calibrating.load();
    for (int ch = 0; ch < numCh; ++ch) {
        auto* data = buffer.getWritePointer(ch);
        auto& chain = chains[(size_t)ch];
        for (int i = 0; i < numSamples; ++i) data[i] = chain.processSample(data[i]);
    }
    float inPk = 0.0f, outPk = 0.0f;
    for (auto& c : chains) { inPk = std::max(inPk, c.inPeak); outPk = std::max(outPk, c.outPeak); }
    inputPeak.store(inPk); outputPeak.store(outPk);

    if (doCalib) {
        auto* data = buffer.getReadPointer(0);
        for (int i = 0; i < numSamples; ++i) {
            const float x = data[i];
            calibSumSq += (double)x * (double)x;
            ++calibCount;
            // 每 256 samples 取一次音高估計（用 chain 內 tracker 的最後估計）
            if ((calibCount & 255) == 0 && calibPitchCount.load() < kMaxCalibPitches) {
                const float f = chains[0].tracker.lastFreq;
                if (f > 50.0f && f < 1200.0f)
                    calibPitches[(size_t)calibPitchCount.fetch_add(1)] = f;
            }
        }
        calibSamplesCollected.fetch_add(numSamples);
        if (calibSamplesCollected.load() >= calibTargetSamples) finishCalibration();
    }
}

void RecordVocalProcessor::startCalibration() {
    calibSumSq = 0.0; calibCount = 0; calibPitchCount.store(0);
    calibSamplesCollected.store(0);
    calibrating.store(true);
}

float RecordVocalProcessor::calibrationProgress() const {
    if (calibTargetSamples <= 0) return 0.0f;
    return recordvocal::clampf((float)calibSamplesCollected.load() / (float)calibTargetSamples, 0.0f, 1.0f);
}

juce::String RecordVocalProcessor::calibrationStatus() const {
    if (calibrating.load())
        return juce::String::fromUTF8("校準中…請正常唱 10 秒（") + juce::String((int)(calibrationProgress() * 100.0f)) + juce::String::fromUTF8("%）");
    bool done = false;
    for (auto& c : chains) if (c.calib.done) done = true;
    if (done) return juce::String::fromUTF8("已校準：已依你的聲音調整 EQ / 齒音");
    return juce::String::fromUTF8("尚未校準：按「自動校準」並唱 10 秒");
}

double RecordVocalProcessor::currentLatencyMs() const {
    const double sr = getSampleRate() > 0 ? getSampleRate() : 44100.0;
    return (double)reportedLatencySamples.load() / sr * 1000.0;
}

recordvocal::LatencyBudget RecordVocalProcessor::getLatencyBudget() const {
    recordvocal::LatencyBudget b;
    b.sampleRate = getSampleRate() > 0 ? getSampleRate() : 44100.0;
    b.bufferSamples = hostBufferSamples.load();
    b.pluginLatencySamples = reportedLatencySamples.load();
    b.interfaceMs = 1.5;
    return b;
}

juce::String RecordVocalProcessor::getAdvancedInfo() const {
    if (chains.empty()) return juce::String::fromUTF8("尚未開始處理");
    const auto& c = chains[0];
    return juce::String::fromUTF8("EQ 去悶 ") + juce::String(c.lastMudDb, 1) + juce::String::fromUTF8(" dB（250 Hz）  •  空氣感 +") +
           juce::String(c.lastAirDb, 1) + juce::String::fromUTF8(" dB（12 kHz）\n壓縮 ") +
           juce::String(c.lastCompRatio, 1) + juce::String::fromUTF8(":1（門檻 ") +
           juce::String(c.lastCompThresholdDb, 1) + juce::String::fromUTF8(" dB）  •  去齒音 ") +
           juce::String((int)(c.lastDeesserAmount * 100.0f)) + juce::String::fromUTF8("%  •  空間感 ") +
           juce::String((int)(c.lastReverbMix * 100.0f)) + "%";
}

void RecordVocalProcessor::finishCalibration() {
    calibrating.store(false);
    recordvocal::CalibrationResult r;
    r.done = true;
    if (calibCount > 0) r.rmsDb = recordvocal::gainToDb((float)std::sqrt(calibSumSq / (double)calibCount));
    // 中位音高
    const int n = calibPitchCount.load();
    if (n > 0) {
        std::vector<float> tmp(calibPitches.begin(), calibPitches.begin() + n);
        std::sort(tmp.begin(), tmp.end());
        r.medianPitchHz = tmp[(size_t)n / 2];
        r.isFemaleLikely = r.medianPitchHz > 200.0f;
    }
    r.suggestedHpHz = r.isFemaleLikely ? 100.0f : 80.0f;
    r.sibilanceDb = -30.0f;
    r.suggestedDeesser = 0.5f;
    for (auto& c : chains) c.applyCalibration(r);
}

void RecordVocalProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void RecordVocalProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml && xml->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessorEditor* RecordVocalProcessor::createEditor() {
    return new RecordVocalEditor(*this);
}

// JUCE 插件進入點
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new RecordVocalProcessor();
}
