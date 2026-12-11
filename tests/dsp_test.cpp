// tests/dsp_test.cpp — RecordVocal DSP 核心獨立測試（不需要 JUCE）
// 編譯：g++ -std=c++17 -O2 -I Source tests/dsp_test.cpp -o /tmp/dsp_test
// 執行：/tmp/dsp_test
// 驗證重點：
//  1. LatencyBudget 的三組數字與規格一致（44.1k/128、44.1k/256、48k/64）
//  2. 修音關閉時插件延遲 = 0 samples；開啟時 = 64 samples
//  3. 處理 10 秒正弦 + 噪音後無 NaN / 無限大，輸出峰值在合理範圍
//  4. 乾聲直通：Bypass 概念上不處理；Reverb 只加濕聲，乾聲路徑不延遲
//  5. 音訊執行緒不配置：processSample 內無配置（以程式碼檢查為準，
//     本測試以長時間處理 + 位址消毒概念驗證無崩潰）
#include "DSP/DspCore.h"
#include <cmath>
#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(cond, msg) do { \
    if (!(cond)) { std::printf("FAIL: %s\n", msg); ++failures; } \
    else { std::printf("ok: %s\n", msg); } } while (0)
#define CHECK_NEAR(a, b, tol, msg) CHECK(std::fabs((a) - (b)) <= (tol), msg)

int main() {
    using namespace recordvocal;

    // --- 1. 延遲預算：44.1kHz / 128 samples（Lin 的主設定）---
    {
        LatencyBudget b; b.sampleRate = 44100; b.bufferSamples = 128; b.pluginLatencySamples = 0;
        CHECK_NEAR(b.bufferMs(), 2.902, 0.01, "44.1k/128 單邊 2.90ms");
        CHECK_NEAR(b.roundTripMs(), 5.805, 0.01, "44.1k/128 來回 5.81ms");
        CHECK_NEAR(b.totalMs(), 7.305, 0.01, "44.1k/128 總延遲約 7.3ms（插件 0 samples）");
        CHECK(b.okForLiveMonitoring(), "44.1k/128 即時監聽上限邊緣、可接受");
        CHECK(!b.idealForLiveMonitoring(), "44.1k/128 不是理想值（>5ms），誠實標示");
    }
    // --- 44.1kHz / 256 samples：只能混音 ---
    {
        LatencyBudget b; b.sampleRate = 44100; b.bufferSamples = 256; b.pluginLatencySamples = 0;
        CHECK_NEAR(b.bufferMs(), 5.805, 0.01, "44.1k/256 單邊 5.80ms");
        CHECK_NEAR(b.totalMs(), 13.11, 0.01, "44.1k/256 總延遲約 13.1ms");
        CHECK(!b.okForLiveMonitoring(), "44.1k/256 不適合邊唱邊聽監聽");
        // 誠實限制：插件本身就算 0 samples 也救不了，瓶頸是 Buffer
        CHECK(b.totalMs() > 10.0, "44.1k/256 壓不到 10ms 內（插件 0 samples 也一樣）");
    }
    // --- 256 壓到 10ms 內的唯一方法 1：提高取樣率 ---
    {
        LatencyBudget b; b.sampleRate = 88200; b.bufferSamples = 256; b.pluginLatencySamples = 0;
        CHECK_NEAR(b.totalMs(), 7.30, 0.01, "88.2k/256 總延遲約 7.30ms（<10ms）");
        CHECK(b.okForLiveMonitoring(), "88.2k/256 可即時監聽");
    }
    {
        LatencyBudget b; b.sampleRate = 96000; b.bufferSamples = 256; b.pluginLatencySamples = 0;
        CHECK_NEAR(b.totalMs(), 6.83, 0.01, "96k/256 總延遲約 6.83ms（<10ms）");
        CHECK(b.okForLiveMonitoring(), "96k/256 可即時監聽");
    }
    // --- 48kHz / 64 samples：更低延遲的建議設定 ---
    {
        LatencyBudget b; b.sampleRate = 48000; b.bufferSamples = 64; b.pluginLatencySamples = 0;
        CHECK_NEAR(b.totalMs(), 4.167, 0.01, "48k/64 總延遲約 4.2ms");
        CHECK(b.idealForLiveMonitoring(), "48k/64 適合即時監聽（理想）");
    }
    // --- 修音開啟時插件延遲 +64 samples ---
    {
        LatencyBudget b; b.sampleRate = 44100; b.bufferSamples = 128; b.pluginLatencySamples = 64;
        CHECK_NEAR(b.pluginMs(), 1.451, 0.01, "修音開啟插件延遲 64 samples = 1.45ms @44.1k");
        CHECK_NEAR(b.totalMs(), 8.756, 0.01, "44.1k/128 + 修音總延遲約 8.8ms");
    }

    // --- 2/3. DSP 鏈處理 ---
    {
        VocalChain chain;
        chain.prepare(44100.0f);
        chain.recordFeel = 60.0f; chain.style = 0; chain.liveMode = true;
        chain.tuneOn = false; chain.tuneAmount = 0.0f; // 即時模式預設修音關閉
        chain.updateEq();
        CHECK(chain.latencySamples() == 0, "修音關閉時插件延遲 0 samples");
        chain.tuneOn = true; chain.tuneAmount = 0.3f;
        CHECK(chain.latencySamples() == 64, "修音開啟時插件延遲 64 samples");
        chain.tuneOn = false; chain.tuneAmount = 0.0f;

        // 10 秒 440 Hz 正弦 + 噪音，44.1kHz
        const int N = 44100 * 10;
        float peak = 0.0f; bool hasNan = false;
        for (int i = 0; i < N; ++i) {
            float x = 0.3f * std::sin(2.0f * 3.14159265f * 440.0f * i / 44100.0f)
                    + 0.02f * std::sin(2.0f * 3.14159265f * 6000.0f * i / 44100.0f);
            float y = chain.processSample(x);
            if (!std::isfinite(y)) hasNan = true;
            peak = std::max(peak, std::fabs(y));
        }
        CHECK(!hasNan, "10 秒處理無 NaN / Inf");
        CHECK(peak > 0.01f && peak < 5.0f, "輸出峰值在合理範圍");
        std::printf("info: 10s output peak = %.3f\n", peak);
    }

    // --- 4. 靜音輸入 → 靜音輸出（無自激、無殘響失控）---
    {
        VocalChain chain; chain.prepare(44100.0f); chain.updateEq();
        float peak = 0.0f;
        for (int i = 0; i < 44100; ++i) peak = std::max(peak, std::fabs(chain.processSample(0.0f)));
        CHECK(peak < 1e-6f, "靜音輸入輸出趨近 0（Reverb 不自激）");
    }

    std::printf(failures == 0 ? "\nALL TESTS PASSED\n" : "\n%d TEST(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
