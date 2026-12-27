#include "crypto.hpp"

#include <array>
#include <cstring>
#include <fstream>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
// std::random_device is predictable in some MinGW versions, so ask Windows itself.
extern "C" BOOLEAN NTAPI SystemFunction036(PVOID buffer, ULONG length);
#endif

namespace {

constexpr std::array<std::uint32_t, 64> K = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

std::uint32_t rotate(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

void compress(std::array<std::uint32_t, 8>& state, const unsigned char* block) {
    std::uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = std::uint32_t(block[4 * i]) << 24 | std::uint32_t(block[4 * i + 1]) << 16 |
               std::uint32_t(block[4 * i + 2]) << 8 | std::uint32_t(block[4 * i + 3]);
    }
    for (int i = 16; i < 64; ++i) {
        const auto s0 = rotate(w[i - 15], 7) ^ rotate(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const auto s1 = rotate(w[i - 2], 17) ^ rotate(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    auto s = state;
    for (int i = 0; i < 64; ++i) {
        const auto s1 = rotate(s[4], 6) ^ rotate(s[4], 11) ^ rotate(s[4], 25);
        const auto t1 = s[7] + s1 + ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i];
        const auto s0 = rotate(s[0], 2) ^ rotate(s[0], 13) ^ rotate(s[0], 22);
        const auto t2 = s0 + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        s = {t1 + t2, s[0], s[1], s[2], s[3] + t1, s[4], s[5], s[6]};
    }
    for (int i = 0; i < 8; ++i) state[i] += s[i];
}

}  // namespace

namespace crypto {

std::string sha256(const std::string& data) {
    std::array<std::uint32_t, 8> state = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                          0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::string padded = data;
    padded.push_back(char(0x80));
    while (padded.size() % 64 != 56) padded.push_back('\0');
    const std::uint64_t bits = std::uint64_t(data.size()) * 8;
    for (int i = 7; i >= 0; --i) padded.push_back(char(bits >> (8 * i)));
    for (std::size_t i = 0; i < padded.size(); i += 64) {
        compress(state, reinterpret_cast<const unsigned char*>(padded.data()) + i);
    }
    std::string result;
    for (const auto word : state) {
        for (int i = 3; i >= 0; --i) result.push_back(char(word >> (8 * i)));
    }
    return result;
}

std::string hmac(const std::string& key, const std::string& data) {
    std::string block = key.size() > 64 ? sha256(key) : key;
    block.resize(64, '\0');
    std::string inner = block, outer = block;
    for (auto& c : inner) c = char(c ^ 0x36);
    for (auto& c : outer) c = char(c ^ 0x5c);
    return sha256(outer + sha256(inner + data));
}

std::string pbkdf2(const std::string& password, const std::string& salt, std::uint32_t rounds) {
    std::string step = hmac(password, salt + std::string("\0\0\0\1", 4));
    std::string result = step;
    for (std::uint32_t i = 1; i < rounds; ++i) {
        step = hmac(password, step);
        for (std::size_t j = 0; j < result.size(); ++j) result[j] = char(result[j] ^ step[j]);
    }
    return result;
}

std::string randomBytes(std::size_t count) {
    std::string bytes(count, '\0');
#ifdef _WIN32
    const bool ok = SystemFunction036(&bytes[0], ULONG(count));
#else
    std::ifstream source("/dev/urandom", std::ios::binary);
    const bool ok = bool(source.read(&bytes[0], std::streamsize(count)));
#endif
    if (!ok) throw std::runtime_error("The system gave no random numbers.");
    return bytes;
}

std::string hex(const std::string& bytes) {
    static const char digits[] = "0123456789abcdef";
    std::string text;
    for (const unsigned char c : bytes) {
        text.push_back(digits[c >> 4]);
        text.push_back(digits[c & 15]);
    }
    return text;
}

bool equal(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned char difference = 0;
    for (std::size_t i = 0; i < a.size(); ++i) difference |= static_cast<unsigned char>(a[i] ^ b[i]);
    return difference == 0;
}

}  // namespace crypto
