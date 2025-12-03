#ifndef AUTH_H
#define AUTH_H

#include <string>
#include <unordered_map>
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
    mutex authMutex;
    const int MAX_FAILED_ATTEMPTS = 3;
    
    string hashPassword(const string& password);

public:
    AuthManager();
    bool addUser(const string& username, const string& password, UserRole role);
    AuthStatus authenticate(const string& username, const string& password, UserRole& outRole);
    bool hasPermission(UserRole role, UserRole requiredRole);
    void unlockAccount(const string& username);
};

#endif 