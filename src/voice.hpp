#pragma once
#include <algorithm>
#include <string>
#include <string_view>

namespace skybox::voice {
inline constexpr std::size_t maxBytes = 120; // One 20 ms Opus packet.
inline constexpr double range = 42.;

inline float gain(double meters) {
    if (!(meters >= 0. && meters < range)) return 0.f;
    // Full volume across a table, about -23 dB at 100 ft, then fade to silence.
    double distance = std::max(0., meters - 2.) / 8.;
    double fade = std::min(1., (range - meters) / (range - 30.48));
    return float(fade / (1. + distance * distance));
}

inline std::string encode(std::string_view raw) {
    if (raw.empty() || raw.size() > maxBytes) return {};
    constexpr char digits[] = "0123456789abcdef";
    std::string hex;
    hex.reserve(2 * raw.size());
    for (unsigned char byte : raw) {
        hex += digits[byte >> 4];
        hex += digits[byte & 15];
    }
    return hex;
}

inline bool valid(std::string_view hex) {
    return !hex.empty() && hex.size() <= 2 * maxBytes && hex.size() % 2 == 0 &&
           hex.find_first_not_of("0123456789abcdefABCDEF") == std::string_view::npos;
}

inline std::string decode(std::string_view hex) {
    if (!valid(hex)) return {};
    auto digit = [](char c) {
        if (c >= 'a') return c - 'a' + 10;
        if (c >= 'A') return c - 'A' + 10;
        return c - '0';
    };
    std::string raw;
    raw.reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2)
        raw += char((digit(hex[i]) << 4) | digit(hex[i + 1]));
    return raw;
}
} // namespace skybox::voice
