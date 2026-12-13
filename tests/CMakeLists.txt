add_executable(sysguard_tests file_integrity_test.cpp)
target_link_libraries(sysguard_tests PRIVATE sysguard_core GTest::gmock GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(sysguard_tests)
