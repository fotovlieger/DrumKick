cmake_minimum_required(VERSION 3.22)
project(DrumKickAndroid LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW TRUE
)
FetchContent_Populate(JUCE)
set(JUCE_DIR "${juce_SOURCE_DIR}")
include("${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/patch_juce_file_sort.cmake")

# Projucer-style standalone Android build: compiles JUCE module unity files directly,
# avoiding the host juceaide step in JUCE's desktop CMake entry point.
set(JUCE_MODULES
    juce_core
    juce_events
    juce_graphics
    juce_gui_basics
    juce_gui_extra
    juce_data_structures
    juce_audio_basics
    juce_audio_formats
    juce_audio_processors_headless
    juce_audio_processors
    juce_audio_devices
    juce_audio_utils
)

set(JUCE_SOURCES)
set(JUCE_MODULE_DEFS)
foreach(module IN LISTS JUCE_MODULES)
    file(GLOB module_sources CONFIGURE_DEPENDS
        "${JUCE_DIR}/modules/${module}/${module}*.cpp"
        "${JUCE_DIR}/modules/${module}/${module}*.c")
    list(APPEND JUCE_SOURCES ${module_sources})
    list(APPEND JUCE_MODULE_DEFS "JUCE_MODULE_AVAILABLE_${module}=1")
endforeach()

set(GENERATED_JUCE_DIR "${CMAKE_BINARY_DIR}/juce_patched")
patch_juce_file_sort_android("${JUCE_DIR}"
    "${GENERATED_JUCE_DIR}/juce_DirectoryContentsList.cpp"
    "${GENERATED_JUCE_DIR}/juce_gui_basics_5.cpp")
list(REMOVE_ITEM JUCE_SOURCES "${JUCE_DIR}/modules/juce_gui_basics/juce_gui_basics_5.cpp")
list(APPEND JUCE_SOURCES "${GENERATED_JUCE_DIR}/juce_gui_basics_5.cpp")

add_subdirectory("${JUCE_DIR}/modules/juce_audio_devices/native/oboe" oboe)

add_library(cpufeatures STATIC "${ANDROID_NDK}/sources/android/cpufeatures/cpu-features.c")
target_include_directories(cpufeatures PUBLIC "${ANDROID_NDK}/sources/android/cpufeatures")
set_source_files_properties("${ANDROID_NDK}/sources/android/cpufeatures/cpu-features.c"
    PROPERTIES COMPILE_FLAGS "-Wno-sign-conversion -Wno-gnu-statement-expression")

add_library(juce_jni SHARED
    "${CMAKE_CURRENT_SOURCE_DIR}/../../Source/Main.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../Source/HitGraph.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../Source/HitGraphPaint.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../Source/KitEditor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../Source/KitList.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../Source/MainComponent.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../Source/MainComponentAudio.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../Source/MainComponentMidi.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../Source/MidiBridge.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../Source/FileLibrary.cpp"
    ${JUCE_SOURCES}
)

target_include_directories(juce_jni PRIVATE "${JUCE_DIR}/modules" "${JUCE_DIR}/modules/juce_gui_basics")

target_compile_definitions(juce_jni PRIVATE
    JUCE_ANDROID=1
    JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
    JUCE_STANDALONE_APPLICATION=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="DrumKick"
    JUCE_APPLICATION_VERSION_STRING="0.1.101"
    JUCE_DISABLE_JUCE_VERSION_PRINTING=1
    ${JUCE_MODULE_DEFS}
)

target_link_libraries(juce_jni PRIVATE
    oboe
    cpufeatures
    log
    android
)

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_compile_options(juce_jni PRIVATE -O2)
endif()
