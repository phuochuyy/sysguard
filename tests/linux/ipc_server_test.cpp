#include "ipc_server.hpp"

#include <gtest/gtest.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <chrono>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>

#include "../temp_dir.hpp"

using nlohmann::json;
using sysguard::IpcServer;
using sysguard::posix::UniqueFd;

namespace {

// Minimal blocking client for the line protocol.
class TestClient {
   public:
    explicit TestClient(const std::filesystem::path& socket) {
        fd_.reset(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::strncpy(address.sun_path, socket.c_str(), sizeof(address.sun_path) - 1);
        if (::connect(fd_.get(), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) !=
            0) {
            throw sysguard::posix::errno_error("connect");
        }
    }

    void send_raw(const std::string& data) const {
        ASSERT_EQ(::send(fd_.get(), data.data(), data.size(), MSG_NOSIGNAL),
                  static_cast<ssize_t>(data.size()));
    }

    void send(const json& message) const { send_raw(message.dump() + "\n"); }

    void shutdown_write() const { ::shutdown(fd_.get(), SHUT_WR); }

    // Next line from the server, or nullopt after a timeout or disconnect.
    std::optional<json> receive(std::chrono::milliseconds timeout = std::chrono::seconds(5)) {
        while (true) {
            if (const auto newline = buffer_.find('\n'); newline != std::string::npos) {
                auto line = buffer_.substr(0, newline);
                buffer_.erase(0, newline + 1);
                return json::parse(line);
            }
            pollfd fd{.fd = fd_.get(), .events = POLLIN, .revents = 0};
            if (::poll(&fd, 1, static_cast<int>(timeout.count())) <= 0) {
                return std::nullopt;
            }
            char chunk[4096];
            const auto count = ::recv(fd_.get(), chunk, sizeof(chunk), 0);
            if (count <= 0) {
                return std::nullopt;
            }
            buffer_.append(chunk, static_cast<std::size_t>(count));
        }
    }

    json request(const json& message) {
        send(message);
        auto reply = receive();
        return reply ? *reply : json();
    }

   private:
    UniqueFd fd_;
    std::string buffer_;
};

class IpcServerTest : public testing::Test {
   protected:
    void SetUp() override {
        server_.emplace(dir_.path() / "test.sock", [](const std::string& cmd) -> json {
            if (cmd == "echo") {
                return "echoed";
            }
            throw std::invalid_argument("unknown command: " + cmd);
        });
        thread_ = std::jthread([this] { server_->run(); });
    }

    void TearDown() override {
        server_->stop();
        thread_.join();
        server_.reset();
    }

    const std::filesystem::path& socket() const { return server_->socket_path(); }
    IpcServer& server() { return *server_; }

   private:
    TempDir dir_;
    std::optional<IpcServer> server_;
    std::jthread thread_;
};

}  // namespace

TEST_F(IpcServerTest, AnswersRequestsWithMatchingId) {
    TestClient client(socket());
    EXPECT_EQ(client.request({{"id", 7}, {"cmd", "echo"}}),
              json({{"id", 7}, {"ok", true}, {"result", "echoed"}}));
}

TEST_F(IpcServerTest, ReportsErrors) {
    TestClient client(socket());
    const auto unknown = client.request({{"id", 1}, {"cmd", "nope"}});
    EXPECT_EQ(unknown["ok"], false);
    EXPECT_EQ(unknown["error"], "unknown command: nope");
    EXPECT_FALSE(unknown.contains("result"));

    client.send_raw("this is not json\n");
    EXPECT_EQ(client.receive().value()["ok"], false);

    client.send_raw("[1,2]\n");
    EXPECT_EQ(client.receive().value()["ok"], false);

    const auto missing = client.request({{"id", 2}});
    EXPECT_EQ(missing["ok"], false);
    EXPECT_EQ(missing["id"], 2);
}

TEST_F(IpcServerTest, HandlesPipelinedAndSplitRequests) {
    TestClient client(socket());
    client.send_raw(R"({"id":1,"cmd":"echo"})"
                    "\n"
                    R"({"id":2,"cmd":"echo"})"
                    "\n"
                    R"({"id":3,)");
    EXPECT_EQ(client.receive().value()["id"], 1);
    EXPECT_EQ(client.receive().value()["id"], 2);
    client.send_raw(R"("cmd":"echo"})"
                    "\n");
    EXPECT_EQ(client.receive().value()["id"], 3);
}

TEST_F(IpcServerTest, BroadcastsOnlyToSubscribers) {
    TestClient subscriber(socket());
    TestClient other(socket());
    EXPECT_EQ(subscriber.request({{"cmd", "subscribe"}})["ok"], true);
    EXPECT_EQ(other.request({{"cmd", "echo"}})["ok"], true);

    server().broadcast({{"event", "ping"}});

    EXPECT_EQ(subscriber.receive().value(), json({{"event", "ping"}}));
    EXPECT_FALSE(other.receive(std::chrono::milliseconds(200)));
}

TEST_F(IpcServerTest, ServesManyClients) {
    std::vector<TestClient> clients;
    for (int i = 0; i < 20; ++i) {
        clients.emplace_back(socket());
    }
    for (std::size_t i = 0; i < clients.size(); ++i) {
        EXPECT_EQ(clients[i].request({{"id", i}, {"cmd", "echo"}})["id"], i);
    }
}

TEST_F(IpcServerTest, SocketIsPrivate) {
    struct stat info = {};
    ASSERT_EQ(::stat(socket().c_str(), &info), 0);
    EXPECT_TRUE(S_ISSOCK(info.st_mode));
    EXPECT_EQ(info.st_mode & 0777, 0600u);
}

TEST_F(IpcServerTest, RefusesSecondServerOnLiveSocket) {
    EXPECT_THROW(IpcServer(socket(), [](const std::string&) { return json(); }), std::system_error);
}

TEST(IpcServer, ReplacesStaleSocketAndRemovesItOnExit) {
    const TempDir dir;
    const auto path = dir.path() / "stale.sock";
    {
        // A bound socket with nobody listening, as a crashed daemon leaves behind.
        UniqueFd stale(::socket(AF_UNIX, SOCK_STREAM, 0));
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::strncpy(address.sun_path, path.c_str(), sizeof(address.sun_path) - 1);
        ASSERT_EQ(::bind(stale.get(), reinterpret_cast<const sockaddr*>(&address), sizeof(address)),
                  0);
    }
    ASSERT_TRUE(std::filesystem::exists(path));
    {
        const IpcServer server(path, [](const std::string&) { return json(); });
        EXPECT_TRUE(std::filesystem::exists(path));
    }
    EXPECT_FALSE(std::filesystem::exists(path));
}

TEST(IpcServer, RejectsTooLongPath) {
    const std::filesystem::path path = "/tmp/" + std::string(200, 'x');
    EXPECT_THROW(IpcServer(path, [](const std::string&) { return json(); }), std::system_error);
}

TEST_F(IpcServerTest, AnswersClientThatClosesItsWriteSide) {
    TestClient client(socket());
    client.send_raw(R"({"id":1,"cmd":"echo"})"
                    "\n"
                    R"({"id":2,"cmd":"echo"})");
    client.shutdown_write();
    EXPECT_EQ(client.receive().value()["id"], 1);
    EXPECT_EQ(client.receive().value()["id"], 2);
    EXPECT_FALSE(client.receive());  // Then the server closes the connection.
}
