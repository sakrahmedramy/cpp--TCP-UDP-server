#ifndef CLIENT_HANDLER_H
#define CLIENT_HANDLER_H

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <string>
#include <cstring>
#include <thread>
#include "../common/protocol.h"
#include "../common/logger.h"
#include "auth.h"

using namespace std;

class ClientHandler {
private:
    int clientSocket;
    struct sockaddr_in clientAddr;
    AuthManager& authManager;
    bool authenticated;
    UserRole clientRole;
    uint64_t sessionToken;       // 0 = not logged in
    string clientIP;
    
    bool receiveMessage(MessageHeader& header, void* payload, size_t maxPayloadSize) {
        // Receive header
        ssize_t received = recv(clientSocket, &header, sizeof(MessageHeader), MSG_WAITALL);
        if (received != sizeof(MessageHeader)) {
            return false;
        }
        header.length = ntohl(header.length);
        header.timestamp = be64toh(header.timestamp);
        
        // Receive payload if any
        if (header.length > 0) {
            if (header.length > maxPayloadSize) {
                globalLogger.error("Payload size exceeds maximum: " + to_string(header.length));
                return false;
            }
            received = recv(clientSocket, payload, header.length, MSG_WAITALL);
            if (received != static_cast<ssize_t>(header.length)) {
                return false;
            }
        }
        return true;
    }
    
    bool sendMessage(MessageType type, const void* payload, uint32_t payloadSize) {
        MessageHeader header;
        header.type = type;
        header.length = htonl(payloadSize);
        header.timestamp = htobe64(time(nullptr));
        
        // Send header
        if (send(clientSocket, &header, sizeof(MessageHeader), MSG_NOSIGNAL) != sizeof(MessageHeader)) {
            return false;
        }
        
        // Send payload if any
        if (payloadSize > 0) {
            if (send(clientSocket, payload, payloadSize, MSG_NOSIGNAL) != static_cast<ssize_t>(payloadSize)) {
                return false;
            }
        }
        return true;
    }
    
    void handleAuthentication(const AuthRequest& authReq) {
        AuthResponse authResp;
        memset(&authResp, 0, sizeof(AuthResponse));
        
        string username(authReq.username);
        string password(authReq.password);
        
        authResp.status = authManager.authenticate(username, password, clientRole);
        authResp.role = clientRole;
        
        // A new login replaces the old session
        authManager.closeSession(sessionToken);
        sessionToken = 0;
        
        if (authResp.status == AuthStatus::SUCCESS) {
            authenticated = true;
            sessionToken = authManager.openSession();
            authResp.token = htobe64(sessionToken);
            strcpy(authResp.message, "Authentication successful");
            globalLogger.info("Client " + clientIP + " authenticated as " + username);
        } else {
            authenticated = false;
            strcpy(authResp.message, "Authentication failed");
            globalLogger.warning("Failed authentication attempt from " + clientIP + " for user " + username);
        }
        
        sendMessage(MessageType::AUTH_RESPONSE, &authResp, sizeof(AuthResponse));
    }
    
    void handleDataRequest(const DataMessage& dataMsg) {
        if (!authenticated) {
            sendErrorMessage("Not authenticated");
            return;
        }
        
        globalLogger.info("Data request from " + clientIP + ": " + string(dataMsg.data));
        
        // Echo back the data (simple example)
        DataMessage response;
        memset(&response, 0, sizeof(DataMessage));
        snprintf(response.data, MAX_MESSAGE_LEN, "Server received: %s", dataMsg.data);
        
        sendMessage(MessageType::DATA_RESPONSE, &response, sizeof(DataMessage));
    }
    
    void handleCommand(const DataMessage& cmdMsg) {
        if (!authenticated) {
            sendErrorMessage("Not authenticated");
            return;
        }
        
        // Check if user has admin privileges
        if (!authManager.hasPermission(clientRole, UserRole::ADMIN)) {
            sendErrorMessage("Insufficient privileges");
            globalLogger.warning("Unauthorized command attempt from " + clientIP);
            return;
        }
        
        globalLogger.info("Admin command from " + clientIP + ": " + string(cmdMsg.data));
        
        DataMessage response;
        memset(&response, 0, sizeof(DataMessage));
        strcpy(response.data, "Command executed successfully");
        
        sendMessage(MessageType::DATA_RESPONSE, &response, sizeof(DataMessage));
    }
    
    void sendErrorMessage(const string& errorMsg) {
        DataMessage errMsg;
        memset(&errMsg, 0, sizeof(DataMessage));
        strncpy(errMsg.data, errorMsg.c_str(), MAX_MESSAGE_LEN - 1);
        sendMessage(MessageType::ERROR, &errMsg, sizeof(DataMessage));
    }

public:
    ClientHandler(int socket, struct sockaddr_in addr, AuthManager& authMgr) 
        : clientSocket(socket), clientAddr(addr), authManager(authMgr),
          authenticated(false), clientRole(UserRole::GUEST), sessionToken(0) {
        clientIP = string(inet_ntoa(clientAddr.sin_addr)) + ":" + to_string(ntohs(clientAddr.sin_port));
    }
    
    ~ClientHandler() {
        authManager.closeSession(sessionToken);
        close(clientSocket);
    }
    
    void handle() {
        globalLogger.info("New client connected: " + clientIP);
        
        MessageHeader header;
        char buffer[BUFFER_SIZE];
        
        while (true) {
            memset(buffer, 0, BUFFER_SIZE);
            
            if (!receiveMessage(header, buffer, BUFFER_SIZE)) {
                globalLogger.info("Client disconnected: " + clientIP);
                break;
            }
            
            switch (header.type) {
                case MessageType::AUTH_REQUEST:
                    handleAuthentication(*reinterpret_cast<AuthRequest*>(buffer));
                    break;
                    
                case MessageType::DATA_REQUEST:
                    handleDataRequest(*reinterpret_cast<DataMessage*>(buffer));
                    break;
                    
                case MessageType::COMMAND:
                    handleCommand(*reinterpret_cast<DataMessage*>(buffer));
                    break;
                    
                case MessageType::HEARTBEAT:
                    sendMessage(MessageType::HEARTBEAT, nullptr, 0);
                    break;
                    
                case MessageType::DISCONNECT:
                    globalLogger.info("Client requested disconnect: " + clientIP);
                    return;
                    
                default:
                    globalLogger.warning("Unknown message type from " + clientIP);
                    sendErrorMessage("Unknown message type");
                    break;
            }
        }
    }
};

#endif 
