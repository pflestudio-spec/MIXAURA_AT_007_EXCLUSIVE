cmake_minimum_required(VERSION 3.22)
project(MixAuraAutoTune007 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE 8: use -DJUCE_DIR=/caminho/JUCE para uma copia local, senao baixa automaticamente.
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
    FetchContent_MakeAvailable(JUCE)
endif()

# Motor DSP (C++ puro, sem JUCE)
add_library(mixaura_engine STATIC engine/TuneEngine.cpp)
target_include_directories(mixaura_engine PUBLIC engine)
set_target_properties(mixaura_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(mixaura_engine PRIVATE /O2 /fp:fast)
else()
    target_compile_options(mixaura_engine PRIVATE -O3 -ffast-math)
endif()

juce_add_plugin(MixAuraAutoTune007
    COMPANY_NAME "MixAura AudioLab"
    PRODUCT_NAME "Auto-Tune 007"
    PLUGIN_MANUFACTURER_CODE Mxau
    PLUGIN_CODE At07
    FORMATS VST3 Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Pitch Shift
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(MixAuraAutoTune007 PRIVATE plugin/PluginProcessor.cpp plugin/PluginEditor.cpp plugin/LicenseClient.cpp)
target_include_directories(MixAuraAutoTune007 PRIVATE plugin)
target_compile_definitions(MixAuraAutoTune007 PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
if(WIN32)
    target_link_libraries(MixAuraAutoTune007 PRIVATE winhttp)
endif()

target_link_libraries(MixAuraAutoTune007
    PRIVATE mixaura_engine juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Testes offline do motor (sem host)
add_executable(engine_tests tests/EngineTests.cpp)
target_link_libraries(engine_tests PRIVATE mixaura_engine)
