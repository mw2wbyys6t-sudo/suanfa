// NexusTransfer — 测试公共辅助（临时文件生成、事件循环等待、节点配置）
#pragma once

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QTemporaryDir>
#include <QThread>

#include <functional>

#include "engine/transfer_node.hpp"

namespace nxtest {

// 在超时时间内驱动 Qt 事件循环，直到条件成立
inline bool waitFor(const std::function<bool()>& cond, int timeoutMs = 20000, int stepMs = 10) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < timeoutMs) {
        if (cond()) return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, stepMs);
        QThread::msleep(static_cast<unsigned long>(stepMs));
    }
    return cond();
}

// 生成确定性的伪随机内容文件（LCG），返回实际写入字节数
inline qint64 writePatternFile(const QString& path, qint64 size, quint32 seed) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return -1;
    QByteArray buf;
    const int block = 256 * 1024;
    buf.resize(block);
    quint32 state = seed ? seed : 1u;
    qint64 remaining = size;
    while (remaining > 0) {
        const int n = static_cast<int>(qMin<qint64>(block, remaining));
        for (int i = 0; i < n; ++i) {
            state = state * 1664525u + 1013904223u;
            buf[i] = static_cast<char>((state >> 24) & 0xFF);
        }
        if (f.write(buf.constData(), n) != n) return -1;
        remaining -= n;
    }
    f.close();
    return size;
}

inline QByteArray readAll(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return f.readAll();
}

inline QString sha256HexOfFile(const QString& path) {
    const auto res = nx::crypto::sha256File(path.toUtf8().toStdString());
    return res.ok ? QString::fromStdString(nx::crypto::toHex(res.hash)) : QString();
}

inline nx::engine::NodeConfig baseConfig(const QString& root, const QString& name) {
    nx::engine::NodeConfig c;
    c.dataDir = root + QStringLiteral("/data");
    c.acceptDir = root + QStringLiteral("/recv");
    c.deviceName = name;
    c.transferPort = 0;  // 系统随机端口
    c.discoveryPort = 0;
    c.enableDiscovery = false;
    c.autoAccept = true;
    c.acceptText = true;
    c.chunkSize = 128 * 1024;
    c.maxConcurrentTasks = 2;
    c.windowChunks = 8;
    c.chunkTimeoutMs = 5000;
    c.heartbeatIntervalMs = 1500;
    c.heartbeatTimeoutMs = 10000;
    c.discoveryIntervalMs = 500;
    c.announceOs = QStringLiteral("Linux");
    return c;
}

} // namespace nxtest
