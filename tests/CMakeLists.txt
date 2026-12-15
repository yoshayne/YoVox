# Offline / unit tests, built as a plain console app using juce::UnitTestRunner.
# Kept separate from the plugin target so tests never need a plugin host to run.
# Links the same JUCE modules as the YoVox plugin target (PluginProcessor.cpp
# includes PluginEditor.h, which needs the GUI modules' headers even though no
# window is ever created in these tests).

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
        ../source/PluginProcessor.cpp
        ../source/PluginEditor.cpp
        ../source/dsp/MacroEngine.cpp
        ../source/dsp/PitchDetector.cpp
        ../source/dsp/PitchCorrector.cpp
        ../source/ui/ChainStrip.cpp
        ../source/ui/LivePitchDisplay.cpp
        ../source/ui/PitchControls.cpp
        ../source/ui/PitchNoteView.cpp
        ../source/ui/KeyboardWidget.cpp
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

add_test(NAME YoVoxTests COMMAND YoVoxTests)
