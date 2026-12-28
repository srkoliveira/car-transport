cmake_minimum_required(VERSION 3.21)
project(CarTransport CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "ViceHook plugins are x64 only")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # no VC++ redist needed

# The ViceHook SDK this mod is built with. It must be the same version as the installed
# ViceHook.dll, or older (now 0.27.0).
set(VICEHOOK_SDK "${CMAKE_SOURCE_DIR}/sdk/vicehook-0.27.0" CACHE PATH "ViceHook SDK folder (inc/ and lib/)")

# Kerosene's addon interface: a single header, so the mod has its page in the Kerosene menu.
set(KEROSENE_ADDON "${CMAKE_SOURCE_DIR}/sdk/kerosene-addon-1.3" CACHE PATH "Folder with kerosene_addon.h")

# The development build: also has the Tests and Debug pages. In build/Release.
add_library(CarTransportDev SHARED src/plugin.cpp)
set_target_properties(CarTransportDev PROPERTIES SUFFIX ".asi" OUTPUT_NAME "CarTransport")
target_include_directories(CarTransportDev PRIVATE "${VICEHOOK_SDK}/inc" "${KEROSENE_ADDON}")
target_link_libraries(CarTransportDev PRIVATE "${VICEHOOK_SDK}/lib/ViceHook.lib")
target_compile_definitions(CarTransportDev PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(CarTransportDev PRIVATE /W4 /WX /utf-8)

# The public build: the same source without the Tests and Debug pages. In build/public/Release.
add_library(CarTransportPublic SHARED src/plugin.cpp)
set_target_properties(CarTransportPublic PROPERTIES SUFFIX ".asi" OUTPUT_NAME "CarTransport"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/public" ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/public")
target_include_directories(CarTransportPublic PRIVATE "${VICEHOOK_SDK}/inc" "${KEROSENE_ADDON}")
target_link_libraries(CarTransportPublic PRIVATE "${VICEHOOK_SDK}/lib/ViceHook.lib")
target_compile_definitions(CarTransportPublic PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN CT_PUBLIC)
target_compile_options(CarTransportPublic PRIVATE /W4 /WX /utf-8)

# vhsim, the plugin simulator, in build/vhsim: tests the plugin without opening the game.
option(VICEHOOK_SIM "Build vhsim, the plugin simulator" ON)
if(VICEHOOK_SIM AND EXISTS "${VICEHOOK_SDK}/sim/CMakeLists.txt")
  add_subdirectory("${VICEHOOK_SDK}/sim" vhsim-build)
endif()
