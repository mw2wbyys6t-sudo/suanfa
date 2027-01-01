// NexusTransfer — 应用层协议编解码与健壮性测试
#include <gtest/gtest.h>

#include <cstring>
#include <random>
#include <vector>

#include "core/crypto.hpp"
#include "core/json.hpp"
#include "protocol/message.hpp"

using namespace nx::proto;

TEST(Protocol, FrameRoundTrip) {
    nx::json::Value body = nx::json::Value::object();
    body.set("transferId", "abc-123");
    body.set("size", static_cast<int64_t>(123456789));
    body.set("ok", true);
    const std::string payload = body.dump();
    const std::vector<uint8_t> frame = encodeFrame(MsgType::OfferFiles, payload);

    MsgType type{};
    std::string out;
    std::string err;
    const long long consumed = decodeFrame(frame.data(), frame.size(), type, out, &err);
    EXPECT_EQ(consumed, static_cast<long long>(frame.size()));
    EXPECT_EQ(type, MsgType::OfferFiles);
    EXPECT_EQ(out, payload);
    nx::json::Value parsed;
    ASSERT_TRUE(nx::json::Value::parse(out, parsed)) << err;
    EXPECT_EQ(parsed["transferId"].str(), "abc-123");
    EXPECT_EQ(parsed["size"].asInt(), 123456789);
}

TEST(Protocol, PartialAndMultipleFrames) {
    const std::vector<uint8_t> f1 = encodeFrame(MsgType::Hello, R"({"a":1})");
    const std::vector<uint8_t> f2 = encodeFrame(MsgType::Heartbeat, R"({"ts":2})");
    std::vector<uint8_t> stream = f1;
    stream.insert(stream.end(), f2.begin(), f2.end());

    // 逐字节喂入：只有完整帧才解析成功
    std::vector<uint8_t> buffer;
    int frames = 0;
    std::vector<MsgType> types;
    for (uint8_t byte : stream) {
        buffer.push_back(byte);
        while (true) {
            MsgType type{};
            std::string payload;
            const long long consumed = decodeFrame(buffer.data(), buffer.size(), type, payload);
            if (consumed <= 0) break;
            ++frames;
            types.push_back(type);
            buffer.erase(buffer.begin(), buffer.begin() + consumed);
        }
    }
    EXPECT_EQ(frames, 2);
    EXPECT_EQ(types[0], MsgType::Hello);
    EXPECT_EQ(types[1], MsgType::Heartbeat);
    EXPECT_TRUE(buffer.empty());
}

TEST(Protocol, RejectsMalformedFrames) {
    MsgType type{};
    std::string payload, err;
    // 魔数错误
    std::vector<uint8_t> bad = {0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 2, '{', '}'};
    EXPECT_EQ(decodeFrame(bad.data(), bad.size(), type, payload, &err), -1);
    // 版本不支持
    std::vector<uint8_t> v2 = encodeFrame(MsgType::Hello, "{}");
    v2[4] = 99;
    EXPECT_EQ(decodeFrame(v2.data(), v2.size(), type, payload, &err), -1);
    // 未知消息类型
    std::vector<uint8_t> unknown = encodeFrame(MsgType::Hello, "{}");
    unknown[5] = 250;
    EXPECT_EQ(decodeFrame(unknown.data(), unknown.size(), type, payload, &err), -1);
    // 长度超限（声明 1GB）
    std::vector<uint8_t> huge = {'N', 'X', 'T', '1', 1, 1, 0, 0, 0x40, 0x00, 0x00, 0x00};
    EXPECT_EQ(decodeFrame(huge.data(), huge.size(), type, payload, &err), -1);
    // 数据不完整返回 0
    EXPECT_EQ(decodeFrame(huge.data(), 5, type, payload, &err), 0);
    // 空负载控制帧合法
    const std::vector<uint8_t> emptyFrame = encodeFrame(MsgType::Heartbeat, "");
    EXPECT_GT(decodeFrame(emptyFrame.data(), emptyFrame.size(), type, payload), 0);
    EXPECT_EQ(type, MsgType::Heartbeat);
    EXPECT_TRUE(payload.empty());
}

TEST(Protocol, FuzzDecodeNeverCrashes) {
    std::mt19937 rng(99);
    MsgType type{};
    std::string payload, err;
    for (int i = 0; i < 20000; ++i) {
        const std::size_t len = rng() % 64;
        std::vector<uint8_t> data(len);
        for (auto& b : data) b = static_cast<uint8_t>(rng() & 0xFF);
        // 有 1/4 概率带合法魔数，触发更深层的解析
        if (i % 4 == 0 && len >= 4) {
            data[0] = 'N'; data[1] = 'X'; data[2] = 'T'; data[3] = '1';
        }
        const long long r = decodeFrame(data.data(), data.size(), type, payload, &err);
        EXPECT_TRUE(r >= -1);
    }
    // 非法负载长度组合的 Chunk 头
    std::vector<uint8_t> payloadBytes(kChunkHeaderSize, 0);
    ChunkHeader h;
    EXPECT_FALSE(decodeChunkHeader(nullptr, 0, h));
    EXPECT_FALSE(decodeChunkHeader(payloadBytes.data(), 10, h));
    EXPECT_TRUE(decodeChunkHeader(payloadBytes.data(), payloadBytes.size(), h));
    EXPECT_EQ(h.dataLen, 0u);
}

TEST(Protocol, ChunkEncodingRoundTrip) {
    const std::string body = "chunk-payload-data";
    ChunkHeader h;
    uuidToBytes(newUuid(), h.fileId);
    h.chunkIndex = 42;
    h.offset = 42ull * 1024 * 1024;
    h.dataLen = static_cast<uint32_t>(body.size());
    const auto sha = nx::crypto::sha256(body);
    std::memcpy(h.sha256, sha.data(), 32);

    const std::vector<uint8_t> payload =
        encodeChunkPayload(h, reinterpret_cast<const uint8_t*>(body.data()), body.size());
    EXPECT_EQ(payload.size(), kChunkHeaderSize + body.size());
    ChunkHeader out;
    ASSERT_TRUE(decodeChunkHeader(payload.data(), payload.size(), out));
    EXPECT_EQ(std::memcmp(out.fileId, h.fileId, 16), 0);
    EXPECT_EQ(out.chunkIndex, 42u);
    EXPECT_EQ(out.offset, h.offset);
    EXPECT_EQ(out.dataLen, body.size());
    EXPECT_EQ(std::memcmp(out.sha256, h.sha256, 32), 0);
    EXPECT_EQ(std::string(payload.begin() + static_cast<long>(kChunkHeaderSize), payload.end()), body);
    // 声明长度与实际负载不符必须拒绝
    EXPECT_FALSE(decodeChunkHeader(payload.data(), payload.size() - 1, out));
    ChunkHeader big;
    big.dataLen = 0xFFFFFFFF;
    std::vector<uint8_t> onlyHeader(kChunkHeaderSize, 0);
    std::memcpy(onlyHeader.data() + 28, &big.dataLen, 4);
    EXPECT_FALSE(decodeChunkHeader(onlyHeader.data(), onlyHeader.size(), out));
}

TEST(Protocol, UuidHelpers) {
    const std::string u = newUuid();
    EXPECT_EQ(u.size(), 36u);
    EXPECT_EQ(u[8], '-');
    uint8_t bytes[16];
    ASSERT_TRUE(uuidToBytes(u, bytes));
    EXPECT_EQ(bytesToUuid(bytes), u);
    EXPECT_FALSE(uuidToBytes("not-a-uuid", bytes));
    EXPECT_NE(newUuid(), newUuid());
    // 版本 4 / 变体位
    EXPECT_EQ(u[14], '4');
    MsgType t{};
    std::string p;
    EXPECT_EQ(decodeFrame(nullptr, 0, t, p), 0);
}
