// NexusTransfer — 安全与校验相关纯函数测试（路径安全、完整性校验、设备身份、发现报文）
#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "core/crypto.hpp"
#include "data_structures/merkle_tree.hpp"
#include "engine/transfer_node.hpp"
#include "engine/verify.hpp"
#include "network/discovery.hpp"
#include "security/identity.hpp"
#include "test_helpers.hpp"

using namespace nx::engine;

// ============================ 路径安全 ============================
TEST(PathSecurity, SanitizesRelativePaths) {
    QString norm, err;
    EXPECT_TRUE(TransferNode::sanitizeRelPath("a.txt", &norm, &err));
    EXPECT_EQ(norm, "a.txt");
    EXPECT_TRUE(TransferNode::sanitizeRelPath("docs/sub/c.txt", &norm, &err));
    EXPECT_EQ(norm, "docs/sub/c.txt");
    EXPECT_TRUE(TransferNode::sanitizeRelPath("中文 目录/文件 (1).txt", &norm, &err));

    // 目录穿越与绝对路径
    EXPECT_FALSE(TransferNode::sanitizeRelPath("../evil.txt", &norm, &err));
    EXPECT_FALSE(TransferNode::sanitizeRelPath("a/../../evil.txt", &norm, &err));
    EXPECT_FALSE(TransferNode::sanitizeRelPath("a/../b", &norm, &err));
    EXPECT_FALSE(TransferNode::sanitizeRelPath("/etc/passwd", &norm, &err));
    EXPECT_FALSE(TransferNode::sanitizeRelPath("C:/Windows/system32", &norm, &err));
    EXPECT_FALSE(TransferNode::sanitizeRelPath("a\\b.txt", &norm, &err));
    EXPECT_FALSE(TransferNode::sanitizeRelPath("file.txt:stream", &norm, &err));
    EXPECT_FALSE(TransferNode::sanitizeRelPath("", &norm, &err));
    EXPECT_FALSE(TransferNode::sanitizeRelPath("./a.txt", &norm, &err));
    EXPECT_FALSE(TransferNode::sanitizeRelPath("a//b.txt", &norm, &err));
    EXPECT_FALSE(TransferNode::sanitizeRelPath("a/", &norm, &err));
    // Windows 保留名 / 尾部空格点 / 超长
    EXPECT_FALSE(TransferNode::sanitizeRelPath("CON", &norm, &err));
    EXPECT_FALSE(TransferNode::sanitizeRelPath("dir/aux.txt", &norm, &err));
    EXPECT_FALSE(TransferNode::sanitizeRelPath("badname. ", &norm, &err));
    EXPECT_FALSE(TransferNode::sanitizeRelPath("dir./file", &norm, &err));
    QString longName(300, QLatin1Char('a'));
    EXPECT_FALSE(TransferNode::sanitizeRelPath(longName, &norm, &err));
    QString longPath;
    for (int i = 0; i < 300; ++i) longPath += QStringLiteral("segment/");
    longPath += QStringLiteral("f.txt");
    EXPECT_FALSE(TransferNode::sanitizeRelPath(longPath, &norm, &err));
}

// ============================ 调度老化 ============================
TEST(Scheduler, EffectivePriorityAgingPreventsStarvation) {
    // 同优先级：等待越久键越大
    EXPECT_LT(TransferNode::effectivePriority(1, 0), TransferNode::effectivePriority(1, 5000));
    // 高优先级初始占优
    EXPECT_GT(TransferNode::effectivePriority(3, 0), TransferNode::effectivePriority(0, 0));
    // 低优先级等待 10 秒后追平上一级，超过 10 秒后反超
    EXPECT_EQ(TransferNode::effectivePriority(1, 0), TransferNode::effectivePriority(0, 10000));
    EXPECT_GT(TransferNode::effectivePriority(0, 10001), TransferNode::effectivePriority(1, 0));
    // 老化最多 +3 级（等待 60 秒仍不超过基础优先级 4 的虚拟任务）
    EXPECT_EQ(TransferNode::effectivePriority(0, 60000), TransferNode::effectivePriority(0, 30000));
    EXPECT_LT(TransferNode::effectivePriority(0, 60000), TransferNode::effectivePriority(4, 0));
    // 负等待时间按 0 处理
    EXPECT_EQ(TransferNode::effectivePriority(2, -5), TransferNode::effectivePriority(2, 0));
}

// ============================ 完整性校验 ============================
namespace {
struct ChunkedFile {
    QString path;
    qint64 size = 0;
    int chunkSize = 0;
    std::vector<nx::crypto::Sha256> leaves;
    QString sha256;
};
ChunkedFile makeChunkedFile(const QString& path, qint64 size, int chunkSize, quint32 seed) {
    ChunkedFile cf;
    cf.path = path;
    cf.size = size;
    cf.chunkSize = chunkSize;
    nxtest::writePatternFile(path, size, seed);
    QFile f(path);
    EXPECT_TRUE(f.open(QIODevice::ReadOnly));
    nx::crypto::Sha256Stream whole;
    whole.init();
    qint64 remaining = size;
    while (remaining > 0) {
        const qint64 want = qMin<qint64>(chunkSize, remaining);
        const QByteArray d = f.read(want);
        cf.leaves.push_back(nx::crypto::sha256(d.constData(), static_cast<std::size_t>(d.size())));
        whole.update(d.constData(), static_cast<std::size_t>(d.size()));
        remaining -= want;
    }
    nx::crypto::Sha256 full{};
    whole.final(full);
    cf.sha256 = QString::fromStdString(nx::crypto::toHex(full));
    return cf;
}
} // namespace

TEST(Verify, DetectsCorruptedChunksAndLocatesThem) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const ChunkedFile cf = makeChunkedFile(dir.filePath("assembled.bin"), 10 * 1024 * 1024 + 777, 128 * 1024, 7);
    ASSERT_EQ(static_cast<int>(cf.leaves.size()), 81);

    // 1) 正常文件通过校验
    auto ok = verifyAssembledFile(cf.path, cf.size, cf.chunkSize, cf.sha256, cf.leaves);
    EXPECT_TRUE(ok.ok) << ok.error.toStdString();
    EXPECT_TRUE(ok.badChunks.isEmpty());

    // 2) 破坏第 3、第 40 个分块（写坏字节，不改变文件大小）
    QFile f(cf.path);
    ASSERT_TRUE(f.open(QIODevice::ReadWrite));
    auto corrupt = [&](int chunkIdx) {
        f.seek(static_cast<qint64>(chunkIdx) * cf.chunkSize + 123);
        f.write("CORRUPTED!");
    };
    corrupt(3);
    corrupt(40);
    f.close();
    auto bad = verifyAssembledFile(cf.path, cf.size, cf.chunkSize, cf.sha256, cf.leaves);
    EXPECT_FALSE(bad.ok);
    EXPECT_EQ(bad.badChunks, (QList<quint32>{3, 40}));

    // 3) 文件被截断
    {
        QFile t(cf.path);
        ASSERT_TRUE(t.open(QIODevice::ReadWrite));
        ASSERT_TRUE(t.resize(cf.size - 10));
    }
    auto truncated = verifyAssembledFile(cf.path, cf.size, cf.chunkSize, cf.sha256, cf.leaves);
    EXPECT_FALSE(truncated.ok);

    // 4) 期望哈希错误（即使数据完整也失败）
    auto wrongSha = verifyAssembledFile(cf.path, cf.size, cf.chunkSize, QString(64, QLatin1Char('0')), cf.leaves);
    EXPECT_FALSE(wrongSha.ok);

    // 5) 空文件：哈希为 SHA-256("") 时通过
    const QString emptyPath = dir.filePath("empty.bin");
    { QFile e(emptyPath); ASSERT_TRUE(e.open(QIODevice::WriteOnly)); }
    const QString emptySha = QString::fromStdString(nx::crypto::toHex(nx::crypto::sha256("", 0)));
    EXPECT_TRUE(verifyAssembledFile(emptyPath, 0, cf.chunkSize, emptySha, {}).ok);
    EXPECT_FALSE(verifyAssembledFile(emptyPath, 0, cf.chunkSize, cf.sha256, {}).ok);
    // 6) 不存在的文件
    EXPECT_FALSE(verifyAssembledFile(dir.filePath("nope.bin"), 10, 4, cf.sha256, cf.leaves).ok);
}

// ============================ 设备身份 ============================
TEST(Identity, GeneratesPersistsAndReloads) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    nx::security::Identity id1;
    QString err;
    ASSERT_TRUE(id1.loadOrCreate(dir.filePath("id"), QStringLiteral("device-0001"), QStringLiteral("TestDevice"), &err)) << err.toStdString();
    EXPECT_TRUE(id1.isValid());
    EXPECT_EQ(id1.fingerprint().size(), 64);
    EXPECT_TRUE(QFileInfo::exists(dir.filePath("id/identity.crt")));
    EXPECT_TRUE(QFileInfo::exists(dir.filePath("id/identity.key")));
    // 私钥文件仅属主可读写
    const auto perms = QFileInfo(dir.filePath("id/identity.key")).permissions();
    EXPECT_TRUE(perms.testFlag(QFileDevice::ReadOwner));
    EXPECT_FALSE(perms.testFlag(QFileDevice::ReadGroup));
    EXPECT_FALSE(perms.testFlag(QFileDevice::ReadOther));

    // 重新加载得到相同指纹
    nx::security::Identity id2;
    ASSERT_TRUE(id2.loadOrCreate(dir.filePath("id"), QStringLiteral("device-0001"), QStringLiteral("TestDevice"), &err));
    EXPECT_EQ(id1.fingerprint(), id2.fingerprint());
    EXPECT_EQ(nx::security::Identity::fingerprintOf(id2.certificate()), id1.fingerprint());

    // 不同目录生成不同身份
    nx::security::Identity id3;
    ASSERT_TRUE(id3.loadOrCreate(dir.filePath("id2"), QStringLiteral("device-0002"), QStringLiteral("Other"), &err));
    EXPECT_NE(id3.fingerprint(), id1.fingerprint());

    // TLS 配置可用
    const QSslConfiguration sc = id1.serverConfiguration();
    EXPECT_FALSE(sc.localCertificate().isNull());
    EXPECT_FALSE(sc.privateKey().isNull());
    const QSslConfiguration cc = id1.clientConfiguration();
    EXPECT_EQ(cc.peerVerifyMode(), QSslSocket::QueryPeer);
}

// ============================ 发现报文解析 ============================
TEST(Discovery, ParseAnnounceByeAndRejectMalformed) {
    nx::network::DeviceAnnouncement info;
    bool isBye = false;
    const QByteArray ok = R"({"nx":1,"t":"announce","id":"dev-1","name":"客厅电脑","os":"Windows","fp":"ABCD","port":45655,"ts":123,"links":[{"id":"dev-2","rtt":12},{"id":"dev-3","rtt":30}]})";
    ASSERT_TRUE(nx::network::DiscoveryService::parsePacket(ok, info, isBye));
    EXPECT_FALSE(isBye);
    EXPECT_EQ(info.deviceId, "dev-1");
    EXPECT_EQ(info.name, "客厅电脑");
    EXPECT_EQ(info.port, 45655);
    EXPECT_EQ(info.links.size(), 2);
    EXPECT_EQ(info.links[0].first, "dev-2");
    EXPECT_EQ(info.links[0].second, 12);

    EXPECT_TRUE(nx::network::DiscoveryService::parsePacket(
        R"({"nx":1,"t":"bye","id":"dev-1","port":1})", info, isBye));
    EXPECT_TRUE(isBye);
    EXPECT_EQ(info.deviceId, "dev-1");

    // 非法报文
    EXPECT_FALSE(nx::network::DiscoveryService::parsePacket("garbage", info, isBye));
    EXPECT_FALSE(nx::network::DiscoveryService::parsePacket("{}", info, isBye));
    EXPECT_FALSE(nx::network::DiscoveryService::parsePacket(R"({"nx":2,"t":"announce","id":"x","port":1})", info, isBye));
    EXPECT_FALSE(nx::network::DiscoveryService::parsePacket(R"({"nx":1,"t":"announce","id":"x","port":0})", info, isBye));
    EXPECT_FALSE(nx::network::DiscoveryService::parsePacket(R"({"nx":1,"t":"announce","id":"x","port":70000})", info, isBye));
    EXPECT_FALSE(nx::network::DiscoveryService::parsePacket(R"({"nx":1,"t":"announce","id":"","port":1})", info, isBye));
    EXPECT_FALSE(nx::network::DiscoveryService::parsePacket(R"({"nx":1,"t":"evil","id":"x","port":1})", info, isBye));
    // 超长 links 列表被截断为 64 条
    QByteArray links;
    for (int i = 0; i < 500; ++i) {
        if (i) links += ",";
        links += QByteArray("{\"id\":\"p") + QByteArray::number(i) + QByteArray("\",\"rtt\":5}");
    }
    const QByteArray flood = QByteArray(R"({"nx":1,"t":"announce","id":"dev-9","port":45655,"links":[)") + links + "]}";
    ASSERT_TRUE(nx::network::DiscoveryService::parsePacket(flood, info, isBye));
    EXPECT_EQ(info.links.size(), 64);
}
