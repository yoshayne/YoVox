# Offline / unit tests, built as a plain console app using juce::UnitTestRunner.
# Kept separate from the plugin target so tests never need a plugin host to run.
# Links the same JUCE modules as the YoVox plugin target (PluginProcessor.cpp
# includes PluginEditor.h, which needs the GUI modules' headers; the M6 view
# tests also create the editor offscreen, and only put it on screen for the
# optional YOVOX_SNAPSHOT_DIR screenshots).

juce_add_console_app(YoVoxTests
    PRODUCT_NAME "YoVoxTests"
)

target_sources(YoVoxTests
    PRIVATE
        TestMain.cpp
        ProcessorTests.cpp
        MacroEngineTests.cpp
        PitchDetectorTests.cpp
        PitchCorrectorTests.cpp
        PitchShiftQualityTests.cpp
        ToneDynamicsTests.cpp
        ModuleViewTests.cpp
        EffectsTestsM7.cpp
        CleanupTestsM8.cpp
        ExciterTests.cpp
        WidthTestsM9.cpp
        KeyScalePickerTests.cpp
        DynamicEqTestsM10.cpp
        CompStyleTestsM11.cpp
        CharacterTestsM11.cpp
        FxTestsM11.cpp
        ModulePresetTestsM11.cpp
        LookTestsM12.cpp
        PresetAndChainTestsM12.cpp
        PresetAuditionM12.cpp
        LevelTestsM12.cpp
        ../source/PluginProcessor.cpp
        ../source/PluginEditor.cpp
        ../source/dsp/MacroEngine.cpp
        ../source/dsp/AutoLevel.cpp
        ../source/dsp/VocalCleanup.cpp
        ../source/dsp/PitchDetector.cpp
        ../source/dsp/PitchCorrector.cpp
        ../source/dsp/ToneEQ.cpp
        ../source/dsp/Compressor.cpp
        ../source/dsp/DeEsser.cpp
        ../source/dsp/DynamicBand.cpp
        ../source/dsp/Saturator.cpp
        ../source/dsp/Exciter.cpp
        ../source/dsp/Width.cpp
        ../source/dsp/FxModule.cpp
        ../source/dsp/Reverb.cpp
        ../source/dsp/Delay.cpp
        ../source/dsp/Space.cpp
        ../source/dsp/Limiter.cpp
        ../source/ModulePresets.cpp
        ../source/FactoryPresets.cpp
        ../source/PresetManager.cpp
        ../source/ui/ChainStrip.cpp
        ../source/ui/LivePitchDisplay.cpp
        ../source/ui/PitchControls.cpp
        ../source/ui/KeyScalePicker.cpp
        ../source/ui/PitchNoteView.cpp
        ../source/ui/KeyboardWidget.cpp
        ../source/ui/MeterComponents.cpp
        ../source/ui/SpectrumAnalyzer.cpp
        ../source/ui/EqGraph.cpp
        ../source/ui/ModuleQuickViews.cpp
        ../source/ui/ModuleStudioViews.cpp
        ../source/ui/ModulePresetBar.cpp
        ../source/ui/Theme.cpp
        ../source/ui/YoVoxLookAndFeel.cpp
        ../source/ui/PitchOrb.cpp
        ../source/ui/EditorWidgets.cpp
        ../source/ui/MacroFollower.cpp
        ../source/ui/ChainView.cpp
        ../source/ui/PresetBrowser.cpp
)

# Tests only: lets the view tests run the message loop for a few
# milliseconds (MessageManager::runDispatchLoopUntil) so UI timers fire.
# The plugin itself is built without this.
target_compile_definitions(YoVoxTests
    PRIVATE
        JUCE_MODAL_LOOPS_PERMITTED=1
)

target_include_directories(YoVoxTests
    PRIVATE
        ${CMAKE_SOURCE_DIR}/source
)

target_link_libraries(YoVoxTests
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# Windows: keep debug symbols (a .pdb next to the test program; the code
# is still optimised) so a crash prints function names and lines.
# Also a 16 MB main-thread stack (Windows' default is 1 MB; macOS gives
# 8 MB). Each test group is one function that creates many processors
# (about 230 KB each) as local variables, and MSVC reserves room for all
# of them at once: the M12 preset tests needed over 5 MB and overflowed
# the default (exception C00000FD). Tests only; the plugin is unaffected
# (hosts never put the processor on the stack).
if (MSVC)
    target_compile_options(YoVoxTests PRIVATE /Zi /FS)
    target_link_options(YoVoxTests PRIVATE /DEBUG /OPT:REF /OPT:ICF /STACK:16777216)
endif()

add_test(NAME YoVoxTests COMMAND YoVoxTests)
