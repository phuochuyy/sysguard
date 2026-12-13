cmake_minimum_required(VERSION 3.21)
project(sysguard LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
  add_compile_options(/W4)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

option(SYSGUARD_BUILD_GUI "Build the Qt GUI" OFF)

if(WIN32)
  set(PLATFORM_DIR platform/windows)
elseif(APPLE)
  set(PLATFORM_DIR platform/macos)
else()
  set(PLATFORM_DIR platform/linux)
endif()

add_library(sysguard_core
  core/src/file_integrity.cpp
  ${PLATFORM_DIR}/process_list.cpp)
target_include_directories(sysguard_core PUBLIC core/include)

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
