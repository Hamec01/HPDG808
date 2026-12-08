cmake_minimum_required(VERSION 3.22)

# HPDG 808: the HPDG bass engine as its own instrument (VST3 + Standalone, Windows x64).
# The version is written only here; Installer/Build-HPDG808.ps1 reads it.
set(HPDG808_VERSION 1.2.0)
project(HPDG808 VERSION ${HPDG808_VERSION})

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(JUCE_TARGET_ARCHITECTURE "x86_64")

# JUCE 8.0.12, vendored in JUCE/
add_subdirectory(JUCE)
include(CTest)

file(GLOB BASS_FACTORY_PATCHES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/Bass808/Factory/BoomBap/*.hpbass"
                                                 "${CMAKE_CURRENT_SOURCE_DIR}/Source/Bass808/Factory/DarkTrap/*.hpbass")
juce_add_binary_data(HPDG808_BassFactoryData NAMESPACE BassFactoryData HEADER_NAME BassFactoryData.h SOURCES ${BASS_FACTORY_PATCHES})

function(hpdg808_add_instrument target product bundle_id code)
    juce_add_plugin(${target}
        VERSION ${HPDG808_VERSION}
        COMPANY_NAME "HamloProd"
        BUNDLE_ID ${bundle_id}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        PLUGIN_MANUFACTURER_CODE BBLB
        PLUGIN_CODE ${code}
        FORMATS ${ARGN}
        VST3_CATEGORIES Instrument Synth
        PRODUCT_NAME "${product}"
    )

    target_sources(${target}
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

    target_include_directories(${target} PRIVATE Source)

    target_compile_definitions(${target}
        PUBLIC
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
            JUCE_DISPLAY_SPLASH_SCREEN=0
    )

    target_link_libraries(${target}
        PRIVATE
            HPDG808_BassFactoryData
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags
    )
endfunction()

hpdg808_add_instrument(HPDG808 "HPDG 808" com.boombaplabs.hpdg808 H808 Standalone VST3)

if (TARGET HPDG808_VST3)
    target_compile_definitions(HPDG808_VST3 PRIVATE JUCE_VST3_CAN_REPLACE_VST2=0)
endif()

option(HPDG808_BUILD_SERUM_IMPORT "Build the separate Windows HPDG 808 Serum Import Standalone" OFF)
if (HPDG808_BUILD_SERUM_IMPORT)
    if (NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "HPDG 808 Serum Import packaging targets Windows x64.")
    endif()
    find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
    hpdg808_add_instrument(HPDG808Serum "HPDG 808 Serum Import" com.boombaplabs.hpdg808.serumimport H8SI Standalone)
    target_compile_definitions(HPDG808Serum PRIVATE HPDG808_SERUM_IMPORT=1)

    set(serum_converter "${CMAKE_CURRENT_SOURCE_DIR}/tools/serum_to_hpdg808.py")
    set(serum_package "${CMAKE_CURRENT_BINARY_DIR}/serum-worker/$<CONFIG>")
    add_custom_command(
        OUTPUT "${serum_package}/dist/serum-import/serum-import.exe"
        COMMAND "${Python3_EXECUTABLE}" -m PyInstaller --noconfirm --onedir
            --name serum-import --distpath "${serum_package}/dist"
            --workpath "${serum_package}/work" --specpath "${serum_package}"
            --copy-metadata cbor2 --copy-metadata zstandard "${serum_converter}"
        DEPENDS "${serum_converter}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/requirements-serum.txt"
        VERBATIM
    )
    add_custom_target(HPDG808Serum_Converter
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${serum_package}/dist/serum-import"
            "$<TARGET_FILE_DIR:HPDG808Serum_Standalone>/serum-import"
        DEPENDS "${serum_package}/dist/serum-import/serum-import.exe"
        VERBATIM
    )
    add_dependencies(HPDG808Serum_Standalone HPDG808Serum_Converter)
endif()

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
    add_test(NAME HPDG808_Wavetable COMMAND HPDG_Bass808Snapshot --wavetable-check)
    add_test(NAME HPDG808_OwnerEngine COMMAND HPDG_Bass808Snapshot --owner-engine-check)
    add_test(NAME HPDG808_OwnerFactory COMMAND HPDG_Bass808Snapshot --owner-factory-check)
    # Bass Architecture 2.0: the Classic sound of every preset stays bit-identical (Tests/golden/classic_v1.tsv)
    add_test(NAME HPDG808_ClassicGolden COMMAND HPDG_Bass808Snapshot
        --golden-check "${CMAKE_SOURCE_DIR}/Tests/golden/classic_v1.tsv")
    set_tests_properties(HPDG808_Memphis HPDG808_PresetBrowser HPDG808_DrawWave HPDG808_SynthTimeline
        HPDG808_AutoGrid HPDG808_OscB HPDG808_ClassicGolden PROPERTIES TIMEOUT 240)
endif()

