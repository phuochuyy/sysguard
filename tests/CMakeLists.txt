add_executable(sysguard_tests
  file_integrity_test.cpp
  hash_test.cpp
  integrity_monitor_test.cpp
  protocol_test.cpp
  scan_test.cpp
  thread_pool_test.cpp)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_sources(sysguard_tests PRIVATE
    linux/autostart_test.cpp
    linux/file_watcher_test.cpp
    linux/ipc_server_test.cpp
    linux/process_list_test.cpp)
  target_include_directories(sysguard_tests PRIVATE ${PROJECT_SOURCE_DIR}/platform/linux)
endif()

target_link_libraries(sysguard_tests PRIVATE sysguard_core GTest::gmock GTest::gtest_main)
if(TARGET sysguard_ipc)
  target_link_libraries(sysguard_tests PRIVATE sysguard_ipc)
endif()
include(GoogleTest)
gtest_discover_tests(sysguard_tests)

# Qt itself is not built with ThreadSanitizer, so TSan only reports noise from
# inside Qt there. The daemon side of the GUI's IPC is covered by the tests above.
if(SYSGUARD_BUILD_GUI AND CMAKE_CXX_FLAGS MATCHES "sanitize=thread")
  message(STATUS "GUI tests are skipped under ThreadSanitizer")
elseif(SYSGUARD_BUILD_GUI)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  add_executable(sysguard_gui_tests
    gui/daemon_client_test.cpp
    gui/main.cpp
    gui/main_window_test.cpp)
  target_link_libraries(sysguard_gui_tests
    PRIVATE sysguard_gui_lib sysguard_ipc Qt6::Test GTest::gtest)
  gtest_discover_tests(sysguard_gui_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
