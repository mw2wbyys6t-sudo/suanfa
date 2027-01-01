// NexusTransfer — 传输引擎集成测试（本机回环上真实 TLS 双节点通信）
#include <gtest/gtest.h>

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "test_helpers.hpp"

using namespace nx::engine;
using namespace nxtest;

namespace {

bool connectNodes(TransferNode& a, TransferNode& b, int timeoutMs = 20000) {
    if (qEnvironmentVariableIsSet("NX_TEST_VERBOSE")) {
        QObject::connect(&a, &TransferNode::logMessage, [&](const QString& lv, const QString& m) {
            fprintf(stderr, "[A %s] %s\n", qUtf8Printable(lv), qUtf8Printable(m));
        });
        QObject::connect(&b, &TransferNode::logMessage, [&](const QString& lv, const QString& m) {
            fprintf(stderr, "[B %s] %s\n", qUtf8Printable(lv), qUtf8Printable(m));
        });
    }
    a.connectTo(QStringLiteral("127.0.0.1"), b.transferPort());
    return waitFor([&] { return a.isOnline(b.deviceId()) && b.isOnline(a.deviceId()); }, timeoutMs);
}

int countHistory(const TransferNode& n, int status) {
    int c = 0;
    for (const auto& h : n.history()) {
        if (h.status == status) ++c;
    }
    return c;
}

int countTempFiles(const QString& acceptDir) {
    return QDir(QDir(acceptDir).filePath(QStringLiteral(".nxincoming")))
        .entryList(QStringList{QStringLiteral("*.nxpart")}, QDir::Files)
        .size();
}

struct NodePair {
    QTemporaryDir dir;
    TransferNode a;
    TransferNode b;
    NodeConfig ca;
    NodeConfig cb;

    bool start(const QString& aName = QStringLiteral("NodeA"), const QString& bName = QStringLiteral("NodeB")) {
        if (!dir.isValid()) return false;
        ca = baseConfig(dir.path() + QStringLiteral("/A"), aName);
        cb = baseConfig(dir.path() + QStringLiteral("/B"), bName);
        QString err;
        if (!a.start(ca, &err)) return false;
        if (!b.start(cb, &err)) return false;
        return true;
    }
};

} // namespace

// ============================ 配对与信任 ============================
TEST(Engine, PairingEstablishesTrustAndTls) {
    NodePair p;
    ASSERT_TRUE(p.start());
    EXPECT_TRUE(p.a.fingerprint().size() == 64);
    // 首次连接：自动配对 + 建立信任
    ASSERT_TRUE(connectNodes(p.a, p.b));
    EXPECT_TRUE(p.a.isTrusted(p.b.deviceId()));
    EXPECT_TRUE(p.b.isTrusted(p.a.deviceId()));
    EXPECT_EQ(p.a.onlinePeerCount(), 1);
    EXPECT_EQ(p.b.onlinePeerCount(), 1);

    // 设备列表包含对方（在线）
    const auto devsA = p.a.devices();
    ASSERT_FALSE(devsA.isEmpty());
    EXPECT_EQ(devsA.first().deviceId, p.b.deviceId());
    EXPECT_EQ(devsA.first().name, QStringLiteral("NodeB"));
    EXPECT_FALSE(devsA.first().fingerprint.isEmpty());

    // 断开后重连：已信任，无需重新配对
    p.a.disconnectPeer(p.b.deviceId());
    ASSERT_TRUE(waitFor([&] { return !p.a.isOnline(p.b.deviceId()) && !p.b.isOnline(p.a.deviceId()); }));
    ASSERT_TRUE(connectNodes(p.a, p.b));
    EXPECT_TRUE(p.a.isTrusted(p.b.deviceId()));
}

TEST(Engine, ManualPairingRequiresBothSidesConfirmation) {
    NodePair p;
    ASSERT_TRUE(p.start());
    p.a.setAutoAccept(false);
    p.b.setAutoAccept(false);
    QString codeA, codeB;
    QObject::connect(&p.a, &TransferNode::pairingRequested, [&](const QString&, const QString&, const QString& code) { codeA = code; });
    QObject::connect(&p.b, &TransferNode::pairingRequested, [&](const QString&, const QString&, const QString& code) { codeB = code; });
    p.a.connectTo(QStringLiteral("127.0.0.1"), p.b.transferPort());
    // 双方都收到 6 位数字配对码，且一致
    ASSERT_TRUE(waitFor([&] { return !codeA.isEmpty() && !codeB.isEmpty(); }));
    EXPECT_EQ(codeA.size(), 6);
    EXPECT_EQ(codeA, codeB);
    EXPECT_FALSE(p.a.isOnline(p.b.deviceId())); // 尚未确认，不能建立业务连接
    // 仅一方确认仍不够
    p.a.confirmPairing(p.b.deviceId(), true);
    waitFor([&] { return p.a.isOnline(p.b.deviceId()); }, 300);
    EXPECT_FALSE(p.b.isOnline(p.a.deviceId()));
    // 服务端确认后建立信任
    p.b.confirmPairing(p.a.deviceId(), true);
    ASSERT_TRUE(waitFor([&] { return p.a.isOnline(p.b.deviceId()) && p.b.isOnline(p.a.deviceId()); }));
    EXPECT_TRUE(p.a.isTrusted(p.b.deviceId()));
    EXPECT_TRUE(p.b.isTrusted(p.a.deviceId()));

    // 拒绝配对不会建立信任
    NodePair q;
    ASSERT_TRUE(q.start(QStringLiteral("Q1"), QStringLiteral("Q2")));
    q.a.setAutoAccept(false);
    q.b.setAutoAccept(false);
    bool rejected = false;
    QObject::connect(&q.a, &TransferNode::pairingFinished, [&](const QString&, bool ok, const QString&) {
        if (!ok) rejected = true;
    });
    q.a.connectTo(QStringLiteral("127.0.0.1"), q.b.transferPort());
    ASSERT_TRUE(waitFor([&] { return !q.a.devices().isEmpty() && q.a.devices().first().lastPort > 0 && !q.b.onlinePeerCount(); }));
    q.b.confirmPairing(q.a.deviceId(), false);
    ASSERT_TRUE(waitFor([&] { return rejected; }));
    EXPECT_FALSE(q.a.isTrusted(q.b.deviceId()));
}

// ============================ 单文件真实传输 ============================
TEST(Engine, SingleFileTransferIntegrity) {
    NodePair p;
    ASSERT_TRUE(p.start());
    ASSERT_TRUE(connectNodes(p.a, p.b));

    const QString src = p.dir.filePath("payload.bin");
    const qint64 size = 3 * 1024 * 1024 + 123;
    ASSERT_EQ(writePatternFile(src, size, 42), size);

    const QStringList ids = p.a.sendFiles(p.b.deviceId(), {src});
    ASSERT_EQ(ids.size(), 1);
    ASSERT_TRUE(waitFor([&] {
        return countHistory(p.a, static_cast<int>(TaskState::Completed)) == 1 &&
               countHistory(p.b, static_cast<int>(TaskState::Completed)) == 1;
    }, 30000));

    const QString dst = p.cb.acceptDir + QStringLiteral("/payload.bin");
    ASSERT_TRUE(QFile::exists(dst));
    EXPECT_EQ(QFileInfo(dst).size(), size);
    EXPECT_EQ(sha256HexOfFile(src), sha256HexOfFile(dst));
    EXPECT_TRUE(p.a.tasks().isEmpty());
    EXPECT_TRUE(p.b.tasks().isEmpty());
    EXPECT_EQ(countTempFiles(p.cb.acceptDir), 0);

    const int totalChunks = static_cast<int>((size + p.ca.chunkSize - 1) / p.ca.chunkSize);
    EXPECT_EQ(p.a.stats().chunksSent, static_cast<quint64>(totalChunks));
    EXPECT_EQ(p.b.stats().chunksReceived, static_cast<quint64>(totalChunks));
    EXPECT_EQ(p.a.stats().tasksCompleted, 1u);
    EXPECT_EQ(p.b.stats().tasksCompleted, 1u);
    EXPECT_EQ(p.a.stats().tasksFailed, 0u);
    EXPECT_EQ(p.b.stats().tasksFailed, 0u);

    // 历史记录字段完整
    const auto hb = p.b.history().first();
    EXPECT_EQ(hb.fileName, QStringLiteral("payload.bin"));
    EXPECT_EQ(hb.size, size);
    EXPECT_EQ(hb.direction, 1);
    EXPECT_EQ(hb.sha256, sha256HexOfFile(src));
    EXPECT_EQ(hb.localPath, dst);
    EXPECT_GT(hb.durationMs, 0);
    EXPECT_EQ(p.b.lastReceivedDir(), p.cb.acceptDir);
    // 接收端已建立文件哈希索引（用于去重）
    EXPECT_TRUE(p.b.db().findByHash(hb.sha256).has_value());
}

// ============================ 批量文件 + 零字节文件 + 文本 ============================
TEST(Engine, BatchFilesZeroByteAndText) {
    NodePair p;
    ASSERT_TRUE(p.start());
    ASSERT_TRUE(connectNodes(p.a, p.b));

    const QString f1 = p.dir.filePath("alpha.txt");
    const QString f2 = p.dir.filePath("empty.bin");
    const QString f3 = p.dir.filePath("beta.bin");
    writePatternFile(f1, 1000, 1);
    writePatternFile(f2, 0, 2);
    writePatternFile(f3, 700 * 1024, 3);

    const QStringList ids = p.a.sendFiles(p.b.deviceId(), {f1, f2, f3});
    ASSERT_EQ(ids.size(), 3);
    ASSERT_TRUE(waitFor([&] {
        return countHistory(p.a, static_cast<int>(TaskState::Completed)) == 3 &&
               countHistory(p.b, static_cast<int>(TaskState::Completed)) == 3;
    }, 30000));
    EXPECT_EQ(sha256HexOfFile(f1), sha256HexOfFile(p.cb.acceptDir + QStringLiteral("/alpha.txt")));
    EXPECT_EQ(sha256HexOfFile(f2), sha256HexOfFile(p.cb.acceptDir + QStringLiteral("/empty.bin")));
    EXPECT_EQ(QFileInfo(p.cb.acceptDir + QStringLiteral("/empty.bin")).size(), 0);
    EXPECT_EQ(sha256HexOfFile(f3), sha256HexOfFile(p.cb.acceptDir + QStringLiteral("/beta.bin")));

    // 文本传输（接收端自动接收）
    ASSERT_TRUE(p.a.sendText(p.b.deviceId(), QStringLiteral("你好，NexusTransfer！")));
    ASSERT_TRUE(waitFor([&] { return p.b.db().texts().size() >= 1; }));
    EXPECT_EQ(p.b.db().texts().first().text, QStringLiteral("你好，NexusTransfer！"));
    EXPECT_EQ(p.b.db().texts().first().direction, 1);
    EXPECT_EQ(p.b.db().texts().first().peerName, QStringLiteral("NodeA"));
    // 发送端也记录了文本
    EXPECT_TRUE(p.a.db().texts().size() >= 1);
}

// ============================ 文件夹（含空目录）传输 ============================
TEST(Engine, FolderTransferRestoresTree) {
    NodePair p;
    ASSERT_TRUE(p.start());
    ASSERT_TRUE(connectNodes(p.a, p.b));

    const QString root = p.dir.filePath("project");
    ASSERT_TRUE(QDir().mkpath(root + QStringLiteral("/docs/sub")));
    ASSERT_TRUE(QDir().mkpath(root + QStringLiteral("/empty")));
    ASSERT_TRUE(QDir().mkpath(root + QStringLiteral("/nested/empty2")));
    writePatternFile(root + QStringLiteral("/README.md"), 500, 10);
    writePatternFile(root + QStringLiteral("/docs/notes.txt"), 4096, 11);
    writePatternFile(root + QStringLiteral("/docs/sub/data.bin"), 300 * 1024 + 7, 12);
    writePatternFile(root + QStringLiteral("/nested/tiny.bin"), 1, 13);

    const QStringList ids = p.a.sendFolder(p.b.deviceId(), root);
    ASSERT_EQ(ids.size(), 4);
    ASSERT_TRUE(waitFor([&] {
        return countHistory(p.a, static_cast<int>(TaskState::Completed)) == 4 &&
               countHistory(p.b, static_cast<int>(TaskState::Completed)) == 4;
    }, 30000));

    const QString out = p.cb.acceptDir + QStringLiteral("/project");
    ASSERT_TRUE(QDir(out).exists());
    EXPECT_EQ(sha256HexOfFile(root + QStringLiteral("/README.md")), sha256HexOfFile(out + QStringLiteral("/README.md")));
    EXPECT_EQ(sha256HexOfFile(root + QStringLiteral("/docs/notes.txt")), sha256HexOfFile(out + QStringLiteral("/docs/notes.txt")));
    EXPECT_EQ(sha256HexOfFile(root + QStringLiteral("/docs/sub/data.bin")), sha256HexOfFile(out + QStringLiteral("/docs/sub/data.bin")));
    EXPECT_EQ(QFileInfo(out + QStringLiteral("/nested/tiny.bin")).size(), 1);
    // 空目录结构被完整恢复（依赖 FileTree 序列化清单）
    EXPECT_TRUE(QDir(out + QStringLiteral("/empty")).exists());
    EXPECT_TRUE(QDir(out + QStringLiteral("/nested/empty2")).exists());
    // 相对路径保留
    const auto relPaths = [&]() {
        QStringList out2;
        for (const auto& h : p.b.history()) {
            if (h.direction == 1) out2 << h.relPath;
        }
        return out2;
    }();
    EXPECT_TRUE(relPaths.contains(QStringLiteral("project/docs/sub/data.bin")));
}

// ============================ 暂停与恢复 ============================
TEST(Engine, PauseAndResume) {
    NodePair p;
    ASSERT_TRUE(p.start());
    p.ca.chunkSize = 64 * 1024;
    p.cb.chunkSize = 64 * 1024;
    p.ca.windowChunks = 4;
    p.a.shutdown();
    p.b.shutdown();
    ASSERT_TRUE(p.a.start(p.ca));
    ASSERT_TRUE(p.b.start(p.cb));
    ASSERT_TRUE(connectNodes(p.a, p.b));
    p.a.setRateLimit(1024 * 1024); // 1 MiB/s，保证有足够时间在传输中暂停

    const QString src = p.dir.filePath("pausable.bin");
    const qint64 size = 3 * 1024 * 1024;
    writePatternFile(src, size, 21);
    const QStringList ids = p.a.sendFiles(p.b.deviceId(), {src});
    ASSERT_EQ(ids.size(), 1);
    const QString taskId = ids.first();

    // 等待进入传输中且已落盘若干分块
    ASSERT_TRUE(waitFor([&] {
        auto t = p.a.task(taskId);
        auto tb = p.b.tasks();
        return t && t->state == static_cast<int>(TaskState::Transferring) && t->chunksDone >= 4 &&
               !tb.isEmpty() && tb.first().chunksDone >= 3;
    }, 15000));
    ASSERT_TRUE(p.a.pauseTask(taskId));
    ASSERT_TRUE(waitFor([&] {
        auto t = p.a.task(taskId);
        auto tb = p.b.tasks();
        return t && t->state == static_cast<int>(TaskState::Paused) && !tb.isEmpty() &&
               tb.first().state == static_cast<int>(TaskState::Paused);
    }, 5000));
    const int doneAtPause = p.b.tasks().first().chunksDone;
    EXPECT_GT(doneAtPause, 0);
    EXPECT_LT(doneAtPause, 48);
    // 暂停期间不应有新的分块写入
    waitFor([] { return false; }, 400);
    EXPECT_EQ(p.b.tasks().first().chunksDone, doneAtPause);

    // 恢复：仅续传缺失分块
    ASSERT_TRUE(p.a.resumeTask(taskId));
    ASSERT_TRUE(waitFor([&] {
        return countHistory(p.a, static_cast<int>(TaskState::Completed)) == 1 &&
               countHistory(p.b, static_cast<int>(TaskState::Completed)) == 1;
    }, 30000));
    const QString dst = p.cb.acceptDir + QStringLiteral("/pausable.bin");
    EXPECT_EQ(sha256HexOfFile(src), sha256HexOfFile(dst));
    const int totalChunks = static_cast<int>(size / (64 * 1024));
    EXPECT_EQ(p.b.stats().chunksReceived, static_cast<quint64>(totalChunks));
}

// ============================ 取消 ============================
TEST(Engine, CancelNotifiesPeerAndCleansTemp) {
    NodePair p;
    ASSERT_TRUE(p.start());
    p.ca.chunkSize = 64 * 1024;
    p.cb.chunkSize = 64 * 1024;
    p.a.shutdown();
    p.b.shutdown();
    ASSERT_TRUE(p.a.start(p.ca));
    ASSERT_TRUE(p.b.start(p.cb));
    ASSERT_TRUE(connectNodes(p.a, p.b));
    p.a.setRateLimit(400 * 1024);

    const QString src = p.dir.filePath("cancelme.bin");
    writePatternFile(src, 3 * 1024 * 1024, 22);
    const QStringList ids = p.a.sendFiles(p.b.deviceId(), {src});
    ASSERT_EQ(ids.size(), 1);
    ASSERT_TRUE(waitFor([&] {
        auto tb = p.b.tasks();
        return !tb.isEmpty() && tb.first().chunksDone >= 2;
    }, 15000));
    EXPECT_GE(countTempFiles(p.cb.acceptDir), 1);

    ASSERT_TRUE(p.a.cancelTask(ids.first()));
    ASSERT_TRUE(waitFor([&] {
        return p.a.tasks().isEmpty() && p.b.tasks().isEmpty() &&
               countHistory(p.a, static_cast<int>(TaskState::Cancelled)) == 1 &&
               countHistory(p.b, static_cast<int>(TaskState::Cancelled)) == 1;
    }, 8000));
    EXPECT_EQ(countTempFiles(p.cb.acceptDir), 0);
    EXPECT_FALSE(QFile::exists(p.cb.acceptDir + QStringLiteral("/cancelme.bin")));
    // 取消后连接仍可用，可以继续传输
    const QString src2 = p.dir.filePath("after-cancel.txt");
    writePatternFile(src2, 100, 23);
    p.a.setRateLimit(0);
    const QStringList ids2 = p.a.sendFiles(p.b.deviceId(), {src2});
    ASSERT_EQ(ids2.size(), 1);
    ASSERT_TRUE(waitFor([&] { return countHistory(p.b, static_cast<int>(TaskState::Completed)) == 1; }, 15000));
    EXPECT_TRUE(QFile::exists(p.cb.acceptDir + QStringLiteral("/after-cancel.txt")));
}

// ============================ 拒绝邀约 ============================
TEST(Engine, OfferRejectedByReceiver) {
    NodePair p;
    ASSERT_TRUE(p.start());
    ASSERT_TRUE(connectNodes(p.a, p.b)); // 先完成配对建立信任
    p.b.setAutoAccept(false);            // 之后所有接收都需要用户手动确认

    const QString src = p.dir.filePath("rejected.txt");
    writePatternFile(src, 2048, 24);
    const QStringList ids = p.a.sendFiles(p.b.deviceId(), {src});
    ASSERT_EQ(ids.size(), 1);
    ASSERT_TRUE(waitFor([&] { return p.b.pendingOffers().size() == 1; }, 8000));
    const PendingOffer offer = p.b.pendingOffers().first();
    EXPECT_EQ(offer.fileCount, 1);
    EXPECT_EQ(offer.totalSize, 2048);
    EXPECT_EQ(offer.peerName, QStringLiteral("NodeA"));
    p.b.respondOffer(offer.transferId, false);
    ASSERT_TRUE(waitFor([&] {
        return countHistory(p.a, static_cast<int>(TaskState::Failed)) == 1 && p.a.tasks().isEmpty() &&
               p.b.pendingOffers().isEmpty();
    }, 8000));
    EXPECT_EQ(p.b.stats().offersRejected, 1u);
    EXPECT_FALSE(QFile::exists(p.cb.acceptDir + QStringLiteral("/rejected.txt")));
    EXPECT_EQ(p.b.tasks().size(), 0);
}

// ============================ 接收端重启后断点续传 ============================
TEST(Engine, ResumeAfterReceiverRestart) {
    NodePair p;
    ASSERT_TRUE(p.start());
    p.ca.chunkSize = 64 * 1024;
    p.cb.chunkSize = 64 * 1024;
    p.ca.windowChunks = 4;
    p.a.shutdown();
    p.b.shutdown();
    ASSERT_TRUE(p.a.start(p.ca));
    ASSERT_TRUE(p.b.start(p.cb));
    ASSERT_TRUE(connectNodes(p.a, p.b));
    p.a.setRateLimit(700 * 1024); // 5 MiB 约需 7 秒，留出重启窗口

    const QString src = p.dir.filePath("resume.bin");
    const qint64 size = 5 * 1024 * 1024;
    writePatternFile(src, size, 31);
    const int totalChunks = static_cast<int>(size / (64 * 1024));
    const QStringList ids = p.a.sendFiles(p.b.deviceId(), {src});
    ASSERT_EQ(ids.size(), 1);

    // 等待接收端落盘足够分块
    ASSERT_TRUE(waitFor([&] {
        auto tb = p.b.tasks();
        return !tb.isEmpty() && tb.first().chunksDone >= 14;
    }, 15000));
    // 等待一次周期性持久化（每 3 秒），确保位图落盘
    waitFor([] { return false; }, 3500);
    const int persistedChunks = p.b.tasks().first().chunksDone;

    // 接收端“崩溃”重启
    p.b.shutdown();
    ASSERT_TRUE(waitFor([&] {
        auto t = p.a.task(ids.first());
        return t && t->state == static_cast<int>(TaskState::Paused) && !p.a.isOnline(p.b.deviceId());
    }, 10000));

    ASSERT_TRUE(p.b.start(p.cb));
    const auto restored = p.b.tasks();
    ASSERT_EQ(restored.size(), 1);
    EXPECT_EQ(restored.first().state, static_cast<int>(TaskState::Paused));
    EXPECT_GE(restored.first().chunksDone, persistedChunks);
    const int chunksBeforeRestart = restored.first().chunksDone;

    // 重连：自动续传，仅传输缺失分块
    p.a.setRateLimit(0);
    ASSERT_TRUE(connectNodes(p.a, p.b));
    ASSERT_TRUE(waitFor([&] {
        return countHistory(p.a, static_cast<int>(TaskState::Completed)) == 1 &&
               countHistory(p.b, static_cast<int>(TaskState::Completed)) == 1;
    }, 30000));

    const QString dst = p.cb.acceptDir + QStringLiteral("/resume.bin");
    EXPECT_EQ(sha256HexOfFile(src), sha256HexOfFile(dst));
    // 重启后的接收端只接收了剩余的分块
    EXPECT_LT(p.b.stats().chunksReceived, static_cast<quint64>(totalChunks));
    EXPECT_LE(p.b.stats().chunksReceived, static_cast<quint64>(totalChunks - chunksBeforeRestart));
    EXPECT_EQ(countTempFiles(p.cb.acceptDir), 0);
}

// ============================ 源文件变化检测 ============================
TEST(Engine, SourceFileModifiedAbortsTransfer) {
    NodePair p;
    ASSERT_TRUE(p.start());
    p.ca.chunkSize = 64 * 1024;
    p.cb.chunkSize = 64 * 1024;
    p.ca.windowChunks = 4;
    p.a.shutdown();
    p.b.shutdown();
    ASSERT_TRUE(p.a.start(p.ca));
    ASSERT_TRUE(p.b.start(p.cb));
    ASSERT_TRUE(connectNodes(p.a, p.b));
    p.a.setRateLimit(350 * 1024);

    const QString src = p.dir.filePath("mutable.bin");
    writePatternFile(src, 4 * 1024 * 1024, 41);
    const QStringList ids = p.a.sendFiles(p.b.deviceId(), {src});
    ASSERT_EQ(ids.size(), 1);
    ASSERT_TRUE(waitFor([&] {
        auto tb = p.b.tasks();
        return !tb.isEmpty() && tb.first().chunksDone >= 3;
    }, 15000));

    // 在尚未发送的后部区域写入不同内容（保持文件大小不变）
    {
        QFile f(src);
        ASSERT_TRUE(f.open(QIODevice::ReadWrite));
        ASSERT_TRUE(f.seek(3 * 1024 * 1024 + 5));
        f.write("MODIFIED-CONTENT-XYZ");
        f.flush();
        f.close();
    }
    // 发送端在读取到被修改分块时检测到哈希与邀约叶子不一致 → 终止并通知接收端取消
    ASSERT_TRUE(waitFor([&] {
        return countHistory(p.a, static_cast<int>(TaskState::Failed)) == 1 &&
               countHistory(p.b, static_cast<int>(TaskState::Cancelled)) == 1;
    }, 20000));
    const auto ha = p.a.history().first();
    EXPECT_NE(ha.error.indexOf(QStringLiteral("变化")), -1) << ha.error.toStdString();
    EXPECT_EQ(p.a.tasks().size(), 0);
    EXPECT_EQ(p.b.tasks().size(), 0);
    EXPECT_EQ(countTempFiles(p.cb.acceptDir), 0);
    EXPECT_FALSE(QFile::exists(p.cb.acceptDir + QStringLiteral("/mutable.bin")));
}

// ============================ 限速与并发/优先级基础 ============================
TEST(Engine, RateLimitThrottlesThroughput) {
    NodePair p;
    ASSERT_TRUE(p.start());
    p.a.shutdown();
    p.ca.chunkSize = 64 * 1024;
    p.ca.windowChunks = 4;
    ASSERT_TRUE(p.a.start(p.ca));
    ASSERT_TRUE(connectNodes(p.a, p.b));
    p.a.setRateLimit(400 * 1024); // 400 KiB/s

    const QString src = p.dir.filePath("limited.bin");
    writePatternFile(src, 1024 * 1024, 51); // 1 MiB
    QElapsedTimer timer;
    const QStringList ids = p.a.sendFiles(p.b.deviceId(), {src});
    ASSERT_EQ(ids.size(), 1);
    // 等待进入传输中再开始计时，扣除准备（哈希）阶段
    ASSERT_TRUE(waitFor([&] {
        auto t = p.a.task(ids.first());
        return t && t->state == static_cast<int>(TaskState::Transferring);
    }, 8000));
    timer.start();
    ASSERT_TRUE(waitFor([&] {
        return countHistory(p.b, static_cast<int>(TaskState::Completed)) == 1;
    }, 20000));
    const qint64 elapsed = timer.elapsed();
    // 1 MiB 在 400 KiB/s 下理论约 2.5 秒（含初始令牌桶突发），必须明显被限速
    EXPECT_GE(elapsed, 1200);
    EXPECT_EQ(sha256HexOfFile(src), sha256HexOfFile(p.cb.acceptDir + QStringLiteral("/limited.bin")));
}

TEST(Engine, PriorityUpdateAndDuplicateSkip) {
    NodePair p;
    ASSERT_TRUE(p.start());
    ASSERT_TRUE(connectNodes(p.a, p.b));

    // 发送一份文件，然后再次发送相同内容到同一接收端 → 去重跳过（自动完成，不重传数据）
    const QString src = p.dir.filePath("dup-source.bin");
    writePatternFile(src, 256 * 1024 + 1, 61);
    const QStringList first = p.a.sendFiles(p.b.deviceId(), {src});
    ASSERT_EQ(first.size(), 1);
    ASSERT_TRUE(p.a.setTaskPriority(first.first(), 3));
    ASSERT_TRUE(waitFor([&] {
        return countHistory(p.b, static_cast<int>(TaskState::Completed)) == 1 &&
               countHistory(p.a, static_cast<int>(TaskState::Completed)) == 1;
    }, 20000));
    const quint64 chunksAfterFirst = p.b.stats().chunksReceived;

    const QStringList second = p.a.sendFiles(p.b.deviceId(), {src});
    ASSERT_EQ(second.size(), 1);
    ASSERT_TRUE(waitFor([&] {
        return countHistory(p.b, static_cast<int>(TaskState::Completed)) == 2 &&
               countHistory(p.a, static_cast<int>(TaskState::Completed)) == 2;
    }, 15000));
    // 第二次没有真正传输分块
    EXPECT_EQ(p.b.stats().chunksReceived, chunksAfterFirst);
    EXPECT_EQ(p.b.stats().duplicateSkipped, 1u);
    // 文件未被重复创建（未覆盖也未生成副本）
    const QString dst = p.cb.acceptDir + QStringLiteral("/dup-source.bin");
    EXPECT_TRUE(QFile::exists(dst));
    EXPECT_FALSE(QFile::exists(dst + QStringLiteral(" (1).bin")));
    EXPECT_EQ(sha256HexOfFile(src), sha256HexOfFile(dst));
}

// ============================ 同名文件冲突不覆盖 ============================
TEST(Engine, SameNameConflictNeverOverwrites) {
    NodePair p;
    ASSERT_TRUE(p.start());
    ASSERT_TRUE(connectNodes(p.a, p.b));

    // 接收目录预先放置同名但内容不同的文件
    const QString existing = p.cb.acceptDir + QStringLiteral("/report.txt");
    const QByteArray original = QByteArrayLiteral("ORIGINAL-CONTENT-DO-NOT-OVERWRITE");
    {
        QFile f(existing);
        ASSERT_TRUE(f.open(QIODevice::WriteOnly));
        f.write(original);
    }
    const QString src = p.dir.filePath("report.txt");
    {
        QFile f(src);
        ASSERT_TRUE(f.open(QIODevice::WriteOnly));
        f.write(QByteArrayLiteral("NEW-CONTENT-FROM-SENDER"));
    }
    const QStringList ids = p.a.sendFiles(p.b.deviceId(), {src});
    ASSERT_EQ(ids.size(), 1);
    ASSERT_TRUE(waitFor([&] { return countHistory(p.b, static_cast<int>(TaskState::Completed)) == 1; }, 15000));
    // 原文件保持不变，新内容写入冲突重命名后的文件
    EXPECT_EQ(readAll(existing), original);
    const QString renamed = p.cb.acceptDir + QStringLiteral("/report (1).txt");
    ASSERT_TRUE(QFile::exists(renamed));
    EXPECT_EQ(readAll(renamed), QByteArrayLiteral("NEW-CONTENT-FROM-SENDER"));
}

// ============================ 未连接时发送的防护 ============================
TEST(Engine, SendWithoutConnectionIsRejectedCleanly) {
    NodePair p;
    ASSERT_TRUE(p.start());
    const QString src = p.dir.filePath("nope.txt");
    writePatternFile(src, 10, 71);
    const QStringList ids = p.a.sendFiles(QStringLiteral("unknown-peer"), {src});
    EXPECT_TRUE(ids.isEmpty());
    EXPECT_TRUE(p.a.tasks().isEmpty());
}
