cmake_minimum_required(VERSION 3.22)
project(Lithophone04 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../libs/JUCE" CACHE PATH "JUCE source checkout")
set(juce_commit 654bdbc7a9db0dae90849b44abe91f339e9f0768)
find_package(Git REQUIRED)
execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${JUCE_DIR}" rev-parse HEAD
    OUTPUT_VARIABLE juce_head OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE juce_status)
if(NOT juce_status EQUAL 0 OR NOT juce_head STREQUAL juce_commit)
    message(FATAL_ERROR "Set JUCE_DIR to a JUCE 9.0.6 checkout at ${juce_commit}")
endif()
add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/juce")

set(plugin_formats VST3 Standalone)
if(APPLE)
    list(APPEND plugin_formats AU)
endif()

juce_add_plugin(Lithophone04
    COMPANY_NAME "Gantry"
    BUNDLE_ID audio.gantry.lithophone04
    PLUGIN_MANUFACTURER_CODE Gntr
    PLUGIN_CODE Lt04
    PRODUCT_NAME "Lithophone-04 SWARM"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Instrument Synth
    FORMATS ${plugin_formats})

target_sources(Lithophone04 PRIVATE Source/Processor.cpp Source/Swarm.cpp Source/Editor.cpp)
target_compile_definitions(Lithophone04 PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Lithophone04 PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

include(CTest)
if(BUILD_TESTING)
    add_executable(SwarmVerify Tests/Verify.cpp)
    target_include_directories(SwarmVerify PRIVATE Source "${JUCE_DIR}/modules")
    target_compile_definitions(SwarmVerify PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1)
    target_link_libraries(SwarmVerify PRIVATE Lithophone04)
    add_test(NAME swarm-audio COMMAND SwarmVerify)
endif()
