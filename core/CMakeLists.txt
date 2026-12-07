add_library(otk_core STATIC
    src/Analyzer.cpp
    src/FFT.cpp
    src/KeyDetector.cpp
    src/KeyNotation.cpp
    src/Resampler.cpp
    src/TempoDetector.cpp
)

target_include_directories(otk_core
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_compile_features(otk_core PUBLIC cxx_std_17)
set_target_properties(otk_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

if (MSVC)
    target_compile_options(otk_core PRIVATE /W3 /fp:fast)
else()
    target_compile_options(otk_core PRIVATE -Wall -Wextra)
endif()
