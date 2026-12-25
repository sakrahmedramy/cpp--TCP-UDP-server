#ifndef AUTH_H
#define AUTH_H

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include "../common/protocol.h"

using namespace std;

struct UserAccount {
    string username;
    string passwordHash;
    UserRole role;
    bool isLocked;
    int failedAttempts;
    
    UserAccount();
    UserAccount(const string& user, const string& passHash, UserRole r);
};

class AuthManager {
private:
    unordered_map<string, UserAccount> users;
    unordered_set<uint64_t> sessions;    // tokens of the clients that are logged in
    mutex authMutex;
    const int MAX_FAILED_ATTEMPTS = 3;
    
    string hashPassword(const string& password);

public:
    AuthManager();
    bool addUser(const string& username, const string& password, UserRole role);
    AuthStatus authenticate(const string& username, const string& password, UserRole& outRole);
    bool hasPermission(UserRole role, UserRole requiredRole);
    void unlockAccount(const string& username);

    // A session starts at login and ends when the TCP client disconnects
    uint64_t openSession();
    bool isValidSession(uint64_t token);
    void closeSession(uint64_t token);
};

#endif 