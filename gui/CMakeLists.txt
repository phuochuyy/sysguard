find_package(Qt6 REQUIRED COMPONENTS Widgets)
add_executable(sysguard_gui main.cpp)
target_link_libraries(sysguard_gui PRIVATE Qt6::Widgets sysguard_core)
