#include "auth.h"
#include <openssl/sha.h>
#include <sstream>
#include <iomanip>
#include <random>

// UserAccount constructors
UserAccount::UserAccount() 
    : username(""), passwordHash(""), role(UserRole::GUEST), 
      isLocked(false), failedAttempts(0) {}

UserAccount::UserAccount(const string& user, const string& passHash, UserRole r)
    : username(user), passwordHash(passHash), role(r), 
      isLocked(false), failedAttempts(0) {}

// AuthManager implementation
AuthManager::AuthManager() {
    // Initialize with default users
    addUser("admin", "admin123", UserRole::ADMIN);
    addUser("user", "user123", UserRole::USER);
    addUser("guest", "guest123", UserRole::GUEST);
}

string AuthManager::hashPassword(const string& password) {
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(password.c_str()), 
           password.length(), hash);
    
    stringstream ss;
    for (int i = 0; i < SHA256_DIGEST_LENGTH; i++) {
        ss << hex << setw(2) << setfill('0') << (int)hash[i];
    }
    return ss.str();
}

bool AuthManager::addUser(const string& username, const string& password, UserRole role) {
    lock_guard<mutex> lock(authMutex);
    
    // Check if the user already exists
    if (users.find(username) != users.end()) {
        return false;
    }
    
    // Create the new user
    UserAccount newAccount(username, hashPassword(password), role);
    users[username] = newAccount;
    
    return true;
}

AuthStatus AuthManager::authenticate(const string& username, 
                                     const string& password, 
                                     UserRole& outRole) {
    lock_guard<mutex> lock(authMutex);
    
    auto it = users.find(username);
    
    // User does not exist
    if (it == users.end()) {
        return AuthStatus::INVALID_CREDENTIALS;
    }
    
    UserAccount& account = it->second;
    
    // Verify if the account is locked
    if (account.isLocked) {
        return AuthStatus::ACCOUNT_LOCKED;
    }
    
    // Verify the password
    string hashedPassword = hashPassword(password);
    if (account.passwordHash != hashedPassword) {
        // Increment failed attempts
        account.failedAttempts++;
        
        // Lock the account if there are too many failed attempts
        if (account.failedAttempts >= MAX_FAILED_ATTEMPTS) {
            account.isLocked = true;
            return AuthStatus::ACCOUNT_LOCKED;
        }
        
        return AuthStatus::INVALID_CREDENTIALS;
    }
    
    // Successful authentication - reset failed attempts
    account.failedAttempts = 0;
    outRole = account.role;
    
    return AuthStatus::SUCCESS;
}

bool AuthManager::hasPermission(UserRole userRole, UserRole requiredRole) {
    // ADMIN can do anything
    if (userRole == UserRole::ADMIN) {
        return true;
    }
    
    // USER can perform USER and GUEST tasks
    if (userRole == UserRole::USER && 
        (requiredRole == UserRole::USER || requiredRole == UserRole::GUEST)) {
        return true;
    }
    
    // GUEST can only perform GUEST tasks
    if (userRole == UserRole::GUEST && requiredRole == UserRole::GUEST) {
        return true;
    }
    
    return false;
}

void AuthManager::unlockAccount(const string& username) {
    lock_guard<mutex> lock(authMutex);
    
    auto it = users.find(username);
    if (it != users.end()) {
        it->second.isLocked = false;
        it->second.failedAttempts = 0;
    }
}

uint64_t AuthManager::openSession() {
    lock_guard<mutex> lock(authMutex);

    // random_device reads random bits from the system, so a token is hard to guess
    random_device random;
    uint64_t token;
    do {
        token = (static_cast<uint64_t>(random()) << 32) | random();
    } while (token == 0 || !sessions.insert(token).second);   // 0 means "no session"
    return token;
}

bool AuthManager::isValidSession(uint64_t token) {
    lock_guard<mutex> lock(authMutex);
    return sessions.count(token) > 0;
}

void AuthManager::closeSession(uint64_t token) {
    lock_guard<mutex> lock(authMutex);
    sessions.erase(token);
}
