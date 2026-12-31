cmake_minimum_required(VERSION 3.22)
project(OculusFusion VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/bigobj /utf-8 /fp:precise)
endif()
set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../JUCE-9.0.7" CACHE PATH "Local JUCE sources")
add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
set(fusion_formats VST3)
if(APPLE)
    list(APPEND fusion_formats AU)
endif()
juce_add_plugin(OculusFusion
    COMPANY_NAME "OCULUS" PLUGIN_MANUFACTURER_CODE Ocul PLUGIN_CODE OcFu
    BUNDLE_ID local.oculus.fusion PRODUCT_NAME "OCULUS Fusion"
    FORMATS ${fusion_formats} COPY_PLUGIN_AFTER_BUILD FALSE NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Fx Dynamics)
juce_add_binary_data(FusionArt NAMESPACE FusionArt HEADER_NAME FusionArt.h SOURCES
    assets/oculus-coin.png
    graphics/fonts/OCULUSDisplay-Bold.ttf graphics/fonts/OCULUSText-Regular.ttf
    graphics/fonts/JetBrainsMono-Regular.ttf)
target_sources(OculusFusion PRIVATE src/Plugin.cpp src/Editor.cpp)
target_compile_definitions(OculusFusion PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(OculusFusion PRIVATE FusionArt juce::juce_audio_processors PUBLIC juce::juce_recommended_config_flags)
target_compile_definitions(OculusFusion_VST3 PRIVATE JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)
if(MSVC)
    target_link_options(OculusFusion_VST3 PRIVATE /Brepro)
endif()


option(FUSION_CHECK "Build the offline plug-in test host" ON)
if(FUSION_CHECK)
    set(with_au FALSE)
    if(APPLE)
        set(with_au TRUE)
    endif()
    juce_add_console_app(FusionCheck PRODUCT_NAME "FusionCheck" PLUGINHOST_AU ${with_au})
    target_sources(FusionCheck PRIVATE Check.cpp)
    target_compile_definitions(FusionCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1)
    target_link_libraries(FusionCheck PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)
endif()
