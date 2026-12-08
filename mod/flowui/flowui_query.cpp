#include "flowui_query.h"
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace flowui {

struct ServerQuery::Impl {
    std::mutex m;
    ServerInfo info;
    unsigned generation = 0;
};

namespace {
bool ReadStr(const unsigned char *d, size_t n, size_t &p, std::string &out) {
    if (p + 4 > n) return false;
    unsigned len = d[p] | (d[p + 1] << 8) | (d[p + 2] << 16) | ((unsigned)d[p + 3] << 24);
    p += 4;
    if (len > 512 || p + len > n) return false;
    out.assign((const char *)d + p, len);
    p += len;
    return true;
}

bool Query(const std::string &host, int port, ServerInfo &out) {
    addrinfo hints; memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
    addrinfo *res = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res) return false;
    sockaddr_in to = *(sockaddr_in *)res->ai_addr;
    freeaddrinfo(res);
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return false;
    unsigned char req[11] = {'S', 'A', 'M', 'P'};
    memcpy(req + 4, &to.sin_addr.s_addr, 4);           // the server's own address, as the protocol wants
    req[8] = (unsigned char)(port & 0xFF); req[9] = (unsigned char)(port >> 8);
    req[10] = 'i';
    bool ok = false;
    for (int attempt = 0; attempt < 2 && !ok; attempt++) {
        std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
        if (sendto(fd, req, sizeof req, 0, (sockaddr *)&to, sizeof to) < 0) break;
        fd_set fds; FD_ZERO(&fds); FD_SET(fd, &fds);
        timeval tv; tv.tv_sec = 1; tv.tv_usec = 200000;
        if (select(fd + 1, &fds, nullptr, nullptr, &tv) <= 0) continue;
        unsigned char buf[1500];
        ssize_t n = recvfrom(fd, buf, sizeof buf, 0, nullptr, nullptr);
        int ms = (int)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        if (n < 11 + 1 + 2 + 2 + 4 || memcmp(buf, "SAMP", 4) != 0 || buf[10] != 'i') continue;
        size_t p = 11;
        out.password = buf[p++] != 0;
        out.players = buf[p] | (buf[p + 1] << 8); p += 2;
        out.maxPlayers = buf[p] | (buf[p + 1] << 8); p += 2;
        if (!ReadStr(buf, (size_t)n, p, out.hostname)) continue;
        out.pingMs = ms;
        ok = true;
    }
    close(fd);
    return ok;
}
}  // namespace

ServerQuery::ServerQuery() : impl_(std::make_shared<Impl>()) {}
ServerQuery::~ServerQuery() {}  // detached workers keep Impl alive through their own shared_ptr

void ServerQuery::Start(const std::string &host, int port) {
    unsigned gen;
    {
        std::lock_guard<std::mutex> l(impl_->m);
        gen = ++impl_->generation;
        impl_->info = ServerInfo();
        impl_->info.state = 1; impl_->info.host = host; impl_->info.port = port;
    }
    std::shared_ptr<Impl> im = impl_;
    std::thread([im, host, port, gen]() {
        ServerInfo r; r.host = host; r.port = port;
        bool ok = Query(host, port, r);
        r.state = ok ? 2 : 3;
        std::lock_guard<std::mutex> l(im->m);
        if (im->generation == gen) im->info = r;   // ignore answers for an address that was replaced meanwhile
    }).detach();
}

ServerInfo ServerQuery::Get() {
    std::lock_guard<std::mutex> l(impl_->m);
    return impl_->info;
}

}  // namespace flowui
