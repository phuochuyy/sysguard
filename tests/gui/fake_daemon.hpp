#pragma once
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>

#include "../temp_dir.hpp"
#include "ipc_server.hpp"

// An IpcServer with canned answers, running on its own thread.
class FakeDaemon {
   public:
    explicit FakeDaemon(std::filesystem::path socket, bool fail_autostart = false)
        : socket_(std::move(socket)), fail_autostart_(fail_autostart) {
        start();
    }
    FakeDaemon(const FakeDaemon&) = delete;
    FakeDaemon& operator=(const FakeDaemon&) = delete;
    FakeDaemon(FakeDaemon&&) = delete;
    FakeDaemon& operator=(FakeDaemon&&) = delete;
    ~FakeDaemon() { stop(); }

    void start() {
        server_.emplace(socket_, [this](const std::string& cmd) -> nlohmann::json {
            if (cmd == "processes") {
                return {{{"pid", 1}, {"parent_pid", 0}, {"name", "init"}},
                        {{"pid", 42}, {"parent_pid", 1}, {"name", "bash"}}};
            }
            if (cmd == "autostart") {
                if (fail_autostart_) {
                    throw std::runtime_error("permission denied");
                }
                return {{{"source", "cron"},
                         {"name", "@reboot"},
                         {"command", "/opt/start"},
                         {"user", "root"},
                         {"origin", "/etc/crontab"}}};
            }
            if (cmd == "integrity") {
                return {{"roots", {"/watched"}},
                        {"baseline_files", 3},
                        {"changes", {{{"path", "/watched/a"}, {"kind", "modified"}}}}};
            }
            throw std::invalid_argument("unknown command: " + cmd);
        });
        thread_ = std::jthread([this] { server_->run(); });
    }

    void stop() {
        if (server_) {
            server_->stop();
            thread_.join();
            server_.reset();
        }
    }

    void broadcast(const nlohmann::json& event) { server_->broadcast(event); }

   private:
    std::filesystem::path socket_;
    bool fail_autostart_;
    std::optional<sysguard::IpcServer> server_;
    std::jthread thread_;
};
