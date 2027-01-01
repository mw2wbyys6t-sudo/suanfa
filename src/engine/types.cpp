#include "engine/types.hpp"

namespace nx::engine {

QString taskStateName(TaskState s) {
    switch (s) {
    case TaskState::Queued: return QStringLiteral("排队中");
    case TaskState::WaitingAccept: return QStringLiteral("等待对方确认");
    case TaskState::Preparing: return QStringLiteral("准备中");
    case TaskState::Transferring: return QStringLiteral("传输中");
    case TaskState::Paused: return QStringLiteral("已暂停");
    case TaskState::Verifying: return QStringLiteral("校验中");
    case TaskState::Completed: return QStringLiteral("已完成");
    case TaskState::Failed: return QStringLiteral("失败");
    case TaskState::Cancelled: return QStringLiteral("已取消");
    }
    return QStringLiteral("未知");
}

QString directionName(Direction d) {
    return d == Direction::Send ? QStringLiteral("发送") : QStringLiteral("接收");
}

bool isTerminal(TaskState s) {
    return s == TaskState::Completed || s == TaskState::Failed || s == TaskState::Cancelled;
}

bool isActive(TaskState s) {
    return s == TaskState::Queued || s == TaskState::Preparing || s == TaskState::WaitingAccept ||
           s == TaskState::Transferring || s == TaskState::Verifying;
}

QString formatBytes(qint64 bytes) {
    const double b = static_cast<double>(bytes);
    if (bytes < 1024) return QString::number(bytes) + QStringLiteral(" B");
    if (bytes < 1024LL * 1024) return QString::number(b / 1024.0, 'f', 1) + QStringLiteral(" KB");
    if (bytes < 1024LL * 1024 * 1024) return QString::number(b / (1024.0 * 1024.0), 'f', 2) + QStringLiteral(" MB");
    return QString::number(b / (1024.0 * 1024.0 * 1024.0), 'f', 2) + QStringLiteral(" GB");
}

QString formatSpeed(double bytesPerSec) {
    return formatBytes(static_cast<qint64>(bytesPerSec)) + QStringLiteral("/s");
}

QString formatDuration(qint64 ms) {
    if (ms < 0) return QStringLiteral("--");
    const qint64 sec = ms / 1000;
    if (sec < 60) return QStringLiteral("%1 秒").arg(sec);
    if (sec < 3600) return QStringLiteral("%1 分 %2 秒").arg(sec / 60).arg(sec % 60);
    return QStringLiteral("%1 时 %2 分").arg(sec / 3600).arg((sec % 3600) / 60);
}

} // namespace nx::engine
