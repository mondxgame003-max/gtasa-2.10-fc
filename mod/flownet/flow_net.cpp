// Flow Launcher: server list from connect.cfg + SA-MP / open.mp query.
//
// Reads <data dir>/connect.cfg (creates a template when missing), asks every server listed in it with the SA-MP
// UDP query protocol (open.mp answers the same query) and writes the answers to <data dir>/server_status.txt and
// to the log. It does not join the server yet: that is the next step (RakNet).
// SA-MP / open.mp UDP query client. Header-only, C++11, POSIX sockets.
// Works on Android (NDK r15c / clang 5), Linux, macOS/iOS.
#include <arpa/inet.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace samp {

struct Info {
    bool password = false;
    uint16_t players = 0, maxPlayers = 0;
    std::string hostname, gamemode, language;
    int pingMs = 0;
};

struct Player {
    uint8_t id = 0;
    std::string name;
    int32_t score = 0;
    uint32_t ping = 0;
};

struct Config {  // what the launcher hands to the game
    std::string host, nick = "Player", pass;
    uint16_t port = 7777;
};

namespace detail {

struct Reader {
    const uint8_t* p;
    size_t n, o = 0;
    bool ok = true;
    Reader(const std::vector<uint8_t>& v) : p(v.data()), n(v.size()) {}
    uint8_t u8() { if (o + 1 > n) { ok = false; return 0; } return p[o++]; }
    uint16_t u16() { uint16_t a = u8(); return a | (uint16_t)(u8() << 8); }
    uint32_t u32() { uint32_t a = u16(); return a | ((uint32_t)u16() << 16); }
    std::string str(size_t len) {
        if (o + len > n) { ok = false; return ""; }
        std::string s((const char*)p + o, len); o += len; return s;
    }
};

// Sends one query packet, returns payload (after the 11-byte echoed header).
inline bool request(const std::string& host, uint16_t port, uint8_t opcode,
                    std::vector<uint8_t>& payload, int timeoutMs) {
    addrinfo hints; std::memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) return false;
    sockaddr_in to = *(sockaddr_in*)res->ai_addr;
    freeaddrinfo(res);
    to.sin_port = htons(port);

    uint8_t pkt[11] = {'S', 'A', 'M', 'P'};
    std::memcpy(pkt + 4, &to.sin_addr, 4);   // IPv4 octets, network order
    pkt[8] = port & 0xFF; pkt[9] = port >> 8; pkt[10] = opcode;

    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return false;
    bool ok = false;
    if (sendto(s, pkt, sizeof pkt, 0, (sockaddr*)&to, sizeof to) == sizeof pkt) {
        auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        for (;;) {
            int left = (int)std::chrono::duration_cast<std::chrono::milliseconds>(
                           end - std::chrono::steady_clock::now()).count();
            pollfd pfd = {s, POLLIN, 0};
            if (left <= 0 || poll(&pfd, 1, left) <= 0) break;
            uint8_t buf[2048];
            sockaddr_in from; socklen_t fl = sizeof from;
            ssize_t r = recvfrom(s, buf, sizeof buf, 0, (sockaddr*)&from, &fl);
            if (r >= 11 && std::memcmp(buf, pkt, 11) == 0) {
                payload.assign(buf + 11, buf + r); ok = true; break;
            }
        }
    }
    close(s);
    return ok;
}

}  // namespace detail

inline bool queryInfo(const std::string& host, uint16_t port, Info& out, int timeoutMs = 3000) {
    std::vector<uint8_t> d;
    auto t0 = std::chrono::steady_clock::now();
    if (!detail::request(host, port, 'i', d, timeoutMs)) return false;
    out.pingMs = (int)std::chrono::duration_cast<std::chrono::milliseconds>(
                     std::chrono::steady_clock::now() - t0).count();
    detail::Reader r(d);
    out.password = r.u8() != 0;
    out.players = r.u16();
    out.maxPlayers = r.u16();
    out.hostname = r.str(r.u32());
    out.gamemode = r.str(r.u32());
    out.language = r.str(r.u32());
    return r.ok;
}

inline bool queryPlayers(const std::string& host, uint16_t port, std::vector<Player>& out,
                         int timeoutMs = 3000) {
    std::vector<uint8_t> d;
    if (!detail::request(host, port, 'c', d, timeoutMs)) return false;
    detail::Reader r(d);
    uint16_t count = r.u16();
    out.clear();
    for (uint16_t i = 0; i < count && r.ok; i++) {
        Player p;
        p.id = r.u8();
        p.name = r.str(r.u8());
        p.score = (int32_t)r.u32();
        p.ping = r.u32();
        out.push_back(p);
    }
    return r.ok;
}

// Simple "key=value" file written by the launcher: host= port= nick= pass=
inline bool loadConfig(const std::string& path, Config& cfg) {
    std::ifstream f(path);
    if (!f) return false;
    std::string line;
    while (std::getline(f, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        while (!v.empty() && (v.back() == '\r' || v.back() == '\n')) v.pop_back();
        if (k == "host") cfg.host = v;
        else if (k == "port") cfg.port = (uint16_t)std::atoi(v.c_str());
        else if (k == "nick") cfg.nick = v;
        else if (k == "pass") cfg.pass = v;
    }
    return !cfg.host.empty();
}

}  // namespace samp

#include <pthread.h>
#include <stdlib.h>
#include <sstream>
#include <map>

void FlowNetStart(const char *dataDir);
void FlowNetRun(const char *dataDir);

namespace {

struct Entry
{
    std::string key, host, pass;
    unsigned port = 7777;
};

const char *kTemplate =
    "# Flow Launcher - server list. Edit this file, then open the game again.\n"
    "# name: the player name used when joining\n"
    "name=Player\n"
    "# active: the server to join (one of the keys in the server.* lines below)\n"
    "active=local\n"
    "# server.<key>=<ip or domain>:<port>   (port 7777 if left out)\n"
    "server.local=127.0.0.1:7777\n"
    "#server.test2=example.com:7777\n"
    "# password.<key>=<server password>   (only if that server has one)\n"
    "#password.local=\n";

std::string Trim(const std::string &s)
{
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos)
        return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool ReadAll(const std::string &path, std::string &out)
{
    std::ifstream f(path.c_str());
    if (!f)
        return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

void WriteAll(const std::string &path, const std::string &text)
{
    std::ofstream f(path.c_str(), std::ios::trunc);
    f << text;
}

void SplitHostPort(const std::string &v, Entry &e)
{
    size_t c = v.rfind(':');
    if (c != std::string::npos && c + 1 < v.size())
    {
        e.host = Trim(v.substr(0, c));
        int p = atoi(v.substr(c + 1).c_str());
        e.port = (p > 0 && p < 65536) ? (unsigned)p : 7777;
    }
    else
    {
        e.host = Trim(v);
        e.port = 7777;
    }
}

void Run(const std::string &dir)
{
    const std::string path = dir + "/connect.cfg";
    std::string text;
    if (!ReadAll(path, text))
    {
        WriteAll(path, kTemplate);
        text = kTemplate;
        fprintf(stderr, "FlowNet: created %s\n", path.c_str());
    }

    std::string name = "Player", active;
    std::vector<Entry> servers;
    std::map<std::string, std::string> passwords;

    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line))
    {
        line = Trim(line);
        if (line.empty() || line[0] == '#')
            continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        std::string k = Trim(line.substr(0, eq)), v = Trim(line.substr(eq + 1));
        if (k == "name")
            name = v;
        else if (k == "active")
            active = v;
        else if (k.compare(0, 7, "server.") == 0)
        {
            Entry e;
            e.key = k.substr(7);
            SplitHostPort(v, e);
            if (!e.host.empty())
                servers.push_back(e);
        }
        else if (k.compare(0, 9, "password.") == 0)
            passwords[k.substr(9)] = v;
    }

    std::ostringstream out;
    out << "name=" << name << "\nactive=" << active << "\n\n";
    if (servers.empty())
        out << "no server.<key>=ip:port lines in connect.cfg\n";

    for (size_t i = 0; i < servers.size(); i++)
    {
        Entry &e = servers[i];
        e.pass = passwords[e.key];
        samp::Info info;
        std::ostringstream row;
        row << (e.key == active ? "* " : "  ") << "[" << e.key << "] " << e.host << ":" << e.port << " -> ";
        if (samp::queryInfo(e.host, (uint16_t)e.port, info, 2000))
            row << "OK \"" << info.hostname << "\" | " << info.gamemode << " | " << info.language << " | players "
                << info.players << "/" << info.maxPlayers << " | ping " << info.pingMs << " ms | password: "
                << (info.password ? "yes" : "no");
        else
            row << "no answer (wrong ip/port, server off, or the server's query is disabled)";
        out << row.str() << "\n";
        fprintf(stderr, "FlowNet: %s\n", row.str().c_str());
    }
    if (!active.empty())
    {
        bool found = false;
        for (size_t i = 0; i < servers.size(); i++)
            found = found || servers[i].key == active;
        if (!found)
            out << "\nactive=" << active << " is not in the server list\n";
    }
    WriteAll(dir + "/server_status.txt", out.str());
}

void *Thread(void *arg)
{
    std::string *dir = static_cast<std::string *>(arg);
    Run(*dir);
    delete dir;
    return 0;
}

} // namespace

void FlowNetRun(const char *dataDir)
{
    Run(dataDir);
}

void FlowNetStart(const char *dataDir)
{
    std::string *dir = new std::string(dataDir);
    pthread_t t;
    if (pthread_create(&t, 0, Thread, dir) == 0)
        pthread_detach(t);
    else
        delete dir;
}
