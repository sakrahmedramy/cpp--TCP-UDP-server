#include <iostream>
#include <cstdint>
#include <string>
#include "Client.h"

using namespace std;

int main(int argc, char* argv[]) {
    string host = "127.0.0.1";
    int port = 8080;

    // Parse command line arguments
    if (argc >= 2) host = argv[1];
    if (argc >= 3) port = stoi(argv[2]);

    cout << "=== TCP/UDP Client ===" << endl;
    cout << "Connecting to " << host << ":" << port << endl;

    // Create client
    Client client(host, port);

    // Connect TCP
    if (!client.connectTCP()) {
        cerr << "Failed to connect to server via TCP" << endl;
        return 1;
    }

    cout << "TCP connection established!" << endl;

    // Setup UDP
    if (!client.setupUDP()) {
        cerr << "Failed to setup UDP socket" << endl;
        return 1;
    }

    cout << "UDP socket ready!" << endl;

    // Get credentials
    string username, password;
    cout << "\n--- Authentication ---" << endl;
    cout << "Username: ";
    cin >> username;
    cout << "Password: ";
    cin >> password;

    // Authenticate
    client.authenticate(username, password);

    // Clear input buffer
    cin.ignore();

    // Run main client loop
    cout << "Available commands:" << endl;
    cout << "  /tcp <message>  - Send TCP message" << endl;
    cout << "  /udp <message>  - Send UDP message" << endl;
    cout << "  /quit           - Disconnect and exit" << endl;
    cout << "  /help           - Show this help" << endl;

    client.run();

    cout << "\nClient terminated." << endl;
    return 0;
}