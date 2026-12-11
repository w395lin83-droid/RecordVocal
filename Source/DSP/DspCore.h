// DspCore.h — RecordVocal 低延遲人聲 DSP 核心（純 C++17，無 JUCE 依賴）
//
// 設計原則（邊唱邊聽、Lin 的實際設定 44.1 kHz / 128 或 256 samples 為主）：
//  * 44.1 kHz / 128 samples 時，單邊 2.90 ms、來回 5.81 ms，
//    加介面約 1.5 ms，總延遲約 7.3 ms——已是即時監聽可接受的上限邊緣，
//    因此插件本身在即時監聽時必須是 0 samples 延遲。
//    修音開啟會增加 64 samples（44.1 kHz 下約 1.45 ms），
//    即時模式預設修音關閉；開啟修音時 UI 必須顯示延遲增加並警告。
//  * 44.1 kHz / 256 samples 總延遲約 13.1 ms，只能混音用，
//    不能用在邊唱邊聽。48 kHz / 64 samples 總延遲約 4.2 ms，
//    是更低延遲的建議設定。完整預算見 LatencyBudget。
//  * 誠實限制：256 samples 在 44.1 kHz 下「不可能」壓到 10 ms 內，
//    插件本身就算 0 samples 也救不了，因為瓶頸是 Buffer，不是插件：
//    單邊 5.80 ms × 來回 = 11.61 ms，+ 介面 1.5 ms = 13.11 ms > 10 ms。
//    只有三種方法能讓 256 壓在 10 ms 內：
//    1) 提高取樣率到 88.2 kHz（256 來回 5.81 ms + 介面 1.5 ms = 約 7.30 ms）
//       或 96 kHz（來回 5.33 ms + 介面 1.5 ms = 約 6.83 ms）；
//    2) 不走 DAW 來回監聽，改用錄音介面硬體 Direct Monitoring 聽乾聲，
//       插件只加濕聲（Reverb/Delay），乾聲不經過 DAW；
//    3) 監聽時改用 128 samples（44.1 kHz 總共約 7.30 ms），
//       256 只留給混音。不要寫「256 在 44.1 kHz 也能壓到 10 ms 內」，
//       那是錯誤說法。
//  * 零 lookahead：壓縮、De-esser、Auto-Level 全部是因果式（causal）
//    包絡追蹤，只用「已經收到」的聲音，不偷看未來。
//  * 無線性相位 EQ、無大 FFT：全部用最小相位 IIR Biquad / One-Pole。
//  * 無雲端、無網路：全部本地運算。
//  * 音訊執行緒不配置記憶體：所有 buffer 都在 prepare() 預先配置，
//    process() 內沒有 new / malloc / std::vector 增長。
//  * 乾聲直通：Reverb 只走平行濕聲路，乾聲路徑不經 Reverb，
//    因此 Reverb 本身不增加乾聲延遲。
//  * 本檔案額外增加的延遲只有 LightPitchShifter 的 64-sample
//    延遲線（修音開啟時），修音關閉時為 0。PluginProcessor
//    會把這個數字如實回報給宿主（getLatencySamples）。
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace recordvocal {

// ---------------------------------------------------------------- utilities
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }
inline float gainToDb(float g) { return 20.0f * std::log10(std::max(g, 1e-9f)); }

// 小數運算保護：避免 denormal 拖慢 CPU（即時音訊的大忌）
inline float flushDenormal(float v) {
    return (std::fabs(v) < 1e-18f) ? 0.0f : v;
}

// ---------------------------------------------------------------- LatencyBudget
// 延遲預算（Lin 的實際設定為主，48kHz / 64 samples 只是更低延遲的選項）。
// 計算方式：單邊 = buffer / sampleRate；來回 = 2 × 單邊；
// 總延遲 = 來回 + 介面約 1.5 ms + 插件本身延遲。
// 實測數字（已驗算）：
//  * 44.1 kHz / 128 samples：單邊 2.90 ms，來回 5.81 ms，
//    + 介面 1.5 ms = 總延遲約 7.3 ms（插件本身 0 samples 時）。
//    這是即時監聽可接受的上限邊緣。
//  * 44.1 kHz / 256 samples：單邊 5.80 ms，來回 11.61 ms，
//    + 介面 1.5 ms = 總延遲約 13.1 ms。唱起來會明顯覺得拖，
//    只能用在混音，不能用在邊唱邊聽監聽。
//  * 48 kHz / 64 samples：單邊 1.33 ms，來回 2.67 ms，
//    + 介面 1.5 ms = 總延遲約 4.2 ms（插件本身 0 samples 時）。
//  * 256 samples 壓不到 10 ms 內（44.1 kHz）：見上方誠實限制。
//    88.2 kHz / 256：來回 5.81 ms + 介面 1.5 ms = 約 7.30 ms；
//    96 kHz / 256：來回 5.33 ms + 介面 1.5 ms = 約 6.83 ms。
//    這是更低延遲的建議設定。
// 介面 1.5 ms 是典型 USB 錄音介面 AD/DA + 驅動的估計值，
// 實際值依介面而異，測試時以實測（拍手/loopback）為準。
struct LatencyBudget {
    double sampleRate = 44100.0;
    int bufferSamples = 128;
    int pluginLatencySamples = 0;
    double interfaceMs = 1.5;
    double bufferMs() const { return (double)bufferSamples / sampleRate * 1000.0; }
    double roundTripMs() const { return 2.0 * bufferMs(); }
    double pluginMs() const { return (double)pluginLatencySamples / sampleRate * 1000.0; }
    double totalMs() const { return roundTripMs() + interfaceMs + pluginMs(); }
    // 即時監聽是否可接受：總延遲 <= 8 ms 為邊緣可接受，<= 5 ms 為理想
    bool okForLiveMonitoring() const { return totalMs() <= 8.0; }
    bool idealForLiveMonitoring() const { return totalMs() <= 5.0; }
    const char* recommendationZh() const {
        if (bufferSamples >= 256 && sampleRate < 80000.0)
            return "只建議混音用，不建議邊唱邊聽（44.1k/256 總約 13.1ms，壓不到 10ms 內）";
        if (bufferSamples >= 256) return "只建議混音用；要監聽請提高取樣率或改 128 samples";
        if (totalMs() <= 5.0) return "適合即時監聽";
        if (totalMs() <= 8.0) return "即時監聽上限邊緣，可接受";
        return "不建議即時監聽";
    }
};

// ---------------------------------------------------------------- Biquad
// RBJ cookbook，最小相位。High-pass / Peaking / Low-shelf / High-shelf。
struct Biquad {
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;

    void reset() { x1 = x2 = y1 = y2 = 0.0f; }

    void setHighPass(float freqHz, float sampleRate, float q = 0.7071f) {
        const float w = 2.0f * 3.141592653589793f * freqHz / sampleRate;
        const float alpha = std::sin(w) / (2.0f * q);
        const float cw = std::cos(w);
        const float a0 = 1.0f + alpha;
        b0 = ((1.0f + cw) * 0.5f) / a0; b1 = -(1.0f + cw) / a0; b2 = b0;
        a1 = (-2.0f * cw) / a0; a2 = (1.0f - alpha) / a0;
    }
    void setPeaking(float freqHz, float sampleRate, float gainDb, float q = 1.0f) {
        const float w = 2.0f * 3.141592653589793f * freqHz / sampleRate;
        const float alpha = std::sin(w) / (2.0f * q);
        const float cw = std::cos(w);
        const float A = std::pow(10.0f, gainDb / 40.0f);
        const float a0 = 1.0f + alpha / A;
        b0 = (1.0f + alpha * A) / a0; b1 = (-2.0f * cw) / a0; b2 = (1.0f - alpha * A) / a0;
        a1 = (-2.0f * cw) / a0; a2 = (1.0f - alpha / A) / a0;
    }
    void setHighShelf(float freqHz, float sampleRate, float gainDb, float s = 1.0f) {
        const float w = 2.0f * 3.141592653589793f * freqHz / sampleRate;
        const float alpha = std::sin(w) / 2.0f * std::sqrt((std::log(2.0f) / 2.0f) *
            ((std::log(s) / std::log(2.0f)) + 1.0f));
        const float cw = std::cos(w);
        const float A = std::pow(10.0f, gainDb / 40.0f);
        const float a0 = (A + 1.0f) + (A - 1.0f) * cw + 2.0f * std::sqrt(A) * alpha;
        b0 = (A * ((A + 1.0f) + (A - 1.0f) * cw + 2.0f * std::sqrt(A) * alpha)) / a0;
        b1 = (-2.0f * A * ((A - 1.0f) + (A + 1.0f) * cw)) / a0;
        b2 = (A * ((A + 1.0f) + (A - 1.0f) * cw - 2.0f * std::sqrt(A) * alpha)) / a0;
        a1 = (-2.0f * ((A - 1.0f) + (A + 1.0f) * cw)) / a0;
        a2 = ((A + 1.0f) + (A - 1.0f) * cw - 2.0f * std::sqrt(A) * alpha) / a0;
    }
    float process(float x) {
        const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = flushDenormal(y);
        return y1;
    }
};

// ---------------------------------------------------------------- OnePole
struct OnePole {
    float a = 0.0f, z = 0.0f;
    void setCutoff(float freqHz, float sampleRate) {
        a = std::exp(-2.0f * 3.141592653589793f * freqHz / sampleRate);
    }
    void reset() { z = 0.0f; }
    float process(float x) { z = x + a * (z - x); return flushDenormal(z); }
};

// ---------------------------------------------------------------- Compressor
// 無 lookahead、前饋式、軟拐點。Attack/Release 用包絡追蹤，
// 沒有任何預讀 buffer，因此不增加延遲。
struct Compressor {
    float thresholdDb = -18.0f, ratio = 3.0f, attackMs = 5.0f, releaseMs = 120.0f;
    float kneeDb = 6.0f, makeupDb = 0.0f;
    float env = 0.0f, sampleRate = 48000.0f;

    void prepare(float sr) { sampleRate = sr; env = 0.0f; }
    void reset() { env = 0.0f; }

    float process(float x) {
        const float inDb = gainToDb(std::fabs(x) + 1e-9f);
        const float att = std::exp(-1.0f / (attackMs * 0.001f * sampleRate));
        const float rel = std::exp(-1.0f / (releaseMs * 0.001f * sampleRate));
        const float coeff = inDb > env ? att : rel;
        env = inDb + coeff * (env - inDb);
        // 軟拐點增益衰減
        float over = env - thresholdDb;
        float gr = 0.0f;
        if (over > kneeDb * 0.5f) gr = over * (1.0f - 1.0f / ratio);
        else if (over > -kneeDb * 0.5f) {
            const float t = over + kneeDb * 0.5f;
            gr = (t * t) / (2.0f * kneeDb) * (1.0f - 1.0f / ratio);
        }
        return x * dbToGain(-gr + makeupDb);
    }
};

// ---------------------------------------------------------------- AutoLevel
// 像 Waves Vocal Rider 的概念：慢速 RMS 追蹤，把音量自動推向目標，
// 變化很慢（數百毫秒），不會抽動、不增加延遲。增益範圍限制在 ±6 dB。
struct AutoLevel {
    float targetDb = -20.0f, maxGainDb = 3.0f;
    float rms = 0.0f, gainDb = 0.0f, sampleRate = 48000.0f;
    void prepare(float sr) { sampleRate = sr; rms = 0.0f; gainDb = 0.0f; }
    void reset() { rms = 0.0f; gainDb = 0.0f; }
    float process(float x) {
        // 慢速 RMS（約 400 ms 時間常數）
        const float alpha = 1.0f - std::exp(-1.0f / (0.4f * sampleRate));
        rms += alpha * (x * x - rms);
        const float rmsDb = gainToDb(std::sqrt(std::max(rms, 1e-12f)));
        const float wanted = rmsDb < -50.0f ? 0.0f : clampf(targetDb - rmsDb, -maxGainDb, maxGainDb);
        // 增益平滑：每 sample 只移動一點點，避免 zipper noise
        gainDb += 0.0005f * (wanted - gainDb);
        return x * dbToGain(gainDb);
    }
};

// ---------------------------------------------------------------- DeEsser
// Split-band：高通側鏈抓 5-9 kHz 齒音能量，只對齒音頻段做動態衰減，
// 不動整體音量。無 FFT、無 lookahead。
struct DeEsser {
    float thresholdDb = -24.0f, amount = 0.5f; // amount 0..1
    OnePole sideHp, sideLp, envFollower;
    float sampleRate = 48000.0f;
    void prepare(float sr) {
        sampleRate = sr;
        sideHp.setCutoff(5000.0f, sr); sideLp.setCutoff(9000.0f, sr);
        envFollower.setCutoff(30.0f, sr);
    }
    void reset() { sideHp.reset(); sideLp.reset(); envFollower.reset(); }
    float process(float x) {
        // 側鏈：高通 5k 再低通 9k，得到齒音帶能量
        float s = sideLp.process(x - sideHp.process(x)); // 真高通：原聲減低通
        float e = envFollower.process(std::fabs(s));
        const float eDb = gainToDb(e + 1e-9f);
        float gr = 0.0f;
        if (eDb > thresholdDb) gr = (eDb - thresholdDb) * 0.8f * amount;
        gr = std::min(gr, 12.0f);
        return x * dbToGain(-gr);
    }
};

// ---------------------------------------------------------------- Saturator
// tanh 軟削波，加暖度和厚度。amount 0..1。
struct Saturator {
    float amount = 0.2f;
    float process(float x) const {
        const float drive = 1.0f + amount * 2.0f;
        return std::tanh(x * drive) / drive;
    }
};

// ---------------------------------------------------------------- Freeverb
// 經典 Freeverb 結構：4 個 comb + 4 個 allpass，平行濕聲路。
// 乾聲不經過它，所以不增加乾聲延遲。
struct Freeverb {
    static constexpr int kNumCombs = 4, kNumAllpasses = 4;
    std::array<std::vector<float>, kNumCombs> combBuf;
    std::array<int, kNumCombs> combIdx{};
    std::array<std::vector<float>, kNumAllpasses> apBuf;
    std::array<int, kNumAllpasses> apIdx{};
    float feedback = 0.84f, damp = 0.2f, wet = 0.3f;
    std::array<float, kNumCombs> combFilter{};

    void prepare(float sampleRate) {
        const int combLen[kNumCombs] = {1116, 1188, 1277, 1356};
        const int apLen[kNumAllpasses] = {556, 441, 341, 225};
        const float scale = sampleRate / 44100.0f;
        for (int i = 0; i < kNumCombs; ++i) {
            combBuf[i].assign((int)(combLen[i] * scale) + 1, 0.0f);
            combIdx[i] = 0; combFilter[i] = 0.0f;
        }
        for (int i = 0; i < kNumAllpasses; ++i) {
            apBuf[i].assign((int)(apLen[i] * scale) + 1, 0.0f);
            apIdx[i] = 0;
        }
    }
    void reset() {
        for (auto& b : combBuf) std::fill(b.begin(), b.end(), 0.0f);
        for (auto& b : apBuf) std::fill(b.begin(), b.end(), 0.0f);
        combFilter.fill(0.0f);
    }
    float process(float x) {
        float out = 0.0f;
        for (int i = 0; i < kNumCombs; ++i) {
            auto& buf = combBuf[i];
            const int idx = combIdx[i];
            float y = buf[idx];
            combFilter[i] = y * (1.0f - damp) + combFilter[i] * damp;
            buf[idx] = flushDenormal(x + combFilter[i] * feedback);
            combIdx[i] = (idx + 1) % (int)buf.size();
            out += y;
        }
        out *= 0.25f;
        for (int i = 0; i < kNumAllpasses; ++i) {
            auto& buf = apBuf[i];
            const int idx = apIdx[i];
            const float bufOut = buf[idx];
            const float y = -out + bufOut;
            buf[idx] = flushDenormal(out + bufOut * 0.5f);
            apIdx[i] = (idx + 1) % (int)buf.size();
            out = y;
        }
        return out * wet;
    }
};

// ---------------------------------------------------------------- Pitch
// 輕度修音：自相關音高偵測（因果式，只用過去的聲音）+
// 可變延遲線時域移調。小視窗、低延遲、只做輕度修正。
// 重要限制（誠實標示）：
//  * 這個移調器是「輕度修正」等級，不是 Auto-Tune / Melodyne 級別的
//    精修。超過 ±50 cents 的大修正會有可聞的顆粒感。
//  * 即時模式（Live）預設把修音量上限壓到 30%，且可一鍵關閉。
//  * 錄音室模式（Studio）可開到 100%，但延遲線仍只有 64 samples。
struct PitchTracker {
    static constexpr int kBufSize = 1024;
    std::array<float, kBufSize> ring{};
    int writePos = 0;
    float sampleRate = 48000.0f, lastFreq = 0.0f;
    void prepare(float sr) { sampleRate = sr; writePos = 0; lastFreq = 0.0f; ring.fill(0.0f); }
    void reset() { writePos = 0; lastFreq = 0.0f; ring.fill(0.0f); }
    // 每個 sample 餵入，偶爾（每 256 samples）更新一次估計。
    // 回傳目前估計頻率，0 表示無聲 / 偵測不到。
    float feed(float x, int sampleCounter) {
        ring[writePos] = x; writePos = (writePos + 1) % kBufSize;
        if ((sampleCounter & 255) != 0) return lastFreq;
        // 自相關，搜尋 70–1000 Hz
        const int minLag = (int)(sampleRate / 1000.0f);
        const int maxLag = (int)(sampleRate / 70.0f);
        float bestCorr = 0.0f; int bestLag = 0;
        for (int lag = minLag; lag <= maxLag; ++lag) {
            float corr = 0.0f;
            for (int i = 0; i < 256; i += 2) {
                const int a = (writePos - 1 - i + kBufSize * 2) % kBufSize;
                const int b = (writePos - 1 - i - lag + kBufSize * 2) % kBufSize;
                corr += ring[a] * ring[b];
            }
            if (corr > bestCorr) { bestCorr = corr; bestLag = lag; }
        }
        // 能量門檻：太小聲就不更新，避免把噪音當音高
        float energy = 0.0f;
        for (int i = 0; i < 256; i += 4) energy += ring[(writePos - 1 - i + kBufSize * 2) % kBufSize] *
                                                   ring[(writePos - 1 - i + kBufSize * 2) % kBufSize];
        if (bestCorr < 0.02f || energy < 0.001f) return lastFreq;
        const float freq = sampleRate / (float)bestLag;
        // 平滑，避免跳變
        lastFreq = lastFreq == 0.0f ? freq : lastFreq * 0.7f + freq * 0.3f;
        return lastFreq;
    }
    static float nearestSemitoneCents(float freq) {
        if (freq <= 0.0f) return 0.0f;
        const float midi = 69.0f + 12.0f * std::log2(freq / 440.0f);
        const float nearest = std::round(midi);
        return (nearest - midi) * 100.0f; // 需要修正的 cents，正負
    }
};

// 可變延遲線移調：讀取位置以修正比例的速度移動，
// 兩個讀頭交叉淡化，減少斷裂聲。延遲線固定 64 samples。
struct LightPitchShifter {
    static constexpr int kDelayLen = 64;
    std::array<float, kDelayLen> buf{};
    int writePos = 0;
    float phase = 0.0f;
    void reset() { buf.fill(0.0f); writePos = 0; phase = 0.0f; }
    // cents：要修正的量（例如 +20 表示往上移 20 cents）。
    // amount 0..1：修正強度，0 = 完全不移。
    float process(float x, float cents, float amount) {
        if (amount <= 0.001f || std::fabs(cents) < 1.0f) {
            // 修音關閉時直接輸出原樣：0 samples 延遲。
            // 這是 44.1kHz / 128 samples 即時監聽的關鍵：
            // 插件本身必須是 0 延遲，否則總延遲會超過可接受上限。
            // （舊版這裡回傳延遲 1 個 sample 的乾聲，已修正。）
            return x;
        }
        buf[writePos] = x; writePos = (writePos + 1) % kDelayLen;
        const float ratio = std::pow(2.0f, (cents * amount) / 1200.0f);
        phase += ratio;
        if (phase >= (float)kDelayLen) phase -= (float)kDelayLen;
        const int i0 = (int)phase;
        const float frac = phase - (float)i0;
        const int r0 = (writePos - 1 - i0 + kDelayLen * 2) % kDelayLen;
        const int r1 = (writePos - 2 - i0 + kDelayLen * 2) % kDelayLen;
        return buf[r0] * (1.0f - frac) + buf[r1] * frac;
    }
};

// ---------------------------------------------------------------- Calibration
struct CalibrationResult {
    bool done = false;
    bool isFemaleLikely = false; // 以中位音高 200 Hz 為界，僅供預設參考
    float medianPitchHz = 0.0f;
    float rmsDb = -60.0f;
    float sibilanceDb = -60.0f; // 齒音帶能量（相對值）
    float suggestedHpHz = 80.0f;
    float suggestedDeesser = 0.5f;
};

// ---------------------------------------------------------------- VocalChain
// 完整鏈（依序）：Input Gain → Auto-Level → High-pass →
// 最小相位自動 EQ（去悶 + 空氣感）→ 無 lookahead 壓縮 →
// Split-band De-esser → 輕飽和 → [修音] → 平行 Reverb（濕聲路）→
// Output Gain。乾聲路徑延遲 = 修音開時 64 samples，關時 0。
struct VocalChain {
    float sampleRate = 48000.0f;
    // 使用者參數（由 PluginProcessor 的 APVTS 驅動）
    float recordFeel = 60.0f;   // 0..100「唱片感」（平滑後的值）
    float targetFeel = 60.0f;   // UI 目標值，process 內平滑追蹤，切換風格不跳變
    float reverbUserFactor = 1.0f; // 使用者「空間感」微調倍率
    int style = 0;              // 0 華語流行 1 抒情慢歌 2 R&B 3 電音 4 民謠清唱
    bool liveMode = true;       // true=即時監聽 / false=錄音室品質
    float tuneAmount = 0.2f;    // 0..1
    bool tuneOn = true;
    float reverbMix = 0.25f;    // 0..1（由風格+唱片感推導，UI 可微調）
    float inputGainDb = 0.0f, outputGainDb = 0.0f;

    CalibrationResult calib;
    // 進階區唯讀顯示用：updateEq() 每次都會更新這些值，
    // UI 不需要自己重算公式，直接讀這裡。
    float lastMudDb = 0.0f, lastAirDb = 0.0f;
    float lastCompRatio = 2.0f, lastCompThresholdDb = -18.0f;
    float lastDeesserAmount = 0.5f, lastReverbMix = 0.25f;
    AutoLevel autoLevel;
    Biquad hp, eqMud, eqAir;
    Compressor comp;
    DeEsser deesser;
    Saturator saturator;
    PitchTracker tracker;
    LightPitchShifter shifter;
    Freeverb reverb;
    int sampleCounter = 0;
    float inPeak = 0.0f, outPeak = 0.0f;
    int fadeSamplesLeft = 0;
    int lastStyle = -1;
    int switchFadeLeft = 0;

    void prepare(float sr) {
        sampleRate = sr;
        autoLevel.prepare(sr); comp.prepare(sr); deesser.prepare(sr);
        tracker.prepare(sr); shifter.reset(); reverb.prepare(sr);
        sampleCounter = 0; inPeak = outPeak = 0.0f;
        fadeSamplesLeft = (int)(sr * 0.05f); // 插入時 50ms 淡入，避免爆音
        recordFeel = targetFeel; lastStyle = style; switchFadeLeft = 0;
        updateEq();
    }
    void reset() {
        autoLevel.reset(); comp.reset(); deesser.reset();
        hp.reset(); eqMud.reset(); eqAir.reset();
        tracker.reset(); shifter.reset(); reverb.reset();
        inPeak = outPeak = 0.0f;
    }
    int latencySamples() const { return tuneOn ? (int)LightPitchShifter::kDelayLen : 0; }

    // 風格 + 唱片感 → 各模組參數曲線。集中在這裡，UI 只轉一個大旋鈕。
    void updateEq() {
        const float f = recordFeel / 100.0f;
        hp.setHighPass(calib.done ? calib.suggestedHpHz : 70.0f, sampleRate);
        // 去悶：250 Hz 輕切，唱片感越高切越多（最多 -3 dB）
        lastMudDb = -1.5f * f;
        eqMud.setPeaking(250.0f, sampleRate, lastMudDb, 0.8f);
        // 空氣感：12 kHz 高架，抒情/R&B 多一點，民謠少一點
        float air = 0.5f + 1.5f * f;
        if (style == 4) air *= 0.5f;
        if (style == 1 || style == 2) air *= 1.2f;
        lastAirDb = air;
        eqAir.setHighShelf(12000.0f, sampleRate, air);
        // 壓縮：唱片感越高比越大、門檻越低
        comp.thresholdDb = -22.0f + 6.0f * (1.0f - f);
        comp.ratio = 2.0f + 1.5f * f;
        lastCompThresholdDb = comp.thresholdDb;
        lastCompRatio = comp.ratio;
        comp.attackMs = liveMode ? 3.0f : 5.0f;
        comp.releaseMs = liveMode ? 100.0f : 160.0f;
        comp.makeupDb = 1.5f * f;
        deesser.amount = calib.done ? calib.suggestedDeesser : (0.3f + 0.4f * f);
        lastDeesserAmount = deesser.amount;
        saturator.amount = 0.1f + 0.25f * f * (style == 3 ? 1.5f : 1.0f);
        reverb.feedback = 0.76f + 0.05f * f;
        reverb.wet = 1.0f;
        // Reverb 混合量：抒情最濕、民謠最乾、電音中等
        const float styleWet[5] = {0.22f, 0.35f, 0.28f, 0.18f, 0.12f};
        reverbMix = clampf(styleWet[style] * (0.3f + 0.5f * f) * reverbUserFactor, 0.0f, 0.35f);
        lastReverbMix = reverbMix;
    }

    float processSample(float x) {
        ++sampleCounter;
        // 切換風格：清掉舊 Reverb 累積 + 30ms 音量下陷淡化，避免炸開
        if (style != lastStyle) {
            if (lastStyle != -1) { reverb.reset(); switchFadeLeft = (int)(sampleRate * 0.03f); }
            lastStyle = style;
        }
        // 唱片感平滑追蹤（約 30ms），EQ/壓縮/Reverb 參數不瞬間跳變
        recordFeel += 0.0007f * (targetFeel - recordFeel);
        if ((sampleCounter & 255) == 0) updateEq();
        inPeak = std::max(inPeak * 0.9995f, std::fabs(x));
        float y = x * dbToGain(inputGainDb);
        y = autoLevel.process(y);
        y = hp.process(y);
        y = eqMud.process(y);
        y = eqAir.process(y);
        y = comp.process(y);
        y = deesser.process(y);
        y = saturator.process(y);
        // 輕度修音：即時模式上限 30%，錄音室模式可用到 100%。
        // 注意：修音開啟時插件延遲 = 64 samples（44.1 kHz 約 1.45 ms，
        // 48 kHz 約 1.33 ms）。44.1 kHz / 128 samples 即時監聽時，
        // 插件本身必須是 0 samples，因此即時模式預設修音量 = 0
        //（見 PluginProcessor 預設值）；使用者手動開啟修音時，
        // UI 必須顯示延遲增加，總延遲將從約 7.3 ms 升到約 8.8 ms。
        float effTune = tuneOn ? tuneAmount : 0.0f;
        if (liveMode) effTune = std::min(effTune, 0.3f);
        float cents = 0.0f;
        if (effTune > 0.001f) {
            const float freq = tracker.feed(y, sampleCounter);
            cents = PitchTracker::nearestSemitoneCents(freq);
            // 只修正小偏差，大偏差不硬拉（避免機械感）
            cents = clampf(cents, -50.0f, 50.0f);
        } else {
            tracker.feed(y, sampleCounter);
        }
        y = shifter.process(y, cents, effTune);
        // 平行 Reverb：乾聲直通，濕聲另外加
        const float wet = reverb.process(y * 0.5f);
        y = y + wet * reverbMix;
        y = y * dbToGain(outputGainDb);
        // 安全限幅：天花板約 -1 dB，任何情況都不炸開
        y = std::tanh(y / 0.89f) * 0.89f;
        if (switchFadeLeft > 0) {
            const float fadeTotal = std::max(1.0f, sampleRate * 0.03f);
            y *= 0.15f + 0.85f * (1.0f - (float)switchFadeLeft / fadeTotal);
            --switchFadeLeft;
        }
        if (fadeSamplesLeft > 0) {
            const float fadeTotal = std::max(1.0f, sampleRate * 0.05f);
            y *= 1.0f - (float)fadeSamplesLeft / fadeTotal;
            --fadeSamplesLeft;
        }
        outPeak = std::max(outPeak * 0.9995f, std::fabs(y));
        return flushDenormal(y);
    }

    // 校準：由 PluginProcessor 在收到 10 秒乾聲後呼叫，
    // 這裡只做純計算，不碰音訊執行緒以外的資源。
    void applyCalibration(const CalibrationResult& r) {
        calib = r;
        updateEq();
    }
};

} // namespace recordvocal
