#include "visuals.hpp"
#include <bcrypt.h>
#include <fstream>

namespace skybox {
namespace {
std::string digest(const std::string& data) {
    UCHAR result[32];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)data.data(), ULONG(data.size()),
                   result, sizeof result) != 0)
        return {};
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (auto byte : result)
        out << std::setw(2) << unsigned(byte);
    return out.str();
}
} // namespace
fs::path Visuals::cached(const Asset& a) const {
    return folder / (a.digest + ".bin");
}
bool Visuals::open(const std::string& world) {
    if (!validWorldName(world)) return false;
    std::error_code ec;
    auto previous=folder;
    folder=home().parent_path()/"worlds"/world/"cache";
    fs::create_directories(folder,ec);
    if (!ec && previous!=folder && !previous.empty()) {
        for (const auto& a : assets) {
            if (!a.ready || a.digest.empty()) continue;
            fs::copy_file(previous/(a.digest+".bin"),cached(a),fs::copy_options::skip_existing,ec);
        }
    }
    return true;
}
void Visuals::cacheIcon(const std::string& png) const {
    if (folder.empty() || png.empty()) return;
    std::ofstream out(folder/(digest(png)+".png"),std::ios::binary);
    out.write(png.data(),png.size());
}

bool Visuals::accept(Furniture& furniture, int slot, const std::string& data, bool cache) {
    auto& a = assets[slot];
    if (digest(data) != a.digest)
        return false;
    a.ready = furniture.load(slot, data);
    if (a.ready && cache) {
        std::error_code ec;
        fs::create_directories(folder, ec);
        if (!ec) {
            auto path = cached(a);
            std::ofstream out(path, std::ios::binary);
            out.write(data.data(), data.size());
        }
    }
    return true;
}

bool Visuals::announce(Furniture& furniture, std::istream& in, int& slot) {
    Asset a;
    if (!(in >> slot >> a.kind >> a.half >> a.color >> a.bytes >> a.digest) ||
        slot < tv || slot >= materialCount || a.kind < 0 || a.kind > show::Camera ||
        (slot == tv && a.kind != 1) || (slot == litTable && a.kind != 2) ||
        !(std::min({a.half.x, a.half.y, a.half.z}) >= .01 &&
          std::max({a.half.x, a.half.z}) <= (a.kind>=19 ? 6 : 1) && a.half.y <= (a.kind>=19 ? 6 : a.kind == 18 ? 5 : 1)) ||
        (a.kind == 18 && a.bytes > 40) || a.color > 0xffffff || a.bytes > (12u << 20) ||
        (a.bytes && (a.digest.size() != 64 ||
            a.digest.find_first_not_of("0123456789abcdef") != std::string::npos)))
        return false;
    size_t total = a.bytes;
    int screens = int(a.kind == 1 && a.bytes);
    for (int i = tv; i < materialCount; ++i) {
        if (i == slot)
            continue;
        total += assets[i].bytes;
        screens += int(assets[i].kind == 1 && assets[i].bytes);
    }
    std::getline(in >> std::ws, a.name);
    while (!a.name.empty() && a.name.back() == ' ')
        a.name.pop_back();
    if (a.name.empty() || a.name.size() > 20 || total > (32u << 20) || screens > 4 ||
        a.name.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_- ") !=
            std::string::npos)
        return false;
    parts[slot].clear();
    furniture.erase(slot);
    assets[slot] = a;
    requested[slot]=false;
    return true;
}

// Model data is needed only by visible neighbourhoods and browsed tools.
// Resolve a cache hit before asking the server, once per asset revision.
void Visuals::need(Channel& net, Furniture& furniture, int slot) {
    if (slot<tv || slot>=materialCount || requested[slot]) return;
    auto& a=assets[slot];
    if (!a.bytes || a.ready) return;
    requested[slot]=true;
    std::ifstream file(cached(a), std::ios::binary | std::ios::ate);
    if (file && file.tellg() == std::streamoff(a.bytes)) {
        std::string data(a.bytes, '\0');
        if (file.seekg(0).read(data.data(), a.bytes) && accept(furniture, slot, data, false))
            return;
    }
    net.sendLine("FETCH", slot, a.digest);
}

bool Visuals::begin(std::istream& in) {
    size_t pos;
    return bool(in >> chunk >> pos >> remaining) && chunk >= tv && chunk < materialCount &&
           !assets[chunk].ready && pos == parts[chunk].size() && remaining && remaining <= 32768 &&
           pos + remaining <= assets[chunk].bytes;
}

bool Visuals::consume(Channel& net, Furniture& furniture) {
    auto& data = parts[chunk];
    size_t n = std::min(remaining, net.in.size());
    data.append(net.in, 0, n);
    net.in.erase(0, n);
    remaining -= n;
    if (!remaining && data.size() == assets[chunk].bytes) {
        bool ok = accept(furniture, chunk, data, true);
        std::string().swap(data);
        return ok;
    }
    return true;
}
} // namespace skybox
