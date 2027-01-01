#include "engine/verify.hpp"

#include <QByteArray>
#include <QFile>

namespace nx::engine {

namespace {
std::string toUtf8Std(const QString& s) {
    return s.toUtf8().toStdString();
}
} // namespace

VerifyResult verifyAssembledFile(const QString& tempPath, qint64 size, int chunkSize,
                                 const QString& sha256Hex, const std::vector<crypto::Sha256>& leaves) {
    VerifyResult r;
    crypto::Sha256 expected{};
    if (!crypto::fromHex(toUtf8Std(sha256Hex), expected)) {
        r.error = QStringLiteral("无效的文件哈希");
        return r;
    }
    if (size == 0) {
        const crypto::Sha256 empty = crypto::sha256("", 0);
        if (crypto::constantTimeEquals(empty.data(), expected.data(), 32)) r.ok = true;
        else r.error = QStringLiteral("空文件哈希不匹配");
        return r;
    }
    if (chunkSize <= 0) {
        r.error = QStringLiteral("无效的分块大小");
        return r;
    }
    QFile f(tempPath);
    if (!f.open(QIODevice::ReadOnly)) {
        r.error = QStringLiteral("无法读取临时文件");
        return r;
    }
    crypto::Sha256Stream whole;
    if (!whole.init()) {
        r.error = QStringLiteral("哈希初始化失败");
        return r;
    }
    qint64 remaining = size;
    int idx = 0;
    while (remaining > 0) {
        const qint64 want = qMin<qint64>(chunkSize, remaining);
        const QByteArray d = f.read(want);
        if (d.size() != want) {
            r.error = QStringLiteral("临时文件不完整");
            return r;
        }
        const crypto::Sha256 h = crypto::sha256(d.constData(), static_cast<std::size_t>(d.size()));
        if (idx >= static_cast<int>(leaves.size()) ||
            !crypto::constantTimeEquals(h.data(), leaves[static_cast<std::size_t>(idx)].data(), 32)) {
            r.badChunks.append(static_cast<quint32>(idx));
        }
        whole.update(d.constData(), static_cast<std::size_t>(d.size()));
        remaining -= want;
        ++idx;
    }
    if (static_cast<std::size_t>(idx) != leaves.size() && leaves.empty()) {
        r.error = QStringLiteral("分块哈希数量与文件不匹配");
        return r;
    }
    if (!r.badChunks.isEmpty()) {
        r.error = QStringLiteral("%1 个分块校验失败").arg(r.badChunks.size());
        return r;
    }
    crypto::Sha256 full{};
    if (!whole.final(full) || !crypto::constantTimeEquals(full.data(), expected.data(), 32)) {
        r.error = QStringLiteral("整文件 SHA-256 不匹配");
        return r;
    }
    r.ok = true;
    return r;
}

} // namespace nx::engine
