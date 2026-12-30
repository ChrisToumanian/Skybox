#include "net.hpp"
#include <stdexcept>

namespace skybox {
fs::path home() {
    wchar_t path[32768];
    GetModuleFileNameW(nullptr, path, 32768);
    return fs::path(path).parent_path() / "engine";
}
Network::Network() {
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data))
        throw std::runtime_error("Winsock startup failed");
}
void Channel::close() {
    if (sock != INVALID_SOCKET)
        closesocket(sock);
    sock = INVALID_SOCKET;
    in.clear();
    out.clear();
    failed = false;
}
void Channel::adopt(SOCKET s) {
    close();
    sock = s;
    u_long on = 1;
    if (s == INVALID_SOCKET || ioctlsocket(sock, FIONBIO, &on))
        throw std::runtime_error("Socket setup failed");
    setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, (const char*)&on, sizeof on);
}
void Channel::listenOn(std::string address, int port) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((u_short)port);
    if (inet_pton(AF_INET, address.c_str(), &a.sin_addr) != 1)
        throw std::runtime_error("bind must be an IPv4 address");
    adopt(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    int on = 1;
    setsockopt(sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&on, sizeof on);
    if (bind(sock, (sockaddr*)&a, sizeof a) != 0 || listen(sock, SOMAXCONN) != 0)
        throw std::runtime_error("Cannot listen on " + address + ":" + std::to_string(port) +
                                 ". Is another server running?");
}
void Channel::connectTo(const std::string& host, int port) {
    addrinfo hint{}, *res = nullptr;
    hint.ai_family = AF_INET;
    hint.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hint, &res))
        throw std::runtime_error("Address not found");
    adopt(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    int result = connect(sock, res->ai_addr, int(res->ai_addrlen));
    int err = WSAGetLastError();
    freeaddrinfo(res);
    if (result && err != WSAEWOULDBLOCK)
        throw std::runtime_error("Connection failed");
    if (result) {
        fd_set write, except;
        FD_ZERO(&write);
        FD_SET(sock, &write);
        except = write;
        timeval wait{3, 0};
        if (select(0, nullptr, &write, &except, &wait) <= 0 || FD_ISSET(sock, &except))
            throw std::runtime_error("No response. Check the address and start the server.");
    }
}
bool Channel::pump(size_t maxOutput) {
    if (failed || sock == INVALID_SOCKET || out.size() > maxOutput)
        return false;
    if (!out.empty()) {
        int sent = send(sock, out.data(), int(out.size()), 0);
        if (sent > 0)
            out.erase(0, sent);
        else if (WSAGetLastError() != WSAEWOULDBLOCK)
            return false;
    }
    char buffer[16384];
    for (int i = 0; i < 4; ++i) {
        int n = recv(sock, buffer, sizeof buffer, 0);
        if (n == 0)
            return false;
        if (n < 0)
            return WSAGetLastError() == WSAEWOULDBLOCK;
        in.append(buffer, n);
        if (in.size() > 262144)
            return false;
        if (n < sizeof buffer)
            return true;
    }
    return true;
}
bool Channel::line(std::string& dest) {
    size_t n = in.find('\n');
    if (n == std::string::npos) {
        if (in.size() > 1024)
            failed = true;
        return false;
    }
    if (n > 1024) {
        failed = true;
        return false;
    }
    dest.assign(in, 0, n);
    in.erase(0, n + 1);
    return true;
}
std::ostream& operator<<(std::ostream& s, const Block& b) {
    return s << b.id << ' ' << b.center << ' ' << b.axes.x << ' ' << b.axes.y << ' ' << b.size << ' '
             << b.finish;
}
std::istream& operator>>(std::istream& s, Block& b) {
    s >> b.id >> b.center >> b.axes.x >> b.axes.y >> b.size >> b.finish;
    if (!s || !b.id || !(b.size >= .25 && b.size <= 4) || !(b.center.length() < maxObjectDistance) ||
        fabs(b.axes.x.length() - 1) > .0001 || fabs(b.axes.y.length() - 1) > .0001 ||
        fabs(dot(b.axes.x, b.axes.y)) > .0001 || b.finish < 0 || b.finish >= 2 * materialCount)
        s.setstate(std::ios::failbit);
    b.axes.z = cross(b.axes.x, b.axes.y);
    return s;
}
std::string addressOf(const sockaddr_in& a) {
    char host[INET_ADDRSTRLEN]{};
    inet_ntop(AF_INET, &a.sin_addr, host, sizeof host);
    return host;
}
} // namespace skybox
