cmake_minimum_required(VERSION 3.22)

# HPDG 808: the HPDG bass engine as its own instrument (VST3 + Standalone, Windows x64).
# The version is written only here; Installer/Build-HPDG808.ps1 reads it.
set(HPDG808_VERSION 1.3.0)
project(HPDG808 VERSION ${HPDG808_VERSION})

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(JUCE_TARGET_ARCHITECTURE "x86_64")

# JUCE 8.0.12, vendored in JUCE/
add_subdirectory(JUCE)
include(CTest)

file(GLOB BASS_FACTORY_PATCHES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/Bass808/Factory/BoomBap/*.hpbass"
                                                 "${CMAKE_CURRENT_SOURCE_DIR}/Source/Bass808/Factory/DnB/*.hpbass"
                                                 "${CMAKE_CURRENT_SOURCE_DIR}/Source/Bass808/Factory/Trap/*.hpbass"
                                                 "${CMAKE_CURRENT_SOURCE_DIR}/Source/Bass808/Factory/Techno/*.hpbass")
juce_add_binary_data(HPDG808_BassFactoryData NAMESPACE BassFactoryData HEADER_NAME BassFactoryData.h SOURCES ${BASS_FACTORY_PATCHES})

juce_add_plugin(HPDG808
    VERSION ${HPDG808_VERSION}
    COMPANY_NAME "HamloProd"
    BUNDLE_ID com.boombaplabs.hpdg808
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE BBLB
    PLUGIN_CODE H808
    FORMATS Standalone VST3
    VST3_CATEGORIES Instrument Synth
    PRODUCT_NAME "HPDG 808"
)

if (TARGET HPDG808_VST3)
    target_compile_definitions(HPDG808_VST3 PRIVATE JUCE_VST3_CAN_REPLACE_VST2=0)
endif()

target_sources(HPDG808
    PRIVATE
        Source/Bass808/Bass808Processor.cpp
        Source/Bass808/Bass808Preview.cpp
        Source/Bass808/Bass808Editor.cpp
        Source/Bass808/Bass808Screen.cpp
        Source/Bass808/BassAdvanced.cpp
        Source/Bass808/BassAdvancedParams.cpp
        Source/Bass808/BassWavetable.cpp
        Source/Bass808/BassEngine.cpp
        Source/Bass808/BassDrawWave.cpp
        Source/Bass808/BassSample.cpp
        Source/Bass808/BassSettingsIO.cpp
        Source/Bass808/BassSaturator.cpp
        Source/Bass808/BassMaster.cpp
        Source/Bass808/BassExport.cpp
        Source/Audio/Synth808Voice.cpp
        Source/UI/SketchDrawing.cpp
)

target_include_directories(HPDG808 PRIVATE Source)

target_compile_definitions(HPDG808
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(HPDG808
    PRIVATE
        HPDG808_BassFactoryData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

if (BUILD_TESTING)
    add_executable(HPDG_Bass808Snapshot
        Tests/Bass808Snapshot.cpp
        Tests/Bass808OscBLab.cpp
        Tests/Bass808PresetsLab.cpp
        Tests/Bass808MemphisLab.cpp
        Tests/Bass808Golden.cpp
        Tests/Bass808AdvancedLab.cpp
        Tests/Bass808ArticulationLab.cpp
        Tests/Bass808OwnerLab.cpp
        Tests/Bass808WavetableLab.cpp
        Tests/Bass808WarpLab.cpp
        Tests/Bass808AdvancedSwitchLab.cpp
    )
    target_include_directories(HPDG_Bass808Snapshot PRIVATE Source)
    target_link_libraries(HPDG_Bass808Snapshot
        PRIVATE HPDG808 juce::juce_audio_utils juce::juce_gui_basics juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags
    )
    add_test(NAME HPDG808_PresetBrowser COMMAND HPDG_Bass808Snapshot
        --preset-browser-check "${CMAKE_BINARY_DIR}/checks/preset-browser")
    add_test(NAME HPDG808_DrawWave COMMAND HPDG_Bass808Snapshot
        --draw-check "${CMAKE_BINARY_DIR}/checks/draw-wave")
    add_test(NAME HPDG808_SynthTimeline COMMAND HPDG_Bass808Snapshot
        --timeline-check "${CMAKE_BINARY_DIR}/checks/synth-timeline")
    add_test(NAME HPDG808_AutoGrid COMMAND HPDG_Bass808Snapshot
        --auto-grid-check "${CMAKE_BINARY_DIR}/checks/auto-grid")
    add_test(NAME HPDG808_OscB COMMAND HPDG_Bass808Snapshot
        --osc-b "${CMAKE_BINARY_DIR}/checks/osc-b")
    add_test(NAME HPDG808_Memphis COMMAND HPDG_Bass808Snapshot --memphis-check)
    add_test(NAME HPDG808_Trio COMMAND HPDG_Bass808Snapshot --trio-check)
    add_test(NAME HPDG808_MixControls COMMAND HPDG_Bass808Snapshot --mix-check)
    add_test(NAME HPDG808_PluginLevels COMMAND HPDG_Bass808Snapshot --plugin-levels-check)
    add_test(NAME HPDG808_Wavetable COMMAND HPDG_Bass808Snapshot --wavetable-check)
    add_test(NAME HPDG808_Warp COMMAND HPDG_Bass808Snapshot --warp-check "${CMAKE_BINARY_DIR}/checks/warp")
    add_test(NAME HPDG808_AdvancedSwitch COMMAND HPDG_Bass808Snapshot --advanced-switch-check "${CMAKE_BINARY_DIR}/checks/advanced")
    add_test(NAME HPDG808_OwnerEngine COMMAND HPDG_Bass808Snapshot --owner-engine-check)
    add_test(NAME HPDG808_OwnerFactory COMMAND HPDG_Bass808Snapshot --owner-factory-check)
    # Bass Architecture 2.0: the Classic sound of every preset keeps its level and peak; hash-only drift is listed (Tests/golden/classic_v1.tsv)
    add_test(NAME HPDG808_ClassicGolden COMMAND HPDG_Bass808Snapshot
        --golden-check "${CMAKE_SOURCE_DIR}/Tests/golden/classic_v1.tsv")
    set_tests_properties(HPDG808_Memphis HPDG808_PresetBrowser HPDG808_DrawWave HPDG808_SynthTimeline
        HPDG808_AutoGrid HPDG808_OscB HPDG808_PluginLevels HPDG808_ClassicGolden PROPERTIES TIMEOUT 240)
endif()

