cmake_minimum_required(VERSION 3.22)
project(RecordVocal VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# 音訊執行緒不允許例外 / RTTI 帶來的額外成本，JUCE 插件慣用設定
set(CMAKE_CXX_EXTENSIONS OFF)

option(RECORDVOCAL_BUILD_TESTS "Build the standalone DSP test (no JUCE needed)" ON)

# ---------------------------------------------------------------- JUCE
# 用 FetchContent 取得 JUCE 8.0.8（固定版本，避免上游改版破壞編譯）。
# 第一次設定時需要網路，會下載約 150 MB。
# 若本機已有 JUCE，可改用 -DJUCE_DIR=<本機 JUCE 路徑> 並把下面
# FetchContent 區塊換成 add_subdirectory(${JUCE_DIR})。
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.8
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------- 插件
juce_add_plugin(RecordVocal
    COMPANY_NAME "Lin Studio"
    BUNDLE_ID "com.linstudio.recordvocal"
    PLUGIN_NAME "RecordVocal"
    # 顯示名：一鍵唱片人聲（在 Studio One 插件列表中看到的名字是
    # PLUGIN_NAME；中文顯示名寫在 README 與 UI 標題，DAW 列表用英文
    # 名稱可避免舊版宿主編碼問題）
    PLUGIN_MANUFACTURER_CODE "Lins"
    PLUGIN_CODE "Rvcl"
    FORMATS VST3 AU
    PRODUCT_NAME "RecordVocal"
    DESCRIPTION "一鍵唱片人聲：邊唱邊聽、幾乎沒有延遲的自動人聲修飾插件"
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_AFTER_BUILD FALSE
    VST3_CATEGORIES "Fx" "Vocal"
    AU_MAIN_TYPE "kAudioUnitType_Effect"
)

target_sources(RecordVocal PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/DSP/DspCore.h
    Source/Presets.h
)

target_compile_definitions(RecordVocal PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

# MinGW 交叉編譯：JUCE 的 juce_RenderingHelpers.h 會用未限定的 memset，
# 但兩階段查找只認範本定義點之前已宣告的 ::memset。
# 只在 PluginProcessor.h 加 <string.h> 不夠，因為 JUCE 模組的 .cpp
# 不經過 PluginProcessor.h。強制每個 TU 最先引入 <string.h> 才能修好。
if(MINGW)
    target_compile_options(RecordVocal PRIVATE -include string.h -include cstring)
endif()

target_link_libraries(RecordVocal PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_dsp
    juce::juce_gui_basics
)

# ---------------------------------------------------------------- DSP 獨立測試（不需要 JUCE，可在本機先驗證 DSP）
if(RECORDVOCAL_BUILD_TESTS)
    add_executable(dsp_test tests/dsp_test.cpp)
    target_include_directories(dsp_test PRIVATE Source)
    # -Wall / -Wextra 是 GCC/Clang 的寫法，MSVC 不認，會報 D8021
    # invalid numeric argument '/Wextra'，所以只在非 MSVC 才加。
    if(NOT MSVC)
        target_compile_options(dsp_test PRIVATE -Wall -Wextra)
    endif()
if(MSVC)
    target_compile_options(RecordVocal PRIVATE /utf-8)
endif()
endif()
