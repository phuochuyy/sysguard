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
