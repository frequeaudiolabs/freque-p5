cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
project(Prophet5Mini VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_C_STANDARD 11)
if(EXISTS ${CMAKE_SOURCE_DIR}/JUCE/CMakeLists.txt)
  add_subdirectory(JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

set(P5_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND P5_FORMATS AU)
endif()
juce_add_plugin(Prophet5Mini
  COMPANY_NAME "Freque Audio Labs" PLUGIN_MANUFACTURER_CODE Frqe PLUGIN_CODE Fp5m
  BUNDLE_ID com.frequeaudiolabs.freque-p5
  FORMATS ${P5_FORMATS}
  IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  PRODUCT_NAME "Freque-p5"
  AU_MAIN_TYPE kAudioUnitType_MusicDevice
  COPY_PLUGIN_AFTER_BUILD FALSE)

# 本物のCエンジンを、16個の「枠」として別々にコンパイルする（Cの中が static 変数だらけで、1個しか動かせないため）
set(P5_SLOT_SRCS "")
foreach(i RANGE 0 15)
  set(f ${CMAKE_BINARY_DIR}/slots/P5Slot${i}.c)
  file(WRITE ${f} "#define P5SLOT ${i}\n#include \"P5Core.c\"\n")
  list(APPEND P5_SLOT_SRCS ${f})
endforeach()
set_source_files_properties(${P5_SLOT_SRCS} PROPERTIES COMPILE_OPTIONS "-ffp-contract=off;-w")

target_sources(Prophet5Mini PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp ${P5_SLOT_SRCS})
target_include_directories(Prophet5Mini PRIVATE Source third_party third_party/melodee)
target_compile_definitions(Prophet5Mini PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0)
target_link_libraries(Prophet5Mini PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)

# 試験用（画面なしで動かして、本物のC版と数字を比べる）
option(P5_BUILD_TESTS "build tests" ON)
if(P5_BUILD_TESTS)
  juce_add_console_app(ProcTest PRODUCT_NAME "ProcTest")
  target_sources(ProcTest PRIVATE tests/ProcTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp ${P5_SLOT_SRCS})
  target_include_directories(ProcTest PRIVATE Source third_party third_party/melodee)
  target_compile_definitions(ProcTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=0)
  target_link_libraries(ProcTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
