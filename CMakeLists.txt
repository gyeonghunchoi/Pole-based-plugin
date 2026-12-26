cmake_minimum_required(VERSION 3.22)
project(CEFilter VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Static runtime: the plugin runs on a PC that has no Visual C++ redistributable installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Point CEFILTER_JUCE_DIR at an existing JUCE checkout to skip the download.
set(CEFILTER_JUCE_DIR "" CACHE PATH "Path to JUCE 9 (downloaded if empty)")
if(CEFILTER_JUCE_DIR)
  add_subdirectory("${CEFILTER_JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(CEFilter
  PRODUCT_NAME "CEFilter"
  COMPANY_NAME "CEFilter"
  BUNDLE_ID com.cefilter.cefilter
  PLUGIN_MANUFACTURER_CODE Cefl
  PLUGIN_CODE Cef1
  FORMATS VST3 Standalone
  VST3_CATEGORIES Fx Filter
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  NEEDS_WEB_BROWSER FALSE
  NEEDS_CURL TRUE
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png"
  ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon_small.png"
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "CEFilter filters the sound of your audio input.")

juce_add_binary_data(CEFilterResources SOURCES
  resources/CEFilterSans-Regular.ttf
  resources/CEFilterSans-SemiBold.ttf)

set(CEFILTER_SOURCES
  src/Parameters.cpp
  src/PluginProcessor.cpp
  src/ai/AiClient.cpp
  src/ai/KeyVault.cpp
  src/ai/Proposal.cpp
  src/midi/MidiPlayer.cpp
  src/ui/AiPanel.cpp
  src/ui/FilterGuide.cpp
  src/ui/OscillatorPanel.cpp
  src/ui/Plots.cpp
  src/ui/PluginEditor.cpp
  src/ui/PolePlane.cpp
  src/ui/Theme.cpp)

set(CEFILTER_DEFINITIONS
  CEFILTER_VERSION="${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}"
  JUCE_WEB_BROWSER=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)

target_sources(CEFilter PRIVATE ${CEFILTER_SOURCES})
target_compile_definitions(CEFilter PUBLIC ${CEFILTER_DEFINITIONS})
target_compile_options(CEFilter PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_link_libraries(CEFilter
  PRIVATE CEFilterResources juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

enable_testing()

add_executable(dsp_tests tests/DspTests.cpp)
target_include_directories(dsp_tests PRIVATE src)
add_test(NAME dsp COMMAND dsp_tests)

juce_add_console_app(plugin_tests PRODUCT_NAME "plugin_tests" NEEDS_CURL TRUE)
target_sources(plugin_tests PRIVATE tests/PluginTests.cpp ${CEFILTER_SOURCES})
target_include_directories(plugin_tests PRIVATE src)
target_compile_definitions(plugin_tests PRIVATE ${CEFILTER_DEFINITIONS} JucePlugin_Name="CEFilter" JUCE_MODAL_LOOPS_PERMITTED=1)
target_compile_options(plugin_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_link_libraries(plugin_tests
  PRIVATE CEFilterResources juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
add_test(NAME plugin COMMAND plugin_tests)
