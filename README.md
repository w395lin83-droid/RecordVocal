# RecordVocal（一鍵唱片人聲）

> **給不會混音的歌手用的 Studio One 插件：掛上就能唱，邊唱邊聽幾乎沒有延遲。**
> 目標用戶：唱歌主播、在 Studio One 錄 Cover / Demo 的素人歌手。
> 產品名稱：RecordVocal，顯示名：一鍵唱片人聲。
> 品牌：**利聲直播專用**（顯示在插件介面左上角，琥珀色粗體 16pt）。

## 目前狀態（2026-12-11，誠實記錄）

- **Windows 優先**：MinGW 交叉編譯已證實行不通（JUCE 8.0.8 明確拒絕 MinGW，
  見 BUILD.md 第 5 節）。Windows 版 `.vst3` 只能用真實 Windows（VS2022）
  或 GitHub Actions（windows-latest + MSVC）編出，本機 Linux VM 產不出來。
  專案已附 `.github/workflows/build.yml`，推到 GitHub 就能在 Actions 下載成品。
- **Mac 之後再做**：macOS VST3 + AU 暫緩，Linux 上拿不到 macOS SDK，編不出來；
  之後用 macOS 實機或 GitHub Actions（見 BUILD.md 第 2.3 節）編。
- **Linux 版不能裝在 Windows / Mac 的 Studio One 上**：`.vst3` 是平台專屬二進位檔，
  Linux 編出來的是 ELF，Windows 要 PE、macOS 要 Mach-O，彼此不能互通。
  Lin 沒有電腦，由助理這邊編出 Windows / Mac 檔案再傳給他，不要叫他自己編。

## 產品一句話

一個大旋鈕「唱片感」0–100，轉一下就自動跑完整條人聲鏈：
自動音量 → High-pass → 自動 EQ → 壓縮 → 去齒音 → 輕飽和 → 輕度修音（可關）→ 平行 Reverb → 輸出。
再選一個風格就好，不用學 EQ 要切幾 Hz。

## 已有功能（本專案已實作）

| 功能 | 說明 |
|---|---|
| 一鍵唱片感 | 大旋鈕 0–100，驅動整條鏈的參數曲線 |
| 5 種風格預設 | 華語流行、抒情慢歌、R&B、電音、民謠清唱 |
| 自動校準 | 按一下、正常唱 10 秒，偵測音高（男女聲傾向）、音量、齒音，存成目前預設 |
| 即時監聽 / 錄音室品質 | 兩種模式切換；即時模式預設修音關閉、壓縮反應更快 |
| Bypass、輸入/輸出音量表 | 一鍵比對原聲，音量表即時顯示 |
| 延遲顯示 | UI 即時顯示插件延遲（samples / ms）與目前設定的總延遲估計 |

## 介面（最簡版，Lin 確認）

第一畫面只能有 6 樣東西，唱歌時不用找、不會按錯（另外左上角固定顯示品牌
「利聲直播專用」，琥珀色粗體 16pt，放在標題「一鍵唱片人聲」上面）：

1. 一個大旋鈕「唱片感」0–100
2. 5 個風格大按鈕（華語流行、抒情慢歌、R&B、電音、民謠清唱），選中的是琥珀黃底黑字，沒選的是深灰底白字
3. 即時監聽開關（大按鈕：開 = 即時監聽，關 = 錄音室品質）
4. Bypass 大按鈕（開的時候紅底白字，一眼看懂現在是原聲）
5. 音量表（輸入 / 輸出兩條大橫條）
6. 延遲顯示（大字，含目前總延遲估計與 44.1 kHz / 128、256 的建議）

進階微調（修音、空間感、輸入/輸出、EQ / 壓縮 / 去齒音 / 空間感數值、自動校準）
全部收進「進階」摺疊區，預設是收起來的，不懂的人不用打開。
黑底白字、字大、按鈕大，對比清楚。**沒有波形、沒有頻譜圖、沒有多餘裝飾。**

## 延遲：誠實標示（最重要）

**嚴格 0 ms 是不可能的。**任何聲音都要經過麥克風 → 轉數位 → 插件運算 → 轉回類比。
本插件的目標是「耳朵聽不出來」，不是謊報 0 ms。

### 延遲怎麼算

總延遲 = DAW 來回（2 × Buffer / 取樣率）+ 錄音介面約 1.5 ms + 插件本身延遲。
介面 1.5 ms 是典型 USB 介面 AD/DA + 驅動的估計值，實際依介面而異，測試以實測為準。

### 實測數字表（插件本身 0 samples 時）

| 設定 | 單邊 | 來回 | 總延遲 | 結論 |
|---|---|---|---|---|
| **44.1 kHz / 128 samples（Lin 的主設定）** | 2.90 ms | 5.81 ms | **約 7.3 ms** | 即時監聽可接受的上限邊緣 |
| **44.1 kHz / 256 samples（Lin 的另一設定）** | 5.80 ms | 11.61 ms | **約 13.1 ms** | **只能混音，不能邊唱邊聽** |
| 48 kHz / 64 samples | 1.33 ms | 2.67 ms | **約 4.2 ms** | 更低延遲的建議設定，理想值 |
| 88.2 kHz / 256 samples | 2.90 ms | 5.81 ms | **約 7.3 ms** | 可即時監聽 |
| 96 kHz / 256 samples | 2.67 ms | 5.33 ms | **約 6.8 ms** | 可即時監聽 |

修音開啟時，插件本身延遲 = 64 samples（44.1 kHz 約 +1.45 ms，48 kHz 約 +1.33 ms）。
例如 44.1 kHz / 128 samples + 修音，總延遲約 8.8 ms。因此即時模式預設修音關閉。

### 使用者追問：256 samples 有辦法壓在 10 ms 內嗎？

**答案：在 44.1 kHz 下，沒有辦法。不要假裝可以。**

256 samples 在 44.1 kHz 下，單邊已經 5.80 ms，來回 11.61 ms，
再加介面約 1.5 ms，總共約 13.11 ms，已經超過 10 ms。
**插件本身就算 0 samples 也救不了，因為瓶頸是 Buffer，不是插件。**
任何聲稱「256 在 44.1 kHz 也能壓到 10 ms 內」的說法都是錯誤的。

只有三種方法能讓 256 壓在 10 ms 內：

1. **提高取樣率到 88.2 kHz 或 96 kHz**
   88.2 kHz / 256：來回 5.81 ms + 介面 1.5 ms = 約 7.30 ms。
   96 kHz / 256：來回 5.33 ms + 介面 1.5 ms = 約 6.83 ms。
   注意：提高取樣率會增加 CPU 負擔，舊電腦可能跑不動，要實測。
2. **不走 DAW 來回監聽，改用錄音介面硬體 Direct Monitoring 聽乾聲，插件只加濕聲**
   乾聲直接從介面進耳機，幾乎零延遲；Reverb / Delay 這類濕聲由插件平行加上去，
   乾聲不經過 DAW。缺點：聽到的乾聲是未經 EQ / 壓縮的原聲，修飾感只來自濕聲。
3. **監聽時改用 128 samples，256 只留給混音**
   44.1 kHz / 128 samples 總延遲約 7.30 ms，是即時監聽可接受的上限邊緣。
   錄完、要混音時再把 Buffer 調回 256 samples，換取更穩定的運算。

**UI 和本文件都已按以上寫法標示，不會寫「256 在 44.1 kHz 也能壓到 10 ms 內」。**

## 低延遲設計（為什麼插件本身可以是 0 samples）

- 無 lookahead：壓縮、De-esser、Auto-Level 全部因果式，只用已收到的聲音。
- 無線性相位 EQ、無大 FFT：全部最小相位 IIR Biquad / One-Pole。
- 無雲端處理：全部本地運算。
- 音訊執行緒不配置記憶體：所有 buffer 在 `prepare()` 預先配置。
- 乾聲直通：Reverb / Delay 只走平行濕聲路，乾聲不經 Reverb。
- 修音是唯一會增加延遲的模組（64 samples 延遲線），關閉時就是 0 samples。
  即時模式預設修音關閉；開啟時 UI 會顯示延遲增加並警告。

## DSP 鏈（依序）

1. Input Gain / Auto-Level（慢速 RMS，目標 -18 dBFS，±6 dB）
2. High-pass（預設 80 Hz，女聲校準後 100 Hz）
3. 最小相位自動 EQ（250 Hz 去悶、12 kHz 空氣感）
4. 無 lookahead 壓縮（軟拐點）
5. Split-band De-esser（5–9 kHz 側鏈）
6. 輕飽和（tanh）
7. 輕度修音（時域、小視窗、只修正 ±50 cents 內，即時模式上限 30%）
8. 平行演算法 Reverb（Freeverb，濕聲路）
9. Output Gain

## 檔案結構

```text
vocal-plugin/
├── CMakeLists.txt            # JUCE FetchContent 8.0.8 + juce_add_plugin（VST3 / AU）
├── README.md                 # 本文件
├── BUILD.md                  # Windows / macOS 編譯、安裝到 Studio One、延遲測試
├── TEST_PLAN.md              # 測試計畫（含 44.1k/128、256、48k/64 實測表）
├── .gitignore
├── Source/
│   ├── PluginProcessor.h/.cpp  # VST3/AU 進入點、APVTS、校準、延遲回報
│   ├── PluginEditor.h/.cpp     # JUCE GUI：大旋鈕、風格、模式、延遲顯示、音量表
│   ├── Presets.h               # 5 種風格預設
│   └── DSP/DspCore.h           # 純 C++17 DSP 核心（無 JUCE 依賴）+ LatencyBudget
└── tests/
    └── dsp_test.cpp            # DSP 獨立測試（不需要 JUCE）
```

## 快速開始（開發者）

```bash
# 1. 先驗證 DSP 核心（不需要 JUCE，約 3 秒）
g++ -std=c++17 -O2 -I Source tests/dsp_test.cpp -o /tmp/dsp_test && /tmp/dsp_test

# 2. 編譯完整 VST3（需要 JUCE，見 BUILD.md）
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 2
```

## 授權與限制

- 本專案是 Lin 的原創插件專案，DSP 為自行實作的輕量演算法，
  修音為「輕度修正」等級，不是 Auto-Tune / Melodyne 級別的精修。
- 錄製、翻唱與傳播歌曲請遵守當地版權法規。
