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
find_package(nlohmann_json 3.10 REQUIRED)

set(SYSGUARD_CORE_SOURCES
  core/src/autostart.cpp
  core/src/file_integrity.cpp
  core/src/hash.cpp
  core/src/integrity_monitor.cpp
  core/src/protocol.cpp)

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
target_link_libraries(sysguard_core
  PUBLIC Threads::Threads nlohmann_json::nlohmann_json
  PRIVATE OpenSSL::Crypto)

# The daemon talks to clients over Unix domain sockets.
if(UNIX)
  add_library(sysguard_ipc daemon/ipc_server.cpp)
  target_include_directories(sysguard_ipc PUBLIC daemon)
  target_link_libraries(sysguard_ipc PUBLIC sysguard_core)

  add_executable(sysguardd daemon/main.cpp)
  target_link_libraries(sysguardd PRIVATE sysguard_ipc)

  include(GNUInstallDirs)
  install(TARGETS sysguardd RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    configure_file(packaging/sysguardd.service.in packaging/sysguardd.service @ONLY)
    install(FILES ${PROJECT_BINARY_DIR}/packaging/sysguardd.service
            DESTINATION lib/systemd/user)
  endif()
endif()

if(SYSGUARD_BUILD_GUI)
  if(NOT UNIX)
    message(FATAL_ERROR "The GUI talks to sysguardd over a Unix socket; only Unix is supported")
  endif()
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
