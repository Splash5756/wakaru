#include "bridge/app_controller.hpp"
#include "bridge/qml_bootstrap.hpp"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QTimer>

#include <filesystem>

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Wakaru"));
    app.setOrganizationName(QStringLiteral("Wakaru"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));

    // Use Basic Qt Quick Controls style so all visuals come purely from Theme.qml tokens.
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Wakaru Local-First Reader & Translator"));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption dataDirOpt(QStringLiteral("data-dir"),
                                  QStringLiteral("Custom application data directory."),
                                  QStringLiteral("path"));
    QCommandLineOption smokeExitOpt(QStringLiteral("smoke-exit-ms"),
                                    QStringLiteral("Auto-exit cleanly after N ms (smoke test)."),
                                    QStringLiteral("ms"));
    parser.addOption(dataDirOpt);
    parser.addOption(smokeExitOpt);
    parser.process(app);

    std::filesystem::path data_dir;
    if (parser.isSet(dataDirOpt)) {
        data_dir = parser.value(dataDirOpt).toStdString();
    } else {
        const QString default_dir =
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        data_dir = default_dir.isEmpty() ? std::filesystem::path("./wakaru_data")
                                         : std::filesystem::path(default_dir.toStdString());
    }

    wakaru::desktop::AppController controller(data_dir);
    QQmlApplicationEngine engine;
    wakaru::desktop::registerQmlEnvironment(engine, controller);

    bool had_qml_warnings = false;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings, &app,
                     [&](const QList<QQmlError>& warnings) {
                         if (!warnings.isEmpty()) {
                             had_qml_warnings = true;
                         }
                     });

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        []() { QCoreApplication::exit(1); }, Qt::QueuedConnection);

    engine.loadFromModule("Wakaru.Desktop", "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    if (parser.isSet(smokeExitOpt)) {
        bool ok = false;
        const int ms = parser.value(smokeExitOpt).toInt(&ok);
        if (ok && ms > 0) {
            QTimer::singleShot(ms, &app, [&]() { QCoreApplication::exit(had_qml_warnings ? 2 : 0); });
        }
    }

    return app.exec();
}
