cmake_minimum_required(VERSION 3.22)
project(DrumKick VERSION 0.1.0 LANGUAGES C CXX)

option(DRUMKICK_ENABLE_LTO "Enable link-time optimization in Release builds" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)
include(cmake/patch_juce_file_sort.cmake)
patch_juce_file_sort("${juce_SOURCE_DIR}")

juce_add_gui_app(DrumKick
    PRODUCT_NAME "DrumKick"
    COMPANY_NAME "DrumKick"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
)

target_sources(DrumKick PRIVATE
    Source/Main.cpp
    Source/HitGraph.cpp
    Source/HitGraphPaint.cpp
    Source/KitEditor.cpp
    Source/KitList.cpp
    Source/MainComponent.cpp
    Source/MainComponentAudio.cpp
    Source/MainComponentMidi.cpp
    Source/MidiBridge.cpp
    Source/FileLibrary.cpp
)

target_compile_definitions(DrumKick PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:DrumKick,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="0.1.101"
)

target_link_libraries(DrumKick PRIVATE
    juce::juce_audio_utils
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

if(DRUMKICK_ENABLE_LTO)
    target_link_libraries(DrumKick PUBLIC juce::juce_recommended_lto_flags)
endif()

if(ANDROID)
    # JUCE's Android Java glue (Java.java) loads "libjuce_jni.so".
    set_target_properties(DrumKick PROPERTIES OUTPUT_NAME "juce_jni")
else()
    enable_testing()

    add_executable(DrumKickTest Tests/DrumKickTest.cpp)
    target_include_directories(DrumKickTest PRIVATE Source)
    if(NOT MSVC)
        target_compile_options(DrumKickTest PRIVATE -Wall -Wextra -UNDEBUG)
    endif()
    add_test(NAME DrumKickTest COMMAND DrumKickTest)
endif()
