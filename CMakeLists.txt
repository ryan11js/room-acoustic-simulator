cmake_minimum_required(VERSION 3.22)

project(AcousticSpace
    VERSION 0.1.0
    DESCRIPTION "Virtual room auralization: VST3 plugin + Room Designer"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ACOUSTICS_BUILD_TESTS "Build core tests" ON)

# --- JUCE: use a local checkout, never download (see README) -------------------------------
if(NOT DEFINED JUCE_DIR OR NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
    foreach(candidate
            "${CMAKE_SOURCE_DIR}/ThirdParty/JUCE"
            "${CMAKE_SOURCE_DIR}/../formantfilter/ThirdParty/JUCE"
            "${CMAKE_SOURCE_DIR}/../formantfilter/build/vs2022-debug/_deps/juce-src"
            "${CMAKE_SOURCE_DIR}/../formantfilter/build/vs2022-release/_deps/juce-src")
        if(EXISTS "${candidate}/CMakeLists.txt")
            set(JUCE_DIR "${candidate}" CACHE PATH "Local JUCE checkout" FORCE)
            break()
        endif()
    endforeach()
endif()

if(NOT DEFINED JUCE_DIR OR NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE not found. Copy JUCE 8 to ThirdParty/JUCE or pass -DJUCE_DIR=...")
endif()

message(STATUS "Using JUCE from: ${JUCE_DIR}")
add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")

# --- Pure C++ physics core (no JUCE) ------------------------------------------------------
add_subdirectory(core)

# --- Shared JUCE modules (compiled into each JUCE target that links them) -----------------
juce_add_module("${CMAKE_SOURCE_DIR}/modules/acoustic_model")
juce_add_module("${CMAKE_SOURCE_DIR}/modules/acoustic_ui")
target_link_libraries(acoustic_model INTERFACE RoomCore)

set(ACOUSTICS_COMMON_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_USE_MP3AUDIOFORMAT=1)

foreach(sub plugin designer tools)
    if(EXISTS "${CMAKE_SOURCE_DIR}/${sub}/CMakeLists.txt")
        add_subdirectory(${sub})
    endif()
endforeach()

if(ACOUSTICS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
