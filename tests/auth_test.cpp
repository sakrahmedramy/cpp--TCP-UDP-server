#include <gtest/gtest.h>
#include "../server/auth.h"

// Every test gets a new AuthManager with the default users
class AuthTest : public ::testing::Test {
protected:
    AuthManager auth;
    UserRole role = UserRole::GUEST;
};

TEST_F(AuthTest, CorrectPasswordGivesTheRole) {
    EXPECT_EQ(auth.authenticate("admin", "admin123", role), AuthStatus::SUCCESS);
    EXPECT_EQ(role, UserRole::ADMIN);
}

TEST_F(AuthTest, UnknownUserIsRefused) {
    EXPECT_EQ(auth.authenticate("nobody", "x", role), AuthStatus::INVALID_CREDENTIALS);
}

TEST_F(AuthTest, AccountIsLockedAfterThreeWrongPasswords) {
    EXPECT_EQ(auth.authenticate("user", "bad", role), AuthStatus::INVALID_CREDENTIALS);
    EXPECT_EQ(auth.authenticate("user", "bad", role), AuthStatus::INVALID_CREDENTIALS);
    EXPECT_EQ(auth.authenticate("user", "bad", role), AuthStatus::ACCOUNT_LOCKED);

    // Even the right password does not work now
    EXPECT_EQ(auth.authenticate("user", "user123", role), AuthStatus::ACCOUNT_LOCKED);

    auth.unlockAccount("user");
    EXPECT_EQ(auth.authenticate("user", "user123", role), AuthStatus::SUCCESS);
}

TEST_F(AuthTest, GoodLoginResetsTheCounter) {
    auth.authenticate("user", "bad", role);
    auth.authenticate("user", "bad", role);
    auth.authenticate("user", "user123", role);

    // This is wrong password number 1 again, not number 3
    EXPECT_EQ(auth.authenticate("user", "bad", role), AuthStatus::INVALID_CREDENTIALS);
}

TEST_F(AuthTest, SessionWorksUntilItIsClosed) {
    uint64_t token = auth.openSession();
    EXPECT_TRUE(auth.isValidSession(token));
    EXPECT_FALSE(auth.isValidSession(token + 1));

    auth.closeSession(token);
    EXPECT_FALSE(auth.isValidSession(token));
}

TEST_F(AuthTest, OnlyAdminHasAdminPermission) {
    EXPECT_TRUE(auth.hasPermission(UserRole::ADMIN, UserRole::ADMIN));
    EXPECT_FALSE(auth.hasPermission(UserRole::USER, UserRole::ADMIN));
    EXPECT_FALSE(auth.hasPermission(UserRole::GUEST, UserRole::USER));
}
