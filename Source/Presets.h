// Presets.h — RecordVocal 五種風格預設
// 每個預設只是「唱片感」曲線的起點：預設的唱片感、修音量、
// Reverb 傾向。真正的效果曲線在 DspCore::VocalChain::updateEq()。
#pragma once
#include <array>

namespace recordvocal {

struct StylePreset {
    const char* nameZh;       // 顯示名（繁體中文）
    const char* nameEn;
    float defaultFeel;        // 0..100
    float defaultTune;        // 0..1
    float defaultReverb;      // 0..1（僅供 UI 顯示參考，實際由 updateEq 推導）
    const char* descriptionZh;
};

inline const std::array<StylePreset, 5>& stylePresets() {
    static const std::array<StylePreset, 5> kPresets{{
        {"華語流行", "Mandarin Pop", 60.0f, 0.30f, 0.22f,
         "靠前、明亮、穩定的主流流行聲，適合大部分 Cover。"},
        {"抒情慢歌", "Ballad", 55.0f, 0.25f, 0.35f,
         "空間感較大、動態較柔，適合慢歌與情感段落。"},
        {"R&B", "R&B", 65.0f, 0.35f, 0.28f,
         "空氣感與滑順度較高，轉音段落更順。"},
        {"電音", "Electronic", 80.0f, 0.60f, 0.18f,
         "修飾較重、飽和度較高；即時模式下修音仍會被上限壓到 30%。"},
        {"民謠清唱", "Folk", 35.0f, 0.15f, 0.12f,
         "最自然、最乾，幾乎只做清理與穩定，保留原始呼吸感。"},
    }};
    return kPresets;
}

} // namespace recordvocal
