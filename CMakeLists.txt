cmake_minimum_required(VERSION 3.22)
project(FastExp LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(MOD_ID "fast_exp" CACHE STRING "")
set(MOD_NAME "Fast Exp" CACHE STRING "")
set(MOD_AUTHOR "FastExp")
set(MOD_VERSION "0.1.0")
set(MOD_LIBRARY_NAME "fast_exp")
set(MOD_MINECRAFT_VERSIONS "[\"1.26.*\"]")

include(FetchContent)
FetchContent_Declare(preloader_android
  GIT_REPOSITORY https://github.com/LiteLDev/preloader-android.git
  GIT_TAG 0.2.2
  SOURCE_SUBDIR cmake/preloader-sdk)
FetchContent_MakeAvailable(preloader_android)
FetchContent_GetProperties(preloader_android)
set(LEVI_GENERATED_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/config")

if(NOT ANDROID)
  message(STATUS "Configure with the Android NDK toolchain to build the .levipack.")
  return()
endif()

if(NOT CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
  message(FATAL_ERROR "Fast Exp test build supports arm64-v8a only.")
endif()

add_subdirectory("${preloader_android_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/_preloader_android")
add_library(fast_exp SHARED src/main.cpp src/mod/FastExpMod.cpp)
target_include_directories(fast_exp PRIVATE src "${preloader_android_SOURCE_DIR}/include")
target_link_options(fast_exp PRIVATE "-Wl,-z,max-page-size=16384")
find_library(log-lib log REQUIRED)
target_link_libraries(fast_exp PRIVATE ${log-lib} preloader)

configure_file(manifest.json.in "${CMAKE_CURRENT_BINARY_DIR}/manifest.json" @ONLY)
set(PACKAGE_ROOT "${CMAKE_CURRENT_BINARY_DIR}/package")
set(PACKAGE_MOD_DIR "${PACKAGE_ROOT}/${MOD_ID}")
set(PACKAGE_FILE "${CMAKE_CURRENT_BINARY_DIR}/fast_exp-${MOD_VERSION}-${CMAKE_ANDROID_ARCH_ABI}.levipack")
add_custom_target(levi_package
  COMMAND "${CMAKE_COMMAND}" -E rm -rf "${PACKAGE_ROOT}"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${PACKAGE_MOD_DIR}"
  COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:fast_exp>" "${PACKAGE_MOD_DIR}/libfast_exp.so"
  COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_BINARY_DIR}/manifest.json" "${PACKAGE_MOD_DIR}/manifest.json"
  COMMAND "${CMAKE_COMMAND}" -E copy_directory "${LEVI_GENERATED_CONFIG_DIR}" "${PACKAGE_MOD_DIR}/config"
  COMMAND "${CMAKE_COMMAND}" -E chdir "${PACKAGE_ROOT}" "${CMAKE_COMMAND}" -E tar cf "${PACKAGE_FILE}" --format=zip "${MOD_ID}"
  DEPENDS fast_exp
  VERBATIM)
