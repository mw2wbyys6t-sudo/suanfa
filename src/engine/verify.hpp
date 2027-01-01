// NexusTransfer — 接收端完整性校验（合并前对临时文件做分块级与整文件级验证）
#pragma once

#include <QList>
#include <QString>

#include <vector>

#include "core/crypto.hpp"

namespace nx::engine {

struct VerifyResult {
    bool ok = false;
    QString error;
    QList<quint32> badChunks; // 与期望叶子哈希不一致的分块下标（用于定位损坏分块并重传）
};

// 流式读取临时文件：逐分块校验哈希并定位损坏分块；全部一致时再校验整文件 SHA-256。
// 不会将整个文件一次性读入内存。
VerifyResult verifyAssembledFile(const QString& tempPath, qint64 size, int chunkSize,
                                 const QString& sha256Hex,
                                 const std::vector<crypto::Sha256>& leaves);

} // namespace nx::engine
