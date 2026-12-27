#pragma once
#include <cstdint>
#include <string>

// A small SHA-256 and PBKDF2, written to learn how they work and checked
// against published test values. Real products should use a known library.
namespace crypto {

std::string sha256(const std::string& data);                              // 32 raw bytes
std::string hmac(const std::string& key, const std::string& data);        // 32 raw bytes
std::string pbkdf2(const std::string& password, const std::string& salt, std::uint32_t rounds);
std::string randomBytes(std::size_t count);
std::string hex(const std::string& bytes);
bool equal(const std::string& a, const std::string& b);                   // takes the same time for any difference

}  // namespace crypto
