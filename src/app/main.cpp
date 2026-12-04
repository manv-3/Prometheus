#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QString>
#include <QMetaObject>
#include <QQmlEngine>

#include "prometheus/ui/OrganismBodyItem.hpp"
#include "prometheus/ui/OrganismViewModel.hpp"
#include "prometheus/core/RuntimeCoordinator.hpp"
#include "prometheus/common/ComputeBudget.hpp"

#include <optional>
#include <string>

Q_DECLARE_METATYPE(std::shared_ptr<const prometheus::common::OrganismSnapshot>)

namespace {

std::optional<prometheus::common::QualityTier> parseFixedTier(const QStringList& args) {
    const int idx = args.indexOf(QStringLiteral("--fixed-tier"));
    if (idx < 0 || idx + 1 >= args.size()) return std::nullopt;
    bool ok = false;
    const int val = args[idx + 1].toInt(&ok);
    if (!ok || val < 0 || val > 4) return std::nullopt;
    return static_cast<prometheus::common::QualityTier>(val);
}

std::string parseSyntheticCurve(const QStringList& args) {
    const int idx = args.indexOf(QStringLiteral("--synthetic-curve"));
    if (idx >= 0 && idx + 1 < args.size()) {
        return args[idx + 1].toStdString();
    }
    return "gaming-surge";
}

} // namespace

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("PROMETHEUS");
    app.setApplicationVersion("0.2.0");
    // Allow RenderMode::Stealth to hide the tool window during fullscreen games without exiting
    app.setQuitOnLastWindowClosed(false);

    const QStringList args = app.arguments();
    const bool syntheticMode = args.contains(QStringLiteral("--synthetic"));
    const auto fixedTier     = parseFixedTier(args);
    const std::string curve  = parseSyntheticCurve(args);

    if (fixedTier.has_value()) {
        qInfo("[PROMETHEUS] Fixed-complexity mode: tier %d (adaptive behaviour disabled)",
              static_cast<int>(*fixedTier));
    }

    qRegisterMetaType<std::shared_ptr<const prometheus::common::OrganismSnapshot>>();
    qRegisterMetaType<prometheus::common::BodyArchetype>();
    qmlRegisterType<prometheus::ui::OrganismBodyItem>("Prometheus.Visual", 1, 0, "OrganismBodyItem");

    prometheus::ui::OrganismViewModel viewModel;
    prometheus::core::RuntimeCoordinator coordinator;

    coordinator.setSnapshotCallback(
        [&viewModel](std::shared_ptr<const prometheus::common::OrganismSnapshot> snap) {
            QMetaObject::invokeMethod(&viewModel, "onSnapshotPublished",
                Qt::QueuedConnection,
                Q_ARG(std::shared_ptr<const prometheus::common::OrganismSnapshot>,
                      std::move(snap)));
        }
    );

    QObject::connect(&viewModel, &prometheus::ui::OrganismViewModel::archetypeRequested,
                     &app, [&coordinator](prometheus::common::BodyArchetype arch) {
        coordinator.requestArchetype(arch);
    });

    coordinator.start(syntheticMode, fixedTier, curve, viewModel.startupArchetype());

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("vm", &viewModel);
    engine.rootContext()->setContextProperty("syntheticModeEnabled", syntheticMode);
    engine.rootContext()->setContextProperty("fixedTierMode", fixedTier.has_value());

    const QUrl mainQml(QStringLiteral("qrc:/Prometheus/resources/qml/Main.qml"));
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        [](const QUrl& url) {
            qCritical("[PROMETHEUS] Failed to load QML component: %s", qUtf8Printable(url.toString()));
            QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection
    );
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::warnings,
        [](const QList<QQmlError>& warnings) {
            for (const auto& w : warnings) {
                qWarning("[PROMETHEUS QML] %s", qUtf8Printable(w.toString()));
            }
        }
    );
    engine.load(mainQml);

    if (engine.rootObjects().isEmpty()) {
        coordinator.stop();
        return -1;
    }

    const int result = app.exec();
    coordinator.stop();
    return result;
}
