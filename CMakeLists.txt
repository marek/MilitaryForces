cmake_minimum_required(VERSION 3.21)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)

project(MilitaryForces VERSION 25.0.0 LANGUAGES C CXX)

set(CLIENT_NAME MilitaryForces)
set(SOURCE_DIR "${CMAKE_SOURCE_DIR}/Military Forces/source/code")

set(MF_SANITIZE "" CACHE STRING "Comma separated list of sanitizers to enable, e.g. address,undefined")
option(MF_WARNINGS "Enable extra compiler warnings" OFF)
option(MF_LTO "Optimise release builds across files; off links faster while developing" ON)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

# link time optimization for release builds
if(MF_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT MF_IPO OUTPUT MF_IPO_WHY LANGUAGES C CXX)
    if(MF_IPO)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    else()
        message(STATUS "No optimisation across files: ${MF_IPO_WHY}")
    endif()
endif()

# the renderers are shared modules that link the internal static libraries (jpeg and the rest)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(utils/arch)
include(compilers/all)
include(platforms/all)
include(libraries/sdl)
include(libraries/zlib)
include(libraries/sodium)
include(libraries/jpeg)
include(libraries/openal)
include(libraries/freetype)
include(libraries/ogg)
include(libraries/vorbis)
include(libraries/opus)
include(symbols)
include(sources)
include(libraries/curl)
include(renderers)
include(client)
include(dedicated)
include(package)
