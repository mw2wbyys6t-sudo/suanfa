// NexusTransfer CLI — 无界面客户端（与 GUI 共用同一传输引擎）
// 用法示例：
//   nexustransfer-cli --name 工作站-A --data-dir ./nodeA --auto-accept
//   交互命令见 help；也支持从标准输入重定向脚本，输入结束后会等待进行中的任务完成再退出。
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QTextStream>
#include <QTimer>

#include <cstdio>
#include <iostream>
#include <mutex>
#include <thread>

#include "engine/transfer_node.hpp"

using namespace nx::engine;

namespace {

QTextStream& out() {
    static QTextStream s(stdout);
    return s;
}

QString ts() {
    return QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"));
}

struct Cli {
    TransferNode node;
    bool exitWhenIdle = false;
    bool verbose = false;

    QString resolvePeer(const QString& prefix) const {
        const QList<nx::storage::DeviceRecord> devs = node.devices();
        // 便捷写法：online / any 表示选择第一台在线设备
        if (prefix == QStringLiteral("online") || prefix == QStringLiteral("any")) {
            for (const auto& d : devs) {
                if (node.isOnline(d.deviceId)) return d.deviceId;
            }
            return {};
        }
        QStringList online, offline;
        for (const auto& d : devs) {
            if (node.isOnline(d.deviceId)) online << d.deviceId;
            else offline << d.deviceId;
        }
        for (const QString& id : online) {
            if (id.startsWith(prefix, Qt::CaseInsensitive)) return id;
        }
        for (const QString& id : offline) {
            if (id.startsWith(prefix, Qt::CaseInsensitive)) return id;
        }
        return {};
    }

    QString resolveTask(const QString& prefix) const {
        for (const TaskInfo& t : node.tasks()) {
            if (t.taskId.startsWith(prefix, Qt::CaseInsensitive)) return t.taskId;
        }
        return {};
    }

    void printHelp() {
        out() << "可用命令:\n"
              << "  info                         显示本机信息\n"
              << "  devices                      列出设备（在线/历史）\n"
              << "  connect <host> <port>        手动连接设备\n"
              << "  disconnect <peer>            断开设备\n"
              << "  pair <peer> accept|reject    响应配对确认\n"
              << "  offers                       列出待确认的传输邀约\n"
              << "  accept <transferId>          接受邀约\n"
              << "  reject <transferId>          拒绝邀约\n"
              << "  texts                        列出待确认文本\n"
              << "  accepttext <requestId>       接收文本\n"
              << "  send <peer> <path>...        发送一个或多个文件\n"
              << "  senddir <peer> <dir>         发送整个文件夹\n"
              << "  text <peer> <文本>           发送文本\n"
              << "  tasks                        列出活动任务与进度\n"
              << "  pause|resume|cancel <task>   任务控制\n"
              << "  prio <task> <0-3>            调整任务优先级（0低 1普通 2高 3紧急）\n"
              << "  history [n]                  查看传输历史\n"
              << "  rate <bytes/s>               动态限速（0 不限速）\n"
              << "  concurrent <n>               最大并发任务数\n"
              << "  auto on|off                  自动接收开关\n"
              << "  stats                        引擎统计\n"
              << "  sleep <ms>                   等待（驱动事件循环）\n"
              << "  quit                         退出\n";
        out().flush();
    }

    void printInfo() {
        out() << "设备名称 : " << node.deviceName() << "\n"
              << "设备 ID  : " << node.deviceId() << "\n"
              << "TLS 指纹 : " << node.fingerprint() << "\n"
              << "传输端口 : " << node.transferPort() << "\n"
              << "发现端口 : " << node.discoveryPort() << "\n"
              << "数据目录 : " << node.config().dataDir << "\n"
              << "接收目录 : " << node.config().acceptDir << "\n"
              << "自动接收 : " << (node.config().autoAccept ? "开" : "关") << "\n";
        out().flush();
    }

    void printDevices() {
        const auto devs = node.devices();
        if (devs.isEmpty()) {
            out() << "(暂无设备)\n";
        }
        for (const auto& d : devs) {
            out() << (node.isOnline(d.deviceId) ? "● " : "○ ") << d.deviceId.left(8) << "  "
                  << d.name.left(16).leftJustified(18) << d.os.leftJustified(10)
                  << (d.trusted ? "已信任 " : "未信任 ") << d.lastIp << ":" << d.lastPort
                  << "  rtt=" << d.latencyMs << "ms\n";
        }
        out().flush();
    }

    void printTasks() {
        const auto list = node.tasks();
        if (list.isEmpty()) out() << "(无活动任务)\n";
        for (const TaskInfo& t : list) {
            out() << t.taskId.left(8) << "  " << (t.direction == 0 ? "↑发送" : "↓接收") << "  "
                  << t.stateName.leftJustified(12) << t.fileName.leftJustified(24)
                  << formatBytes(t.bytesDone) << "/" << formatBytes(t.size) << "  "
                  << t.chunksDone << "/" << t.totalChunks << " 块  "
                  << formatSpeed(t.speedBps) << (t.error.isEmpty() ? "" : "  [" + t.error + "]")
                  << "\n";
        }
        out().flush();
    }

    void printHistory(int limit) {
        const auto list = node.history(limit);
        if (list.isEmpty()) out() << "(暂无历史)\n";
        for (const auto& h : list) {
            out() << QDateTime::fromMSecsSinceEpoch(h.finishedAt).toString(QStringLiteral("MM-dd HH:mm:ss"))
                  << "  " << taskStateName(static_cast<TaskState>(h.status)) << "  "
                  << (h.direction == 0 ? "↑" : "↓") << "  " << h.fileName.leftJustified(26)
                  << formatBytes(h.size).leftJustified(11) << "  " << formatSpeed(h.avgSpeed).leftJustified(14)
                  << (h.error.isEmpty() ? "" : "  错误: " + h.error) << "\n";
        }
        out().flush();
    }

    void printOffers() {
        const auto offers = node.pendingOffers();
        if (offers.isEmpty()) out() << "(无待确认邀约)\n";
        for (const PendingOffer& o : offers) {
            out() << o.transferId << "  来自 " << o.peerName << "  文件数 " << o.fileCount << "  总大小 "
                  << formatBytes(o.totalSize) << "\n";
            for (const OfferItem& it : o.items) {
                out() << "    - " << it.relPath << " (" << formatBytes(it.size) << ")\n";
            }
        }
        const auto texts = node.pendingTexts();
        for (const PendingText& pt : texts) {
            out() << "文本 " << pt.requestId << " 来自 " << pt.peerName << ": " << pt.text.left(80) << "\n";
        }
        out().flush();
    }

    bool handle(const QString& line) {
        const QString cmd = line.trimmed();
        if (cmd.isEmpty()) return true;
        const QStringList parts = cmd.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        const QString c = parts.first().toLower();

        if (c == "help" || c == "?") { printHelp(); return true; }
        if (c == "info") { printInfo(); return true; }
        if (c == "devices") { printDevices(); return true; }
        if (c == "tasks") { printTasks(); return true; }
        if (c == "offers") { printOffers(); return true; }
        if (c == "history") { printHistory(parts.size() > 1 ? parts[1].toInt() : 30); return true; }
        if (c == "sleep" && parts.size() > 1) {
            QEventLoop loop;
            QTimer::singleShot(qBound(0, parts[1].toInt(), 60000), &loop, &QEventLoop::quit);
            loop.exec();
            return true;
        }
        if (c == "connect" && parts.size() >= 3) {
            const bool ok = node.connectTo(parts[1], static_cast<quint16>(parts[2].toUShort()));
            out() << (ok ? "正在连接 " + parts[1] + ":" + parts[2] : QStringLiteral("连接请求无效")) << "\n";
            out().flush();
            return true;
        }
        if (c == "disconnect" && parts.size() >= 2) {
            const QString peer = resolvePeer(parts[1]);
            if (peer.isEmpty()) { out() << "未找到设备\n"; out().flush(); return true; }
            node.disconnectPeer(peer);
            out() << "已断开 " << peer << "\n";
            out().flush();
            return true;
        }
        if (c == "pair" && parts.size() >= 3) {
            const QString peer = resolvePeer(parts[1]);
            if (peer.isEmpty()) { out() << "未找到设备\n"; out().flush(); return true; }
            node.confirmPairing(peer, parts[2].toLower() == QStringLiteral("accept"));
            return true;
        }
        if (c == "accept" && parts.size() >= 2) { node.respondOffer(parts[1], true); return true; }
        if (c == "reject" && parts.size() >= 2) { node.respondOffer(parts[1], false); return true; }
        if (c == "accepttext" && parts.size() >= 3) {
            node.respondText(parts[1], parts[2].toLower() != QStringLiteral("reject"));
            return true;
        }
        if (c == "send" && parts.size() >= 3) {
            const QString peer = resolvePeer(parts[1]);
            if (peer.isEmpty()) { out() << "未找到设备 " << parts[1] << "\n"; out().flush(); return true; }
            if (!node.isOnline(peer)) { out() << "设备未连接，无法发送\n"; out().flush(); return true; }
            QStringList paths;
            for (int i = 2; i < parts.size(); ++i) paths << parts[i];
            const QStringList ids = node.sendFiles(peer, paths);
            out() << "已创建 " << ids.size() << " 个发送任务\n";
            for (const QString& id : ids) out() << "  task " << id << "\n";
            out().flush();
            return true;
        }
        if (c == "senddir" && parts.size() >= 3) {
            const QString peer = resolvePeer(parts[1]);
            if (peer.isEmpty() || !node.isOnline(peer)) { out() << "设备未找到或未连接\n"; out().flush(); return true; }
            const QStringList ids = node.sendFolder(peer, parts[2]);
            out() << "已创建 " << ids.size() << " 个文件夹传输任务\n";
            out().flush();
            return true;
        }
        if (c == "text" && parts.size() >= 3) {
            const QString peer = resolvePeer(parts[1]);
            if (peer.isEmpty() || !node.isOnline(peer)) { out() << "设备未找到或未连接\n"; out().flush(); return true; }
            const QString text = cmd.mid(cmd.indexOf(QLatin1Char(' ')) + 1);
            const QString rest = text.mid(text.indexOf(QLatin1Char(' ')) + 1);
            out() << (node.sendText(peer, rest) ? "文本已发送" : "文本发送失败") << "\n";
            out().flush();
            return true;
        }
        if ((c == "pause" || c == "resume" || c == "cancel") && parts.size() >= 2) {
            const QString id = resolveTask(parts[1]);
            if (id.isEmpty()) { out() << "未找到任务\n"; out().flush(); return true; }
            bool ok = false;
            if (c == "pause") ok = node.pauseTask(id);
            else if (c == "resume") ok = node.resumeTask(id);
            else ok = node.cancelTask(id);
            out() << (ok ? "操作成功" : "操作失败（状态不允许或设备未连接）") << "\n";
            out().flush();
            return true;
        }
        if (c == "prio" && parts.size() >= 3) {
            const QString id = resolveTask(parts[1]);
            if (id.isEmpty()) { out() << "未找到任务\n"; out().flush(); return true; }
            node.setTaskPriority(id, parts[2].toInt());
            out() << "优先级已更新\n";
            out().flush();
            return true;
        }
        if (c == "rate" && parts.size() >= 2) {
            node.setRateLimit(parts[1].toLongLong());
            out() << "限速已设置为 " << (parts[1].toLongLong() == 0 ? QStringLiteral("不限速")
                                                                   : formatSpeed(parts[1].toDouble()))
                  << "\n";
            out().flush();
            return true;
        }
        if (c == "concurrent" && parts.size() >= 2) {
            node.setMaxConcurrent(parts[1].toInt());
            out() << "最大并发任务数: " << node.config().maxConcurrentTasks << "\n";
            out().flush();
            return true;
        }
        if (c == "auto" && parts.size() >= 2) {
            node.setAutoAccept(parts[1].toLower() == QStringLiteral("on"));
            out() << "自动接收: " << (node.config().autoAccept ? "开" : "关") << "\n";
            out().flush();
            return true;
        }
        if (c == "stats") {
            const auto& s = node.stats();
            out() << "任务创建 " << s.tasksCreated << "，完成 " << s.tasksCompleted << "，失败 " << s.tasksFailed
                  << "，取消分块重传 " << s.chunkRetries << "\n"
                  << "分块发送 " << s.chunksSent << "，接收 " << s.chunksReceived << "，发送字节 "
                  << formatBytes(static_cast<qint64>(s.bytesSent)) << "，接收字节 "
                  << formatBytes(static_cast<qint64>(s.bytesReceived)) << "\n"
                  << "协议错误 " << s.protocolErrors << "，非法邀约 " << s.malformedOffers << "，拒收 "
                  << s.offersRejected << "，去重跳过 " << s.duplicateSkipped << "，续传查询 " << s.resumeQueries
                  << "\n";
            out().flush();
            return true;
        }
        if (c == "quit" || c == "exit") {
            out() << "正在退出…\n";
            out().flush();
            return false;
        }
        out() << "未知命令: " << c << "（输入 help 查看帮助）\n";
        out().flush();
        return true;
    }
};

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("NexusTransferCLI"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("NexusTransfer 无界面命令行客户端"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption dataDir(QStringLiteral("data-dir"), QStringLiteral("数据目录"), QStringLiteral("dir"),
                               QDir::homePath() + QStringLiteral("/.nexustransfer-cli"));
    QCommandLineOption acceptDir(QStringLiteral("accept-dir"), QStringLiteral("接收目录"), QStringLiteral("dir"));
    QCommandLineOption name(QStringLiteral("name"), QStringLiteral("设备名称"), QStringLiteral("name"));
    QCommandLineOption port(QStringLiteral("port"), QStringLiteral("传输端口（0=自动）"), QStringLiteral("port"),
                            QStringLiteral("45655"));
    QCommandLineOption discPort(QStringLiteral("discovery-port"), QStringLiteral("发现端口"), QStringLiteral("port"),
                                QStringLiteral("45654"));
    QCommandLineOption noDiscovery(QStringLiteral("no-discovery"), QStringLiteral("关闭局域网发现"));
    QCommandLineOption autoAccept(QStringLiteral("auto-accept"), QStringLiteral("自动接收传输请求"));
    QCommandLineOption autoPair(QStringLiteral("auto-pair"), QStringLiteral("自动确认配对请求（无界面模式）"));
    QCommandLineOption serve(QStringLiteral("serve"), QStringLiteral("常驻接收模式：标准输入结束后继续运行，直到收到 quit 或进程被终止"));
    QCommandLineOption acceptText(QStringLiteral("accept-text"), QStringLiteral("自动接收文本"));
    QCommandLineOption rate(QStringLiteral("rate"), QStringLiteral("发送限速（字节/秒）"), QStringLiteral("bytes"));
    QCommandLineOption concurrent(QStringLiteral("concurrent"), QStringLiteral("最大并发任务数"),
                                  QStringLiteral("n"), QStringLiteral("2"));
    QCommandLineOption chunk(QStringLiteral("chunk-size"), QStringLiteral("分块大小（字节）"),
                             QStringLiteral("bytes"));
    QCommandLineOption window(QStringLiteral("window"), QStringLiteral("滑动窗口大小（分块数）"), QStringLiteral("n"));
    QCommandLineOption quiet(QStringLiteral("quiet"), QStringLiteral("静默模式，不打印日志"));
    parser.addOptions({dataDir, acceptDir, name, port, discPort, noDiscovery, autoAccept, autoPair,
                       serve, acceptText, rate, concurrent, chunk, window, quiet});
    parser.process(app);

    Cli cli;
    NodeConfig cfg;
    cfg.dataDir = parser.value(dataDir);
    cfg.acceptDir = parser.isSet(acceptDir) ? parser.value(acceptDir)
                                            : QDir(cfg.dataDir).filePath(QStringLiteral("received"));
    cfg.deviceName = parser.value(name);
    cfg.transferPort = static_cast<quint16>(parser.value(port).toUShort());
    cfg.discoveryPort = static_cast<quint16>(parser.value(discPort).toUShort());
    cfg.enableDiscovery = !parser.isSet(noDiscovery);
    cfg.autoAccept = parser.isSet(autoAccept);
    cfg.acceptText = parser.isSet(acceptText);
    cfg.maxConcurrentTasks = parser.value(concurrent).toInt();
    if (parser.isSet(rate)) cfg.rateLimitBytesPerSec = parser.value(rate).toLongLong();
    if (parser.isSet(chunk)) cfg.chunkSize = parser.value(chunk).toInt();
    if (parser.isSet(window)) cfg.windowChunks = parser.value(window).toInt();
    cli.verbose = !parser.isSet(quiet);

    QString err;
    if (!cli.node.start(cfg, &err)) {
        QTextStream(stderr) << "启动失败: " << err << "\n";
        return 1;
    }
    // 与 GUI 共用同一数据目录时保持接收目录设置一致
    if (parser.isSet(acceptDir)) {
        cli.node.db().setSetting(QStringLiteral("settings.acceptDir"), cli.node.config().acceptDir);
    }
    const bool logQuiet = parser.isSet(quiet);
    QObject::connect(&cli.node, &TransferNode::logMessage, [&](const QString& level, const QString& msg) {
        if (logQuiet && level == QStringLiteral("info")) return;
        out() << "[" << ts() << " " << level << "] " << msg << "\n";
        out().flush();
    });
    QObject::connect(&cli.node, &TransferNode::peerConnected, [&](const QString& peer) {
        out() << "[" << ts() << "] +++ 设备已连接: " << peer.left(8) << "\n";
        out().flush();
    });
    QObject::connect(&cli.node, &TransferNode::peerDisconnected, [&](const QString& peer) {
        out() << "[" << ts() << "] --- 设备已断开: " << peer.left(8) << "\n";
        out().flush();
    });
    QObject::connect(&cli.node, &TransferNode::pairingRequested, [&](const QString& peer, const QString& nm,
                                                                      const QString& code) {
        out() << "[" << ts() << "] 配对请求: " << nm << " (" << peer.left(8) << ") 确认码 " << code
              << "  → 输入 pair " << peer.left(8) << " accept|reject\n";
        out().flush();
        if (parser.isSet(autoPair)) {
            const QString p = peer;
            QTimer::singleShot(300, &cli.node, [&cli, p]() { cli.node.confirmPairing(p, true); });
        }
    });
    QObject::connect(&cli.node, &TransferNode::offerReceived, [&](const QString& transferId) {
        out() << "[" << ts() << "] 收到传输邀约 " << transferId
              << "  → 输入 accept|reject " << transferId.left(8) << "\n";
        for (const PendingOffer& o : cli.node.pendingOffers()) {
            if (o.transferId != transferId) continue;
            out() << "        来自 " << o.peerName << "：" << o.fileCount << " 个文件，共 "
                  << formatBytes(o.totalSize) << "\n";
        }
        out().flush();
    });
    QObject::connect(&cli.node, &TransferNode::textReceived, [&](const QString& requestId) {
        for (const PendingText& t : cli.node.pendingTexts()) {
            if (t.requestId == requestId) {
                out() << "[" << ts() << "] 收到文本（来自 " << t.peerName << "）: " << t.text
                      << "  → 输入 accepttext " << requestId.left(8) << "\n";
            }
        }
        out().flush();
    });
    QObject::connect(&cli.node, &TransferNode::taskNotification,
                     [&](const QString&, const QString& title, const QString& message) {
                         out() << "[" << ts() << "] ** " << title << ": " << message << "\n";
                         out().flush();
                     });
    QObject::connect(&cli.node, &TransferNode::devicesChanged, [&]() {
        // 仅在设备首次出现/在线状态变化时打印（节流）
    });

    cli.printInfo();
    out() << "输入 help 查看命令。\n";
    out().flush();

    // 后台线程读取标准输入（行命令），通过线程安全队列交给主线程执行
    std::mutex inputMutex;
    QStringList pendingCommands;
    bool inputEof = false;
    std::thread reader([&]() {
        std::string line;
        while (std::getline(std::cin, line)) {
            std::lock_guard<std::mutex> lock(inputMutex);
            pendingCommands.append(QString::fromStdString(line));
        }
        std::lock_guard<std::mutex> lock(inputMutex);
        inputEof = true;
    });
    reader.detach();

    bool running = true;
    QTimer poll;
    poll.setInterval(20);
    QObject::connect(&poll, &QTimer::timeout, [&]() {
        QStringList cmds;
        bool eof = false;
        {
            std::lock_guard<std::mutex> lock(inputMutex);
            cmds.swap(pendingCommands);
            eof = inputEof;
            inputEof = false;
        }
        for (const QString& cmd : cmds) {
            if (!cli.handle(cmd)) {
                running = false;
                break;
            }
        }
        if (!running) {
            QCoreApplication::quit();
            return;
        }
        if (eof && !parser.isSet(serve)) cli.exitWhenIdle = true;
        if (cli.exitWhenIdle && cli.node.tasks().isEmpty()) QCoreApplication::quit();
    });
    poll.start();

    const int rc = app.exec();
    cli.node.shutdown();
    return rc;
}
