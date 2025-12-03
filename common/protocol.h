#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <cstdint>

// Protocol constants
#define BUFFER_SIZE 4096
#define MAX_USERNAME_LEN 32
#define MAX_PASSWORD_LEN 64
#define MAX_MESSAGE_LEN 1024

// Message types
enum class MessageType : uint8_t {
    AUTH_REQUEST = 0x01,
    AUTH_RESPONSE = 0x02,
    DATA_REQUEST = 0x03,
    DATA_RESPONSE = 0x04,
    COMMAND = 0x05,
    HEARTBEAT = 0x06,
    DISCONNECT = 0x07,
    ERROR = 0xFF
};

// User roles
enum class UserRole : uint8_t {
    GUEST = 0x01,
    USER = 0x02,
    ADMIN = 0x03
};

// Authentication status
enum class AuthStatus : uint8_t {
    SUCCESS = 0x00,
    INVALID_CREDENTIALS = 0x01,
    ACCOUNT_LOCKED = 0x02,
    INSUFFICIENT_PRIVILEGES = 0x03,
    SERVER_ERROR = 0x04
};

// Message header structure
struct MessageHeader {
    MessageType type;
    uint32_t length;
    uint64_t timestamp;
} __attribute__((packed));

// Authentication request
struct AuthRequest {
    char username[MAX_USERNAME_LEN];
    char password[MAX_PASSWORD_LEN];
} __attribute__((packed));

// Authentication response
struct AuthResponse {
    AuthStatus status;
    UserRole role;
    char message[MAX_MESSAGE_LEN];
} __attribute__((packed));

// Generic data message
struct DataMessage {
    char data[MAX_MESSAGE_LEN];
} __attribute__((packed));

#endif 