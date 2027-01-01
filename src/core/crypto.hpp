// NexusTransfer — 密码学与编码工具（基于 OpenSSL EVP，不自研密码学算法）
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace nx::crypto {

using Sha256 = std::array<uint8_t, 32>;

// 一次性 SHA-256
Sha256 sha256(const void* data, std::size_t len);
Sha256 sha256(const std::string& s);

// 流式 SHA-256：用于分块哈希与整文件哈希单次遍历同时计算
class Sha256Stream {
public:
    Sha256Stream();
    ~Sha256Stream();
    Sha256Stream(const Sha256Stream&) = delete;
    Sha256Stream& operator=(const Sha256Stream&) = delete;

    bool init();
    bool update(const void* data, std::size_t len);
    bool final(Sha256& out);

private:
    void* ctx_ = nullptr; // EVP_MD_CTX*
};

// 流式分块读取计算文件 SHA-256（不会将整个文件一次性读入内存）
struct FileHashResult {
    Sha256 hash{};
    bool ok = false;
    std::string error;
};
FileHashResult sha256File(const std::string& path,
                          const std::function<void(uint64_t done, uint64_t total)>& progress = {});

// 十六进制
std::string toHex(const uint8_t* data, std::size_t len);
std::string toHex(const Sha256& h);
std::string toHex(const std::vector<uint8_t>& bytes);
bool fromHex(const std::string& hex, std::vector<uint8_t>& out);
bool fromHex(const std::string& hex, Sha256& out);

// Base64（协议中传递 Bitmap / 分块哈希数组）
std::string base64Encode(const uint8_t* data, std::size_t len);
std::string base64Encode(const std::vector<uint8_t>& bytes);
std::vector<uint8_t> base64Decode(const std::string& s, bool* ok = nullptr);

// 随机字节（OpenSSL RAND_bytes）
std::vector<uint8_t> randomBytes(std::size_t n);
uint64_t randomU64();

// 常量时间比较，用于校验和/配对码比较
bool constantTimeEquals(const uint8_t* a, const uint8_t* b, std::size_t len);

} // namespace nx::crypto
