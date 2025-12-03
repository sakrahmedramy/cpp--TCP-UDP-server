#include "Client.h"
#include "../common/protocol.h"
#include "../common/logger.h"
#include <iostream>
#include <cstring>
#include <unistd.h>
#include <arpa/inet.h>
#include <thread>

using namespace std;

Client::Client(const string& ip, int port) 
    : tcpSocket(-1), udpSocket(-1), serverIP(ip), serverPort(port), connected(false) {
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
    
    thread(&Client::receiveMessages, this).detach();
    return true;
}

bool Client::setupUDP() {
    udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
    if (udpSocket < 0) {
        cerr << "[ERROR] Failed to create UDP socket" << endl;
        return false;
    }

    cout << "[INFO] UDP socket created" << endl;
    return true;
}

void Client::sendUDP(const string& message) {
    if (udpSocket < 0) {
        cerr << "[ERROR] UDP socket not initialized" << endl;
        return;
    }

    struct sockaddr_in serverAddr;
    memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(serverPort + 1);
    inet_pton(AF_INET, serverIP.c_str(), &serverAddr.sin_addr);

    DataMessage msg;
    strncpy(msg.data, message.c_str(), sizeof(msg.data) - 1);
    msg.data[sizeof(msg.data) - 1] = '\0';

    ssize_t sent = sendto(udpSocket, &msg, sizeof(msg), 0, 
                          (struct sockaddr*)&serverAddr, sizeof(serverAddr));
    
    if (sent < 0) {
        cerr << "[ERROR] Failed to send UDP message" << endl;
    } else {
        cout << "[INFO] Sent UDP message: " << message << endl;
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

    ssize_t sent = send(tcpSocket, &authReq, sizeof(authReq), 0);
    if (sent < 0) {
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

    ssize_t sent = send(tcpSocket, &msg, sizeof(msg), 0);
    if (sent < 0) {
        cerr << "[ERROR] Failed to send command" << endl;
    } else {
        cout << "[INFO] Command sent: " << command << endl;
    }
}

void Client::receiveMessages() {
    char buffer[4096];
    
    while (connected) {
        ssize_t received = recv(tcpSocket, buffer, sizeof(buffer), 0);
        
        if (received <= 0) {
            if (received == 0) {
                cout << "\n[INFO] Server closed connection" << endl;
            } else {
                cerr << "[ERROR] Error receiving data" << endl;
            }
            connected = false;
            break;
        }

        if (received == sizeof(AuthResponse)) {
            AuthResponse* authResp = reinterpret_cast<AuthResponse*>(buffer);
            if (authResp->status == AuthStatus::SUCCESS) {
                cout << "\n✓ Authentication successful!" << endl;
                cout << "Role: ";
                switch (authResp->role) {
                    case UserRole::ADMIN: cout << "ADMIN"; break;
                    case UserRole::USER: cout << "USER"; break;
                    case UserRole::GUEST: cout << "GUEST"; break;
                }
                cout << endl;
            } else {
                cout << "\n✗ Authentication failed: ";
                switch (authResp->status) {
                    case AuthStatus::INVALID_CREDENTIALS:
                        cout << "Invalid credentials";
                        break;
                    case AuthStatus::ACCOUNT_LOCKED:
                        cout << "Account locked";
                        break;
                    case AuthStatus::INSUFFICIENT_PRIVILEGES:
                        cout << "Insufficient privileges";
                        break;
                    default:
                        cout << authResp->message;
                }
                cout << endl;
            }
        } 
        else if (received >= sizeof(DataMessage)) {
            DataMessage* dataMsg = reinterpret_cast<DataMessage*>(buffer);
            cout << "\nServer: " << dataMsg->data << endl;
            cout << "> " << flush;
        }
    }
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