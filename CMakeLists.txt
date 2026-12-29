cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (IOS OR "${CMAKE_SYSTEM_NAME}" STREQUAL "iOS")
    set(CMAKE_OSX_ARCHITECTURES "arm64")
else()
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")
endif()
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(memory-demon VERSION 0.1.0)

add_library(${PROJECT_NAME} SHARED src/main.cpp)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK is not set")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

if ((IOS OR "${CMAKE_SYSTEM_NAME}" STREQUAL "iOS") AND TARGET GeodeBindings)
    if (EXISTS "$ENV{GEODE_SDK}/loader/include/Geode/fmod/fmod.hpp")
        target_compile_options(GeodeBindings PRIVATE "-include$ENV{GEODE_SDK}/loader/include/Geode/fmod/fmod.hpp")
    elseif (EXISTS "$ENV{GEODE_SDK}/loader/include/Geode/fmod/fmod.h")
        target_compile_options(GeodeBindings PRIVATE "-include$ENV{GEODE_SDK}/loader/include/Geode/fmod/fmod.h")
    endif()
endif()

setup_geode_mod(${PROJECT_NAME})
