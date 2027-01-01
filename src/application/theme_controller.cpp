#include "application/theme_controller.hpp"

#include <QColor>
#include <QFontDatabase>
#include <QVariant>

namespace nx::app {

ThemeController::ThemeController(QObject* parent) : QObject(parent) {
    // 优先选择支持中文的字体，保证跨平台观感一致
    const QStringList prefer = {QStringLiteral("Noto Sans CJK SC"), QStringLiteral("Noto Sans SC"),
                                QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Microsoft YaHei"),
                                QStringLiteral("PingFang SC"), QStringLiteral("Source Han Sans SC"),
                                QStringLiteral("Noto Sans"), QStringLiteral("DejaVu Sans")};
    const QStringList families = QFontDatabase::families();
    QString chosen = QStringLiteral("Noto Sans CJK SC");
    for (const QString& f : prefer) {
        if (families.contains(f)) {
            chosen = f;
            break;
        }
    }
    font_ = chosen + QStringLiteral(", 'Microsoft YaHei UI', 'PingFang SC', 'Noto Sans', sans-serif");
    const QStringList monoPrefer = {QStringLiteral("JetBrains Mono"), QStringLiteral("DejaVu Sans Mono"),
                                    QStringLiteral("Cascadia Mono"), QStringLiteral("Consolas"),
                                    QStringLiteral("Noto Sans Mono")};
    QString mono = QStringLiteral("DejaVu Sans Mono");
    for (const QString& f : monoPrefer) {
        if (families.contains(f)) {
            mono = f;
            break;
        }
    }
    mono_ = mono + QStringLiteral(", 'Noto Sans Mono CJK SC', monospace");
}

void ThemeController::setMode(const QString& mode) {
    const QString m = (mode == QStringLiteral("light")) ? QStringLiteral("light") : QStringLiteral("dark");
    if (m == mode_) return;
    mode_ = m;
    emit changed();
}

QVariantMap ThemeController::colors() const {
    QVariantMap c;
    auto put = [&c](const char* k, const char* hex, double alpha = 1.0) {
        QColor col(QString::fromLatin1(hex));
        col.setAlphaF(alpha);
        c.insert(QString::fromLatin1(k), col);
    };
    if (isDark()) {
        put("bg", "#0A1020");
        put("bgAlt", "#0E1729");
        put("sidebar", "#0C1424");
        put("surface", "#111C31");
        put("surfaceAlt", "#16233C");
        put("surfaceHover", "#1B2C4A");
        put("inputBg", "#0D1729");
        put("border", "#1F3252");
        put("borderStrong", "#2E4A72");
        put("text", "#E9F1FF");
        put("textSecondary", "#A9BAD6");
        put("textMuted", "#6E82A3");
        put("accent", "#2DD4BF");
        put("accentAlt", "#38BDF8");
        put("accentText", "#052E2A");
        put("accentSoft", "#2DD4BF", 0.14);
        put("success", "#34D399");
        put("warning", "#FBBF24");
        put("danger", "#F87171");
        put("info", "#60A5FA");
        put("purple", "#A78BFA");
        put("orange", "#FB923C");
        put("pink", "#F472B6");
        put("chartGrid", "#FFFFFF", 0.06);
        put("shadow", "#000000", 0.45);
        put("overlay", "#030812", 0.72);
        put("badgeBg", "#FFFFFF", 0.06);
        put("glowA", "#2DD4BF", 0.20);
        put("glowB", "#3B82F6", 0.18);
    } else {
        put("bg", "#F2F6FB");
        put("bgAlt", "#E8EEF7");
        put("sidebar", "#FFFFFF");
        put("surface", "#FFFFFF");
        put("surfaceAlt", "#F2F6FC");
        put("surfaceHover", "#E7EFF9");
        put("inputBg", "#F6FAFE");
        put("border", "#DCE6F2");
        put("borderStrong", "#C3D2E5");
        put("text", "#0E1D33");
        put("textSecondary", "#42577A");
        put("textMuted", "#7C8EA9");
        put("accent", "#0D9488");
        put("accentAlt", "#0284C7");
        put("accentText", "#FFFFFF");
        put("accentSoft", "#0D9488", 0.10);
        put("success", "#059669");
        put("warning", "#D97706");
        put("danger", "#DC2626");
        put("info", "#2563EB");
        put("purple", "#7C3AED");
        put("orange", "#EA580C");
        put("pink", "#DB2777");
        put("chartGrid", "#0E1D33", 0.06);
        put("shadow", "#0E1D33", 0.16);
        put("overlay", "#0E1D33", 0.32);
        put("badgeBg", "#0E1D33", 0.05);
        put("glowA", "#0D9488", 0.10);
        put("glowB", "#38BDF8", 0.10);
    }
    return c;
}

} // namespace nx::app
