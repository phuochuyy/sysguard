cmake_minimum_required(VERSION 3.21)
project(sysguard LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SYSGUARD_BUILD_GUI "Build the Qt GUI" OFF)
option(SYSGUARD_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

if(MSVC)
  add_compile_options(/W4)
  if(SYSGUARD_WARNINGS_AS_ERRORS)
    add_compile_options(/WX)
  endif()
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
  if(SYSGUARD_WARNINGS_AS_ERRORS)
    add_compile_options(-Werror)
  endif()
endif()

find_package(OpenSSL REQUIRED COMPONENTS Crypto)
find_package(Threads REQUIRED)

set(SYSGUARD_CORE_SOURCES
  core/src/autostart.cpp
  core/src/file_integrity.cpp
  core/src/hash.cpp)

if(WIN32)
  set(SYSGUARD_PLATFORM_DIR platform/windows)
elseif(APPLE)
  set(SYSGUARD_PLATFORM_DIR platform/macos)
else()
  set(SYSGUARD_PLATFORM_DIR platform/linux)
endif()

set(SYSGUARD_PLATFORM_SOURCES
  ${SYSGUARD_PLATFORM_DIR}/autostart.cpp
  ${SYSGUARD_PLATFORM_DIR}/file_watcher.cpp
  ${SYSGUARD_PLATFORM_DIR}/process_list.cpp)

add_library(sysguard_core ${SYSGUARD_CORE_SOURCES} ${SYSGUARD_PLATFORM_SOURCES})
target_include_directories(sysguard_core PUBLIC core/include)
target_link_libraries(sysguard_core PUBLIC Threads::Threads PRIVATE OpenSSL::Crypto)

add_executable(sysguardd daemon/main.cpp)
target_link_libraries(sysguardd PRIVATE sysguard_core)

if(SYSGUARD_BUILD_GUI)
  add_subdirectory(gui)
endif()

include(CTest)
if(BUILD_TESTING)
  find_package(GTest QUIET)
  if(GTest_FOUND)
    add_subdirectory(tests)
  else()
    message(WARNING "GoogleTest not found, tests are skipped")
  endif()
endif()
