// Prophet-5 Rev4 のsyx（Sequential v1.03 / Melodee のネイティブ形式）の読み書き。HTML版の syx5.js と同じ規則。
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>
namespace p5 {
constexpr int kRaw = 133, kNameAt = 65, kNameLen = 20;
struct Patch {
    std::array<uint8_t, kRaw> raw{};
    int size = kRaw; uint8_t model = 0x32, command = 2, group = 0, program = 0;
    std::string name() const {
        std::string s; int end = 0;
        for (int i = 0; i < kNameLen; ++i) { uint8_t c = raw[kNameAt + i]; s += (c >= 32 && c <= 126) ? (char) c : ' '; if (s.back() != ' ') end = i + 1; }
        return s.substr(0, (size_t) end);
    }
    void setName(const std::string& n) { for (int i = 0; i < kNameLen; ++i) { int c = i < (int) n.size() ? (uint8_t) n[(size_t) i] : 32; raw[kNameAt + i] = (c >= 32 && c <= 126) ? (uint8_t) c : 32; } }
};
inline bool decode(const uint8_t* f, size_t n, Patch& out) {
    if (n < 5 || f[0] != 0xF0 || f[n - 1] != 0xF7 || f[1] != 1 || (f[2] != 0x32 && f[2] != 0x31) || (f[3] != 2 && f[3] != 3)) return false;
    size_t start = f[3] == 2 ? 6 : 4;
    if (n <= start || (f[3] == 2 && (f[4] > 9 || f[5] > 39))) return false;
    size_t packed = n - start - 1; int size = packed == 152 ? 133 : packed == 147 ? 128 : 0;
    if (!size) return false;
    Patch p; int pos = 0;
    for (size_t i = start; i < n - 1;) {
        int k = std::min(size - pos, 7); uint8_t mask = f[i++];
        if (mask >= 128 || (mask >> k)) return false;
        for (int j = 0; j < k; ++j) { uint8_t b = f[i++]; if (b >= 128) return false; p.raw[(size_t) pos++] = (uint8_t) (b | (((mask >> j) & 1) << 7)); }
    }
    p.size = size; p.model = f[2]; p.command = f[3]; p.group = f[3] == 2 ? f[4] : 0; p.program = f[3] == 2 ? f[5] : 0;
    out = p; return true;
}
inline int encodeTo(const Patch& p, uint8_t group, uint8_t program, uint8_t* o) {   // out は 160バイト以上
    int n = 0; o[n++] = 0xF0; o[n++] = 1; o[n++] = p.model; o[n++] = 2; o[n++] = group; o[n++] = program;
    for (int pos = 0; pos < p.size;) {
        int k = std::min(p.size - pos, 7); uint8_t mask = 0; int at = n++;
        for (int j = 0; j < k; ++j, ++pos) { mask |= (uint8_t) ((p.raw[(size_t) pos] >> 7) << j); o[n++] = p.raw[(size_t) pos] & 127; }
        o[at] = mask;
    }
    o[n++] = 0xF7; return n;
}
inline std::vector<uint8_t> encode(const Patch& p, uint8_t group, uint8_t program) {
    uint8_t b[200]; int n = encodeTo(p, group, program, b); return std::vector<uint8_t>(b, b + n);
}
inline std::vector<Patch> parse(const uint8_t* d, size_t n) {
    std::vector<Patch> res;
    for (size_t i = 0; i < n; ++i) {
        if (d[i] != 0xF0) continue;
        size_t j = i + 1; while (j < n && d[j] != 0xF7 && d[j] != 0xF0) ++j;
        if (j < n && d[j] == 0xF7) { Patch p; if (decode(d + i, j - i + 1, p)) res.push_back(p); }
        i = j - 1;
    }
    return res;
}
}  // namespace p5
