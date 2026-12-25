#ifndef CLIENT_H
#define CLIENT_H
#include <string>
#include <thread>
#include <atomic>
#include "../common/protocol.h"

using namespace std;

class Client {
private:
    int tcpSocket;
    int udpSocket;
    string serverIP;
    int serverPort;
    atomic<bool> connected;      // shared by the main thread and the receiver thread
    thread receiver;
    atomic<uint64_t> token;      // received at login, sent with every UDP message; 0 = not logged in

    bool sendMessage(MessageType type, const void* payload, uint32_t size);

    void receiveMessages();

public:
    Client(const string& ip, int port);
    ~Client();

    bool connectTCP();
    bool setupUDP();
    void sendUDP(const string& message);
    void authenticate(const string& username, const string& password);
    void sendCommand(const string& command);
    void run();
    void disconnect();
};

#endif
