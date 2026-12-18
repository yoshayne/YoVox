cmake_minimum_required(VERSION 3.22)

# Must be set BEFORE project(): CMake creates CMAKE_OSX_DEPLOYMENT_TARGET as a
# cache variable (defaulting to whatever the installed Xcode/SDK's newest
# macOS is) the moment project() runs. A plain set(... CACHE ...) call after
# that point is a silent no-op, because the cache entry already exists. This
# is exactly what happened in M1: the build silently ended up requiring the
# CI runner's current macOS instead of 11.0 (Big Sur) - see docs/DSP_NOTES.md.
if (NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment target")
endif()

project(YoVox VERSION 0.7.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build a universal (Apple Silicon + Intel) binary" FORCE)
endif()

# Pull JUCE at an exact, verified tag (see docs/VERSIONS.md) so builds are reproducible.
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.7
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(YoVox
    VERSION                    "0.7.0"
    COMPANY_NAME                "R.O. Media Studios"
    BUNDLE_ID                   "com.romediastudios.yovox"
    PLUGIN_MANUFACTURER_CODE    Roms
    PLUGIN_CODE                 Yvx1
    FORMATS                     VST3 AU Standalone
    PRODUCT_NAME                "YoVox"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD     TRUE
    VST3_CATEGORIES             Fx Pitch Shift
    AU_MAIN_TYPE                kAudioUnitType_Effect
)

target_sources(YoVox
    PRIVATE
        source/PluginProcessor.cpp
        source/PluginEditor.cpp
        source/dsp/MacroEngine.cpp
        source/dsp/AutoLevel.cpp
        source/dsp/VocalCleanup.cpp
        source/dsp/PitchDetector.cpp
        source/dsp/PitchCorrector.cpp
        source/dsp/ToneEQ.cpp
        source/dsp/Compressor.cpp
        source/dsp/DeEsser.cpp
        source/dsp/DynamicBand.cpp
        source/dsp/Saturator.cpp
        source/dsp/Exciter.cpp
        source/dsp/Width.cpp
        source/dsp/FxModule.cpp
        source/dsp/Reverb.cpp
        source/dsp/Delay.cpp
        source/dsp/Space.cpp
        source/dsp/Limiter.cpp
        source/ModulePresets.cpp
        source/FactoryPresets.cpp
        source/PresetManager.cpp
        source/ui/ChainStrip.cpp
        source/ui/LivePitchDisplay.cpp
        source/ui/PitchControls.cpp
        source/ui/KeyScalePicker.cpp
        source/ui/PitchNoteView.cpp
        source/ui/KeyboardWidget.cpp
        source/ui/MeterComponents.cpp
        source/ui/SpectrumAnalyzer.cpp
        source/ui/EqGraph.cpp
        source/ui/ModuleQuickViews.cpp
        source/ui/ModuleStudioViews.cpp
        source/ui/ModulePresetBar.cpp
        source/ui/Theme.cpp
        source/ui/YoVoxLookAndFeel.cpp
        source/ui/PitchOrb.cpp
        source/ui/EditorWidgets.cpp
        source/ui/MacroFollower.cpp
        source/ui/ChainView.cpp
        source/ui/PresetBrowser.cpp
)

target_compile_definitions(YoVox
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
)

target_link_libraries(YoVox
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# --- Tests ------------------------------------------------------------------
enable_testing()
add_subdirectory(tests)
