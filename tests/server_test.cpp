// Starts the real server and talks to it over real sockets on localhost.
#include <gtest/gtest.h>
#include <chrono>
#include <future>
#include "../server/server.h"

const uint16_t TCP_PORT = 19080;
const uint16_t UDP_PORT = 19081;

static sockaddr_in localAddress(uint16_t port) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    return addr;
}

// A small client, so the tests decide exactly which bytes are sent and when
class TestClient {
public:
    int sock = -1;

    TestClient() {
        sockaddr_in addr = localAddress(TCP_PORT);
        // The server needs a moment to start, so try for 2 seconds
        for (int i = 0; i < 100; i++) {
            sock = socket(AF_INET, SOCK_STREAM, 0);
            timeval limit{3, 0};     // a test fails instead of waiting forever
            setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
            if (connect(sock, (sockaddr*)&addr, sizeof(addr)) == 0) return;
            close(sock);
            sock = -1;
            this_thread::sleep_for(chrono::milliseconds(20));
        }
    }
    ~TestClient() { if (sock >= 0) close(sock); }

    // Header and payload as one block of bytes
    static string message(MessageType type, const void* payload, uint32_t size) {
        MessageHeader header{type, size, 0};
        return string((char*)&header, sizeof(header)) + string(size > 0 ? (const char*)payload : "", size);
    }
    static string text(MessageType type, const string& words) {
        DataMessage data{};
        strncpy(data.data, words.c_str(), sizeof(data.data) - 1);
        return message(type, &data, sizeof(data));
    }
    static string login(const string& user, const string& password) {
        AuthRequest request{};
        strncpy(request.username, user.c_str(), sizeof(request.username) - 1);
        strncpy(request.password, password.c_str(), sizeof(request.password) - 1);
        return message(MessageType::AUTH_REQUEST, &request, sizeof(request));
    }

    void sendBytes(const string& bytes) {
        send(sock, bytes.data(), bytes.size(), MSG_NOSIGNAL);
    }

    // Reads one answer. False if the server closed the connection or did not answer.
    bool receive(MessageType& type, string& payload) {
        MessageHeader header;
        if (recv(sock, &header, sizeof(header), MSG_WAITALL) != (ssize_t)sizeof(header)) return false;
        uint32_t length = header.length;
        payload.assign(length, '\0');
        if (length > 0 && recv(sock, &payload[0], length, MSG_WAITALL) != (ssize_t)length) return false;
        type = header.type;
        return true;
    }
    string receiveText(MessageType expected) {
        MessageType type;
        string payload;
        if (!receive(type, payload)) return "<no answer>";
        if (type != expected) return "<other type>";
        return payload.c_str();
    }
    AuthStatus receiveLogin() {
        MessageType type;
        string payload;
        if (!receive(type, payload) || type != MessageType::AUTH_RESPONSE) return AuthStatus::SERVER_ERROR;
        return reinterpret_cast<const AuthResponse*>(payload.data())->status;
    }
};

// Every test gets its own server, started before the test and stopped after it
class ServerTest : public ::testing::Test {
protected:
    Server server{TCP_PORT, UDP_PORT};
    future<void> running;

    void SetUp() override {
        running = async(launch::async, [this] { server.start(); });

        // An answer to a heartbeat means that the server is completely started
        TestClient first;
        first.sendBytes(TestClient::message(MessageType::HEARTBEAT, nullptr, 0));
        MessageType type;
        string payload;
        ASSERT_TRUE(first.receive(type, payload));
        ASSERT_EQ(type, MessageType::HEARTBEAT);
    }
    bool stopsInTime() {
        server.stop();
        return running.wait_for(chrono::seconds(5)) == future_status::ready;
    }
    void TearDown() override {
        if (!stopsInTime()) {
            cerr << "The server did not stop" << endl;
            _exit(1);                          // a stuck thread cannot be joined
        }
    }
};

TEST_F(ServerTest, LoginThenEcho) {
    TestClient client;
    client.sendBytes(TestClient::login("admin", "admin123"));
    EXPECT_EQ(client.receiveLogin(), AuthStatus::SUCCESS);

    client.sendBytes(TestClient::text(MessageType::DATA_REQUEST, "hello"));
    EXPECT_EQ(client.receiveText(MessageType::DATA_RESPONSE), "Server received: hello");
}

TEST_F(ServerTest, DataBeforeLoginIsRefused) {
    TestClient client;
    client.sendBytes(TestClient::text(MessageType::DATA_REQUEST, "hello"));
    EXPECT_EQ(client.receiveText(MessageType::ERROR), "Not authenticated");
}

TEST_F(ServerTest, NormalUserCannotRunCommands) {
    TestClient client;
    client.sendBytes(TestClient::login("user", "user123"));
    EXPECT_EQ(client.receiveLogin(), AuthStatus::SUCCESS);

    client.sendBytes(TestClient::text(MessageType::COMMAND, "restart"));
    EXPECT_EQ(client.receiveText(MessageType::ERROR), "Insufficient privileges");
}

// TCP is a stream of bytes: one message can arrive in several pieces
TEST_F(ServerTest, MessageSentInPiecesIsPutTogether) {
    TestClient client;
    string bytes = TestClient::login("admin", "admin123");

    client.sendBytes(bytes.substr(0, 5));      // not even the whole header
    this_thread::sleep_for(chrono::milliseconds(100));
    client.sendBytes(bytes.substr(5, 40));
    this_thread::sleep_for(chrono::milliseconds(100));
    client.sendBytes(bytes.substr(45));

    EXPECT_EQ(client.receiveLogin(), AuthStatus::SUCCESS);
}

// ... and several messages can arrive together
TEST_F(ServerTest, MessagesSentTogetherAreSeparated) {
    TestClient client;
    client.sendBytes(TestClient::login("admin", "admin123")
                     + TestClient::text(MessageType::DATA_REQUEST, "one")
                     + TestClient::text(MessageType::DATA_REQUEST, "two"));

    EXPECT_EQ(client.receiveLogin(), AuthStatus::SUCCESS);
    EXPECT_EQ(client.receiveText(MessageType::DATA_RESPONSE), "Server received: one");
    EXPECT_EQ(client.receiveText(MessageType::DATA_RESPONSE), "Server received: two");
}

TEST_F(ServerTest, TooBigLengthClosesTheConnection) {
    TestClient client;
    MessageHeader header{MessageType::DATA_REQUEST, 1000000, 0};   // the buffer has 4096
    client.sendBytes(string((char*)&header, sizeof(header)));

    char byte;
    EXPECT_EQ(recv(client.sock, &byte, 1, 0), 0);                  // 0 = closed by the server
}

// All ten stay connected. If the server had only one thread, client 2 would wait forever.
TEST_F(ServerTest, TenClientsAtTheSameTime) {
    TestClient clients[10];
    for (TestClient& client : clients) {
        client.sendBytes(TestClient::login("admin", "admin123"));
        ASSERT_EQ(client.receiveLogin(), AuthStatus::SUCCESS);
    }
    for (int i = 0; i < 10; i++) {
        clients[i].sendBytes(TestClient::text(MessageType::DATA_REQUEST, "client " + to_string(i)));
    }
    for (int i = 0; i < 10; i++) {
        EXPECT_EQ(clients[i].receiveText(MessageType::DATA_RESPONSE), "Server received: client " + to_string(i));
    }
}

TEST_F(ServerTest, UdpMessageIsSentBack) {
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    timeval limit{3, 0};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
    sockaddr_in addr = localAddress(UDP_PORT);
    sendto(sock, "ping", 4, 0, (sockaddr*)&addr, sizeof(addr));

    char buffer[100] = {};
    recv(sock, buffer, sizeof(buffer) - 1, 0);
    close(sock);
    EXPECT_STREQ(buffer, "UDP Echo: ping");
}

// The old bug: Ctrl+C waited forever if a client was still connected
TEST_F(ServerTest, StopsWhileAClientIsConnected) {
    TestClient client;
    client.sendBytes(TestClient::login("admin", "admin123"));
    EXPECT_EQ(client.receiveLogin(), AuthStatus::SUCCESS);

    EXPECT_TRUE(stopsInTime());
}
