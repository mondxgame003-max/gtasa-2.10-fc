// SA-MP / open.mp server query (UDP 'i' info) on a background thread. Portable POSIX sockets.
#pragma once
#include <memory>
#include <string>

namespace flowui {

struct ServerInfo {
    int state = 0;            // 0 idle, 1 checking, 2 ok, 3 unreachable
    std::string hostname;
    int players = 0, maxPlayers = 0, pingMs = 0;
    bool password = false;
    std::string host;         // the address this result belongs to
    int port = 0;
};

class ServerQuery {
public:
    ServerQuery();
    ~ServerQuery();
    void Start(const std::string &host, int port);   // cancels nothing: a newer Start simply supersedes older results
    ServerInfo Get();                                // latest result (thread safe)
private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

}  // namespace flowui
