# BUILD.md — RecordVocal 編譯、安裝與延遲測試

## 0. 先說結論：本機編譯結果（2026-12-11，誠實記錄）

| 項目 | 結果 |
|---|---|
| DSP 核心獨立測試（`tests/dsp_test.cpp`，不需要 JUCE） | ✅ 已通過（見下方） |
| Windows VST3（MinGW 交叉編譯，本機 Linux VM） | ❌ **此路不通**：JUCE 8.0.8 明確拒絕 MinGW（見第 5 節），沒有產出 |
| macOS VST3 + AU | ⏸️ 之後再做：**Windows 優先**，先全力做出 Windows 版，Mac 之後再說 |
| Linux `.vst3` 成品 | ❌ 不能交給 Lin 裝在 Windows / Mac 的 Studio One 上（見下文警告） |
| `.vst3` 成品（任何平台） | ❌ 目前本機還沒有產出，**不要假裝已有** |
| 下一步唯一可行的 Windows 產出管道 | ✅ 第 2.3 節 GitHub Actions（windows-latest + MSVC）或真實 Windows 機器（第 2.1 節） |

> ⚠️ **重要：Linux 版不能直接裝在 Windows / Mac 上。**
> `.vst3` 是平台專屬的二進位檔：Linux 編出來的是 ELF 格式，Windows 要 PE 格式、
> macOS 要 Mach-O 格式，彼此完全不能互通。把 Linux 的 `.vst3` 複製到
> Windows 的 `C:\Program Files\Common Files\VST3\` 或 Mac 的
> `/Library/Audio/Plug-Ins/VST3\`，Studio One 根本掃不到，也打不開。
> 一定要用 Windows 機器（或 MinGW 交叉編譯）產出 Windows 版，
> 用 macOS 機器產出 macOS 版。Lin 沒有電腦，所以由助理這邊編出檔案再傳給他，
> 或用第 2.3 節的 GitHub Actions 在真正的 Windows / macOS 機器上編。

DSP 測試已驗證的數字（`g++ -std=c++17 -O2`，全部通過）：

- 44.1 kHz / 128：總延遲約 7.3 ms；44.1 kHz / 256：約 13.1 ms（壓不到 10 ms 內）
- 88.2 kHz / 256：約 7.30 ms；96 kHz / 256：約 6.83 ms
- 48 kHz / 64：約 4.2 ms；修音開啟插件延遲 64 samples（44.1 kHz +1.45 ms）
- 10 秒處理無 NaN / Inf，靜音輸入輸出趨近 0

## 1. 需求

- CMake ≥ 3.22、C++17 編譯器（Windows：Visual Studio 2022；macOS：Xcode 15+）
- 第一次設定需要網路：CMake 會用 FetchContent 下載 JUCE 8.0.8（約 150 MB）
- Studio One Pro（第三方插件支援；舊版 Artist 可能需確認是否支援第三方插件）
- 測試用錄音介面（建議支援 ASIO / Core Audio、可設 64–256 samples 的介面）

## 2. 編譯（Windows / macOS）

### 2.1 Windows（Visual Studio 2022，官方正規做法）

前置需求：

- Windows 10/11 64-bit
- Visual Studio 2022（Community 免費版即可），安裝時勾選
  「Desktop development with C++」工作負載（含 MSVC v143、Windows 10/11 SDK、CMake）
- CMake ≥ 3.22（可裝獨立版，或用 VS 內建的 CMake）
- Git（FetchContent 要用它下載 JUCE）
- 第一次設定需要網路：CMake 會用 FetchContent 下載 JUCE 8.0.8（約 150 MB）

```powershell
# PowerShell，Visual Studio 2022 已安裝
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j 4
```

產出：`build/RecordVocal_artefacts/Release/VST3/RecordVocal.vst3`

### 2.2 macOS（Xcode，之後再做；Windows 優先）

前置需求：

- macOS 13+，Xcode 15+（從 App Store 安裝，另跑 `xcode-select --install` 裝命令列工具）
- CMake ≥ 3.22、Git
- 第一次設定需要網路（下載 JUCE 8.0.8，約 150 MB）
- 注意：未簽名的插件在 macOS 上第一次載入可能被 Gatekeeper 擋下，
  需在「系統設定 → 隱私權與安全性」允許，或用開發者憑證簽名＋公證（notarize）後再發給使用者

```bash
# Terminal，Xcode 已安裝
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -GXcode
cmake --build build --config Release -j 4
```

產出：`build/RecordVocal_artefacts/Release/VST3/RecordVocal.vst3`
以及 AU：`build/RecordVocal_artefacts/Release/AU/RecordVocal.component`

### 2.3 沒有電腦時的備案：GitHub Actions（Windows + macOS 真機編譯）

本專案已附 `.github/workflows/build.yml`。把專案推到 GitHub 後，
Actions 會在真正的 `windows-latest`（Visual Studio 2022）和
`macos-latest`（Xcode）機器上編譯，產出：

- `RecordVocal-Windows-VST3`：`RecordVocal.vst3`
- `RecordVocal-macOS-VST3` / `RecordVocal-macOS-AU`：`.vst3` / `.component`

從 Actions 頁面下載即可，不需要本機有 Windows / Mac。這是 Lin
（沒有電腦）拿到 Windows 版和 macOS 版最可靠的做法；MinGW
交叉編譯已證實不可行（見第 2.4 節），不要再走那條路。

### 2.4 本機 Linux VM 的 Windows 交叉編譯（MinGW）——已證實此路不通

~~因為 Lin 沒有電腦、Windows 優先，本機 Linux VM 上用 MinGW
`x86_64-w64-mingw32-g++` 交叉編譯 Windows 版（工具鏈檔
`toolchain-mingw.cmake`）~~

**2026-12-11 實測結論：MinGW 編不出來，不要再試。**
JUCE 8.0.8 在 `juce_TargetPlatform.h` 明確 `#error "MinGW is not supported"`，
外加 `memset` 未宣告、`pointer_sized_uint` 精度遺失等一連串不相容錯誤
（完整記錄見第 5 節與 `/tmp/build-win-2.log`）。
Windows 版請走第 2.1 節（真實 Windows + VS2022）或第 2.3 節
（GitHub Actions windows-latest + MSVC）。`toolchain-mingw.cmake` 與
`build-win/` 保留在專案中，僅作為「已試過、不可行」的記錄，不要再用它編譯。

> 注意：本專案 `COPY_AFTER_BUILD` 設為 `FALSE`，不會自動複製到系統插件目錄，
> 請手動按第 3 節安裝，避免誤裝未完成的版本。

只驗證 DSP（不需要 JUCE）：

```bash
g++ -std=c++17 -O2 -I Source tests/dsp_test.cpp -o /tmp/dsp_test && /tmp/dsp_test
# 或用 CMake：cmake -S . -B build && cmake --build build --target dsp_test
```

## 3. 安裝到 Studio One

| 格式 | Windows 路徑 | macOS 路徑 |
|---|---|---|
| VST3 | `C:\Program Files\Common Files\VST3\RecordVocal.vst3` | `/Library/Audio/Plug-Ins/VST3/RecordVocal.vst3` |
| AU（僅 Mac） | 不適用 | `/Library/Audio/Plug-Ins/Components/RecordVocal.component` |

步驟：

1. 把 `.vst3` 複製到上表路徑。
2. 開啟 Studio One → Options（Windows）/ Preferences（Mac）→ Locations → VST Plug-Ins，
   確認 VST3 路徑已列出，重新啟動 Studio One 讓它掃描。
3. 在一軌人聲軌上掛 RecordVocal，選「即時監聽」模式。
4. 優先用 VST3 版本；Mac 上若同時有 VST3 和 AU，選 VST3。

## 4. 延遲測試（以 Lin 的設定為主）

### 4.1 測試設定表（插件本身 0 samples、修音關閉時）

| 設定 | 單邊 | 來回 | 總延遲估計 | 預期結論 |
|---|---|---|---|---|
| 44.1 kHz / 128 samples | 2.90 ms | 5.81 ms | 約 7.3 ms | 即時監聽上限邊緣，可接受 |
| 44.1 kHz / 256 samples | 5.80 ms | 11.61 ms | 約 13.1 ms | 只能混音，不能邊唱邊聽 |
| 48 kHz / 64 samples | 1.33 ms | 2.67 ms | 約 4.2 ms | 理想，適合即時監聽 |
| 88.2 kHz / 256 samples | 2.90 ms | 5.81 ms | 約 7.3 ms | 可即時監聽 |
| 96 kHz / 256 samples | 2.67 ms | 5.33 ms | 約 6.8 ms | 可即時監聽 |

修音開啟時，總延遲再加 64 samples（44.1 kHz +1.45 ms，48 kHz +1.33 ms）。

### 4.2 256 samples 壓不到 10 ms 內（誠實說明）

在 44.1 kHz 下，256 samples 來回已經 11.61 ms，加介面 1.5 ms 是 13.11 ms，
**插件本身就算 0 samples 也救不了，瓶頸是 Buffer，不是插件。**
只有三種方法能讓 256 壓在 10 ms 內：

1. 提高取樣率到 88.2 kHz（總約 7.30 ms）或 96 kHz（總約 6.83 ms）。
2. 不走 DAW 來回監聽，改用錄音介面硬體 Direct Monitoring 聽乾聲，插件只加濕聲。
3. 監聽時改用 128 samples（44.1 kHz 總約 7.30 ms），256 只留給混音。

測試時請不要把 44.1 kHz / 256 samples 的結果寫成「<10 ms」，那是錯誤的。

### 4.3 實測方法

1. Studio One 設定取樣率與 Buffer（先測 44.1 kHz / 128，再測 256）。
2. 掛上 RecordVocal，UI 會顯示插件延遲與總延遲估計，拍照記錄。
3. 戴耳機唱「啊—」並拍一下手，感覺聲音有沒有拖；再請另一人聽監聽輸出。
4. 開啟修音，記錄總延遲變化（應增加約 1.45 ms @44.1 kHz），確認 UI 有警告。
5. 若要精確量測：用 loopback 線把輸出接回輸入，錄一軌拍手聲，量測輸入與輸出波形的時間差，
   與上表估計值比對（誤差應在 ±1 ms 內，超出請檢查介面驅動與 Buffer 設定）。

## 5. 本機遇到的問題（Linux VM，2026-12-11）

本機是 Linux VM（Ubuntu 24.04、g++ 13、CMake 3.28、4 核心、可用記憶體約 500 MB–1 GB），
嘗試完整 JUCE 編譯時遇到以下問題，**因此未產出 `.vst3`，以下如實記錄**：

- 第一次 `cmake -S . -B build`（耗時約 4.7 分鐘，JUCE 8.0.8 已成功下載到
  `build/_deps/juce-src`）在設定 juceaide 時失敗，確切錯誤：
  `juce_gui_basics.h:361: fatal error: X11/extensions/Xrandr.h: No such file or directory`，
  `Failed to build juceaide`，`CMAKE_EXIT:1`。
  同時 pkg-config 回報缺失：`gl`、`libcurl`、`webkit2gtk-4.0`、`gtk+-x11-3.0`
 （`alsa`、`freetype2`、`fontconfig` 有找到）。
- 本機原本沒有 JUCE、沒有 ninja、沒有 clang++、沒有 JACK、沒有 OpenGL 標頭
  （`/usr/include/GL/gl.h` 缺失），沒有 libcurl 開發檔。
- 已嘗試以 root 權限 `apt-get install` 補裝
  `libxrandr-dev libxinerama-dev libxcursor-dev libxcomposite-dev libxext-dev
  libxrender-dev libgl1-mesa-dev libglu1-mesa-dev libcurl4-openssl-dev
  libjack-jackd2-dev libfreetype6-dev libfontconfig1-dev libasound2-dev
  libwebkit2gtk-4.1-dev libgtk-3-dev ladspa-sdk`（`APT_EXIT:0`，
  `Xrandr.h` 與 `gl.h` 已就位）；重跑設定時改遇
  `juce_graphics.cpp.o.d: No such file or directory`（juceaide 並行編譯的
  依賴檔競態），設定仍失敗。之後一次重試在 FetchContent 重新抓取 JUCE 時
  被中斷，`build/_deps/juce-src` 一度只剩空 `.git`，已將 `build/` 整個刪除，
  改走 Windows 交叉編譯路線。
- **Windows 優先，MinGW 交叉編譯此路不通（2026-12-11 實測定論）**：
  已確認本機有 `x86_64-w64-mingw32-g++`（GCC 13-posix），工具鏈檔
  `toolchain-mingw.cmake` 已就緒，`build-win/` 設定（Configure）確實通過、
  juceaide 也編出來了，但編譯插件本體時失敗，確切原因有三個，全都在
  `/tmp/build-win-2.log`（`BUILD_EXIT:2`，21 個 error）：
  1. **JUCE 8.0.8 明確拒絕 MinGW**：`modules/juce_core/system/juce_TargetPlatform.h:113`
     `#ifdef __MINGW32__ #error "MinGW is not supported. Please use an alternative compiler."`
     ——這是 JUCE 官方的硬性限制，不是缺標頭，改 CMake 設定繞不過去；
     硬改 JUCE 原始碼跳過這行檢查只會換來更多 MinGW 不相容錯誤。
  2. 同一批錯誤還有 `memset was not declared in this scope`
     （`juce_Memory.h:40`、`juce_RenderingHelpers.h:622/630`）與
     `juce_HashMap.h:61: cast from 'const void*' to 'pointer_sized_uint' loses precision`
     ——都是 MinGW 標頭 / 64-bit 指標模型與 JUCE 預期不符造成的，
     在 MSVC 上不會出現。
  3. 順帶抓到一個**真正的程式錯誤**（與 MinGW 無關，在 MSVC 上也會失敗）：
     `PluginProcessor.h` 曾寫 `int getLatencySamples() override`，
     但 JUCE 的 `AudioProcessor::getLatencySamples()` 是
     `int getLatencySamples() const noexcept` 且**不是 virtual**，
     所以 override 不成立。已修正：刪除 override，改由
     `setLatencySamples()` 回報延遲（`.cpp` 早已這樣做），
     Editor 讀 `processor.getLatencySamples()` 時走基底方法即可。
  結論：**不要再用 MinGW 編這個插件。**Windows 版唯一可行的管道是
  第 2.1 節（真實 Windows + Visual Studio 2022）或第 2.3 節
  （GitHub Actions windows-latest + MSVC），兩者都是 JUCE 官方支援的組合。
  另外提醒：`PluginEditor.cpp` 還有一批 `juce::Font(float, int)` 已棄用
  （deprecated）的警告，只影響編譯警告，不會讓編譯失敗，之後可改用 FontOptions。
- **Mac 之後再做**：macOS 交叉編譯（osxcross）需要 Apple 的 macOS SDK，
  本機拿不到、也沒有合法取得管道，Linux 上編不出可用的 macOS `.vst3` / AU。
  Mac 版請用第 2.2 節（macOS 實機）或第 2.3 節（GitHub Actions macos-latest）。

## 6. 疑難排解

- Studio One 找不到插件：確認 `.vst3` 在上表路徑，重新啟動 Studio One，
  檢查 Options → Locations → VST Plug-Ins 是否包含該路徑。
- 聲音拖：先看 UI 總延遲估計；44.1 kHz / 256 samples 本來就會拖，
  請改 128 samples 或按第 4.2 節的三種方法處理，不要只調插件。
- 修音一開就拖：正常，修音會加 64 samples；即時監聽請關閉修音。
- 破音 / 爆音：把 Input Gain 調低，或把「唱片感」調低，檢查輸入音量表是否長期爆紅。
