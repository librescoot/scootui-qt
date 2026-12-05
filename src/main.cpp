#include <QGuiApplication>
#include <QScopeGuard>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickWindow>
#include <QFontDatabase>
#include <QFont>
#include <QDebug>
#include <QElapsedTimer>
#include <QTimer>
#include <exception>

#include <memory>

#include "core/EnvConfig.h"
#include "core/Application.h"
#include "core/BootHandover.h"
#include "core/DataPartition.h"
#include "repositories/BootChannels.h"
#include "repositories/BootPrefetch.h"
#include "services/AutoThemeService.h"
#include "routing/RouteModels.h"

#include <QDir>

// Global boot timer — logged via BOOT_MARK() from main() and createStores()
// to pinpoint where startup time goes. Grep journal for '\[boot \+'.
QElapsedTimer g_bootTimer;
#define BOOT_MARK(what) \
    qDebug().nospace().noquote() << QStringLiteral("[boot +%1ms] %2").arg(g_bootTimer.elapsed(), 5).arg(QStringLiteral(what))

// Qt's qmlcache, pipeline and shader caches go under $HOME/.cache unless
// XDG_CACHE_HOME is set, and the unit points HOME at the not-yet-mounted /data.
static void keepCachesOffUnmountedData()
{
    if (qEnvironmentVariableIsSet("XDG_CACHE_HOME"))
        return;
    const QString home = QDir::homePath();
    if (home != DataPartition::Root
        && !home.startsWith(DataPartition::Root + QLatin1Char('/')))
        return;
    if (DataPartition::probe())
        return;
    qputenv("XDG_CACHE_HOME", "/var/volatile/cache");
    qDebug() << "Cache dir moved to /var/volatile/cache:" << DataPartition::Root << "not mounted";
}

// Hand the display over only once a frame is actually on screen. The root
// object exists ~2s before the first swap on the DBC, and on kernels without
// /sys/class/graphics/fb1/overlay_alpha the handoff is an immediate stop of
// boot-animation rather than a fade, so presenting earlier leaves a visible
// gap between the splash going away and the cluster appearing.
static void presentWhenPainted(Application &application, QObject *root)
{
    auto *window = qobject_cast<QQuickWindow *>(root);
    if (!window) {
        application.uiPresented();
        return;
    }
    application.observeWindow(window);
    QObject::connect(window, &QQuickWindow::frameSwapped,
        &application, [&application]() {
            BOOT_MARK("first frameSwapped");
            application.uiPresented();
        },
        Qt::SingleShotConnection);
}

int main(int argc, char *argv[])
{
    g_bootTimer.start();
    BOOT_MARK("main() entered");
    // Sent before anything else so the animation's finale overlaps the rest
    // of startup instead of following the first frame.
    if (BootAnimation::cue() > 0)
        BOOT_MARK("boot animation cued");
    EnvConfig::initialize();

    // Redis is reachable well before Qt is up, so the fetch overlaps platform
    // init instead of following it.
    std::unique_ptr<BootPrefetch> prefetch;
    auto ambientLightProbe = std::make_unique<AmbientLightProbe>();
    ambientLightProbe->start();
    {
        const QString host = EnvConfig::redisHost();
        if (!host.isEmpty() && host != QLatin1String("none")) {
            prefetch = std::make_unique<BootPrefetch>(
                host, static_cast<quint16>(EnvConfig::redisPort()),
                QStringLiteral("192.168.8.1"), BootChannels::all());
            prefetch->start();
            BOOT_MARK("prefetch thread started");
        }
    }

    qRegisterMetaType<Route>("Route");
    keepCachesOffUnmountedData();

    QGuiApplication app(argc, argv);
    BOOT_MARK("QGuiApplication ready");

    app.setApplicationName(QStringLiteral("ScootUI"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));

    // Load bundled Roboto fonts (matching Flutter's default Material font)
    QFontDatabase::addApplicationFont(QStringLiteral(":/ScootUI/assets/fonts/subset/Roboto-Regular.ttf"));
    BOOT_MARK("font: Roboto-Regular");
    QFontDatabase::addApplicationFont(QStringLiteral(":/ScootUI/assets/fonts/subset/Roboto-Bold.ttf"));
    BOOT_MARK("font: Roboto-Bold");
    QFontDatabase::addApplicationFont(QStringLiteral(":/ScootUI/assets/fonts/subset/Roboto-Medium.ttf"));
    BOOT_MARK("font: Roboto-Medium");
    QFontDatabase::addApplicationFont(QStringLiteral(":/ScootUI/assets/fonts/subset/Roboto-Light.ttf"));
    BOOT_MARK("font: Roboto-Light");
    QFontDatabase::addApplicationFont(QStringLiteral(":/ScootUI/assets/fonts/subset/RobotoCondensed-Bold.ttf"));
    BOOT_MARK("font: RobotoCondensed-Bold");
    QFontDatabase::addApplicationFont(QStringLiteral(":/ScootUI/assets/fonts/subset/RobotoCondensed-Regular.ttf"));
    BOOT_MARK("font: RobotoCondensed-Regular");
    QFontDatabase::addApplicationFont(QStringLiteral(":/ScootUI/assets/fonts/subset/MaterialSymbolsOutlined-Filled.ttf"));
    QFont::insertSubstitution(QStringLiteral("Material Icons"), QStringLiteral("Material Symbols Outlined"));
    BOOT_MARK("font: MaterialSymbolsOutlined");
    // Symbol fallback for glyphs Roboto lacks; see scripts/subset-fonts.sh.
    QFontDatabase::addApplicationFont(QStringLiteral(":/ScootUI/assets/fonts/subset/ScootUISymbols.ttf"));
    BOOT_MARK("font: ScootUISymbols");

    // Roboto first, the symbol subset behind it for missing glyphs.
    QFont defaultFont(QStringLiteral("Roboto"));
    defaultFont.setFamilies({QStringLiteral("Roboto"), QStringLiteral("ScootUI Symbols")});
    defaultFont.setPixelSize(16);
    app.setFont(defaultFont);

    // Keep the application services alive until after QML is destroyed. QML
    // bindings refer to these objects, so the engine must be destroyed first.
    Application application;
    application.setBootPrefetch(prefetch.get());
    application.setAmbientLightProbe(ambientLightProbe.get());

    QQmlApplicationEngine engine;
    // Runs on normal exit, initialization failure and exception paths, before
    // QML, services and Qt/static state are destroyed. No joins during HMI use.
    const auto backgroundWorkerShutdown = qScopeGuard([&application]() {
        application.shutdownBackgroundWorkers();
    });
    BOOT_MARK("QQmlApplicationEngine ready");

    // Ensure QMapLibre QML modules (MapLibre.Location) are found
    engine.addImportPath(QStringLiteral("/usr/local/qml"));
    engine.addImportPath(QStringLiteral("/usr/qml"));

    BOOT_MARK("Application::initialize starting");
    if (!application.initialize(engine)) {
        qCritical() << "Failed to initialize application";
        return 1;
    }
    BOOT_MARK("Application::initialize done");

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed,
        &app, []() { QCoreApplication::exit(1); },
        Qt::QueuedConnection);

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreated,
        &application, [&application](QObject *obj, const QUrl &) {
            BOOT_MARK("QML objectCreated");
            if (obj)
                presentWhenPainted(application, obj);
        },
        Qt::QueuedConnection);

    const QUrl url(QStringLiteral("qrc:/ScootUI/qml/Main.qml"));
    BOOT_MARK("engine.load() starting");
    if (qEnvironmentVariableIsSet("SCOOTUI_SPLIT_LOAD")) {
        // Same work engine.load() does, in two halves, to see which one costs.
        // Compiling resolves every type Main.qml names, including the screen
        // Components it never instantiates; creating walks the object graph.
        // Component.onCompleted cannot tell these apart because it fires in a
        // batch once the whole tree exists.
        QQmlComponent component(&engine);
        component.loadUrl(url);
        BOOT_MARK("  QML compiled + types resolved");
        application.seedFromPrefetch("split seed point");
        if (component.isError()) {
            qCritical() << "QML errors:" << component.errors();
            return 1;
        }
        QObject *root = component.create(engine.rootContext());
        BOOT_MARK("  QML object graph created");
        if (!root) {
            qCritical() << "QML errors:" << component.errors();
            return 1;
        }
        root->setParent(&engine);
        presentWhenPainted(application, root);
    } else {
        engine.load(url);
    }
    BOOT_MARK("engine.load() returned");
    // Consume the async boot sample before queued map composition and painting.
    application.applyStartupTheme();

    // In simulator mode, also load the simulator control panel window
    if (application.isSimulatorMode()) {
        const QUrl simUrl(QStringLiteral("qrc:/ScootUI/qml/simulator/SimulatorWindow.qml"));
        engine.load(simUrl);
    }

    // TEMPORARY DIAGNOSTIC: dump every running QML animation with the file it
    // came from. Qt Quick keeps rendering at full frame rate while any
    // animation runs, even one whose target is invisible.
    if (qEnvironmentVariableIsSet("SCOOTUI_DUMP_ANIMATIONS")) {
        auto *dumpTimer = new QTimer(&app);
        QObject::connect(dumpTimer, &QTimer::timeout, [&engine]() {
            int n = 0;
            for (QObject *root : engine.rootObjects()) {
                for (QObject *o : root->findChildren<QObject *>()) {
                    const QByteArray cls = o->metaObject()->className();
                    if (!cls.contains("Animation") && !cls.contains("Animator"))
                        continue;
                    const QVariant r = o->property("running");
                    if (!r.isValid() || !r.toBool())
                        continue;
                    QString where;
                    if (QQmlContext *c = qmlContext(o))
                        where = c->baseUrl().toString();
                    qInfo().noquote() << "RUNNING-ANIM" << cls << where;
                    ++n;
                }
            }
            qInfo().noquote() << "RUNNING-ANIM-TOTAL" << n;
        });
        dumpTimer->start(3000);
    }

    // Safety net: catch exceptions from MapLibre's internal sqlite reader
    // (e.g. mapbox::sqlite::Exception on malformed mbtiles databases)
    int exitCode = 0;
    try {
        exitCode = app.exec();
    } catch (const std::exception &e) {
        qCritical() << "Unhandled exception:" << e.what();
        exitCode = 1;
    }

    // Before unwinding the stack, which destroys the engine first: a
    // QQmlComponent outliving its engine faults in its destructor.
    application.releaseQmlComponents();

    return exitCode;
}
