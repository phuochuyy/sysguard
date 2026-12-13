#include "ipc_server.hpp"

#include <poll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <utility>

#include "sysguard/protocol.hpp"

namespace sysguard {

namespace {

using nlohmann::json;
using posix::errno_error;
using posix::UniqueFd;

constexpr std::size_t kMaxLineLength = 1024 * std::size_t{1024};
constexpr std::size_t kMaxPendingOutput = 16 * kMaxLineLength;  // Drop clients that fall behind.

sockaddr_un make_address(const std::filesystem::path& path) {
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const auto& native = path.native();
    if (native.size() >= sizeof(address.sun_path)) {
        throw std::system_error(std::make_error_code(std::errc::filename_too_long), native);
    }
    std::memcpy(address.sun_path, native.c_str(), native.size() + 1);
    return address;
}

UniqueFd make_socket() {
    UniqueFd fd(::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0));
    if (!fd.valid()) {
        throw errno_error("socket");
    }
    return fd;
}

// Whether a server is accepting connections at address.
bool is_live(const sockaddr_un& address) {
    UniqueFd probe(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
    return probe.valid() && ::connect(probe.get(), reinterpret_cast<const sockaddr*>(&address),
                                      sizeof(address)) == 0;
}

}  // namespace

std::filesystem::path IpcServer::default_socket_path() {
    if (const char* runtime = std::getenv("XDG_RUNTIME_DIR");
        runtime != nullptr && *runtime != '\0') {
        return std::filesystem::path(runtime) / "sysguard.sock";
    }
    return std::filesystem::temp_directory_path() /
           ("sysguard-" + std::to_string(::getuid()) + ".sock");
}

IpcServer::IpcServer(std::filesystem::path socket_path, Handler handler)
    : socket_path_(std::move(socket_path)), handler_(std::move(handler)) {
    const auto address = make_address(socket_path_);
    if (is_live(address)) {
        throw std::system_error(std::make_error_code(std::errc::address_in_use),
                                "another sysguardd is serving " + socket_path_.string());
    }
    ::unlink(socket_path_.c_str());  // Stale file from a process that died.

    listener_ = make_socket();
    // Nobody else may connect. umask covers the moment between bind and chmod.
    const mode_t old_mask = ::umask(0177);
    const int bound =
        ::bind(listener_.get(), reinterpret_cast<const sockaddr*>(&address), sizeof(address));
    ::umask(old_mask);
    if (bound != 0) {
        throw errno_error("bind");
    }
    if (::chmod(socket_path_.c_str(), S_IRUSR | S_IWUSR) != 0) {
        const auto error = errno_error("chmod");
        ::unlink(socket_path_.c_str());
        throw error;
    }
    if (::listen(listener_.get(), 16) != 0) {
        const auto error = errno_error("listen");
        ::unlink(socket_path_.c_str());
        throw error;
    }

    wakeup_.reset(::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC));
    if (!wakeup_.valid()) {
        const auto error = errno_error("eventfd");
        ::unlink(socket_path_.c_str());
        throw error;
    }
}

IpcServer::~IpcServer() { ::unlink(socket_path_.c_str()); }

void IpcServer::wake() const {
    const std::uint64_t one = 1;
    // Fails only if the counter is about to overflow, in which case the loop is awake anyway.
    (void)::write(wakeup_.get(), &one, sizeof(one));
}

void IpcServer::stop() {
    stopping_ = true;
    wake();
}

void IpcServer::broadcast(const json& event) {
    {
        const std::scoped_lock lock(pending_mutex_);
        pending_events_.push_back(encode_line(event));
    }
    wake();
}

void IpcServer::flush_broadcasts() {
    std::vector<std::string> events;
    {
        const std::scoped_lock lock(pending_mutex_);
        events.swap(pending_events_);
    }
    for (auto& client : clients_) {
        if (!client.subscribed) {
            continue;
        }
        for (const auto& event : events) {
            client.out += event;
        }
    }
}

void IpcServer::accept_clients() {
    while (true) {
        UniqueFd fd(::accept4(listener_.get(), nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC));
        if (!fd.valid()) {
            return;  // EAGAIN, or a client that gave up before we accepted.
        }
        auto& client = clients_.emplace_back();
        client.fd = std::move(fd);
    }
}

void IpcServer::read_from(Client& client) {
    std::array<char, 64 * std::size_t{1024}> buffer{};
    while (true) {
        const auto count = ::recv(client.fd.get(), buffer.data(), buffer.size(), 0);
        if (count > 0) {
            client.in.append(buffer.data(), static_cast<std::size_t>(count));
            continue;
        }
        if (count == 0) {
            client.eof = true;  // Still answer what was sent before the client stopped writing.
            break;
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno != EAGAIN) {
            client.closed = true;
            return;
        }
        break;
    }

    std::size_t start = 0;
    for (auto newline = client.in.find('\n'); newline != std::string::npos;
         newline = client.in.find('\n', start)) {
        handle_line(client, client.in.substr(start, newline - start));
        start = newline + 1;
    }
    client.in.erase(0, start);
    if (client.eof && !client.in.empty()) {
        handle_line(client, client.in);  // Last request without a trailing newline.
        client.in.clear();
    }
    if (client.in.size() > kMaxLineLength) {
        client.closed = true;
    }
}

void IpcServer::handle_line(Client& client, const std::string& line) {
    json reply{{"ok", false}};
    try {
        const auto request = json::parse(line);
        if (!request.is_object()) {
            throw std::invalid_argument("request must be a JSON object");
        }
        if (const auto id = request.find("id"); id != request.end()) {
            reply["id"] = *id;
        }
        const auto cmd = request.find("cmd");
        if (cmd == request.end() || !cmd->is_string()) {
            throw std::invalid_argument("missing \"cmd\"");
        }
        if (*cmd == "subscribe") {
            client.subscribed = true;
            reply["result"] = true;
        } else {
            reply["result"] = handler_(cmd->get<std::string>());
        }
        reply["ok"] = true;
    } catch (const std::exception& error) {
        reply.erase("result");
        reply["error"] = error.what();
    }
    client.out += encode_line(reply);
}

void IpcServer::write_to(Client& client) {
    while (!client.out.empty()) {
        const auto count =
            ::send(client.fd.get(), client.out.data(), client.out.size(), MSG_NOSIGNAL);
        if (count < 0) {
            if (errno != EAGAIN && errno != EINTR) {
                client.closed = true;
            }
            break;
        }
        client.out.erase(0, static_cast<std::size_t>(count));
    }
    if (client.out.size() > kMaxPendingOutput) {
        client.closed = true;
    }
}

void IpcServer::run() {
    std::vector<pollfd> fds;
    while (!stopping_) {
        fds.clear();
        fds.push_back({.fd = wakeup_.get(), .events = POLLIN, .revents = 0});
        fds.push_back({.fd = listener_.get(), .events = POLLIN, .revents = 0});
        for (const auto& client : clients_) {
            const auto read_events = static_cast<short>(client.eof ? 0 : POLLIN);
            const auto events =
                static_cast<short>(client.out.empty() ? read_events : (read_events | POLLOUT));
            fds.push_back({.fd = client.fd.get(), .events = events, .revents = 0});
        }

        if (::poll(fds.data(), fds.size(), -1) < 0) {
            if (errno == EINTR) {
                continue;
            }
            throw errno_error("poll");
        }

        if ((fds[0].revents & POLLIN) != 0) {
            std::uint64_t ignored = 0;
            (void)::read(wakeup_.get(), &ignored, sizeof(ignored));
            flush_broadcasts();
        }
        // Clients accepted below are polled from the next round on.
        for (std::size_t i = 0; i + 2 < fds.size(); ++i) {
            auto& client = clients_[i];
            if (!client.eof && (fds[i + 2].revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
                read_from(client);
            }
        }
        if ((fds[1].revents & POLLIN) != 0) {
            accept_clients();
        }
        // Replies and events go out right away; whatever does not fit waits for POLLOUT.
        for (auto& client : clients_) {
            if (!client.closed && !client.out.empty()) {
                write_to(client);
            }
            if (client.eof && client.out.empty()) {
                client.closed = true;
            }
        }
        std::erase_if(clients_, [](const Client& client) { return client.closed; });
    }
}

}  // namespace sysguard
