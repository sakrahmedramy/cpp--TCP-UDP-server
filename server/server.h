#ifndef SERVER_H
#define SERVER_H

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <thread>
#include <vector>
#include <set>
#include <mutex>
#include <atomic>
#include <csignal>
#include "../common/protocol.h"
#include "../common/logger.h"
#include "auth.h"
#include "client_handler.h"
using namespace std;

class Server {
private:
    int tcpSocket;
    int udpSocket;
    uint16_t tcpPort;
    uint16_t udpPort;
      atomic<bool> running;
      vector<  thread> clientThreads;
    set<int> clientSockets;      // open client sockets, so shutdown can wake their threads
    mutex clientsMutex;
    AuthManager authManager;
    
    void setupTCPSocket() {
        tcpSocket = socket(AF_INET, SOCK_STREAM, 0);
        if (tcpSocket < 0) {
            throw   runtime_error("Failed to create TCP socket");
        }
        
        // Set socket options
        int opt = 1;
        if (setsockopt(tcpSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
            close(tcpSocket);
            throw   runtime_error("Failed to set socket options");
        }
        
        struct sockaddr_in serverAddr;
          memset(&serverAddr, 0, sizeof(serverAddr));
        serverAddr.sin_family = AF_INET;
        serverAddr.sin_addr.s_addr = INADDR_ANY;
        serverAddr.sin_port = htons(tcpPort);
        
        if (bind(tcpSocket, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
            close(tcpSocket);
            throw   runtime_error("Failed to bind TCP socket");
        }
        
        if (listen(tcpSocket, 10) < 0) {
            close(tcpSocket);
            throw   runtime_error("Failed to listen on TCP socket");
        }
        
        globalLogger.info("TCP server listening on port " +   to_string(tcpPort));
    }
    
    void setupUDPSocket() {
        udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
        if (udpSocket < 0) {
            throw   runtime_error("Failed to create UDP socket");
        }
        
        struct sockaddr_in serverAddr;
          memset(&serverAddr, 0, sizeof(serverAddr));
        serverAddr.sin_family = AF_INET;
        serverAddr.sin_addr.s_addr = INADDR_ANY;
        serverAddr.sin_port = htons(udpPort);
        
        if (bind(udpSocket, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
            close(udpSocket);
            throw   runtime_error("Failed to bind UDP socket");
        }
        
        globalLogger.info("UDP server listening on port " +   to_string(udpPort));
    }
    
    void handleTCPConnections() {
        while (running) {
            struct sockaddr_in clientAddr;
            socklen_t addrLen = sizeof(clientAddr);
            
            int clientSocket = accept(tcpSocket, (struct sockaddr*)&clientAddr, &addrLen);
            if (clientSocket < 0) {
                if (running) {
                    globalLogger.error("Failed to accept connection");
                }
                continue;
            }
            
            {
                lock_guard<mutex> lock(clientsMutex);
                clientSockets.insert(clientSocket);
            }

            // Create new thread for client
            clientThreads.emplace_back([this, clientSocket, clientAddr]() {
                ClientHandler handler(clientSocket, clientAddr, authManager);
                try {
                    handler.handle();
                } catch (const   exception& e) {
                    globalLogger.error("Client handler exception: " +   string(e.what()));
                }
                // Forget the socket before the handler closes it
                lock_guard<mutex> lock(clientsMutex);
                clientSockets.erase(clientSocket);
            });
        }
    }
    
    void handleUDPMessages() {
        char buffer[BUFFER_SIZE];
        struct sockaddr_in clientAddr;
        socklen_t addrLen = sizeof(clientAddr);
        
        while (running) {
            ssize_t received = recvfrom(udpSocket, buffer, BUFFER_SIZE, 0,
                                       (struct sockaddr*)&clientAddr, &addrLen);
            if (!running) break;
            if (received < 0) {
                if (running) {
                    globalLogger.error("Failed to receive UDP message");
                }
                continue;
            }
            
              string clientIP =   string(inet_ntoa(clientAddr.sin_addr)) + ":" + 
                                    to_string(ntohs(clientAddr.sin_port));

            // UDP has no connection, so every message must bring the token from login
            uint64_t token = 0;
            string text;
            if (received >= static_cast<ssize_t>(sizeof(token))) {
                memcpy(&token, buffer, sizeof(token));
                token = be64toh(token);
                text = string(buffer + sizeof(token), received - sizeof(token));
            }

            string response;
            if (authManager.isValidSession(token)) {
                globalLogger.info("UDP message from " + clientIP + ": " + text);
                response = "UDP Echo: " + text;
            } else {
                globalLogger.warning("UDP message without login from " + clientIP);
                response = "Not authenticated";
            }
            sendto(udpSocket, response.c_str(), response.length(), 0,
                   (struct sockaddr*)&clientAddr, addrLen);
        }
    }

public:
    Server(uint16_t tcpPort = 8080, uint16_t udpPort = 8081) 
        : tcpSocket(-1), udpSocket(-1), tcpPort(tcpPort), 
          udpPort(udpPort), running(false) {
    }
    
    ~Server() {
        if (tcpSocket >= 0) close(tcpSocket);
        if (udpSocket >= 0) close(udpSocket);
    }
    
    void start() {
        globalLogger.info("Starting server...");
        
        try {
            setupTCPSocket();
            setupUDPSocket();
            running = true;
            
            // Start TCP and UDP handlers
              thread tcpThread(&Server::handleTCPConnections, this);
              thread udpThread(&Server::handleUDPMessages, this);
            
            globalLogger.info("Server started successfully");
            
            // Wait for threads
            tcpThread.join();
            udpThread.join();

            // Accept loop is over: wake up the client threads and wait for them
            globalLogger.info("Stopping server...");
            {
                lock_guard<mutex> lock(clientsMutex);
                for (int s : clientSockets) shutdown(s, SHUT_RDWR);
            }
            for (auto& t : clientThreads) {
                if (t.joinable()) t.join();
            }
            globalLogger.info("Server stopped");
            
        } catch (const   exception& e) {
            globalLogger.critical("Server error: " +   string(e.what()));
            throw;
        }
    }
    
    // Called from the signal handler, so it only does async-signal-safe work:
    // it sets a flag and wakes up the threads blocked in accept() and recvfrom().
    void stop() {
        running = false;
        if (tcpSocket >= 0) shutdown(tcpSocket, SHUT_RDWR);
        if (udpSocket >= 0) shutdown(udpSocket, SHUT_RDWR);
    }
};

#endif
