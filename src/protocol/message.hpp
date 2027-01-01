// NexusTransfer — 应用层协议（纯 C++，不依赖 Qt，便于单元测试）
//
// 帧格式（大端序）：
//   +--------+---------+--------+-----------+-------------+------------------+
//   | Magic  | Version | Type   | Reserved  | Payload Len | Payload          |
//   | 4 字节 | 1 字节   | 1 字节 | 2 字节     | 4 字节       | Len 字节         |
//   | "NXT1" | 1       | MsgType| 0         | u32 BE      | JSON 或二进制     |
//   +--------+---------+--------+-----------+-------------+------------------+
// 控制类消息的 Payload 为 UTF-8 JSON；Chunk 消息的 Payload 为 64 字节二进制块头 + 分块数据。
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nx::proto {

constexpr uint8_t kMagic[4] = {'N', 'X', 'T', '1'};
constexpr uint8_t kProtocolVersion = 1;
constexpr std::size_t kFrameHeaderSize = 12;
// 单帧最大负载：64 MiB（防止恶意超大报文耗尽内存）
constexpr uint32_t kMaxPayloadSize = 64u * 1024u * 1024u;
// 分块二进制头：fileId(16) + chunkIndex(4) + offset(8) + dataLen(4) + sha256(32)
constexpr std::size_t kChunkHeaderSize = 64;
constexpr uint16_t kDefaultDiscoveryPort = 45654;
constexpr uint16_t kDefaultTransferPort = 45655;

enum class MsgType : uint8_t {
    Hello = 1,          // 发起方身份声明
    HelloAck = 2,       // 响应方身份声明 + 是否需要配对
    PairRequest = 3,    // 响应方 -> 发起方：请求配对确认（携带 6 位配对码）
    PairConfirm = 4,    // 发起方 -> 响应方：用户确认配对码
    PairResult = 5,     // 响应方 -> 发起方：配对结果
    Text = 6,           // 文本传输
    OfferFiles = 7,     // 文件传输邀约（元数据 + 分块哈希 + Merkle 根）
    OfferResponse = 8,  // 接收方应答（接受/拒绝 + 每文件已拥有位图）
    ResumeQuery = 9,    // 重连后查询续传状态
    ResumeState = 10,   // 续传状态应答（位图）
    Chunk = 11,         // 分块数据（二进制负载）
    ChunkAck = 12,      // 分块确认
    RequestChunks = 13, // 请求重传指定分块（校验失败定位后）
    Pause = 14,         // 暂停
    Resume = 15,        // 恢复
    Cancel = 16,        // 取消
    FileComplete = 17,  // 接收方通知文件完成 / 失败
    Heartbeat = 18,     // 心跳
    Error = 19,         // 错误
    DirManifest = 20,   // 目录清单（多叉树序列化）
    TransferDone = 21,  // 整组传输完成
    Bye = 22            // 主动断开
};

const char* msgTypeName(MsgType t);

// 编码完整帧
std::vector<uint8_t> encodeFrame(MsgType type, const std::string& payload);

// 从缓冲区解析一帧：
//   返回值 > 0  : 已消费的字节数，out 中为解析结果
//   返回值 == 0 : 数据不完整，需要继续读取
//   返回值 == -1: 协议错误（魔数错误 / 版本不支持 / 长度超限），err 填入原因
long long decodeFrame(const uint8_t* data, std::size_t len, MsgType& outType,
                      std::string& outPayload, std::string* err = nullptr);

// ---- 分块负载 ----
struct ChunkHeader {
    uint8_t fileId[16]{};
    uint32_t chunkIndex = 0;
    uint64_t offset = 0;
    uint32_t dataLen = 0;
    uint8_t sha256[32]{};
};

std::vector<uint8_t> encodeChunkPayload(const ChunkHeader& header, const uint8_t* data,
                                        std::size_t len);
bool decodeChunkHeader(const uint8_t* payload, std::size_t payloadLen, ChunkHeader& out);

// ---- UUID 工具（16 字节二进制 <-> 36 字符字符串）----
std::string bytesToUuid(const uint8_t in[16]);
bool uuidToBytes(const std::string& uuid, uint8_t out[16]);
std::string newUuid();

// 大端序读写
void putU16(std::vector<uint8_t>& out, uint16_t v);
void putU32(std::vector<uint8_t>& out, uint32_t v);
void putU64(std::vector<uint8_t>& out, uint64_t v);
uint16_t readU16(const uint8_t* p);
uint32_t readU32(const uint8_t* p);
uint64_t readU64(const uint8_t* p);

} // namespace nx::proto
