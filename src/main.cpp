#include "controller.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>

int main(int argc, char *argv[])
{
    QElapsedTimer startup;
    startup.start();
    QGuiApplication application(argc, argv);
    application.setApplicationName("Trace");
    application.setOrganizationName("Trace");
    const auto arguments = application.arguments();
    const auto profileIndex = arguments.indexOf("--profile-url");
    const auto profile = profileIndex >= 0 ? arguments.value(profileIndex + 1) : QString{};
    const auto smoke = arguments.contains("--smoke") || !profile.isEmpty();
    if (smoke)
        QStandardPaths::setTestModeEnabled(true);

    QQuickStyle::setStyle("Basic");
    const auto dataDirectory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    trace::Controller controller(dataDirectory + "/workspace.db");
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"backend", QVariant::fromValue(&controller)}});
    engine.loadFromModule("TraceApp", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    if (!smoke)
        return application.exec();

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window)
        return 1;
    qint64 firstFrame = -1;
    qint64 lastPulse = 0;
    qint64 maxGap = 0;
    bool transferStarted = false;
    bool transferEnded = false;
    QTimer pulse;
    pulse.setTimerType(Qt::PreciseTimer);
    pulse.setInterval(16);
    QObject::connect(&pulse, &QTimer::timeout, &application, [&] {
        const auto now = startup.elapsed();
        maxGap = qMax(maxGap, now - lastPulse);
        lastPulse = now;
    });
    QTimer settled;
    settled.setSingleShot(true);
    settled.setInterval(250);
    QObject::connect(&settled, &QTimer::timeout, &application, [&] {
        const auto loaded = controller.storageReady();
        qInfo("trace_smoke first_frame_ms=%lld storage_ready=%d", static_cast<long long>(firstFrame), int(loaded));
        const auto response = controller.response();
        if (!profile.isEmpty()) {
            qInfo("trace_profile response_bytes=%lld transfer_ms=%lld max_ui_gap_ms=%lld preview_chars=%lld",
                  response.value("bytes").toLongLong(), response.value("ms").toLongLong(),
                  static_cast<long long>(maxGap), static_cast<long long>(response.value("body").toString().size()));
        }
        application.exit(loaded && (profile.isEmpty() || response.value("canSave").toBool()) ? 0 : 1);
    });
    QObject::connect(&controller, &trace::Controller::responseChanged, &application, [&] {
        if (transferStarted && !transferEnded && !controller.busy()) {
            transferEnded = true;
            settled.start();
        }
    });
    QObject::connect(window, &QQuickWindow::frameSwapped, &application, [&] {
        if (firstFrame >= 0)
            return;
        firstFrame = startup.elapsed();
        if (profile.isEmpty()) {
            settled.start();
        } else {
            controller.setField("url", profile);
            controller.setField("timeout", 25000);
            transferStarted = true;
            lastPulse = startup.elapsed();
            pulse.start();
            controller.sendRequest();
        }
    }, Qt::QueuedConnection);
    QTimer::singleShot(profile.isEmpty() ? 10000 : 30000, &application, [&] {
        qCritical("Trace: no frame or no response within the smoke-test deadline");
        application.exit(1);
    });
    return application.exec();
}
