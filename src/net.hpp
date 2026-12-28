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
// Protocol 13 streams a bounded neighbourhood per connection, with silent
// additions/evictions and an atomic change of region before each ARRIVE.
constexpr int protocol = 14;
// Protocol 12 carries colors above the seven visibility bits in VISITOR.
// Keeping a single gear field leaves the optional light, seat and swim
// fields unambiguous, even with a pre-WEAR snapshot already in flight.
constexpr unsigned outfitBits = 7;
constexpr int outfitMask = (1 << outfitBits) - 1;
inline uint32_t visitorGear(int outfit, uint32_t wardrobe) {
    return uint32_t(outfit) | (wardrobe << outfitBits);
}
// Opted-in receivers get an additional seven bits above wardrobe. A packet
// queued before the handshake still decodes as the original explorer.
constexpr unsigned appearanceShift = outfitBits + 21;
inline bool readGear(int64_t gear, Visitor& visitor, bool styled=false) {
    if (gear < 0 || (gear >> (appearanceShift + (styled ? 7 : 0)))) return false;
    const int code = int(gear >> appearanceShift);
    visitor.look = {2-(code & 1), (code>>1)&7, (code>>4)&7};
    visitor.outfit = int(gear & outfitMask);
    visitor.wardrobe = (uint32_t(gear) >> outfitBits) & wardrobeMask;
    return true;
}
// Public destination labels are not player IDs or file names. Keep their
// display case and normalize whitespace before comparing or persisting them.
constexpr int maxTravelPins = 32;
inline std::string travelName(std::string s) {
    if (s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-.'") !=
        std::string::npos) return {};
    std::istringstream words(s);
    std::string name, word;
    while (words >> word) {
        if (!name.empty()) name += ' ';
        name += word;
        if (name.size() > 32) return {};
    }
    return name;
}
inline bool validWorldName(const std::string& name) {
    if (name.empty() || name.size()>32 || name.front()==' ' || name.back()==' ' ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-")!=std::string::npos)
        return false;
    std::string upper=name;
    for (char& c : upper) if (c>='a' && c<='z') c=char(c-'a'+'A');
    return upper!="CON" && upper!="PRN" && upper!="AUX" && upper!="NUL" &&
        !(upper.size()==4 && (upper.substr(0,3)=="COM" || upper.substr(0,3)=="LPT") &&
          upper[3]>='0' && upper[3]<='9');
}
inline bool validName(const std::string& s) {
    return !s.empty() && s.size() <= 16 &&
           s.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-") ==
               std::string::npos;
}
// Chat uses a single UTF-8 line. Size the wire limit for 180 UTF-16 units.
constexpr int chatLimit = 180;
inline bool chatChar(wchar_t c) {
    return c >= 32 && !(c >= 127 && c <= 159) &&
           !(c >= 0x2028 && c <= 0x202e) && !(c >= 0x2066 && c <= 0x2069);
}
inline std::wstring chatText(std::string& text) {
    auto start = text.find_first_not_of(' ');
    if (start == std::string::npos) return {};
    text = text.substr(start, text.find_last_not_of(' ') - start + 1);
    if (text.size() > 3 * chatLimit || text.front() == '/') return {};
    wchar_t buffer[chatLimit];
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()),
                                    buffer, chatLimit);
    if (!count || !std::all_of(buffer, buffer+count, chatChar)) return {};
    return {buffer, buffer+count};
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
    bool pump(size_t maxOutput = 4 * 1024 * 1024);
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
