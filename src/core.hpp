// Pure C++ (no Geode): randomness and level planning, so it can be tested alone.
#pragma once
#include <array>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace core {

inline uint32_t rotl(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }

inline void quarter(uint32_t& a, uint32_t& b, uint32_t& c, uint32_t& d) {
    a += b; d ^= a; d = rotl(d, 16);
    c += d; b ^= c; b = rotl(b, 12);
    a += b; d ^= a; d = rotl(d, 8);
    c += d; b ^= c; b = rotl(b, 7);
}

// ChaCha20 block function (RFC 8439).
inline std::array<uint32_t, 16> chachaBlock(std::array<uint32_t, 8> const& key,
                                            uint32_t counter,
                                            std::array<uint32_t, 3> const& nonce) {
    std::array<uint32_t, 16> s = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574,
        key[0], key[1], key[2], key[3], key[4], key[5], key[6], key[7],
        counter, nonce[0], nonce[1], nonce[2]};
    auto x = s;
    for (int i = 0; i < 10; i++) {
        quarter(x[0], x[4], x[8], x[12]);  quarter(x[1], x[5], x[9], x[13]);
        quarter(x[2], x[6], x[10], x[14]); quarter(x[3], x[7], x[11], x[15]);
        quarter(x[0], x[5], x[10], x[15]); quarter(x[1], x[6], x[11], x[12]);
        quarter(x[2], x[7], x[8], x[13]);  quarter(x[3], x[4], x[9], x[14]);
    }
    for (int i = 0; i < 16; i++) x[i] += s[i];
    return x;
}

inline int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Reads the first 64 hex characters (256 bits). False if the text is not valid.
inline bool parseSeed(std::string const& text, std::array<uint32_t, 8>& key) {
    std::string hex;
    for (char c : text) {
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        if (hexValue(c) < 0) return false;
        hex += c;
    }
    if (hex.size() < 64) return false;
    for (int w = 0; w < 8; w++) {
        uint32_t v = 0;
        for (int i = 0; i < 8; i++) v = (v << 4) | hexValue(hex[w * 8 + i]);
        key[w] = v;
    }
    return true;
}

inline std::string seedToHex(std::array<uint32_t, 8> const& key) {
    std::string out;
    char buf[9];
    for (auto w : key) {
        std::snprintf(buf, sizeof(buf), "%08x", static_cast<unsigned>(w));
        out += buf;
    }
    return out;
}

inline std::array<uint32_t, 8> osSeed() {
    std::random_device rd;
    std::array<uint32_t, 8> key;
    for (auto& w : key) w = rd();
    return key;
}

// true = floor spike is real (jump). false = ceiling spike is real (stay down).
inline std::vector<bool> makePlan(std::array<uint32_t, 8> const& key, int length) {
    std::vector<bool> plan;
    std::array<uint32_t, 16> block{};
    for (int i = 0; i < length; i++) {
        if (i % 512 == 0) block = chachaBlock(key, i / 512, {0, 0, 0});
        plan.push_back((block[(i % 512) / 32] >> (i % 32)) & 1u);
    }
    return plan;
}

constexpr float FIRST_X = 615.f;
constexpr float UNIT = 30.f;       // one editor block
constexpr float FLOOR_Y = 15.f;
constexpr float CEILING_Y = 75.f;  // third block up

inline float slotX(int i, int spacingBlocks) { return FIRST_X + i * spacingBlocks * UNIT; }

// Object keys: 1=id, 2=x, 3=y, 5=flip vertically, 32=scale, 121=no touch.
inline std::string spike(float x, float y, bool ceiling, bool real, int hintPercent) {
    std::string s = "1,8,2," + std::to_string(static_cast<int>(x)) +
                    ",3," + std::to_string(static_cast<int>(y));
    if (ceiling) s += ",5,1";
    if (!real) {
        s += ",121,1";
        if (hintPercent > 0) {
            char buf[32];
            int scale = 100 - hintPercent;
            std::snprintf(buf, sizeof(buf), ",32,%d.%02d", scale / 100, scale % 100);
            s += buf;
        }
    }
    return s + ";";
}

inline std::string levelObjects(std::vector<bool> const& plan, int spacingBlocks, int hintPercent) {
    std::string out;
    for (size_t i = 0; i < plan.size(); i++) {
        float x = slotX(static_cast<int>(i), spacingBlocks);
        out += spike(x, FLOOR_Y, false, plan[i], hintPercent);
        out += spike(x, CEILING_Y, true, !plan[i], hintPercent);
    }
    return out;
}

} // namespace core
