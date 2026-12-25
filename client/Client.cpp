#include "Client.h"
#include "../common/protocol.h"
#include "../common/logger.h"
#include <iostream>
#include <cstring>
#include <unistd.h>
#include <arpa/inet.h>
#include <thread>
#include <ctime>
#include <algorithm>

using namespace std;

Client::Client(const string& ip, int port) 
    : tcpSocket(-1), udpSocket(-1), serverIP(ip), serverPort(port), connected(false), token(0) {
}

Client::~Client() {
    disconnect();
}

bool Client::connectTCP() {
    tcpSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (tcpSocket < 0) {
        cerr << "[ERROR] Failed to create TCP socket" << endl;
        return false;
    }

    struct sockaddr_in serverAddr;
    memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(serverPort);
    
    if (inet_pton(AF_INET, serverIP.c_str(), &serverAddr.sin_addr) <= 0) {
        cerr << "[ERROR] Invalid server IP address" << endl;
        close(tcpSocket);
        tcpSocket = -1;
        return false;
    }

    if (connect(tcpSocket, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
        cerr << "[ERROR] Failed to connect to server" << endl;
        close(tcpSocket);
        tcpSocket = -1;
        return false;
    }

    connected = true;
    cout << "[INFO] Connected to server via TCP" << endl;
    
    receiver = thread(&Client::receiveMessages, this);
    return true;
}

bool Client::setupUDP() {
    udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
    if (udpSocket < 0) {
        cerr << "[ERROR] Failed to create UDP socket" << endl;
        return false;
    }

    // UDP can lose messages, so never wait more than 1 second for an answer
    struct timeval limit;
    limit.tv_sec = 1;
    limit.tv_usec = 0;
    setsockopt(udpSocket, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));

    cout << "[INFO] UDP socket created" << endl;
    return true;
}

void Client::sendUDP(const string& message) {
    if (udpSocket < 0) {
        cerr << "[ERROR] UDP socket not initialized" << endl;
        return;
    }
    if (token == 0) {
        cerr << "[ERROR] Log in before sending UDP messages" << endl;
        return;
    }

    struct sockaddr_in serverAddr;
    memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(serverPort + 1);
    inet_pton(AF_INET, serverIP.c_str(), &serverAddr.sin_addr);

    // An answer that came too late for the last message must not be shown for this one
    char answer[BUFFER_SIZE];
    while (recv(udpSocket, answer, sizeof(answer), MSG_DONTWAIT) > 0) {}

    UdpMessage msg;
    msg.token = htobe64(token);
    size_t length = min(message.length(), sizeof(msg.data));
    memcpy(msg.data, message.c_str(), length);

    ssize_t sent = sendto(udpSocket, &msg, sizeof(msg.token) + length, 0, 
                          (struct sockaddr*)&serverAddr, sizeof(serverAddr));
    
    if (sent < 0) {
        cerr << "[ERROR] Failed to send UDP message" << endl;
        return;
    }
    cout << "[INFO] Sent UDP message: " << message << endl;

    ssize_t received = recv(udpSocket, answer, sizeof(answer), 0);
    if (received < 0) {
        cout << "[INFO] No UDP answer after 1 second" << endl;
    } else {
        cout << "Server (UDP): " << string(answer, received) << endl;
    }
}

void Client::authenticate(const string& username, const string& password) {
    if (tcpSocket < 0 || !connected) {
        cerr << "[ERROR] Not connected to server" << endl;
        return;
    }

    AuthRequest authReq;
    strncpy(authReq.username, username.c_str(), sizeof(authReq.username) - 1);
    strncpy(authReq.password, password.c_str(), sizeof(authReq.password) - 1);
    authReq.username[sizeof(authReq.username) - 1] = '\0';
    authReq.password[sizeof(authReq.password) - 1] = '\0';

    if (!sendMessage(MessageType::AUTH_REQUEST, &authReq, sizeof(authReq))) {
        cerr << "[ERROR] Failed to send authentication request" << endl;
        return;
    }

    cout << "[INFO] Authentication request sent" << endl;
}

void Client::sendCommand(const string& command) {
    if (tcpSocket < 0 || !connected) {
        cerr << "[ERROR] Not connected to server" << endl;
        return;
    }

    DataMessage msg;
    strncpy(msg.data, command.c_str(), sizeof(msg.data) - 1);
    msg.data[sizeof(msg.data) - 1] = '\0';

    if (!sendMessage(MessageType::DATA_REQUEST, &msg, sizeof(msg))) {
        cerr << "[ERROR] Failed to send command" << endl;
    } else {
        cout << "[INFO] Command sent: " << command << endl;
    }
}

// Every message on TCP is: header (type, length, timestamp), then `length` bytes of payload.
bool Client::sendMessage(MessageType type, const void* payload, uint32_t size) {
    MessageHeader header;
    header.type = type;
    header.length = htonl(size);
    header.timestamp = htobe64(time(nullptr));

    if (send(tcpSocket, &header, sizeof(header), MSG_NOSIGNAL) != static_cast<ssize_t>(sizeof(header))) {
        return false;
    }
    if (size > 0 && send(tcpSocket, payload, size, MSG_NOSIGNAL) != static_cast<ssize_t>(size)) {
        return false;
    }
    return true;
}

void Client::receiveMessages() {
    char buffer[BUFFER_SIZE];

    while (connected) {
        // 1. Read the header first: it says what comes next and how long it is
        MessageHeader header;
        ssize_t received = recv(tcpSocket, &header, sizeof(header), MSG_WAITALL);
        if (received != static_cast<ssize_t>(sizeof(header))) {
            if (connected) cout << "\n[INFO] Server closed connection" << endl;
            break;
        }
        header.length = ntohl(header.length);
        if (header.length > sizeof(buffer)) {
            cerr << "[ERROR] Message too large" << endl;
            break;
        }

        // 2. Read exactly header.length bytes of payload
        memset(buffer, 0, sizeof(buffer));
        if (header.length > 0) {
            received = recv(tcpSocket, buffer, header.length, MSG_WAITALL);
            if (received != static_cast<ssize_t>(header.length)) {
                cerr << "[ERROR] Incomplete message" << endl;
                break;
            }
        }

        // 3. Decide by type, not by size
        if (header.type == MessageType::AUTH_RESPONSE) {
            AuthResponse* authResp = reinterpret_cast<AuthResponse*>(buffer);
            token = be64toh(authResp->token);        // 0 if the login failed
            if (authResp->status == AuthStatus::SUCCESS) {
                cout << "\n✓ Authentication successful! Role: ";
                switch (authResp->role) {
                    case UserRole::ADMIN: cout << "ADMIN"; break;
                    case UserRole::USER: cout << "USER"; break;
                    case UserRole::GUEST: cout << "GUEST"; break;
                }
                cout << endl;
            } else if (authResp->status == AuthStatus::ACCOUNT_LOCKED) {
                cout << "\n✗ Authentication failed: account locked" << endl;
            } else {
                cout << "\n✗ Authentication failed: invalid credentials" << endl;
            }
        } else if (header.type == MessageType::DATA_RESPONSE) {
            cout << "\nServer: " << reinterpret_cast<DataMessage*>(buffer)->data << endl;
        } else if (header.type == MessageType::ERROR) {
            cout << "\nServer error: " << reinterpret_cast<DataMessage*>(buffer)->data << endl;
        }
        cout << "> " << flush;
    }
    connected = false;
}

void Client::run() {
    string input;
    
    while (connected) {
        cout << "> ";
        getline(cin, input);

        if (input.empty()) continue;

        if (input == "/quit" || input == "quit") {
            break;
        }

        if (input == "/help" || input == "help") {
            cout << "Available commands:" << endl;
            cout << "  /tcp <message>  - Send TCP message" << endl;
            cout << "  /udp <message>  - Send UDP message" << endl;
            cout << "  /quit           - Disconnect and exit" << endl;
            cout << "  /help           - Show this help" << endl;
            continue;
        }

        if (input.length() > 5 && input.substr(0, 5) == "/tcp ") {
            sendCommand(input.substr(5));
        } else if (input.length() > 5 && input.substr(0, 5) == "/udp ") {
            sendUDP(input.substr(5));
        } else {
            sendCommand(input);
        }
    }

    disconnect();
}

void Client::disconnect() {
    connected = false;
    
    if (tcpSocket >= 0) {
        shutdown(tcpSocket, SHUT_RDWR);           // wakes up the receiver thread
        if (receiver.joinable()) receiver.join();
        close(tcpSocket);
        tcpSocket = -1;
        cout << "[INFO] TCP connection closed" << endl;
    }
    
    if (udpSocket >= 0) {
        close(udpSocket);
        udpSocket = -1;
        cout << "[INFO] UDP socket closed" << endl;
    }
}