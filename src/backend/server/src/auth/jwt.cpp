#include "auth/jwt.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>

#include <array>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "util/string.h"

namespace evwang::auth {

namespace {
const char* kB64Url =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string b64UrlEncode(const unsigned char* data, size_t len) {
    std::string out;
    for (size_t i = 0; i < len; i += 3) {
        unsigned int v = data[i] << 16;
        if (i + 1 < len) v |= data[i + 1] << 8;
        if (i + 2 < len) v |= data[i + 2];
        out.push_back(kB64Url[(v >> 18) & 63]);
        out.push_back(kB64Url[(v >> 12) & 63]);
        out.push_back(i + 1 < len ? kB64Url[(v >> 6) & 63] : '=');
        out.push_back(i + 2 < len ? kB64Url[v & 63] : '=');
    }
    return out;
}

std::string b64UrlDecode(const std::string& in) {
    std::string out;
    unsigned int buf = 0;
    int bits = 0;
    for (char c : in) {
        if (c == '=') continue;
        int v;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '-') v = 62;
        else if (c == '_') v = 63;
        else continue;
        buf = (buf << 6) | (unsigned int)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((char)((buf >> bits) & 0xFF));
        }
    }
    return out;
}

std::string hmacSha256(const std::string& key, const std::string& data) {
    unsigned char* md = HMAC(EVP_sha256(), key.data(), (int)key.size(),
                             (const unsigned char*)data.data(), data.size(),
                             nullptr, nullptr);
    return std::string((char*)md, 32);
}
}  // namespace

static std::string jsonQuote(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else out += c;
    }
    out += "\"";
    return out;
}

std::string Jwt::sign(const JwtClaims& c) const {
    std::string header = R"({"alg":"HS256","typ":"JWT"})";
    std::string payload = "{\"uid\":" + jsonQuote(c.uid) + ",\"account\":" +
                          jsonQuote(c.account) + ",\"role\":" +
                          jsonQuote(c.global_role) + ",\"aff\":" +
                          jsonQuote(c.affiliation) + ",\"lvl\":" +
                          std::to_string(c.main_level) + ",\"type\":" +
                          jsonQuote(c.type) + ",\"iat\":" +
                          std::to_string(c.iat) + ",\"exp\":" +
                          std::to_string(c.exp) + "}";

    std::string data = b64UrlEncode((const unsigned char*)header.data(),
                                    header.size()) + "." +
                       b64UrlEncode((const unsigned char*)payload.data(),
                                    payload.size());
    std::string sig = hmacSha256(secret_, data);
    return data + "." + b64UrlEncode((const unsigned char*)sig.data(), 32);
}

bool Jwt::verify(const std::string& token, JwtClaims& out) const {
    std::vector<std::string> parts = str::split(token, '.');
    if (parts.size() != 3) return false;

    std::string sigText = b64UrlDecode(parts[2]);
    std::string expectSig = hmacSha256(secret_, parts[0] + "." + parts[1]);
    if (sigText.size() != expectSig.size() ||
        CRYPTO_memcmp(sigText.data(), expectSig.data(), expectSig.size()) != 0) {
        return false;
    }

    std::string body = b64UrlDecode(parts[1]);
    JwtClaims c;
    // 简易解析：按 key 提取
    auto grab = [&](const std::string& key, std::string& store) {
        std::string k = "\"" + key + "\":\"";
        size_t p = body.find(k);
        if (p == std::string::npos) return false;
        size_t s = p + k.size();
        size_t e = body.find('"', s);
        if (e == std::string::npos) return false;
        store = body.substr(s, e - s);
        return true;
    };
    if (!grab("uid", c.uid)) return false;
    grab("account", c.account);
    grab("role", c.global_role);
    grab("aff", c.affiliation);
    grab("type", c.type);

    auto grabInt = [&](const std::string& key, int64_t& store) {
        std::string k = "\"" + key + "\":";
        size_t p = body.find(k);
        if (p == std::string::npos) return false;
        size_t s = p + k.size();
        store = std::atoll(body.c_str() + s);
        return true;
    };
    grabInt("iat", c.iat);
    grabInt("exp", c.exp);
    auto grabInt32 = [&](const std::string& key, int& store) {
        std::string k = "\"" + key + "\":";
        size_t p = body.find(k);
        if (p == std::string::npos) return false;
        store = std::atoi(body.c_str() + p + k.size());
        return true;
    };
    grabInt32("lvl", c.main_level);
    if (c.iat == 0) return false;
    if (c.exp != 0 && (int64_t)std::time(nullptr) >= c.exp) return false;
    out = std::move(c);
    return true;
}

std::string randomToken() {
    std::array<unsigned char, 32> buf{};
    RAND_bytes(buf.data(), (int)buf.size());
    return str::toHex(buf.data(), buf.size());
}

}  // namespace evwang::auth