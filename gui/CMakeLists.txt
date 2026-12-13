find_package(Qt6 REQUIRED COMPONENTS Network Widgets)

set(CMAKE_AUTOMOC ON)

# Everything but main(), so that tests can use it.
add_library(sysguard_gui_lib
  daemon_client.cpp
  daemon_client.hpp
  main_window.cpp
  main_window.hpp)
target_include_directories(sysguard_gui_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sysguard_gui_lib PUBLIC Qt6::Network Qt6::Widgets)

add_executable(sysguard_gui main.cpp)
# sysguard_ipc only provides the default socket path here.
target_link_libraries(sysguard_gui PRIVATE sysguard_gui_lib sysguard_ipc)

install(TARGETS sysguard_gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
