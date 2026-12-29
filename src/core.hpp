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

// Raw bit view of the generator.
inline std::vector<bool> makePlan(std::array<uint32_t, 8> const& key, int length) {
    std::vector<bool> plan;
    std::array<uint32_t, 16> block{};
    for (int i = 0; i < length; i++) {
        if (i % 512 == 0) block = chachaBlock(key, i / 512, {0, 0, 0});
        plan.push_back((block[(i % 512) / 32] >> (i % 32)) & 1u);
    }
    return plan;
}

constexpr float UNIT = 30.f;       // one editor block
constexpr float FLOOR_Y = 15.f;
constexpr float CEILING_Y = 75.f;  // third block up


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

// Unbiased numbers from the ChaCha20 stream.
struct Stream {
    std::array<uint32_t, 8> key;
    uint32_t id, counter = 0;
    int used = 16;
    std::array<uint32_t, 16> block{};
    uint32_t next() {
        if (used == 16) { block = chachaBlock(key, counter++, {id, 0, 0}); used = 0; }
        return block[used++];
    }
    uint32_t below(uint32_t n) { // rejection sampling: no modulo bias
        uint32_t limit = (0u - n) % n, v;
        do { v = next(); } while (v < limit);
        return v % n;
    }
};

struct Config {
    int cycles = 2, minSeconds = 30, maxSeconds = 60, length = 12, spacing = 8;
    int hintPercent = 8, maxSpikes = 3;
    bool decoHint = true;
};
struct Slot { int x; bool jump; };
struct Level { std::string objects; std::vector<Slot> slots; };

constexpr float SPEED = 311.58f; // units per second at normal speed

inline std::string num(int v) { return std::to_string(v); }

inline std::string color(int x, int channel, int r, int g, int b, char const* seconds) {
    return "1,899,2," + num(x) + ",3,450,7," + num(r) + ",8," + num(g) + ",9," + num(b) +
           ",10," + seconds + ",23," + num(channel) + ",35,1;";
}
inline std::string zoom(int x, char const* amount) {
    return "1,1913,2," + num(x) + ",3,510,10,0.8,371," + amount + ";";
}
inline std::string shake(int x) {
    return "1,1520,2," + num(x) + ",3,570,10,0.3,75,2;";
}
// Decoration: never collides.
inline std::string deco(int id, int x, int y, char const* scale, int channel) {
    return "1," + num(id) + ",2," + num(x) + ",3," + num(y) + ",121,1,32," + scale +
           ",21," + num(channel) + ",22," + num(channel) + ";";
}
// A solid spike or block, plus two faded echoes that show it early.
inline std::string obstacle(int id, int x) {
    return "1," + num(id) + ",2," + num(x) + ",3,15;" +
           deco(id, x - 240, 165, "0.6", 1) + deco(id, x - 480, 255, "0.4", 2);
}

inline Level buildLevel(std::array<uint32_t, 8> const& key, Config c) {
    Level out;
    Stream layout{key, 1}, memory{key, 2};
    std::string& o = out.objects;
    o += color(15, 1, 90, 110, 170, "0") + color(15, 2, 50, 60, 110, "0");
    o += color(15, 1000, 40, 70, 160, "0") + color(15, 1001, 20, 40, 100, "0");

    int x = 615;
    int range = c.maxSeconds > c.minSeconds ? c.maxSeconds - c.minSeconds + 1 : 1;
    for (int cycle = 0; cycle < c.cycles; cycle++) {
        int seconds = c.minSeconds + static_cast<int>(layout.below(range));
        int end = x + static_cast<int>(seconds * SPEED);
        while (x < end) { // normal gameplay
            int pick = static_cast<int>(layout.below(10));
            if (pick >= 8) {
                o += obstacle(1, x);
                x += 30;
            } else {
                int count = pick < 4 ? 1 : pick < 7 ? 2 : 3;
                if (count > c.maxSpikes) count = c.maxSpikes;
                for (int i = 0; i < count; i++) o += obstacle(8, x + i * 30);
                x += count * 30;
            }
            x += (5 + static_cast<int>(layout.below(4))) * 30;
        }

        // Transition in: darken, zoom, shake.
        o += color(x, 1000, 25, 10, 50, "1") + color(x, 1001, 15, 5, 35, "1");
        o += zoom(x, "1.15") + shake(x);
        x += 300;
        for (int i = 0; i < c.length; i++) {
            bool jump = memory.below(2) == 1;
            out.slots.push_back({x, jump});
            o += spike(x, FLOOR_Y, false, jump, c.hintPercent);
            o += spike(x, CEILING_Y, true, !jump, c.hintPercent);
            // Deco clue: the small square leans left for jump, right for stay.
            if (c.decoHint) o += deco(1, jump ? x - 30 : x + 30, 135, "0.2", 1);
            x += c.spacing * 30;
        }

        // Transition out.
        o += color(x, 1000, 40, 70, 160, "1") + color(x, 1001, 20, 40, 100, "1");
        o += zoom(x, "1.00") + shake(x);
        x += 300;
    }
    return out;
}

} // namespace core
