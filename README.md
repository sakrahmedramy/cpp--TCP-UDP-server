# Multithreaded TCP/UDP Server in C++

A Linux client-server application written with raw POSIX sockets and `std::thread`, without a networking library. Clients log in over TCP, send messages, and get an answer. UDP is used for quick messages, with a token received at login.

## How it works

- **Threads:** one thread accepts TCP connections, one reads UDP messages, and every TCP client gets its own thread.
- **Message format:** TCP sends a stream of bytes and does not keep message boundaries. So every message starts with a 13-byte header (type, length, timestamp). The receiver reads the header first, then exactly `length` bytes. Numbers are sent in network byte order.
- **Login:** passwords are stored as SHA-256 hashes. After 3 wrong passwords the account is locked. A `mutex` protects the user list, because many client threads use it.
- **UDP login:** UDP has no connection, so the server cannot know who sent a message. At login, the client gets a random 64-bit token over TCP and puts it in every UDP message. The token stops working when the TCP client disconnects.
- **Lost UDP messages:** the client waits at most 1 second for a UDP answer, because UDP does not guarantee delivery.
- **Roles:** `ADMIN`, `USER` and `GUEST`. Only `ADMIN` can run a `COMMAND` message.
- **Shutdown:** on Ctrl+C the server calls `shutdown()` on its sockets. This wakes the threads blocked in `accept()` and `recv()`, so all of them can finish and be joined.
- **Logging:** connections, logins and messages are written to `server.log`. A `mutex` keeps lines from different threads from mixing.

| Folder | Contents |
|---|---|
| `server/` | connections, client threads, login |
| `client/` | command-line client |
| `common/` | message format and logger |
| `tests/` | GoogleTest tests |

## Running

Linux or WSL, with g++ (C++17), make and OpenSSL:

```bash
sudo apt install build-essential libssl-dev
make
./bin/server            # default ports: TCP 8080, UDP 8081
```

In a second terminal:

```bash
./bin/client 127.0.0.1 8080
```

To use other ports: `./bin/server <tcp port> <udp port>`. The client sends UDP to the TCP port + 1.

Demo accounts: `admin/admin123`, `user/user123`, `guest/guest123`.

Example (shortened):

```
Username: admin
Password: admin123
✓ Authentication successful! Role: ADMIN
> hello
Server: Server received: hello
> /udp ping
[INFO] Sent UDP message: ping
Server (UDP): UDP Echo: ping
> /quit
```

## Tests

```bash
sudo apt install libgtest-dev
make test
```

There are 18 tests. The server tests start the real server and connect to it with real sockets. They check, for example:

- a message sent in several pieces, and several messages sent together
- 10 clients connected at the same time
- account lock after 3 wrong passwords
- UDP messages without a valid token, or after the client disconnected
- shutdown while a client is still connected

## Limitations

- **No encryption:** passwords and tokens travel over the network as plain text. TLS would fix this.
- **Weak password storage:** SHA-256 without salt is fast to guess. bcrypt or Argon2 would be better.
- **Accounts are in memory:** they are written in the code and the locks are lost at restart.
- **One thread per client:** simple, but it does not scale to thousands of clients. A thread pool or `epoll` would.
