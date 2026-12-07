cmake_minimum_required(VERSION 3.22)

project(Otkrivanje VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Statički MSVC runtime: plugin i program rade bez instalacije Visual C++ Redistributable paketa.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Izvorni kod je UTF-8 (hrvatski znakovi u tekstovima sučelja).
if (MSVC)
    add_compile_options(/utf-8)
endif()

option(OTK_BUILD_PLUGIN "Izgradi VST3 plugin, samostalni program i CLI (zahtijeva JUCE)" ON)
option(OTK_BUILD_TESTS "Izgradi testove jezgre" ON)

add_subdirectory(core)

if (OTK_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if (OTK_BUILD_PLUGIN)
    set(OTK_JUCE_DIR "" CACHE PATH "Lokalna kopija JUCE-a (opcionalno). Ako je prazno, JUCE se preuzima automatski.")
    if (OTK_JUCE_DIR)
        add_subdirectory(${OTK_JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG 8.0.9
            GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()

    add_subdirectory(plugin)
    add_subdirectory(cli)
endif()
