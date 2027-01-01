// NexusTransfer — Qt Quick / QML 桌面客户端入口
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>

#include <functional>

#include "application/app_controller.hpp"
#include "application/theme_controller.hpp"
#include "application/viz_controller.hpp"

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("NexusTransfer"));
    QCoreApplication::setApplicationName(QStringLiteral("NexusTransfer"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QString dataDir;
    QString shotsDir;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == QStringLiteral("--data-dir") && i + 1 < args.size()) dataDir = args[++i];
        if (args[i] == QStringLiteral("--shots") && i + 1 < args.size()) shotsDir = args[++i];
    }

    nx::app::AppController controller;
    if (!controller.startNode(dataDir)) return 1;

    nx::app::ThemeController theme;
    theme.setMode(controller.node()->db().setting(QStringLiteral("settings.theme"), QStringLiteral("dark")));
    QObject::connect(&theme, &nx::app::ThemeController::changed, [&]() {
        controller.node()->db().setSetting(QStringLiteral("settings.theme"), theme.mode());
    });

    nx::app::VizController viz(controller.node());

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("App"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("Theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("Viz"), &viz);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 2;

    // 可选：自动截图（用于界面验证与答辩素材）
    if (!shotsDir.isEmpty()) {
        QDir().mkpath(shotsDir);
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        struct Step {
            QString page;
            QString vizTab;
            QString file;
        };
        const QList<Step> steps = {
            {QStringLiteral("devices"), QString(), QStringLiteral("01-devices")},
            {QStringLiteral("transfer"), QString(), QStringLiteral("02-transfer")},
            {QStringLiteral("tasks"), QString(), QStringLiteral("03-tasks")},
            {QStringLiteral("history"), QString(), QStringLiteral("04-history")},
            {QStringLiteral("viz"), QStringLiteral("sort"), QStringLiteral("05-viz-sort")},
            {QStringLiteral("viz"), QStringLiteral("search"), QStringLiteral("06-viz-search")},
            {QStringLiteral("viz"), QStringLiteral("heap"), QStringLiteral("07-viz-heap")},
            {QStringLiteral("viz"), QStringLiteral("list"), QStringLiteral("08-viz-list")},
            {QStringLiteral("viz"), QStringLiteral("queue"), QStringLiteral("09-viz-queue")},
            {QStringLiteral("viz"), QStringLiteral("tree"), QStringLiteral("10-viz-tree")},
            {QStringLiteral("viz"), QStringLiteral("merkle"), QStringLiteral("11-viz-merkle")},
            {QStringLiteral("viz"), QStringLiteral("graph"), QStringLiteral("12-viz-graph")},
            {QStringLiteral("viz"), QStringLiteral("bitmap"), QStringLiteral("13-viz-bitmap")},
            {QStringLiteral("viz"), QStringLiteral("live"), QStringLiteral("14-viz-live")},
            {QStringLiteral("viz"), QStringLiteral("complexity"), QStringLiteral("15-viz-complexity")},
            {QStringLiteral("settings"), QString(), QStringLiteral("16-settings")},
            {QStringLiteral("devices"), QString(), QStringLiteral("17-devices-light")},
        };
        auto index = std::make_shared<int>(0);
        auto capture = std::make_shared<std::function<void()>>();
        *capture = [&, window, index, capture, steps]() {
            if (*index >= steps.size()) {
                // 切回浅色截图后恢复深色
                QMetaObject::invokeMethod(window, "setThemeMode", Q_ARG(QVariant, QStringLiteral("dark")));
                QTimer::singleShot(200, &app, &QCoreApplication::quit);
                return;
            }
            const Step& s = steps[*index];
            if (s.file.contains(QStringLiteral("light"))) {
                QMetaObject::invokeMethod(window, "setThemeMode", Q_ARG(QVariant, QStringLiteral("light")));
            } else {
                QMetaObject::invokeMethod(window, "setThemeMode", Q_ARG(QVariant, QStringLiteral("dark")));
            }
            QMetaObject::invokeMethod(window, "navigate", Q_ARG(QVariant, s.page));
            if (!s.vizTab.isEmpty()) {
                QMetaObject::invokeMethod(window, "openVizTab", Q_ARG(QVariant, s.vizTab));
            }
            QTimer::singleShot(900, &app, [window, &shotsDir, s, index, capture]() {
                if (window) {
                    const QImage img = window->grabWindow();
                    img.save(shotsDir + QLatin1Char('/') + s.file + QStringLiteral(".png"));
                }
                ++(*index);
                (*capture)();
            });
        };
        QTimer::singleShot(1200, &app, [capture]() { (*capture)(); });
    }

    return app.exec();
}
