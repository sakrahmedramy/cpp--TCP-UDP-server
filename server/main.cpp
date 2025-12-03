#include <iostream>
#include <csignal>
#include <atomic>
#include "../common/logger.h"
#include "server.h"

// Global logger instance

// Global server pointer for signal handling
Server* globalServer = nullptr;
  atomic<bool> shutdownRequested(false);

void signalHandler(int signum) {
      cout << "\nInterrupt signal (" << signum << ") received." <<   endl;
    shutdownRequested = true;
    if (globalServer) {
        globalServer->stop();
    }
}

int main(int argc, char* argv[]) {
    // Setup signal handlers
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    uint16_t tcpPort = 8080;
    uint16_t udpPort = 8081;
    
    // Parse command line arguments
    if (argc >= 2) {
        tcpPort =   atoi(argv[1]);
    }
    if (argc >= 3) {
        udpPort =   atoi(argv[2]);
    }
    
      cout << "TCP Port: " << tcpPort <<   endl;
      cout << "UDP Port: " << udpPort <<   endl;
      cout << "\nDefault users:" <<   endl;
      cout << "  admin/admin123 (ADMIN)" <<   endl;
      cout << "  user1/password1 (USER)" <<   endl;
      cout << "  guest/guest123 (GUEST)" <<   endl;
    
    try {
        Server server(tcpPort, udpPort);
        globalServer = &server;
        
        server.start();
        
    } catch (const   exception& e) {
          cerr << "Fatal error: " << e.what() <<   endl;
        return 1;
    }
    
      cout << "Server shutdown complete" <<   endl;
    return 0;
}