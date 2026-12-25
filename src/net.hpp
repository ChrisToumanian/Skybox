#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <filesystem>
#include <sstream>
#include <string>
#include <iomanip>
#include "world.hpp"

namespace skybox {
namespace fs = std::filesystem;
constexpr int protocol = 3;
inline bool validName(const std::string& s) {
    return !s.empty() && s.size() <= 16 &&
           s.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-") ==
               std::string::npos;
}
struct Network {
    Network();
    ~Network() { WSACleanup(); }
};
fs::path home();
struct Channel {
    SOCKET sock = INVALID_SOCKET;
    std::string in, out;
    bool failed = false;
    Channel() = default;
    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;
    ~Channel() { close(); }
    void close();
    void adopt(SOCKET s);
    void connectTo(const std::string& host, int port);
    void listenOn(std::string address, int port);
    bool pump();
    bool line(std::string& dest);
    template <class... T> void sendLine(const T&... args) {
        std::ostringstream s;
        s << std::setprecision(16);
        ((s << args << ' '), ...);
        out += s.str() + '\n';
    }
};
inline std::ostream& operator<<(std::ostream& s, Vec v) {
    return s << v.x << " " << v.y << " " << v.z;
}
inline std::istream& operator>>(std::istream& s, Vec& v) {
    return s >> v.x >> v.y >> v.z;
}
std::ostream& operator<<(std::ostream&, const Block&);
std::istream& operator>>(std::istream&, Block&);
std::string addressOf(const sockaddr_in&);
} // namespace skybox
