cmake_minimum_required(VERSION 3.22)
project(EmxRecon VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)

enable_testing()
add_executable(emx_tests tests/tests.cpp)
add_test(NAME dsp COMMAND emx_tests)

option(EMX_PLUGIN "Build the VST3 plugin" ON)
if(EMX_PLUGIN)
  if(DEFINED JUCE_DIR_LOCAL)
    add_subdirectory(${JUCE_DIR_LOCAL} juce EXCLUDE_FROM_ALL)
  else()
    include(FetchContent)
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(juce)
  endif()
  juce_add_plugin(EmxRecon
    PRODUCT_NAME "EMX Recon" COMPANY_NAME "EmxRecon" PLUGIN_MANUFACTURER_CODE Emxr PLUGIN_CODE Emx1
    FORMATS VST3 IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE VST3_CATEGORIES Instrument Synth)
  target_sources(EmxRecon PRIVATE Source/plugin/Plugin.cpp)
  target_compile_definitions(EmxRecon PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(EmxRecon PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

if(EMX_PLUGIN)
  juce_add_console_app(emx_plugin_test)
  target_sources(emx_plugin_test PRIVATE tests/plugin_test.cpp)
  target_compile_definitions(emx_plugin_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="EMX Recon")
  target_link_libraries(emx_plugin_test PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_dsp)
  add_test(NAME plugin COMMAND emx_plugin_test)
endif()
