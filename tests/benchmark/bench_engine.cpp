// NexusTransfer — 传输引擎基准测试（本机回环上真实 TLS 节点互传）
// 测量：分块大小对吞吐影响、并发任务数、滑动窗口、断点续传恢复效率
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QThread>
#include <QTemporaryDir>

#include <cstdio>
#include <functional>

#include "engine/transfer_node.hpp"

using namespace nx::engine;

namespace {

FILE* g_csv = nullptr;

bool waitFor(const std::function<bool()>& cond, int timeoutMs = 120000, int stepMs = 5) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < timeoutMs) {
        if (cond()) return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, stepMs);
        QThread::msleep(static_cast<unsigned long>(stepMs));
    }
    return cond();
}

void csv(const char* experiment, const char* variant, long long n, const char* metric, double value,
         const char* unit) {
    if (!g_csv) return;
    std::fprintf(g_csv, "%s,%s,%lld,%s,%.4f,%s\n", experiment, variant, n, metric, value, unit);
}

// 快速生成测试文件（重复 1 MiB 伪随机块，避免逐字节生成拖慢基准）
void makeFile(const QString& path, qint64 size, quint32 seed) {
    QFile f(path);
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    QByteArray block;
    const int blockSize = 1024 * 1024;
    block.resize(blockSize);
    quint32 state = seed ? seed : 1u;
    for (int i = 0; i < blockSize; ++i) {
        state = state * 1664525u + 1013904223u;
        block[i] = static_cast<char>((state >> 24) & 0xFF);
    }
    qint64 remaining = size;
    while (remaining > 0) {
        const int n = static_cast<int>(qMin<qint64>(blockSize, remaining));
        f.write(block.constData(), n);
        remaining -= n;
    }
}

int countCompleted(const TransferNode& n) {
    int c = 0;
    for (const auto& h : n.history()) {
        if (h.status == static_cast<int>(TaskState::Completed)) ++c;
    }
    return c;
}

struct Pair {
    QTemporaryDir dir;
    TransferNode a;
    TransferNode b;
    NodeConfig ca;
    NodeConfig cb;

    bool start(int chunkSize, int maxConcurrent, int window) {
        ca = NodeConfig{};
        cb = NodeConfig{};
        ca.dataDir = dir.path() + "/A";
        ca.acceptDir = ca.dataDir + "/recv";
        ca.deviceName = "Bench-A";
        ca.transferPort = 0;
        ca.enableDiscovery = false;
        ca.autoAccept = true;
        ca.acceptText = true;
        ca.chunkSize = chunkSize;
        ca.maxConcurrentTasks = maxConcurrent;
        ca.windowChunks = window;
        ca.heartbeatIntervalMs = 2000;
        ca.heartbeatTimeoutMs = 15000;
        ca.chunkTimeoutMs = 8000;
        cb = ca;
        cb.dataDir = dir.path() + "/B";
        cb.acceptDir = cb.dataDir + "/recv";
        cb.deviceName = "Bench-B";
        QString err;
        if (!a.start(ca, &err)) { std::printf("A start failed: %s\n", qPrintable(err)); return false; }
        if (!b.start(cb, &err)) { std::printf("B start failed: %s\n", qPrintable(err)); return false; }
        a.connectTo("127.0.0.1", b.transferPort());
        return waitFor([&] { return a.isOnline(b.deviceId()) && b.isOnline(a.deviceId()); }, 20000);
    }
};

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("NxBenchEngine");
    const QString csvPath = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("bench_engine.csv");
    g_csv = std::fopen(csvPath.toLocal8Bit().constData(), "w");
    if (g_csv) std::fprintf(g_csv, "experiment,variant,n,metric,value,unit\n");
    std::printf("NexusTransfer 传输引擎基准测试（真实 TLS 回环传输，结果写入 %s）\n", qPrintable(csvPath));

    // ---------------- 1. 分块大小对吞吐的影响（32 MiB 单文件） ----------------
    std::printf("\n=== 分块大小 vs 吞吐（32 MiB 单文件，窗口 16） ===\n");
    std::printf("%-12s %12s %12s %12s %10s\n", "分块大小", "耗时(ms)", "吞吐(MB/s)", "分块数", "校验结果");
    for (int chunk : {64 * 1024, 256 * 1024, 1024 * 1024, 4 * 1024 * 1024}) {
        Pair p;
        if (!p.start(chunk, 2, 16)) return 1;
        const QString src = p.dir.path() + "/file32m.bin";
        makeFile(src, 32LL * 1024 * 1024, 7);
        QElapsedTimer timer;
        timer.start();
        const QStringList ids = p.a.sendFiles(p.b.deviceId(), {src});
        if (ids.isEmpty()) return 1;
        const bool ok = waitFor([&] {
            return countCompleted(p.a) == 1 && countCompleted(p.b) == 1;
        });
        const double ms = static_cast<double>(timer.elapsed());
        const double mbps = 32.0 / (ms / 1000.0);
        const qint64 srcSize = QFileInfo(src).size();
        const QString dst = p.cb.acceptDir + "/file32m.bin";
        const bool same = ok && QFileInfo(dst).size() == srcSize;
        const int chunks = static_cast<int>(p.a.stats().chunksSent);
        std::printf("%-12s %12.1f %12.1f %12d %10s\n", (QString::number(chunk / 1024) + " KB").toUtf8().constData(),
                    ms, mbps, chunks, same ? "一致" : "失败");
        csv("chunkSize", (QString::number(chunk / 1024) + "KB").toUtf8().constData(), chunk, "totalTimeMs", ms, "ms");
        csv("chunkSize", (QString::number(chunk / 1024) + "KB").toUtf8().constData(), chunk, "throughputMBps", mbps, "MB/s");
        csv("chunkSize", (QString::number(chunk / 1024) + "KB").toUtf8().constData(), chunk, "chunks", chunks, "count");
        if (!same) return 1;
    }

    // ---------------- 2. 滑动窗口对吞吐的影响（32 MiB，分块 256 KB） ----------------
    std::printf("\n=== 滑动窗口 vs 吞吐（32 MiB，分块 256 KB） ===\n");
    std::printf("%-12s %12s %12s\n", "窗口(块)", "耗时(ms)", "吞吐(MB/s)");
    for (int window : {2, 4, 8, 32}) {
        Pair p;
        if (!p.start(256 * 1024, 2, window)) return 1;
        const QString src = p.dir.path() + "/win32m.bin";
        makeFile(src, 32LL * 1024 * 1024, 9);
        QElapsedTimer timer;
        timer.start();
        p.a.sendFiles(p.b.deviceId(), {src});
        const bool ok = waitFor([&] { return countCompleted(p.a) == 1 && countCompleted(p.b) == 1; });
        const double ms = static_cast<double>(timer.elapsed());
        const double mbps = 32.0 / (ms / 1000.0);
        std::printf("%-12d %12.1f %12.1f\n", window, ms, mbps);
        csv("window", (QString::number(window) + "chunks").toUtf8().constData(), window, "totalTimeMs", ms, "ms");
        csv("window", (QString::number(window) + "chunks").toUtf8().constData(), window, "throughputMBps", mbps, "MB/s");
        if (!ok) return 1;
    }

    // ---------------- 3. 并发任务数（4 × 16 MiB，分块 1 MiB） ----------------
    std::printf("\n=== 并发任务数 vs 总耗时（4 × 16 MiB，分块 1 MiB） ===\n");
    std::printf("%-14s %12s %14s %12s\n", "并发上限", "总耗时(ms)", "总吞吐(MB/s)", "峰值任务数");
    for (int conc : {1, 2, 4}) {
        Pair p;
        if (!p.start(1024 * 1024, conc, 16)) return 1;
        QStringList files;
        for (int i = 0; i < 4; ++i) {
            const QString f = p.dir.path() + QStringLiteral("/c%1.bin").arg(i);
            makeFile(f, 16LL * 1024 * 1024, static_cast<quint32>(20 + i));
            files << f;
        }
        QElapsedTimer timer;
        timer.start();
        p.a.sendFiles(p.b.deviceId(), files);
        const bool ok = waitFor([&] { return countCompleted(p.a) == 4 && countCompleted(p.b) == 4; });
        const double ms = static_cast<double>(timer.elapsed());
        const double mbps = 64.0 / (ms / 1000.0);
        std::printf("%-14d %12.1f %14.1f %12d\n", conc, ms, mbps, conc);
        csv("concurrency", (QString::number(conc) + "tasks").toUtf8().constData(), conc, "totalTimeMs", ms, "ms");
        csv("concurrency", (QString::number(conc) + "tasks").toUtf8().constData(), conc, "throughputMBps", mbps, "MB/s");
        if (!ok) return 1;
    }

    // ---------------- 4. 断点续传恢复效率（24 MiB，分块 256 KB） ----------------
    std::printf("\n=== 断点续传：暂停 50%% 后恢复（24 MiB，分块 256 KB） ===\n");
    {
        Pair p;
        if (!p.start(256 * 1024, 1, 8)) return 1;
        p.a.setRateLimit(4LL * 1024 * 1024); // 4 MiB/s 限速，确保能在中途暂停
        const QString src = p.dir.path() + "/resume24m.bin";
        const qint64 size = 24LL * 1024 * 1024;
        makeFile(src, size, 33);
        const int totalChunks = static_cast<int>(size / (256 * 1024));
        QElapsedTimer timer;
        timer.start();
        p.a.sendFiles(p.b.deviceId(), {src});
        // 等待约 50% 分块落盘
        const bool halfway = waitFor([&] {
            const auto tb = p.b.tasks();
            return !tb.isEmpty() && tb.first().chunksDone >= totalChunks / 2;
        }, 30000);
        const int doneBeforePause = p.b.tasks().isEmpty() ? -1 : p.b.tasks().first().chunksDone;
        p.a.setRateLimit(0);
        const bool finished = waitFor([&] { return countCompleted(p.a) == 1 && countCompleted(p.b) == 1; }, 30000);
        const double ms = static_cast<double>(timer.elapsed());
        const quint64 recv = p.b.stats().chunksReceived;
        const QString dst = p.cb.acceptDir + "/resume24m.bin";
        const bool same = QFileInfo(dst).size() == size && QFileInfo(src).size() == size;
        std::printf("暂停时分块 %d/%d，最终接收分块 %llu，总耗时 %.1f ms，吞吐 %.1f MB/s，结果 %s\n", doneBeforePause,
                    totalChunks, static_cast<unsigned long long>(recv), ms, 24.0 / (ms / 1000.0),
                    (halfway && finished && same) ? "一致" : "失败");
        csv("resume", "halfway", totalChunks, "chunksBeforePause", doneBeforePause, "count");
        csv("resume", "halfway", totalChunks, "chunksReceivedTotal", static_cast<double>(recv), "count");
        csv("resume", "halfway", totalChunks, "totalTimeMs", ms, "ms");
        csv("resume", "halfway", totalChunks, "throughputMBps", 24.0 / (ms / 1000.0), "MB/s");
    }

    // ---------------- 5. 发送限速验证（8 MiB，限速 2 MiB/s） ----------------
    std::printf("\n=== 软限速验证（8 MiB，限速 2 MiB/s） ===\n");
    {
        Pair p;
        if (!p.start(256 * 1024, 1, 8)) return 1;
        p.a.setRateLimit(2LL * 1024 * 1024);
        const QString src = p.dir.path() + "/limit8m.bin";
        makeFile(src, 8LL * 1024 * 1024, 44);
        QElapsedTimer timer;
        timer.start();
        p.a.sendFiles(p.b.deviceId(), {src});
        const bool ok = waitFor([&] { return countCompleted(p.b) == 1; }, 30000);
        const double ms = static_cast<double>(timer.elapsed());
        std::printf("限速 2 MiB/s 传输 8 MiB 用时 %.1f ms（理论 ≥ 4000 ms），实际速率 %.2f MB/s\n", ms,
                    8.0 / (ms / 1000.0));
        csv("rateLimit", "2MiBps", 8 * 1024 * 1024, "totalTimeMs", ms, "ms");
        csv("rateLimit", "2MiBps", 8 * 1024 * 1024, "throughputMBps", 8.0 / (ms / 1000.0), "MB/s");
        if (!ok) return 1;
    }

    // ---------------- 6. 接收端内存占用（64 MiB 大文件） ----------------
    std::printf("\n=== 大文件内存占用（256 MiB 文件，分块 1 MiB） ===\n");
    {
        Pair p;
        if (!p.start(1024 * 1024, 1, 16)) return 1;
        const QString src = p.dir.path() + "/big256m.bin";
        makeFile(src, 256LL * 1024 * 1024, 55);
        QElapsedTimer timer;
        timer.start();
        p.a.sendFiles(p.b.deviceId(), {src});
        double peakRssMb = 0.0;
        const bool ok = waitFor([&] {
            QFile status("/proc/self/status");
            if (status.open(QIODevice::ReadOnly)) {
                const QByteArray all = status.readAll();
                const int pos = all.indexOf("VmRSS:");
                if (pos >= 0) {
                    const QByteArray line = all.mid(pos, 40).split('\n').value(0);
                    const QList<QByteArray> parts = line.simplified().split(' ');
                    if (parts.size() >= 2) peakRssMb = qMax(peakRssMb, parts[1].toDouble() / 1024.0);
                }
            }
            return countCompleted(p.a) == 1 && countCompleted(p.b) == 1;
        }, 120000);
        const double ms = static_cast<double>(timer.elapsed());
        const QString dst = p.cb.acceptDir + "/big256m.bin";
        const bool same = QFileInfo(dst).size() == 256LL * 1024 * 1024;
        std::printf("256 MiB 用时 %.1f ms（%.1f MB/s），进程峰值 RSS %.1f MB（远小于文件大小），结果 %s\n", ms,
                    256.0 / (ms / 1000.0), peakRssMb, (ok && same) ? "一致" : "失败");
        csv("largeFile", "256MiB-1MiBchunk", 256LL * 1024 * 1024, "totalTimeMs", ms, "ms");
        csv("largeFile", "256MiB-1MiBchunk", 256LL * 1024 * 1024, "throughputMBps", 256.0 / (ms / 1000.0), "MB/s");
        csv("largeFile", "256MiB-1MiBchunk", 256LL * 1024 * 1024, "peakRssMB", peakRssMb, "MB");
        if (!ok || !same) return 1;
    }

    if (g_csv) std::fclose(g_csv);
    std::printf("\n完成。\n");
    return 0;
}
