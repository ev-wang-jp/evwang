#include "auth/password.h"

#include <openssl/evp.h>
#include <openssl/rand.h>

#include <array>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace evwang::auth {

namespace {
const char* kB64Chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string b64Encode(const unsigned char* data, size_t len) {
    std::string out;
    for (size_t i = 0; i < len; i += 3) {
        unsigned int v = data[i] << 16;
        if (i + 1 < len) v |= data[i + 1] << 8;
        if (i + 2 < len) v |= data[i + 2];
        out.push_back(kB64Chars[(v >> 18) & 63]);
        out.push_back(kB64Chars[(v >> 12) & 63]);
        out.push_back(i + 1 < len ? kB64Chars[(v >> 6) & 63] : '=');
        out.push_back(i + 2 < len ? kB64Chars[v & 63] : '=');
    }
    return out;
}

int b64Val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

bool b64Decode(const std::string& in, std::vector<unsigned char>& out) {
    std::vector<unsigned char> tmp;
    unsigned int buf = 0;
    int bits = 0;
    for (char c : in) {
        if (c == '=' || c == '\n' || c == '\r') continue;
        int v = b64Val(c);
        if (v < 0) return false;
        buf = (buf << 6) | (unsigned int)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((unsigned char)((buf >> bits) & 0xFF));
        }
    }
    return true;
}
}  // namespace

std::string hashPassword(const std::string& password) {
    const int iterations = 100000;
    std::array<unsigned char, 16> salt{};
    RAND_bytes(salt.data(), (int)salt.size());

    std::array<unsigned char, 32> key{};
    PKCS5_PBKDF2_HMAC(password.c_str(), (int)password.size(), salt.data(),
                      (int)salt.size(), iterations, EVP_sha256(), (int)key.size(),
                      key.data());

    return "pbkdf2$" + std::to_string(iterations) + "$" +
           b64Encode(salt.data(), salt.size()) + "$" +
           b64Encode(key.data(), key.size());
}

bool verifyPassword(const std::string& password, const std::string& stored) {
    // 格式：pbkdf2$iter$salt_b64$hash_b64
    std::string p = stored;
    const std::string prefix = "pbkdf2$";
    if (p.compare(0, prefix.size(), prefix) != 0) return false;
    size_t i1 = p.find('$', prefix.size());
    if (i1 == std::string::npos) return false;
    size_t i2 = p.find('$', i1 + 1);
    if (i2 == std::string::npos) return false;

    int iterations = std::atoi(p.substr(prefix.size(), i1 - prefix.size()).c_str());
    if (iterations <= 0) return false;
    std::string saltB64 = p.substr(i1 + 1, i2 - i1 - 1);
    std::string hashB64 = p.substr(i2 + 1);

    std::vector<unsigned char> salt;
    std::vector<unsigned char> expectedHash;
    if (!b64Decode(saltB64, salt)) return false;
    if (!b64Decode(hashB64, expectedHash)) return false;

    std::vector<unsigned char> computed(expectedHash.size());
    PKCS5_PBKDF2_HMAC(password.c_str(), (int)password.size(), salt.data(),
                      (int)salt.size(), iterations, EVP_sha256(),
                      (int)computed.size(), computed.data());

    if (computed.size() != expectedHash.size()) return false;
    return CRYPTO_memcmp(computed.data(), expectedHash.data(), computed.size()) == 0;
}

bool passwordWeak(const std::string& password) {
    if (password.size() < 8) return true;
    bool hasLetter = false, hasDigit = false;
    for (char c : password) {
        if (std::isalpha((unsigned char)c)) hasLetter = true;
        if (std::isdigit((unsigned char)c)) hasDigit = true;
    }
    return !(hasLetter && hasDigit);
}

}  // namespace evwang::auth