# Compiler and flags
CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -pthread -I./common -I./server -I./client
LDFLAGS = -pthread -lssl -lcrypto

# Directories
BIN_DIR = bin
SERVER_DIR = server
CLIENT_DIR = client
COMMON_DIR = common

# Source files
SERVER_SRCS = $(SERVER_DIR)/main.cpp $(SERVER_DIR)/auth.cpp $(COMMON_DIR)/logger.cpp
CLIENT_SRCS = $(CLIENT_DIR)/main.cpp $(CLIENT_DIR)/Client.cpp

# Output binaries
SERVER_BIN = $(BIN_DIR)/server
CLIENT_BIN = $(BIN_DIR)/client

.PHONY: all clean server client

all: $(BIN_DIR) server client

$(BIN_DIR):
	@mkdir -p $(BIN_DIR)

server: $(SERVER_SRCS)
	$(CXX) $(CXXFLAGS) $(SERVER_SRCS) -o $(SERVER_BIN) $(LDFLAGS)
	@echo "✓ Server built successfully"

client: $(CLIENT_SRCS)
	$(CXX) $(CXXFLAGS) $(CLIENT_SRCS) -o $(CLIENT_BIN) -pthread
	@echo "✓ Client built successfully"

clean:
	rm -rf $(BIN_DIR)
	@echo "✓ Cleaned"

# Tests (GoogleTest: sudo apt install libgtest-dev)
.PHONY: test
test: $(BIN_DIR)
	$(CXX) $(CXXFLAGS) tests/auth_test.cpp tests/server_test.cpp server/auth.cpp common/logger.cpp -o bin/tests -lgtest -lgtest_main $(LDFLAGS)
	./bin/tests
