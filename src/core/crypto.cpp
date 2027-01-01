#include "core/crypto.hpp"

#include <openssl/evp.h>
#include <openssl/rand.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>

namespace nx::crypto {

namespace {
constexpr char kHexDigits[] = "0123456789abcdef";
constexpr char kB64Chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
} // namespace

Sha256 sha256(const void* data, std::size_t len) {
    Sha256 out{};
    unsigned int outLen = 0;
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (ctx) {
        if (EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) == 1 &&
            EVP_DigestUpdate(ctx, data, len) == 1) {
            EVP_DigestFinal_ex(ctx, out.data(), &outLen);
        }
        EVP_MD_CTX_free(ctx);
    }
    return out;
}

Sha256 sha256(const std::string& s) {
    return sha256(s.data(), s.size());
}

Sha256Stream::Sha256Stream() = default;
Sha256Stream::~Sha256Stream() {
    if (ctx_) {
        EVP_MD_CTX_free(static_cast<EVP_MD_CTX*>(ctx_));
        ctx_ = nullptr;
    }
}

bool Sha256Stream::init() {
    if (!ctx_) ctx_ = EVP_MD_CTX_new();
    if (!ctx_) return false;
    return EVP_DigestInit_ex(static_cast<EVP_MD_CTX*>(ctx_), EVP_sha256(), nullptr) == 1;
}

bool Sha256Stream::update(const void* data, std::size_t len) {
    if (!ctx_) return false;
    return EVP_DigestUpdate(static_cast<EVP_MD_CTX*>(ctx_), data, len) == 1;
}

bool Sha256Stream::final(Sha256& out) {
    if (!ctx_) return false;
    unsigned int outLen = 0;
    const bool ok = EVP_DigestFinal_ex(static_cast<EVP_MD_CTX*>(ctx_), out.data(), &outLen) == 1;
    EVP_MD_CTX_free(static_cast<EVP_MD_CTX*>(ctx_));
    ctx_ = nullptr;
    return ok;
}

FileHashResult sha256File(const std::string& path,
                          const std::function<void(uint64_t, uint64_t)>& progress) {
    FileHashResult res;
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        res.error = "cannot open file: " + path;
        return res;
    }
    in.seekg(0, std::ios::end);
    const std::streamoff total = in.tellg();
    in.seekg(0, std::ios::beg);
    if (total < 0) {
        res.error = "cannot determine file size";
        return res;
    }

    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx || EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) != 1) {
        if (ctx) EVP_MD_CTX_free(ctx);
        res.error = "digest init failed";
        return res;
    }
    std::vector<char> buf(1 << 20); // 1 MiB 流式缓冲
    uint64_t done = 0;
    while (in) {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const std::streamsize n = in.gcount();
        if (n <= 0) break;
        EVP_DigestUpdate(ctx, buf.data(), static_cast<std::size_t>(n));
        done += static_cast<uint64_t>(n);
        if (progress) progress(done, static_cast<uint64_t>(total));
    }
    unsigned int outLen = 0;
    const bool ok = EVP_DigestFinal_ex(ctx, res.hash.data(), &outLen) == 1;
    EVP_MD_CTX_free(ctx);
    if (!ok) {
        res.error = "digest final failed";
        return res;
    }
    res.ok = true;
    return res;
}

std::string toHex(const uint8_t* data, std::size_t len) {
    std::string out;
    out.resize(len * 2);
    for (std::size_t i = 0; i < len; ++i) {
        out[i * 2] = kHexDigits[(data[i] >> 4) & 0x0F];
        out[i * 2 + 1] = kHexDigits[data[i] & 0x0F];
    }
    return out;
}

std::string toHex(const Sha256& h) {
    return toHex(h.data(), h.size());
}

std::string toHex(const std::vector<uint8_t>& bytes) {
    return toHex(bytes.data(), bytes.size());
}

bool fromHex(const std::string& hex, std::vector<uint8_t>& out) {
    if (hex.size() % 2 != 0) return false;
    out.clear();
    out.reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        const int hi = hexVal(hex[i]);
        const int lo = hexVal(hex[i + 1]);
        if (hi < 0 || lo < 0) return false;
        out.push_back(static_cast<uint8_t>((hi << 4) | lo));
    }
    return true;
}

bool fromHex(const std::string& hex, Sha256& out) {
    if (hex.size() != 64) return false;
    for (std::size_t i = 0; i < 32; ++i) {
        const int hi = hexVal(hex[i * 2]);
        const int lo = hexVal(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<uint8_t>((hi << 4) | lo);
    }
    return true;
}

std::string base64Encode(const uint8_t* data, std::size_t len) {
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    std::size_t i = 0;
    while (i + 2 < len) {
        const uint32_t n = (static_cast<uint32_t>(data[i]) << 16) |
                           (static_cast<uint32_t>(data[i + 1]) << 8) |
                           static_cast<uint32_t>(data[i + 2]);
        out.push_back(kB64Chars[(n >> 18) & 63]);
        out.push_back(kB64Chars[(n >> 12) & 63]);
        out.push_back(kB64Chars[(n >> 6) & 63]);
        out.push_back(kB64Chars[n & 63]);
        i += 3;
    }
    if (i + 1 == len) {
        const uint32_t n = static_cast<uint32_t>(data[i]) << 16;
        out.push_back(kB64Chars[(n >> 18) & 63]);
        out.push_back(kB64Chars[(n >> 12) & 63]);
        out.push_back('=');
        out.push_back('=');
    } else if (i + 2 == len) {
        const uint32_t n = (static_cast<uint32_t>(data[i]) << 16) |
                           (static_cast<uint32_t>(data[i + 1]) << 8);
        out.push_back(kB64Chars[(n >> 18) & 63]);
        out.push_back(kB64Chars[(n >> 12) & 63]);
        out.push_back(kB64Chars[(n >> 6) & 63]);
        out.push_back('=');
    }
    return out;
}

std::string base64Encode(const std::vector<uint8_t>& bytes) {
    return base64Encode(bytes.data(), bytes.size());
}

std::vector<uint8_t> base64Decode(const std::string& s, bool* ok) {
    std::vector<uint8_t> out;
    if (ok) *ok = true;
    int table[256];
    for (int& v : table) v = -1;
    for (int i = 0; i < 64; ++i) table[static_cast<unsigned char>(kB64Chars[i])] = i;

    uint32_t buffer = 0;
    int bits = 0;
    for (char ch : s) {
        if (ch == '=' || ch == '\n' || ch == '\r' || ch == ' ') continue;
        const int v = table[static_cast<unsigned char>(ch)];
        if (v < 0) {
            if (ok) *ok = false;
            return {};
        }
        buffer = (buffer << 6) | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<uint8_t>((buffer >> bits) & 0xFF));
        }
    }
    return out;
}

std::vector<uint8_t> randomBytes(std::size_t n) {
    std::vector<uint8_t> out(n);
    if (n > 0) RAND_bytes(out.data(), static_cast<int>(n));
    return out;
}

uint64_t randomU64() {
    uint64_t v = 0;
    RAND_bytes(reinterpret_cast<unsigned char*>(&v), sizeof(v));
    return v;
}

bool constantTimeEquals(const uint8_t* a, const uint8_t* b, std::size_t len) {
    if (len == 0) return true;
    return CRYPTO_memcmp(a, b, len) == 0;
}

} // namespace nx::crypto
