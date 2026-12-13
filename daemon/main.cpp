#include <pthread.h>

#include <atomic>
#include <charconv>
#include <csignal>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#include "ipc_server.hpp"
#include "sysguard/autostart.hpp"
#include "sysguard/file_watcher.hpp"
#include "sysguard/integrity_monitor.hpp"
#include "sysguard/process.hpp"
#include "sysguard/protocol.hpp"

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

constexpr std::string_view kUsage = R"(Usage: sysguardd [options]

Monitors processes, autostart entries, and the integrity of watched directories,
and serves the results to clients over a Unix domain socket.

Options:
  -w, --watch DIR     Watch DIR recursively for file changes (repeatable)
  -s, --socket PATH   Socket path (default: $XDG_RUNTIME_DIR/sysguard.sock)
  -j, --threads N     Hashing threads (default: number of CPUs)
  -h, --help          Show this help
)";

struct Options {
    std::vector<fs::path> watch;
    fs::path socket;
    std::size_t threads = std::thread::hardware_concurrency();
};

std::optional<Options> parse_args(int argc, char** argv) {
    Options options;
    options.socket = sysguard::IpcServer::default_socket_path();
    const std::vector<std::string_view> args(argv + 1, argv + argc);
    for (std::size_t i = 0; i < args.size(); ++i) {
        const auto arg = args[i];
        if (arg == "-h" || arg == "--help") {
            std::cout << kUsage;
            return std::nullopt;
        }
        if (i + 1 >= args.size()) {
            throw std::invalid_argument("unknown option or missing value: " + std::string(arg));
        }
        const auto value = args[++i];
        if (arg == "-w" || arg == "--watch") {
            options.watch.emplace_back(fs::absolute(value));
        } else if (arg == "-s" || arg == "--socket") {
            options.socket = value;
        } else if (arg == "-j" || arg == "--threads") {
            const auto [end, ec] =
                std::from_chars(value.data(), value.data() + value.size(), options.threads);
            if (ec != std::errc{} || end != value.data() + value.size() || options.threads == 0) {
                throw std::invalid_argument("invalid thread count: " + std::string(value));
            }
        } else {
            throw std::invalid_argument("unknown option: " + std::string(arg));
        }
    }
    return options;
}

void log(std::string_view message) { std::cerr << "sysguardd: " << message << '\n'; }

json integrity_status(const sysguard::IntegrityMonitor& monitor) {
    json roots = json::array();
    for (const auto& root : monitor.roots()) {
        roots.push_back(root.string());
    }
    return {{"roots", roots},
            {"baseline_files", monitor.baseline_size()},
            {"changes", monitor.changes()}};
}

class SignalThreadWaker {
   public:
    SignalThreadWaker(std::jthread& thread, std::atomic<bool>& shutting_down)
        : thread_(thread), shutting_down_(shutting_down) {}
    SignalThreadWaker(const SignalThreadWaker&) = delete;
    SignalThreadWaker& operator=(const SignalThreadWaker&) = delete;
    SignalThreadWaker(SignalThreadWaker&&) = delete;
    SignalThreadWaker& operator=(SignalThreadWaker&&) = delete;
    ~SignalThreadWaker() {
        shutting_down_ = true;
        pthread_kill(thread_.native_handle(), SIGUSR1);  // Harmless if it already returned.
    }

   private:
    std::jthread& thread_;
    std::atomic<bool>& shutting_down_;
};

int run(const Options& options) {
    // Handle SIGINT/SIGTERM on a dedicated thread: block them before any other
    // thread starts so that every thread inherits the mask.
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    sigaddset(&signals, SIGUSR1);  // Internal: wakes the signal thread at shutdown.
    pthread_sigmask(SIG_BLOCK, &signals, nullptr);

    std::vector<fs::path> roots;
    for (const auto& root : options.watch) {
        std::error_code ec;
        if (fs::is_directory(root, ec)) {
            roots.push_back(root);
        } else {
            log("skipping " + root.string() + ": not a directory");
        }
    }

    sysguard::IntegrityMonitor monitor(roots, options.threads);
    monitor.take_baseline();
    log("baseline: " + std::to_string(monitor.baseline_size()) + " files in " +
        std::to_string(roots.size()) + " directories");

    sysguard::IpcServer server(options.socket, [&monitor](const std::string& cmd) -> json {
        if (cmd == "processes") {
            return sysguard::list_processes();
        }
        if (cmd == "autostart") {
            return sysguard::list_autostart_entries();
        }
        if (cmd == "integrity") {
            return integrity_status(monitor);
        }
        throw std::invalid_argument("unknown command: " + cmd);
    });
    log("listening on " + server.socket_path().string());

    std::vector<std::unique_ptr<sysguard::FileWatcher>> watchers;
    for (const auto& root : roots) {
        auto watcher = std::make_unique<sysguard::FileWatcher>();
        watcher->start(root, {
                                 .on_change =
                                     [&monitor, &server](const sysguard::FileEvent& event) {
                                         for (const auto& status : monitor.apply(event)) {
                                             json message = status;
                                             message["event"] = "file_status";
                                             server.broadcast(message);
                                         }
                                     },
                                 .on_overflow =
                                     [&monitor, &server] {
                                         monitor.rescan();
                                         server.broadcast({{"event", "rescan"}});
                                     },
                             });
        watchers.push_back(std::move(watcher));
    }

    std::atomic<bool> shutting_down{false};
    std::jthread signal_thread([&server, &shutting_down, signals] {
        int received = 0;
        if (sigwait(&signals, &received) == 0 && received != SIGUSR1 && !shutting_down) {
            log(received == SIGINT ? "interrupted" : "terminated");
        }
        server.stop();
    });
    // However run() ends, the signal thread must leave sigwait() before it is joined.
    const SignalThreadWaker waker(signal_thread, shutting_down);

    server.run();
    log("stopped");
    return EXIT_SUCCESS;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const auto options = parse_args(argc, argv);
        if (!options) {
            return EXIT_SUCCESS;
        }
        return run(*options);
    } catch (const std::exception& error) {
        log(error.what());
        return EXIT_FAILURE;
    }
}
