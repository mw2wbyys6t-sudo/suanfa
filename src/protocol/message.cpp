#include "protocol/message.hpp"

#include <cstdio>
#include <cstring>

#include "core/crypto.hpp"

namespace nx::proto {

const char* msgTypeName(MsgType t) {
    switch (t) {
    case MsgType::Hello: return "HELLO";
    case MsgType::HelloAck: return "HELLO_ACK";
    case MsgType::PairRequest: return "PAIR_REQUEST";
    case MsgType::PairConfirm: return "PAIR_CONFIRM";
    case MsgType::PairResult: return "PAIR_RESULT";
    case MsgType::Text: return "TEXT";
    case MsgType::OfferFiles: return "OFFER_FILES";
    case MsgType::OfferResponse: return "OFFER_RESPONSE";
    case MsgType::ResumeQuery: return "RESUME_QUERY";
    case MsgType::ResumeState: return "RESUME_STATE";
    case MsgType::Chunk: return "CHUNK";
    case MsgType::ChunkAck: return "CHUNK_ACK";
    case MsgType::RequestChunks: return "REQUEST_CHUNKS";
    case MsgType::Pause: return "PAUSE";
    case MsgType::Resume: return "RESUME";
    case MsgType::Cancel: return "CANCEL";
    case MsgType::FileComplete: return "FILE_COMPLETE";
    case MsgType::Heartbeat: return "HEARTBEAT";
    case MsgType::Error: return "ERROR";
    case MsgType::DirManifest: return "DIR_MANIFEST";
    case MsgType::TransferDone: return "TRANSFER_DONE";
    case MsgType::Bye: return "BYE";
    }
    return "UNKNOWN";
}

void putU16(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>(v & 0xFF));
}

void putU32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>(v & 0xFF));
}

void putU64(std::vector<uint8_t>& out, uint64_t v) {
    for (int i = 7; i >= 0; --i) out.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFF));
}

uint16_t readU16(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

uint32_t readU32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

uint64_t readU64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v = (v << 8) | p[i];
    return v;
}

std::vector<uint8_t> encodeFrame(MsgType type, const std::string& payload) {
    std::vector<uint8_t> out;
    out.reserve(kFrameHeaderSize + payload.size());
    out.insert(out.end(), kMagic, kMagic + 4);
    out.push_back(kProtocolVersion);
    out.push_back(static_cast<uint8_t>(type));
    putU16(out, 0); // reserved
    putU32(out, static_cast<uint32_t>(payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

long long decodeFrame(const uint8_t* data, std::size_t len, MsgType& outType,
                      std::string& outPayload, std::string* err) {
    if (len < kFrameHeaderSize) return 0;
    if (std::memcmp(data, kMagic, 4) != 0) {
        if (err) *err = "bad magic";
        return -1;
    }
    if (data[4] != kProtocolVersion) {
        if (err) *err = "unsupported protocol version";
        return -1;
    }
    const uint8_t type = data[5];
    if (type == 0 || type > static_cast<uint8_t>(MsgType::Bye)) {
        if (err) *err = "unknown message type";
        return -1;
    }
    const uint32_t payloadLen = readU32(data + 8);
    if (payloadLen > kMaxPayloadSize) {
        if (err) *err = "payload too large";
        return -1;
    }
    if (len < kFrameHeaderSize + payloadLen) return 0;
    outType = static_cast<MsgType>(type);
    outPayload.assign(reinterpret_cast<const char*>(data + kFrameHeaderSize), payloadLen);
    return static_cast<long long>(kFrameHeaderSize + payloadLen);
}

std::vector<uint8_t> encodeChunkPayload(const ChunkHeader& header, const uint8_t* data,
                                        std::size_t len) {
    // 头部布局：fileId(16) | chunkIndex(4) | offset(8) | dataLen(4) | sha256(32)
    std::vector<uint8_t> out;
    out.reserve(kChunkHeaderSize + len);
    out.insert(out.end(), header.fileId, header.fileId + 16);
    putU32(out, header.chunkIndex);
    putU64(out, header.offset);
    putU32(out, static_cast<uint32_t>(len));
    out.insert(out.end(), header.sha256, header.sha256 + 32);
    if (len > 0 && data) out.insert(out.end(), data, data + len);
    return out;
}

bool decodeChunkHeader(const uint8_t* payload, std::size_t payloadLen, ChunkHeader& out) {
    if (payloadLen < kChunkHeaderSize) return false;
    std::memcpy(out.fileId, payload, 16);
    out.chunkIndex = readU32(payload + 16);
    out.offset = readU64(payload + 20);
    out.dataLen = readU32(payload + 28);
    std::memcpy(out.sha256, payload + 32, 32);
    if (static_cast<std::size_t>(out.dataLen) + kChunkHeaderSize != payloadLen) return false;
    return true;
}

namespace {
int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
} // namespace

std::string bytesToUuid(const uint8_t in[16]) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                  in[0], in[1], in[2], in[3], in[4], in[5], in[6], in[7], in[8], in[9], in[10],
                  in[11], in[12], in[13], in[14], in[15]);
    return std::string(buf);
}

bool uuidToBytes(const std::string& uuid, uint8_t out[16]) {
    std::string hex;
    hex.reserve(32);
    for (char c : uuid) {
        if (c == '-') continue;
        if (hexDigit(c) < 0) return false;
        hex.push_back(c);
    }
    if (hex.size() != 32) return false;
    for (int i = 0; i < 16; ++i) {
        out[i] = static_cast<uint8_t>((hexDigit(hex[i * 2]) << 4) | hexDigit(hex[i * 2 + 1]));
    }
    return true;
}

std::string newUuid() {
    const std::vector<uint8_t> r = crypto::randomBytes(16);
    uint8_t b[16];
    std::memcpy(b, r.data(), 16);
    b[6] = static_cast<uint8_t>((b[6] & 0x0F) | 0x40); // version 4
    b[8] = static_cast<uint8_t>((b[8] & 0x3F) | 0x80); // variant
    return bytesToUuid(b);
}

} // namespace nx::proto
