#ifndef CLIENT_H
#define CLIENT_H
using namespace std;
#include <string>

class Client {
private:
    int tcpSocket;
    int udpSocket;
    string serverIP;
    int serverPort;
    bool connected;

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
