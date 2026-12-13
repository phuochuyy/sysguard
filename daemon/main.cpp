#include <iostream>

#include "sysguard/process.hpp"

int main() {
    // TODO: run as a service, watch files, serve the GUI over IPC.
    const auto processes = sysguard::list_processes();
    std::cout << "sysguardd: " << processes.size() << " processes\n";
}
