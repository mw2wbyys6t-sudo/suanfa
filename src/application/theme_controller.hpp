// NexusTransfer — 主题控制器：向 QML 暴露统一设计系统的颜色 / 字体 / 圆角 / 间距令牌
#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

namespace nx::app {

class ThemeController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY changed)
    Q_PROPERTY(bool isDark READ isDark NOTIFY changed)
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
    Q_PROPERTY(QString fontFamily READ fontFamily CONSTANT)
    Q_PROPERTY(QString monoFamily READ monoFamily CONSTANT)
    Q_PROPERTY(int radiusSm READ radiusSm CONSTANT)
    Q_PROPERTY(int radiusMd READ radiusMd CONSTANT)
    Q_PROPERTY(int radiusLg READ radiusLg CONSTANT)
public:
    explicit ThemeController(QObject* parent = nullptr);

    QString mode() const { return mode_; }
    void setMode(const QString& mode);
    bool isDark() const { return mode_ != QStringLiteral("light"); }
    QVariantMap colors() const;
    QString fontFamily() const { return font_; }
    QString monoFamily() const { return mono_; }
    int radiusSm() const { return 8; }
    int radiusMd() const { return 14; }
    int radiusLg() const { return 20; }

    Q_INVOKABLE void toggle() { setMode(isDark() ? QStringLiteral("light") : QStringLiteral("dark")); }

signals:
    void changed();

private:
    QString mode_ = QStringLiteral("dark");
    QString font_;
    QString mono_;
};

} // namespace nx::app
