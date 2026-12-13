#pragma once
#include <atomic>
#include <filesystem>
#include <functional>
#include <mutex>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "sysguard/posix/unique_fd.hpp"

namespace sysguard {

// Serves the line-delimited JSON protocol (see sysguard/protocol.hpp) on a Unix
// domain socket. run() handles every client on the calling thread; stop() and
// broadcast() may be called from any thread.
class IpcServer {
   public:
    // Computes the result for a command, or throws to send an error reply.
    using Handler = std::function<nlohmann::json(const std::string& cmd)>;

    // Binds the socket with mode 0600. A stale socket file left by a dead
    // process is replaced; a live one makes this throw std::system_error.
    IpcServer(std::filesystem::path socket_path, Handler handler);
    ~IpcServer();  // Removes the socket file.

    IpcServer(const IpcServer&) = delete;
    IpcServer& operator=(const IpcServer&) = delete;
    IpcServer(IpcServer&&) = delete;
    IpcServer& operator=(IpcServer&&) = delete;

    // $XDG_RUNTIME_DIR/sysguard.sock, or /tmp/sysguard-<uid>.sock without it.
    static std::filesystem::path default_socket_path();

    void run();
    void stop();
    // Queues an event for every subscribed client.
    void broadcast(const nlohmann::json& event);

    [[nodiscard]] const std::filesystem::path& socket_path() const { return socket_path_; }

   private:
    struct Client {
        posix::UniqueFd fd;
        std::string in;
        std::string out;
        bool subscribed = false;
        bool eof = false;     // The client stopped sending; close once replies are out.
        bool closed = false;  // Drop at the end of this round.
    };

    void wake() const;
    void accept_clients();
    void read_from(Client& client);
    static void write_to(Client& client);
    void handle_line(Client& client, const std::string& line);
    void flush_broadcasts();

    std::filesystem::path socket_path_;
    Handler handler_;
    posix::UniqueFd listener_;
    posix::UniqueFd wakeup_;
    std::vector<Client> clients_;  // Only touched by the run() thread.

    std::atomic<bool> stopping_{false};
    std::mutex pending_mutex_;
    std::vector<std::string> pending_events_;
};

}  // namespace sysguard
