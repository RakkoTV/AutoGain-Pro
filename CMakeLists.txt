cmake_minimum_required(VERSION 3.15)
project(AutoGainPro VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find OBS Studio
if(NOT DEFINED LIBOBS_INCLUDE_DIR)
    set(LIBOBS_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/../../obs-studio/libobs" CACHE PATH "libobs include directory")
endif()

if(NOT DEFINED LIBOBS_LIB)
    set(LIBOBS_LIB "${CMAKE_SOURCE_DIR}/../../obs-studio/build/libobs/libobs.so" CACHE PATH "libobs library file")
endif()

# Include directories
include_directories(
    ${LIBOBS_INCLUDE_DIR}
    ${CMAKE_SOURCE_DIR}/src
)

# Source files
set(SOURCES
    src/autogain-pro.cpp
    src/audio-processor.cpp
    src/loudness-meter.cpp
)

set(HEADERS
    src/autogain-pro.hpp
    src/audio-processor.hpp
    src/loudness-meter.hpp
)

# Create shared library
add_library(${PROJECT_NAME} SHARED
    ${SOURCES}
    ${HEADERS}
)

# Link libraries
target_link_libraries(${PROJECT_NAME}
    ${LIBOBS_LIB}
)

# Installation
install(TARGETS ${PROJECT_NAME}
    LIBRARY DESTINATION obs-plugins/64bit
    RUNTIME DESTINATION obs-plugins/64bit
)

# Platform-specific settings
if(WIN32)
    target_link_libraries(${PROJECT_NAME}
        Ws2_32
        Winmm
    )
    set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        SUFFIX ".dll"
    )
elseif(APPLE)
    set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        SUFFIX ".so"
    )
endif()
