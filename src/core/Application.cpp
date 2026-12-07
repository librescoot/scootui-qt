#include "Application.h"
#include <QQmlComponent>
#include "HmiLatencyMonitor.h"
#include "services/RoadWorkerThreads.h"
#include "AppConfig.h"
#include "EnvConfig.h"
#include "core/BootGate.h"
#include "core/BootHandover.h"
#include "core/BootTransition.h"
#include "core/BootWipe.h"
#include "repositories/BootChannels.h"
#include "repositories/BootPrefetch.h"
#include "repositories/MdbRepository.h"
#include "utils/FileOps.h"
#include "repositories/InMemoryMdbRepository.h"
#include "repositories/RedisMdbRepository.h"
#include "models/EnumStrings.h"
#include "stores/SyncableStore.h"
#include "stores/EngineStore.h"
#include "stores/VehicleStore.h"
#include "stores/BatteryStore.h"
#include "stores/GpsStore.h"
#include "stores/MotionStore.h"
#include "stores/BluetoothStore.h"
#include "stores/InternetStore.h"
#include "stores/ModemStore.h"
#include "stores/NavigationStore.h"
#include "stores/SettingsStore.h"
#include "stores/OtaStore.h"
#include "stores/UsbStore.h"
#include "stores/UmsLogStore.h"
#include "stores/SpeedLimitStore.h"
#include "stores/AutoStandbyStore.h"
#include "stores/ScooterStore.h"
#include "stores/CbBatteryStore.h"
#include "stores/AuxBatteryStore.h"
#include "stores/ThemeStore.h"
#include "stores/ScreenStore.h"
#include "stores/MenuStore.h"
#include "stores/HopOnStore.h"
#include "stores/KeycardStore.h"
#include "stores/FaultEventStore.h"
#include "stores/SmsStore.h"
#include "stores/FaultsStore.h"
#include "stores/TripStore.h"
#include "stores/ShutdownStore.h"
#include "stores/LocaleStore.h"
#include "stores/ShortcutMenuStore.h"
#include "stores/ConnectionStore.h"
#include "stores/DashboardStore.h"
#include "stores/SavedLocationsStore.h"
#include "stores/RecentDestinationsStore.h"
#include "services/SettingsService.h"
#include "services/BootThemeService.h"
#include "services/AutoThemeService.h"
#include "services/InputHandler.h"
#include "services/NavigationService.h"
#include "services/ToastService.h"
#include "services/NotificationService.h"
#include "services/NotificationIngress.h"
#include "services/SoundCueService.h"
#include "services/SoundCuePlayer.h"
#include "services/MapService.h"
#include "services/RideGroupService.h"
#include "services/RegionalMapCatalog.h"
#include "services/LowTemperatureMonitor.h"
#include "services/LowSocMonitor.h"
#include "services/OtaMonitor.h"
#include "services/BluetoothHealthMonitor.h"
#include "services/HandlebarLockMonitor.h"
#include "services/BackupBatteryMonitor.h"
#include "services/ChargingSystemMonitor.h"
#include "services/NavigationAvailabilityService.h"
#include "services/SavedLocationsService.h"
#include "services/RecentDestinationsService.h"
#include "services/SerialNumberService.h"
#include "services/AddressDatabaseService.h"
#include "services/MapDownloadService.h"
#include "services/MapDownloadHold.h"
#include "services/UpdateChannelService.h"
#include "services/CloudPairingService.h"
#include "services/PairingQrItem.h"
#include "services/RoadInfoService.h"
#include "services/OdometerMilestoneService.h"
#include "core/DataPartition.h"
#include "services/SystemInfoService.h"
#include "services/TripHistoryService.h"
#include "services/DoctorService.h"
#include "l10n/Translations.h"
#include "utils/FaultFormatter.h"
#include "simulator/SimulatorService.h"

#include <QQmlContext>
#include <QtQml/qqml.h>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QFileInfo>
#include <QProcess>
#include <QFile>
#include <QTimer>
#include <QDateTime>
#include <QGuiApplication>
#include <QImage>
#include <QQuickWindow>
#include <memory>
#include <cerrno>
#include <cstring>
#include <unistd.h>

// Shared boot timer defined in main.cpp — markers added at startup
// checkpoints so we can see where time goes on a live DBC.
extern QElapsedTimer g_bootTimer;
#define BOOT_MARK(what) \
    qDebug().nospace().noquote() << QStringLiteral("[boot +%1ms] %2").arg(g_bootTimer.elapsed(), 5).arg(QStringLiteral(what))

// Tiny QObject wrapper exposed to QML so Component.onCompleted handlers
// can log "[boot +Nms]" markers aligned with the C++ BOOT_MARK output.
// Remove alongside the BOOT_MARK call sites once we're done measuring.
class BootTimer : public QObject {
    Q_OBJECT
public:
    explicit BootTimer(QObject *parent = nullptr) : QObject(parent) {}
    Q_INVOKABLE qint64 elapsed() const { return g_bootTimer.elapsed(); }
};

// Owns the screen components Main.qml compiles ahead of time. Keeping them in
// C++ rather than a QML array keeps their lifetime off the JavaScript heap,
// which is swept from inside ~QQmlApplicationEngine.
class ScreenPreloader : public QObject {
    Q_OBJECT
public:
    explicit ScreenPreloader(QQmlEngine *engine, QObject *parent = nullptr)
        : QObject(parent), m_engine(engine) {}

    Q_INVOKABLE void preload(const QUrl &url)
    {
        m_components.append(
            new QQmlComponent(m_engine, url, QQmlComponent::Asynchronous, this));
    }

    // Call while the engine is still alive; see releaseQmlComponents().
    void release()
    {
        qDeleteAll(m_components);
        m_components.clear();
    }

private:
    QQmlEngine *m_engine;
    QList<QQmlComponent *> m_components;
};

#ifdef Q_OS_LINUX
#include <QSocketNotifier>
#include <sys/socket.h>
#include <sys/un.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <string.h>
#include <stddef.h>

static int s_sigTermFd[2];

static void sigTermHandler(int)
{
    char a = 1;
    const ssize_t written = ::write(s_sigTermFd[0], &a, sizeof(a));
    (void)written;
}

static void sdNotifyReady()
{
    const char *sockPath = ::getenv("NOTIFY_SOCKET");
    if (!sockPath) return;

    int fd = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return;

    struct sockaddr_un addr = {};
    addr.sun_family = AF_UNIX;
    ::strncpy(addr.sun_path, sockPath, sizeof(addr.sun_path) - 1);
    if (addr.sun_path[0] == '@')
        addr.sun_path[0] = '\0';

    ::sendto(fd, "READY=1", 7, 0, (struct sockaddr *)&addr,
             offsetof(struct sockaddr_un, sun_path) + ::strlen(sockPath));
    ::close(fd);
}
#endif

Application::Application(QObject *parent)
    : QObject(parent)
{
}

Application::~Application()
{
    if (m_repository && m_mapCommandSubscriptionId != 0) {
        m_repository->unsubscribe(QStringLiteral("scootui:command"),
                                  m_mapCommandSubscriptionId);
    }

    // Delete all QObject children before m_repository (unique_ptr) is destroyed.
    // Stores access m_repo in their destructors (unsubscribe, disconnect), so the
    // repo must still be alive when they're deleted.
    const auto children = this->children();
    for (auto *child : children)
        delete child;
}

void Application::releaseQmlComponents()
{
    if (m_screenPreloader)
        m_screenPreloader->release();
}

void Application::shutdownBackgroundWorkers()
{
    if (m_soundCueService)
        m_soundCueService->stop();
    if (m_roadInfoService)
        m_roadInfoService->stopWorkers();
    SoundCuePlayer::drainAfterEventLoop();
    RoadWorkerThreads::drainAfterEventLoop();
}

void Application::observeWindow(QQuickWindow *window)
{
    if (m_latencyMonitor)
        m_latencyMonitor->attachWindow(window);
    if (m_bootWipe)
        m_bootWipe->setWindow(window);
}

bool Application::initialize(QQmlApplicationEngine &engine)
{
    m_latencyMonitor = new HmiLatencyMonitor(this);
    m_bootWipe = new BootWipe(this);
    // Two independent choices. Which repository backs the UI, and whether the
    // simulator panel runs on top of it. They used to be one: "no Redis host"
    // meant both, which ruled out driving a dedicated Redis from the panel or
    // mirroring a vehicle's.
    const QString redisHost = EnvConfig::redisHost();
    m_inMemoryBackend = redisHost.isEmpty() || redisHost == QLatin1String("none");
    if (m_inMemoryBackend) {
        qDebug() << "Using InMemoryMdbRepository";
        m_repository = std::make_unique<InMemoryMdbRepository>();
        // No local Valhalla behind an in-memory repo, so routing goes online.
        m_repository->set(QStringLiteral("settings"),
                          QLatin1String(AppConfig::valhallaEndpointKey),
                          QLatin1String(AppConfig::valhallaOnlineEndpoint));
    } else {
        const int redisPort = EnvConfig::redisPort();
        qDebug() << "Connecting to Redis at" << redisHost << ":" << redisPort;
        m_repository = std::make_unique<RedisMdbRepository>(redisHost, redisPort, QStringLiteral("192.168.8.1"));
    }

    m_backendDescription = m_inMemoryBackend
                         ? QStringLiteral("in-memory")
                         : QStringLiteral("%1:%2").arg(redisHost).arg(EnvConfig::redisPort());
    m_simulatorMode = EnvConfig::simulatorEnabled(m_inMemoryBackend);
    qDebug() << "Simulator panel:" << (m_simulatorMode ? "on" : "off")
             << "backend:" << (m_inMemoryBackend ? QStringLiteral("in-memory") : redisHost);

    qmlRegisterUncreatableMetaObject(ScootEnums::staticMetaObject, "ScootUI", 1, 0, "Scooter", "");
    qmlRegisterType<PairingQrItem>("ScootUI.Pairing", 1, 0, "PairingQr");
    qmlRegisterType<TransparentFill>("ScootUI.Boot", 1, 0, "TransparentFill");

    BOOT_MARK("createStores() start");
    createStores(engine);
    BOOT_MARK("createStores() done");
    registerContextProperties(engine);
    BOOT_MARK("registerContextProperties() done");
    setupSignalHandlers();
    setupScreenshotWatcher();
    setupMapCommandChannel();

    return true;
}

void Application::applyStartupTheme()
{
    if (m_autoThemeService)
        m_autoThemeService->applyStartupSample();
}

void Application::createStores(QQmlApplicationEngine &engine)
{
    auto *repo = m_repository.get();

    // Consume the nonblocking boot fetch before any setting consumers exist.
    seedFromPrefetch("before stores constructed");

    // Core stores (M1)
    auto *engineStore = new EngineStore(repo, this);
    auto *vehicleStore = new VehicleStore(repo, this);
    auto *battery0Store = new BatteryStore(repo, QStringLiteral("0"), this);
    auto *battery1Store = new BatteryStore(repo, QStringLiteral("1"), this);
    auto *gpsStore = new GpsStore(repo, this);
    auto *motionStore = new MotionStore(repo, this);
    auto *bluetoothStore = new BluetoothStore(repo, this);
    auto *internetStore = new InternetStore(repo, this);
    auto *modemStore = new ModemStore(repo, this);
    auto *smsStore = new SmsStore(repo, this);
    auto *navigationStore = new NavigationStore(repo, this);
    auto *settingsStore = new SettingsStore(repo, this);
    // ThemeStore and ScreenStore read their initial values in their
    // constructors, so hydrate settings before constructing either consumer.
    settingsStore->start();
    auto *otaStore = new OtaStore(repo, this);
    auto *usbStore = new UsbStore(repo, this);
    auto *umsLogStore = new UmsLogStore(repo, this);
    auto *speedLimitStore = new SpeedLimitStore(repo, this);
    auto *autoStandbyStore = new AutoStandbyStore(repo, this);
    auto *scooterStore = new ScooterStore(repo, this);
    auto *cbBatteryStore = new CbBatteryStore(repo, this);
    auto *auxBatteryStore = new AuxBatteryStore(repo, this);
    auto *themeStore = new ThemeStore(settingsStore, this);
    auto *screenStore = new ScreenStore(settingsStore, repo, this);
    auto *tripStore = new TripStore(repo, engineStore, vehicleStore, this);
    m_shutdownStore = new ShutdownStore(this);
    auto *shutdownStore = m_shutdownStore;
    auto *localeStore = new LocaleStore(settingsStore, this);

    // New stores
    auto *connectionStore = new ConnectionStore(repo, this);
    auto *dashboardStore = new DashboardStore(repo, this);
    BOOT_MARK("stores constructed");

    // M5: Services
    m_settingsService = new SettingsService(repo, settingsStore, this);
    m_bootThemeService = new BootThemeService(this);
    m_bootThemeService->setRepository(repo);
    m_translations = new Translations(this);
    m_translations->setLanguage(localeStore->language());
    m_autoThemeService = new AutoThemeService(repo, themeStore, this);
    m_autoThemeService->setLocalProbe(m_ambientLightProbe);
    m_notificationService = new NotificationService(m_simulatorMode, this);
    auto *notificationIngress = new NotificationIngress(repo, m_notificationService);
    connect(notificationIngress, &NotificationIngress::rejected, this, [](const QString &reason) {
        qWarning() << "External notification rejected:" << reason;
    });
    m_notificationService->setVehicleStore(vehicleStore);
    // Speed must lose trust immediately, independently of the connection banner's grace period.
    m_notificationService->setTelemetryConnected(repo->isConnected());
    connect(repo, &MdbRepository::connectionStateChanged,
            m_notificationService, &NotificationService::setTelemetryConnected);
    connect(connectionStore, &ConnectionStore::prolongedDisconnectChanged, this, [this, connectionStore]() {
        if (connectionStore->prolongedDisconnect() && connectionStore->hasEverConnected())
            m_notificationService->publishCondition(QStringLiteral("redis-disconnect"), QStringLiteral("connection"),
                                                     m_translations->redisDisconnected(), {}, 0, QStringLiteral("critical"));
        else
            m_notificationService->resolveCondition(QStringLiteral("redis-disconnect"));
    });
    connect(connectionStore, &ConnectionStore::usingBackupConnectionChanged, this, [this, connectionStore]() {
        const bool hidden = EnvConfig::hideUsbWarning();
        if (connectionStore->usingBackupConnection() && !hidden)
            m_notificationService->publishCondition(QStringLiteral("usb-disconnect"), QStringLiteral("connection"),
                                                     m_translations->usbDisconnected(), {}, 2, QStringLiteral("warning"));
        else
            m_notificationService->resolveCondition(QStringLiteral("usb-disconnect"));
    });
    m_toastService = new ToastService(this);
    m_toastService->setNotificationService(m_notificationService);
    m_soundCueService = new SoundCueService(vehicleStore, battery0Store, battery1Store,
                                              m_toastService,
                                              QStringLiteral("qrc:/ScootUI/assets/sounds"), this);
    m_soundCueService->setNotificationService(m_notificationService);
    m_serialNumberService = new SerialNumberService(this);
    m_systemInfoService = new SystemInfoService(repo, this);
    m_tripHistoryService = new TripHistoryService(repo, this);
    m_doctorService = new DoctorService(this);
    connect(screenStore, &ScreenStore::currentScreenChanged, this, [this, screenStore] {
        if (screenStore->currentScreenMode() == ScootEnums::ScreenMode::Doctor)
            m_doctorService->start();
        else
            m_doctorService->cancel();
    });

    // Address database (for destination code lookup). Its asynchronous build
    // starts after the first rendered frame; starting it during scene-graph
    // setup can corrupt the DBC's heap under EGLFS.
    m_addressDatabaseService = new AddressDatabaseService(this);

    // M7: Navigation service
    m_navigationService = new NavigationService(gpsStore, navigationStore, vehicleStore,
                                                 settingsStore, speedLimitStore, repo, this);
    const auto refreshNavigationAttention = [this]() {
        const int status = m_navigationService->status();
        const bool hasInstruction = m_navigationService->hasCurrentManeuver();
        if (status == 0 || status == static_cast<int>(NavigationStatus::Error)
            || (status == 2 && !hasInstruction)) {
            m_notificationService->resolveCondition(QStringLiteral("navigation-offroute"));
            m_notificationService->setNavigationPayload({});
            return;
        }
        if (status == 2 && m_navigationService->isOffRoute())
            m_notificationService->publishCondition(QStringLiteral("navigation-offroute"), QStringLiteral("navigation"),
                                                     m_translations->navOffRoute(), {}, 2, QStringLiteral("warning"));
        else
            m_notificationService->resolveCondition(QStringLiteral("navigation-offroute"));
        QVariantMap nav{{QStringLiteral("id"), QStringLiteral("navigation-session")},

                        {QStringLiteral("source"), QStringLiteral("navigation")},
                        {QStringLiteral("kind"), QStringLiteral("nav")},
                        {QStringLiteral("status"), status},
                        {QStringLiteral("valid"), status != 2 || hasInstruction},
                        {QStringLiteral("distance"), m_navigationService->currentManeuverDistance()},
                        {QStringLiteral("maneuverType"), m_navigationService->currentManeuverType()},
                        {QStringLiteral("street"), m_navigationService->currentStreetName()},
                        {QStringLiteral("instruction"), m_navigationService->currentVerbalInstruction()},
                        {QStringLiteral("compactInstruction"), m_navigationService->currentCompactInstruction()},
                        {QStringLiteral("isStart"), m_navigationService->currentIsStart()},
                        {QStringLiteral("distanceToDestination"), m_navigationService->distanceToDestination()},
                        {QStringLiteral("remainingDuration"), m_navigationService->remainingDuration()},
                        {QStringLiteral("eta"), m_navigationService->eta()},
                        {QStringLiteral("destination"), m_navigationService->destAddress()},
                        {QStringLiteral("nextType"), m_navigationService->nextManeuverType()},
                        {QStringLiteral("nextStreet"), m_navigationService->nextStreetName()},
                        {QStringLiteral("nextDistance"), m_navigationService->nextManeuverDistance()},
                        {QStringLiteral("offRoute"), m_navigationService->isOffRoute()},
                        {QStringLiteral("roundabout"), m_navigationService->currentRoundaboutRender()},
                        {QStringLiteral("roundaboutExit"), m_navigationService->roundaboutExitCount()},
                        {QStringLiteral("showNextPreview"), m_navigationService->showNextPreview()},
                        {QStringLiteral("hasPlan"), m_navigationService->hasPlan()},
                        {QStringLiteral("currentStep"), m_navigationService->currentStep()},
                        {QStringLiteral("stopCount"), m_navigationService->stopCount()},
                        {QStringLiteral("error"), m_navigationService->errorMessage()}};
        m_notificationService->setNavigationPayload(nav);
    };
    const auto refreshDriveStartAttention = [this, vehicleStore]() {
        const QString status = vehicleStore->driveStartStatus();
        const QString title = m_translations->driveStartTitle(status);
        const QString id = QStringLiteral("vehicle-drive-start");
        if (vehicleStore->state() != int(ScootEnums::VehicleState::Parked)
            || vehicleStore->kickstand() != int(ScootEnums::Kickstand::Up) || title.isEmpty()) {
            m_notificationService->resolveCondition(id);
            return;
        }
        const bool failed = status == QLatin1String("timeout");
        const bool action = status == QLatin1String("release-throttle")
            || status == QLatin1String("stop-vehicle") || status == QLatin1String("close-seatbox");
        m_notificationService->publishCondition(id, QStringLiteral("vehicle"), title,
            failed ? m_translations->driveStartRetry() : QString{}, failed ? 0 : (action ? 2 : 4),
            failed ? QStringLiteral("error") : (action ? QStringLiteral("warning") : QStringLiteral("info")));
    };
    connect(vehicleStore, &VehicleStore::driveStartStatusChanged, this, refreshDriveStartAttention);
    connect(vehicleStore, &VehicleStore::stateChanged, this, refreshDriveStartAttention);
    connect(vehicleStore, &VehicleStore::kickstandChanged, this, refreshDriveStartAttention);
    connect(m_translations, &Translations::languageChanged, this, refreshDriveStartAttention);
    refreshDriveStartAttention();
    const auto refreshAccuracyWaitAttention = [this, gpsStore]() {
        if (m_navigationService->isWaitingForPosition() && gpsStore->hasRecentFix())
            m_notificationService->publishCondition(
                QStringLiteral("navigation-accuracy-wait"), QStringLiteral("navigation"),
                m_translations->navWaitingForAccuracy(), {}, 4, QStringLiteral("info"));
        else
            m_notificationService->resolveCondition(QStringLiteral("navigation-accuracy-wait"));
    };
    connect(m_navigationService, &NavigationService::statusChanged, this, refreshAccuracyWaitAttention);
    connect(gpsStore, &GpsStore::recentFixChanged, this, refreshAccuracyWaitAttention);
    connect(m_translations, &Translations::languageChanged, this, refreshAccuracyWaitAttention);
    refreshAccuracyWaitAttention();
    connect(m_navigationService, &NavigationService::statusChanged, this, refreshNavigationAttention);
    connect(m_navigationService, &NavigationService::routeChanged, this, refreshNavigationAttention);
    connect(m_navigationService, &NavigationService::instructionChanged, this, refreshNavigationAttention);
    connect(m_navigationService, &NavigationService::positionChanged, this, refreshNavigationAttention);
    connect(m_navigationService, &NavigationService::roundaboutRenderChanged, this, refreshNavigationAttention);
    connect(m_navigationService, &NavigationService::destinationChanged, this, refreshNavigationAttention);
    connect(m_navigationService, &NavigationService::planChanged, this, refreshNavigationAttention);
    connect(m_navigationService, &NavigationService::errorChanged, this, refreshNavigationAttention);
    const auto refreshHopAttention = [this]() {
        if (m_navigationService->hopPromptVisible()) {
            m_notificationService->publishCondition(
                QStringLiteral("navigation-hop"), QStringLiteral("navigation"),
                m_translations->navStopReached().arg(m_navigationService->currentStep() + 1)
                    .arg(m_navigationService->stopCount()),
                m_translations->navPauseHint(), 2, QStringLiteral("warning"));
        } else {
            m_notificationService->resolveCondition(QStringLiteral("navigation-hop"));
        }
    };
    connect(m_navigationService, &NavigationService::planStateChanged, this, refreshHopAttention);
    connect(m_navigationService, &NavigationService::planChanged, this, refreshHopAttention);
    connect(m_navigationService, &NavigationService::planStateChanged, this, [this]() {
        if (m_navigationService->hopParkedNoticeVisible()) {
            m_notificationService->publishEvent(
                QStringLiteral("navigation-hop-parked"), QStringLiteral("navigation"),
                m_translations->navStopReached().arg(m_navigationService->currentStep() + 1)
                    .arg(m_navigationService->stopCount()),
                m_translations->navNextUnlock(), 3, QStringLiteral("info"), 5000);
        } else {
            m_notificationService->clearEvent(QStringLiteral("navigation-hop-parked"));
        }
    });
    refreshHopAttention();
    connect(m_navigationService, &NavigationService::arrived, this, [this]() {
        m_notificationService->publishEvent(QStringLiteral("navigation-arrived"), QStringLiteral("navigation"),
                                            m_translations->navArrived(), {}, 3, QStringLiteral("success"), 10000);
    });
    connect(m_navigationService, &NavigationService::arrivalReset, this, [this]() {
        m_notificationService->clearEvent(QStringLiteral("navigation-arrived"));
    });
    // A restored plan resumes on its own; say so, or the rider has no way to
    // know a trip is waiting.
    connect(m_navigationService, &NavigationService::planRestored, this,
            [this](const QString &label, int, int) {
        if (label.isEmpty())
            m_toastService->showInfo(m_translations->navRouteRestored());
        else
            m_toastService->showInfo(m_translations->navRouteRestoredTo().arg(label));
    });
    connect(m_navigationService, &NavigationService::destinationRequested, this,
            [this](double, double, const QString &) {
        m_soundCueService->play(SoundEvent::NavigationStart);
    });
    connect(m_navigationService, &NavigationService::planRestored, this,
            [this](const QString &, int, int) {
        m_soundCueService->play(SoundEvent::NavigationStart);
    });
    connect(m_navigationService, &NavigationService::hopReached, this,
            [this](int, const QString &) {
        m_soundCueService->play(SoundEvent::NavigationHop);
    });
    connect(m_navigationService, &NavigationService::arrived, this, [this]() {
        m_soundCueService->play(SoundEvent::NavigationArrive);
    });
    connect(m_navigationService, &NavigationService::navigationStopped, this, [this]() {
        m_soundCueService->play(SoundEvent::NavigationStop);
    });
    refreshNavigationAttention();

    // Show toast on navigation errors so the user knows what went wrong
    connect(m_navigationService, &NavigationService::errorChanged, this, [this]() {
        QString msg = m_navigationService->errorMessage();
        if (!msg.isEmpty())
            m_toastService->showError(msg);
    });

    // Road info service (extracts street name + speed limit from vector tiles)
    m_roadInfoService = new RoadInfoService(gpsStore, speedLimitStore,
                                             m_navigationService, this);

    m_dataPartition = new DataPartition(this);

    // Odometer milestones at 10 km and every 100 km, plus one-shot easter eggs
    m_odometerMilestoneService = new OdometerMilestoneService(
        engineStore, vehicleStore, connectionStore, settingsStore, m_dataPartition, this);
    m_odometerMilestoneService->setSettingsService(m_settingsService);

    // Map service (A2)
    m_mapService = new MapService(gpsStore, engineStore, m_navigationService,
                                   settingsStore, themeStore, speedLimitStore,
                                   motionStore, this);
    m_rideGroupService = new RideGroupService(repo, this);

    // Wire MapService's dead-reckoned position into NavigationService so
    // TBT and off-route detection update smoothly between GPS samples.
    m_navigationService->setMapService(m_mapService);
    // Share the free-drive road match: RoadInfoService selects one segment
    // for metadata, while MapService projects its independent physical pose
    // onto that segment for presentation only.
    m_roadInfoService->setMapService(m_mapService);
    m_mapService->setRoadInfoService(m_roadInfoService);
    const auto refreshCoverageWarning = [this]() {
        m_notificationService->setCoverageWarning(m_mapService->isOutOfCoverage(),
            m_translations->mapOutOfCoverage(), m_translations->mapCoverageUnavailable());
    };
    connect(m_mapService, &MapService::isOutOfCoverageChanged, this, refreshCoverageWarning);
    connect(m_translations, &Translations::languageChanged, this, refreshCoverageWarning);
    refreshCoverageWarning();

    // Navigation availability (B6)
    m_navAvailability = new NavigationAvailabilityService(settingsStore, internetStore, repo,
                                                          m_dataPartition, this);

    // Map download service. Takes the repository so it can mirror what is
    // installed into the `maps` hash on the MDB.
    m_mapDownloadService = new MapDownloadService(repo, this);
    m_navigationService->setRoutingTilesAvailable([this]() {
        return m_mapDownloadService->hasRoutingTilesInstalled();
    });

    // Keep regional archives in place; only the active display readers and
    // Valhalla's symlink change when the vehicle enters another installed pack.
    auto packs = std::make_shared<QVector<RegionalMapCatalog::Pack>>();
    auto selected = std::make_shared<QString>();
    auto selectedMapRevision = std::make_shared<QString>();
    auto selectedRouting = std::make_shared<QString>(QStringLiteral("(uninitialized)"));
    const auto refreshPacks = [packs]() { *packs = RegionalMapCatalog::scan(); };
    const auto selectPack = [this, gpsStore, packs, selected, selectedMapRevision, selectedRouting]() {
        if (!RegionalMapCatalog::enabled()) {
            if (!selected->isEmpty()) {
                selected->clear();
                selectedMapRevision->clear();
                *selectedRouting = QStringLiteral("(uninitialized)");
                m_mapService->setRegionalMbtilesPath({});
                m_roadInfoService->setRegionalMbtilesPath({});
                if (m_addressDatabaseStarted)
                    m_addressDatabaseService->setRegionalMbtilesPath({});
                else
                    m_pendingRegionalMapPath.clear();
            }
            return;
        }
        if (!gpsStore->hasRecentFix())
            return;
        const auto *pack = RegionalMapCatalog::select(*packs, gpsStore->latitude(),
                                                      gpsStore->longitude(), *selected);
        if (!pack)
            return;
        const QFileInfo mapFile(pack->mapPath);
        const QString revision = QStringLiteral("%1:%2:%3")
            .arg(pack->mapPath).arg(mapFile.size()).arg(mapFile.lastModified().toMSecsSinceEpoch());
        if (revision != *selectedMapRevision) {
            const bool changedRegion = pack->slug != *selected;
            *selected = pack->slug;
            *selectedMapRevision = revision;
            if (changedRegion)
                qDebug() << "Regional map selected:" << pack->slug;
            m_mapService->setRegionalMbtilesPath(pack->mapPath);
            m_roadInfoService->setRegionalMbtilesPath(pack->mapPath);
            if (m_addressDatabaseStarted) {
                if (changedRegion)
                    m_addressDatabaseService->setRegionalMbtilesPath(pack->mapPath);
                else
                    m_addressDatabaseService->reloadRegionalMbtiles();
            } else {
                m_pendingRegionalMapPath = pack->mapPath;
            }
        }
        if (pack->routingPath == *selectedRouting)
            return;
        *selectedRouting = pack->routingPath;

#ifdef Q_OS_LINUX
        // Never replace a regular legacy archive. The regional installer owns
        // creation of this symlink; swapping it atomically keeps readers valid.
        const QByteArray active = QByteArrayLiteral("/data/valhalla/tiles.tar");
        if (pack->routingPath.isEmpty()) {
            QProcess::startDetached(QStringLiteral("systemctl"),
                                    {QStringLiteral("stop"), QStringLiteral("valhalla")});
        } else if (QFileInfo(QString::fromUtf8(active)).isSymLink()) {
            const QByteArray target = QFile::encodeName(pack->routingPath);
            const QByteArray temporary = active + ".next";
            ::unlink(temporary.constData());
            if (::symlink(target.constData(), temporary.constData()) == 0
                && ::rename(temporary.constData(), active.constData()) == 0) {
                if (!FileOps::syncDirectory(QStringLiteral("/data/valhalla")))
                    qWarning() << "Could not sync the regional routing selection:" << std::strerror(errno);
                QProcess::startDetached(QStringLiteral("systemctl"),
                                        {QStringLiteral("restart"), QStringLiteral("valhalla")});
            } else {
                qWarning() << "Could not select regional routing archive:" << std::strerror(errno);
                ::unlink(temporary.constData());
            }
        } else {
            qWarning() << "Regional routing needs /data/valhalla/tiles.tar to be a symlink";
            QProcess::startDetached(QStringLiteral("systemctl"),
                                    {QStringLiteral("stop"), QStringLiteral("valhalla")});
        }
#endif
    };
    refreshPacks();
    connect(gpsStore, &GpsStore::sampleChanged, this, selectPack);
    auto *packTimer = new QTimer(this);
    packTimer->setInterval(30000);
    connect(packTimer, &QTimer::timeout, this, [refreshPacks, selectPack]() {
        refreshPacks();
        selectPack();
    });
    packTimer->start();
    connect(m_dataPartition, &DataPartition::becameMounted, this,
            [refreshPacks, selectPack]() { refreshPacks(); selectPack(); });
    // The service reads metadata.json and publishes the maps hash in its
    // constructor, before /data is mounted on a cold DBC boot. The mbtiles
    // watcher below cannot see the mount (inotify has no event for it), so
    // reload off the partition edge, which the availability poller drives.
    connect(m_dataPartition, &DataPartition::becameMounted,
            m_mapDownloadService, &MapDownloadService::reloadMetadata);
    m_gpsStore = gpsStore;
    m_vehicleStore = vehicleStore;
    m_settingsStore = settingsStore;
    m_internetStore = internetStore;

    // Auto-check for map updates when connectivity is established
    // Vehicles whose maps came from the flasher have no region on record. The
    // check identifies them by tile digest where it can; where it can't, a GPS
    // fix gives it something to resolve from.
    m_mapDownloadService->setPositionProvider([gpsStore](double &lat, double &lng) {
        if (!gpsStore->hasRecentFix())
            return false;
        lat = gpsStore->latitude();
        lng = gpsStore->longitude();
        return true;
    });

    // The check needs both the modem connected and the setting loaded, and the
    // two stores sync independently. Listening to only one of them loses the
    // race whenever the other lands second: m_stores starts internetStore
    // before settingsStore, so the initial modemStateChanged used to arrive
    // while mapCheckForUpdates was still its default "false", and modem-state
    // never changes again on a vehicle that stays online. Hooking both signals
    // means whichever settles last runs the check, in either order.
    connect(internetStore, &InternetStore::modemStateChanged, this,
            &Application::maybeCheckForMapUpdates);
    connect(settingsStore, &SettingsStore::mapCheckForUpdatesChanged, this,
            &Application::maybeCheckForMapUpdates);

    // Notify user when a map update is found, or auto-download if enabled.
    // The actual download is state-gated (see maybeAutoDownloadMaps).
    connect(m_mapDownloadService, &MapDownloadService::updateAvailableChanged, this,
            [this]() {
        m_notificationService->setMapUpdateAvailable(m_mapDownloadService->updateAvailable(),
                                                       m_translations->mapUpdateAvailableToast());
        if (!m_mapDownloadService->updateAvailable())
            return;
        if (m_settingsStore->mapAutoDownload())
            maybeAutoDownloadMaps();
    });

    // Retry the auto-download on every state the download is allowed in, so an
    // update discovered at an awkward moment (or already pending from a
    // previous session) starts as soon as the vehicle reaches one of them.
    connect(vehicleStore, &VehicleStore::stateChanged, this, [this]() {
        auto state = static_cast<ScootEnums::VehicleState>(m_vehicleStore->state());
        if (state == ScootEnums::VehicleState::Parked
            || state == ScootEnums::VehicleState::StandBy
            || state == ScootEnums::VehicleState::ReadyToDrive) {
            maybeAutoDownloadMaps();
        }
    });

    // Ask vehicle-service to keep DBC power up while a download is running, the
    // way a DBC OTA does. Without it, locking the scooter cuts power mid
    // transfer: the .part file resumes next time, but on a scooter that parks
    // often a large tar may never finish. vehicle-service caps the hold, so a
    // dashboard that dies mid download cannot pin power on.
    //
    // Installing asks for a longer cap than downloading. Applying a delta
    // serialises, patches and rebuilds the map on the dashboard's own CPU for
    // minutes, and a power cut there restarts that work from the beginning.
    connect(m_mapDownloadService, &MapDownloadService::statusChanged, this, [this]() {
        const int st = m_mapDownloadService->status();
        const QString hold = mapDownloadHoldFor(st);
        if (hold == m_mapDownloadHold)
            return;
        m_mapDownloadHold = hold;
        m_repository->push(QStringLiteral("scooter:dbc-hold"),
                           hold.isEmpty() ? QStringLiteral("release") : hold);
        // vehicle-service caps an install hold and restarts the cap on every
        // request, so a long rebuild repeats it while a hung dashboard stops.
        if (hold == QLatin1String("map-install"))
            m_mapInstallHeartbeat->start();
        else
            m_mapInstallHeartbeat->stop();
    });
    m_mapInstallHeartbeat = new QTimer(this);
    m_mapInstallHeartbeat->setInterval(MapInstallHeartbeatMs);
    connect(m_mapInstallHeartbeat, &QTimer::timeout, this, [this]() {
        if (m_mapDownloadHold == QLatin1String("map-install"))
            m_repository->push(QStringLiteral("scooter:dbc-hold"), m_mapDownloadHold);
    });

    // Refresh map/road-info/address-db as soon as an install finishes.
    // Belt-and-suspenders with the mbtiles file watcher below, which reacts
    // to the same rename but only once inotify delivers the event.
    connect(m_mapDownloadService, &MapDownloadService::downloadComplete,
            this, &Application::reloadMapServices);

    // Show persisted update notification on startup while parked/stand-by
    if (m_mapDownloadService->updateAvailable()) {
        m_notificationService->setMapUpdateAvailable(true,
                                                       m_translations->mapUpdateAvailableToast());
        auto *startupConn = new QMetaObject::Connection;
        *startupConn = connect(vehicleStore, &VehicleStore::stateChanged, this,
                [this, vehicleStore, startupConn]() {
            auto state = static_cast<ScootEnums::VehicleState>(vehicleStore->state());
            if (state == ScootEnums::VehicleState::Parked
                || state == ScootEnums::VehicleState::StandBy) {
                if (m_mapDownloadService->updateAvailable())
                    m_notificationService->setMapUpdateAvailable(true,
                                                                   m_translations->mapUpdateAvailableToast());
            }
            disconnect(*startupConn);
            delete startupConn;
        });

        // A persisted flag from a previous session never re-fires
        // updateAvailableChanged, so kick the parked-gated auto-download once
        // here too; it self-gates on the current vehicle state and setting.
        maybeAutoDownloadMaps();
    }

    // Watch /data/maps/ for mbtiles appearing late (e.g. /data not yet
    // mounted at startup) or being replaced (e.g. OTA map update).
    // inotify on the mountpoint directory fires when the filesystem is mounted.
    auto *mbtilesWatcher = new QFileSystemWatcher(this);
    static const QString mapsDir = QStringLiteral("/data/maps");
    if (QDir(mapsDir).exists())
        mbtilesWatcher->addPath(mapsDir);
    else
        mbtilesWatcher->addPath(QStringLiteral("/data"));

    const auto mbtilesFingerprint = [] {
        const QFileInfo info(QStringLiteral("/data/maps/map.mbtiles"));
        if (!info.exists())
            return QString();
        return QStringLiteral("%1:%2")
            .arg(info.size())
            .arg(info.lastModified().toMSecsSinceEpoch());
    };

    connect(mbtilesWatcher, &QFileSystemWatcher::directoryChanged, this,
            [this, mbtilesWatcher, mbtilesFingerprint,
             lastFingerprint = mbtilesFingerprint()](const QString &path) mutable {
        static const QString mapsDir = QStringLiteral("/data/maps");
        // /data was just mounted — start watching /data/maps/ instead
        if (path == QLatin1String("/data") && QDir(mapsDir).exists()) {
            mbtilesWatcher->removePath(QStringLiteral("/data"));
            mbtilesWatcher->addPath(mapsDir);
        }

        // Everything below the mbtiles check needs /data to exist, and both of
        // these were previously stranded when it mounted late. The metadata read
        // in MapDownloadService's constructor happens ~8s before the mount, and
        // the update check only ran off the modem and settings edges, which can
        // both settle while hasMapsInstalled() is still false.
        if (m_mapDownloadService)
            m_mapDownloadService->reloadMetadata();
        maybeCheckForMapUpdates();

        const QString fingerprint = mbtilesFingerprint();
        if (fingerprint.isEmpty() || fingerprint == lastFingerprint)
            return;
        lastFingerprint = fingerprint;
        qDebug() << "Mbtiles change detected, reloading services";
        reloadMapServices();
        // Re-run availability detection immediately. The service also polls
        // while maps are unavailable (covers mounts, which inotify can't see),
        // but reacting to the watcher here flips the flag without waiting for
        // the next poll tick.
        if (m_navAvailability)
            m_navAvailability->recheck();
    });

    // The QFileSystemWatcher above cannot see /data being *mounted* over the
    // watched mountpoint (inotify delivers no event for a mount), so on a cold
    // boot where scootui starts before /data is mounted it never fires. The
    // availability poller does detect the late mount — reload the mbtiles-backed
    // services off its edge so the map + road-info recover, not just the flag.
    if (m_navAvailability)
        connect(m_navAvailability, &NavigationAvailabilityService::localMapsBecameAvailable,
                this, &Application::reloadMapServices);
    connect(m_dataPartition, &DataPartition::becameMounted,
            this, &Application::reloadMapServices);
    // MapService queues its initial reload from its constructor. Keep that work
    // off createStores() when /data is already mounted as well.

    // Saved locations (B7)
    m_savedLocationsService = new SavedLocationsService(repo, this);
    auto *savedLocationsStore = new SavedLocationsStore(
        repo, m_savedLocationsService, gpsStore, m_roadInfoService,
        m_navigationService, m_toastService, m_translations, this);

    // Recent destinations — auto-capture every nav request, keep last 10.
    m_recentDestinationsService = new RecentDestinationsService(repo, this);
    auto *recentDestinationsStore = new RecentDestinationsStore(
        repo, m_recentDestinationsService, m_savedLocationsService,
        m_navigationService, m_roadInfoService, m_toastService, m_translations, this);
    connect(m_navigationService, &NavigationService::destinationRequested,
            recentDestinationsStore, &RecentDestinationsStore::push);

    // Monitoring services (B3, B4)
    m_lowTempMonitor = new LowTemperatureMonitor(engineStore, battery0Store,
                                                   cbBatteryStore, m_toastService, m_translations, this);
    m_bleHealthMonitor = new BluetoothHealthMonitor(bluetoothStore, m_toastService,
                                                    m_translations, this);
    m_lowSocMonitor = new LowSocMonitor(battery0Store, m_toastService, m_translations, this);
    m_otaMonitor = new OtaMonitor(otaStore, m_toastService, m_translations, this);
    m_handlebarLockMonitor = new HandlebarLockMonitor(vehicleStore, m_toastService, m_translations, this);
    m_backupBatteryMonitor = new BackupBatteryMonitor(battery0Store, battery1Store, cbBatteryStore,
                                                       auxBatteryStore, vehicleStore, m_toastService,
                                                       m_translations, this);
    m_chargingSystemMonitor = new ChargingSystemMonitor(battery0Store, cbBatteryStore,
                                                       auxBatteryStore, settingsStore,
                                                       m_toastService, m_translations, this);

    // Battery fault monitoring
    auto refreshFault = [this, settingsStore](BatteryStore *batteryStore) {
        const QString conditionId = QStringLiteral("battery-fault-") + batteryStore->batteryId();
        auto faults = batteryStore->faults();
        // Suppress battery 1 fault notifications unless dual battery mode is enabled.
        if (batteryStore->batteryId() != QLatin1String("0") && !settingsStore->dualBattery()) {
            m_notificationService->resolveCondition(conditionId);
            return;
        }
        if (faults.isEmpty()) {
            m_notificationService->resolveCondition(conditionId);
            return;
        }
        QString slotName = batteryStore->batteryId() == QLatin1String("0")
            ? m_translations->batterySlot0()
            : m_translations->batterySlot1();
        const bool critical = FaultFormatter::hasAnyCritical(faults);
        QString title;
        QString detail;
        if (faults.size() == 1) {
            title = slotName + QStringLiteral(": ")
                + FaultFormatter::formatSingleFault(faults.first(), m_translations);
        } else {
            title = slotName + QStringLiteral(": ")
                + FaultFormatter::getMultipleFaultsTitle(faults, m_translations);
            detail = FaultFormatter::formatMultipleFaults(faults, m_translations);
        }
        m_notificationService->publishCondition(conditionId, QStringLiteral("battery"), title,
                                                 detail, critical ? 0 : 2,
                                                 critical ? QStringLiteral("critical") : QStringLiteral("warning"));
    };
    connect(battery0Store, &BatteryStore::faultsChanged, this, [refreshFault, battery0Store]() {
        refreshFault(battery0Store);
    });
    connect(battery1Store, &BatteryStore::faultsChanged, this, [refreshFault, battery1Store]() {
        refreshFault(battery1Store);
    });
    connect(settingsStore, &SettingsStore::dualBatteryChanged, this, [refreshFault, battery1Store]() {
        refreshFault(battery1Store);
    });
    refreshFault(battery0Store);
    refreshFault(battery1Store);

    // ECU fault monitoring — mirrors the battery pattern but with "E" prefix and
    // different code→description mapping. Single-code, no fault set.
    const auto refreshEngineFault = [this, engineStore]() {
        int code = engineStore->faultCode();
        if (code == 0) {
            m_notificationService->resolveCondition(QStringLiteral("ecu-fault"));
            return;
        }
        const bool critical = FaultFormatter::getEcuSeverity(code) == FaultSeverity::Critical;
        m_notificationService->publishCondition(QStringLiteral("ecu-fault"), QStringLiteral("ecu"),
                                                 FaultFormatter::formatEcuFault(code, m_translations), {},
                                                 critical ? 0 : 2,
                                                 critical ? QStringLiteral("critical") : QStringLiteral("warning"));
    };
    connect(engineStore, &EngineStore::faultCodeChanged, this, refreshEngineFault);
    refreshEngineFault();

    // Wire UMS log polling to USB status
    connect(usbStore, &UsbStore::statusChanged, this, [usbStore, umsLogStore]() {
        const QString &status = usbStore->status();
        if (status == QLatin1String("processing")) {
            umsLogStore->startPolling();
        } else if (status == QLatin1String("idle")) {
            umsLogStore->stopPolling();
            umsLogStore->clear();
        } else {
            umsLogStore->stopPolling();
        }
    });

    // M5: Wire translations to locale
    connect(localeStore, &LocaleStore::languageChanged, m_translations,
            [this, localeStore, connectionStore, battery0Store, battery1Store,
             refreshFault, refreshEngineFault]() {
        m_translations->setLanguage(localeStore->language());
        refreshFault(battery0Store);
        refreshFault(battery1Store);
        refreshEngineFault();
        if (connectionStore->prolongedDisconnect() && connectionStore->hasEverConnected())
            m_notificationService->publishCondition(QStringLiteral("redis-disconnect"),
                                                     QStringLiteral("connection"),
                                                     m_translations->redisDisconnected(), {}, 0,
                                                     QStringLiteral("critical"));
        if (connectionStore->usingBackupConnection() && !EnvConfig::hideUsbWarning())
            m_notificationService->publishCondition(QStringLiteral("usb-disconnect"),
                                                     QStringLiteral("connection"),
                                                     m_translations->usbDisconnected(), {}, 2,
                                                     QStringLiteral("warning"));
        if (m_notificationService->mapUpdateAvailable())
            m_notificationService->setMapUpdateAvailable(true,
                                                           m_translations->mapUpdateAvailableToast());
    });

    // M5: Wire auto-theme to settings
    connect(settingsStore, &SettingsStore::themeChanged, this, [this, settingsStore]() {
        m_autoThemeService->setEnabled(settingsStore->theme() == QLatin1String("auto"));
    });
    if (settingsStore->theme() == QLatin1String("auto")) {
        m_autoThemeService->setEnabled(true);
    }

    // M5: MenuStore with full dependencies
    auto *menuStore = new MenuStore(settingsStore, vehicleStore, themeStore,
                                    tripStore, m_translations, m_settingsService,
                                    repo, this);

    // Wire saved locations, screen store, navigation, and availability into menu
    const auto refreshSharingMenu = [this, menuStore]() {
        QString status = m_translations->rideGroupTitle();
        if (m_rideGroupService->busy()) status = m_translations->rideGroupSaving();
        else if (!m_rideGroupService->storageAvailable()) status = m_translations->rideGroupUnavailable();
        else if (m_rideGroupService->phase() == QStringLiteral("confirmed")) status = m_translations->rideGroupConfirmed();
        else if (m_rideGroupService->phase() == QStringLiteral("uncertain")) status = m_translations->rideGroupUncertain();
        else if (m_rideGroupService->blocked()) status = m_translations->rideGroupPending();
        menuStore->setRideGroupActions(m_rideGroupService->enabled(), status,
            m_rideGroupService->storageAvailable() && m_rideGroupService->blocked() && !m_rideGroupService->busy(),
            [this]() { m_rideGroupService->stopSharing(); },
            [this]() { m_rideGroupService->enableSharing(); });
    };
    connect(m_rideGroupService, &RideGroupService::changed, this, refreshSharingMenu);
    connect(m_translations, &Translations::languageChanged, this, refreshSharingMenu);
    refreshSharingMenu();
    menuStore->setSavedLocationsStore(savedLocationsStore);
    menuStore->setRecentDestinationsStore(recentDestinationsStore);
    menuStore->setScreenStore(screenStore);
    menuStore->setNavigationService(m_navigationService);
    menuStore->setNavigationAvailabilityService(m_navAvailability);
    menuStore->setInternetStore(internetStore);

    // Hop-on / hop-off store: combo learning, matching, lock screen.
    auto *hopOnStore = new HopOnStore(vehicleStore, settingsStore,
                                      m_settingsService, dashboardStore,
                                      repo, screenStore, this);
    menuStore->setHopOnStore(hopOnStore);
    auto *keycardStore = new KeycardStore(repo, this);
    menuStore->setKeycardStore(keycardStore);
    menuStore->setSmsStore(smsStore);
    menuStore->setMapDownloadService(m_mapDownloadService);

    // Fault aggregation: stream tail + union of per-service active-fault sets.
    auto *faultEventStore = new FaultEventStore(repo, this);
    auto *faultsStore = new FaultsStore(battery0Store, battery1Store, engineStore,
                                         vehicleStore, bluetoothStore, internetStore,
                                         faultEventStore, m_translations, this);
    menuStore->setFaultsStore(faultsStore);
    menuStore->setToastService(m_toastService);
    // The boot-animation theme/sound pair and the odometer milestone state
    // are the easter-egg level's dependencies; supplying them here keeps the
    // level out of the main menu until it is unlocked.
    menuStore->setBootThemeService(m_bootThemeService);
    menuStore->setOdometerMilestoneService(m_odometerMilestoneService);

    // Release-channel switching: asks both update-service instances what a
    // switch would download, then applies it on confirmation.
    m_updateChannelService = new UpdateChannelService(m_settingsService, settingsStore,
                                                      otaStore, internetStore,
                                                      m_systemInfoService, this);
    menuStore->setUpdateChannelService(m_updateChannelService);

    m_cloudPairingService = new CloudPairingService(repo, this);
    const auto syncPairingInternet = [this, internetStore]() {
        m_cloudPairingService->setInternetAvailable(internetStore->status() == static_cast<int>(ScootEnums::ConnectionStatus::Connected));
    };
    connect(internetStore, &InternetStore::statusChanged, this, syncPairingInternet);
    syncPairingInternet();
    const auto syncPairingStationary = [this, vehicleStore]() {
        const auto state = vehicleStore->state();
        m_cloudPairingService->setStationary(state == static_cast<int>(ScootEnums::VehicleState::Parked)
            || state == static_cast<int>(ScootEnums::VehicleState::StandBy));
    };
    connect(vehicleStore, &VehicleStore::stateChanged, this, syncPairingStationary);
    syncPairingStationary();
    connect(screenStore, &ScreenStore::currentScreenChanged, this, [this, screenStore]() {
        m_cloudPairingService->setVisible(screenStore->currentScreenMode() == ScootEnums::ScreenMode::CloudPairing);
    });

    // Speed up polling while the faults screen is open, slow it back down
    // when it closes so the active-count badge still refreshes without
    // hammering Redis.
    connect(screenStore, &ScreenStore::currentScreenChanged, this,
            [screenStore, faultEventStore]() {
        if (screenStore->currentScreen() == static_cast<int>(ScootEnums::ScreenMode::Faults))
            faultEventStore->setPollIntervalMs(5000);
        else
            faultEventStore->setPollIntervalMs(30000);
    });
    faultEventStore->start();

    // UMS entry confirmation from the Update Mode info screen. The info
    // screen handles the Back/Start prompt in QML; on Start it emits this
    // signal, and we flip usb:mode so vehicle-service / ums-service kick in.
    connect(screenStore, &ScreenStore::umsModeRequested, this, [repo]() {
        repo->set(QStringLiteral("usb"), QStringLiteral("mode"),
                  QStringLiteral("ums-by-dbc"));
    });

    // M5: ShortcutMenuStore
    auto *shortcutMenuStore = new ShortcutMenuStore(
        engineStore, vehicleStore, screenStore, savedLocationsStore,
        m_navAvailability, m_navigationService, m_mapService,
        settingsStore, repo, m_settingsService, this);

    // Input handler: consumes vehicle-service's "input-events" gesture stream
    m_inputHandler = new InputHandler(vehicleStore, repo, this);

    // M6: Wire shutdown to vehicle state monitoring
    m_shutdownStore->connectToVehicle(vehicleStore);

    // Register context properties
    auto *ctx = engine.rootContext();
    ctx->setContextProperty(QStringLiteral("bootTimer"), new BootTimer(this));
    m_screenPreloader = new ScreenPreloader(&engine, this);
    ctx->setContextProperty(QStringLiteral("screenPreloader"), m_screenPreloader);
    ctx->setContextProperty(QStringLiteral("enumStrings"), new EnumStrings(this));
    ctx->setContextProperty(QStringLiteral("engineStore"), engineStore);
    ctx->setContextProperty(QStringLiteral("vehicleStore"), vehicleStore);
    ctx->setContextProperty(QStringLiteral("battery0Store"), battery0Store);
    ctx->setContextProperty(QStringLiteral("battery1Store"), battery1Store);
    ctx->setContextProperty(QStringLiteral("gpsStore"), gpsStore);
    ctx->setContextProperty(QStringLiteral("motionStore"), motionStore);
    ctx->setContextProperty(QStringLiteral("bluetoothStore"), bluetoothStore);
    ctx->setContextProperty(QStringLiteral("internetStore"), internetStore);
    ctx->setContextProperty(QStringLiteral("modemStore"), modemStore);
    ctx->setContextProperty(QStringLiteral("smsStore"), smsStore);
    ctx->setContextProperty(QStringLiteral("navigationStore"), navigationStore);
    ctx->setContextProperty(QStringLiteral("settingsStore"), settingsStore);
    ctx->setContextProperty(QStringLiteral("otaStore"), otaStore);
    ctx->setContextProperty(QStringLiteral("usbStore"), usbStore);
    ctx->setContextProperty(QStringLiteral("speedLimitStore"), speedLimitStore);
    ctx->setContextProperty(QStringLiteral("autoStandbyStore"), autoStandbyStore);
    ctx->setContextProperty(QStringLiteral("scooterStore"), scooterStore);
    ctx->setContextProperty(QStringLiteral("cbBatteryStore"), cbBatteryStore);
    ctx->setContextProperty(QStringLiteral("auxBatteryStore"), auxBatteryStore);
    ctx->setContextProperty(QStringLiteral("themeStore"), themeStore);
    ctx->setContextProperty(QStringLiteral("screenStore"), screenStore);
    ctx->setContextProperty(QStringLiteral("menuStore"), menuStore);
    ctx->setContextProperty(QStringLiteral("hopOnStore"), hopOnStore);
    ctx->setContextProperty(QStringLiteral("keycardStore"), keycardStore);
    ctx->setContextProperty(QStringLiteral("tripStore"), tripStore);
    ctx->setContextProperty(QStringLiteral("shutdownStore"), shutdownStore);
    ctx->setContextProperty(QStringLiteral("localeStore"), localeStore);
    ctx->setContextProperty(QStringLiteral("shortcutMenuStore"), shortcutMenuStore);
    ctx->setContextProperty(QStringLiteral("translations"), m_translations);
    ctx->setContextProperty(QStringLiteral("settingsService"), m_settingsService);
    ctx->setContextProperty(QStringLiteral("bootThemeService"), m_bootThemeService);
    ctx->setContextProperty(QStringLiteral("navigationService"), m_navigationService);

    // New context properties
    ctx->setContextProperty(QStringLiteral("connectionStore"), connectionStore);
    ctx->setContextProperty(QStringLiteral("dashboardStore"), dashboardStore);
    ctx->setContextProperty(QStringLiteral("toastService"), m_toastService);
    ctx->setContextProperty(QStringLiteral("notificationService"), m_notificationService);
    ctx->setContextProperty(QStringLiteral("mapService"), m_mapService);
    ctx->setContextProperty(QStringLiteral("rideGroupService"), m_rideGroupService);
    ctx->setContextProperty(QStringLiteral("inputHandler"), m_inputHandler);
    ctx->setContextProperty(QStringLiteral("navAvailabilityService"), m_navAvailability);
    ctx->setContextProperty(QStringLiteral("savedLocationsStore"), savedLocationsStore);
    ctx->setContextProperty(QStringLiteral("recentDestinationsStore"), recentDestinationsStore);
    ctx->setContextProperty(QStringLiteral("serialNumberService"), m_serialNumberService);
    ctx->setContextProperty(QStringLiteral("addressDatabase"), m_addressDatabaseService);
    ctx->setContextProperty(QStringLiteral("roadInfoService"), m_roadInfoService);
    ctx->setContextProperty(QStringLiteral("mapDownloadService"), m_mapDownloadService);
    ctx->setContextProperty(QStringLiteral("umsLogStore"), umsLogStore);
    ctx->setContextProperty(QStringLiteral("systemInfoService"), m_systemInfoService);
    ctx->setContextProperty(QStringLiteral("tripHistoryService"), m_tripHistoryService);
    ctx->setContextProperty(QStringLiteral("doctorService"), m_doctorService);
    ctx->setContextProperty(QStringLiteral("odometerMilestoneService"), m_odometerMilestoneService);
    ctx->setContextProperty(QStringLiteral("faultsStore"), faultsStore);
    ctx->setContextProperty(QStringLiteral("updateChannelService"), m_updateChannelService);
    ctx->setContextProperty(QStringLiteral("cloudPairingService"), m_cloudPairingService);

    // Simulator service (created in sim mode, null otherwise)
    if (m_simulatorMode) {
        // Seed only into the in-memory repository. Against a real Redis the
        // same call would overwrite whatever the vehicle or the services on
        // that instance had already put there, so it becomes a button in the
        // panel instead of something launching the app does to you.
        m_simulatorService = new SimulatorService(repo, m_navigationService,
                                                  screenStore, m_settingsService,
                                                  m_inMemoryBackend, this);
        ctx->setContextProperty(QStringLiteral("simulator"), m_simulatorService);
        // The panel writes into whatever backs it, so it says what that is.
        ctx->setContextProperty(QStringLiteral("simulatorBackend"), m_backendDescription);
        ctx->setContextProperty(QStringLiteral("simulatorSeeded"), m_inMemoryBackend);
        ctx->setContextProperty(QStringLiteral("simulatorMode"), true);
        setupSimulatorAutoDrive();
    } else {
        ctx->setContextProperty(QStringLiteral("simulator"), nullptr);
        ctx->setContextProperty(QStringLiteral("simulatorMode"), false);
    }

    // Store references for lifecycle management
    m_stores = {engineStore, vehicleStore, battery0Store, battery1Store,
                gpsStore, motionStore, bluetoothStore, internetStore, modemStore, smsStore, navigationStore,
                settingsStore, otaStore, usbStore, speedLimitStore,
                autoStandbyStore, scooterStore, cbBatteryStore, auxBatteryStore, dashboardStore,
                screenStore, keycardStore, tripStore};

    BOOT_MARK("services wired");

    seedFromPrefetch("before stores start");

    // Start all syncable stores (registers their channels with the repo)
    for (auto *store : m_stores) {
        if (auto *syncable = qobject_cast<SyncableStore*>(store)) {
            syncable->start();
        }
    }
    BOOT_MARK("stores started");

    for (const QString &channel : BootChannels::extraPollChannels())
        repo->registerPollChannel(channel, 30000);

    // Fallback for a link that came up too late for the prefetch: a
    // synchronous fill capped at 300ms, anything missed falls through to the
    // worker's poll loop. No-op for the in-memory repo (sim mode).
    if (auto *redisRepo = qobject_cast<RedisMdbRepository*>(repo)) {
        if (!redisRepo->isDataSeeded())
            redisRepo->prewarmCache(300);
    }
    m_soundCueService->arm();
    BOOT_MARK("redis prewarm done");

    // Start the Redis worker thread (after all channels are registered)
    if (auto *redisRepo = qobject_cast<RedisMdbRepository*>(repo)) {
        redisRepo->startWorker();
    }
    BOOT_MARK("redis worker started");

    // Debug: log battery store state after initial sync
    qDebug() << "Battery0 after start: present=" << battery0Store->present()
             << "state=" << battery0Store->batteryState()
             << "charge=" << battery0Store->charge();
    qDebug() << "Battery1 after start: present=" << battery1Store->present()
             << "state=" << battery1Store->batteryState()
             << "charge=" << battery1Store->charge();

    auto publishIdentity = [repo, this]() {
        if (m_serialNumberService->available()) {
            repo->set(QStringLiteral("dashboard"), QStringLiteral("serial-number"),
                      m_serialNumberService->serialNumber());
        }
        if (m_mapDownloadService)
            m_mapDownloadService->publishToRedis();
    };
    connect(repo, &MdbRepository::connectionStateChanged, this, [publishIdentity, this](bool connected) {
        if (connected)
            publishIdentity();
        else
            m_readyPublished = false;
        evaluateReadyGate(connected ? "connected" : "disconnected");
    });
    connect(repo, &MdbRepository::dataSeeded, this, [this]() { evaluateReadyGate("data seeded"); });
    publishIdentity();
    // The worker may already be connected before this handler was attached;
    // evaluate once here so the link edge is not missed.
    evaluateReadyGate("stores created");

    qDebug() << "All stores created and started (M5: menu, settings, translations, auto-theme, toast, map, nav-availability, saved-locations, serial-number)";
}

void Application::reloadMapServices()
{
    // Each reload is idempotent: MapService/RoadInfoService early-return when the
    // path is unchanged, and AddressDatabaseService skips a rebuild already in
    // flight — so this is safe to call from both the file watcher and the
    // availability edge, including the re-entrant watcher->recheck() case.
    if (m_mapService)
        m_mapService->reloadMbtiles();
    if (m_roadInfoService)
        m_roadInfoService->reloadMbtiles();
    // The initial scene graph must own startup until its first frame. Before
    // that point, reload the lightweight map readers but leave the allocation-
    // heavy address sidecar build deferred to startAddressDatabase().
    if (m_addressDatabaseStarted && m_addressDatabaseService)
        m_addressDatabaseService->initialize();
}

void Application::maybeCheckForMapUpdates()
{
    if (!m_settingsStore || !m_internetStore || !m_mapDownloadService)
        return;
    if (!m_settingsStore->mapCheckForUpdates())
        return;
    if (m_internetStore->modemState() != static_cast<int>(ScootEnums::ModemState::Connected))
        return;
    if (!m_mapDownloadService->hasMapsInstalled())
        return;
    if (!m_mapDownloadService->shouldCheckForUpdates())
        return;

    qDebug() << "Auto-checking for map updates (weekly)";
    m_mapDownloadService->checkForUpdatesNow();
}

void Application::maybeAutoDownloadMaps()
{
    if (!m_settingsStore || !m_gpsStore || !m_vehicleStore || !m_mapDownloadService)
        return;
    if (!m_settingsStore->mapAutoDownload())
        return;
    if (!m_mapDownloadService->updateAvailable())
        return;
    if (m_mapDownloadService->status() != static_cast<int>(ScootEnums::MapDownloadStatus::Idle))
        return;

    auto state = static_cast<ScootEnums::VehicleState>(m_vehicleStore->state());
    if (state != ScootEnums::VehicleState::Parked
        && state != ScootEnums::VehicleState::StandBy
        && state != ScootEnums::VehicleState::ReadyToDrive)
        return;

    qDebug() << "Auto-downloading map update, vehicle state" << m_vehicleStore->state();
    m_mapDownloadService->startDownload(m_gpsStore->latitude(), m_gpsStore->longitude(), true, true);
}

void Application::registerContextProperties(QQmlApplicationEngine &engine)
{
    auto *ctx = engine.rootContext();
    ctx->setContextProperty(QStringLiteral("appWidth"), EnvConfig::resolution().width());
    ctx->setContextProperty(QStringLiteral("appHeight"), EnvConfig::resolution().height());
    ctx->setContextProperty(QStringLiteral("scaleFactor"), EnvConfig::scaleFactor());
    ctx->setContextProperty(QStringLiteral("hideUsbWarning"), EnvConfig::hideUsbWarning());
    ctx->setContextProperty(QStringLiteral("bootWipe"), m_bootWipe);

    m_bootGate = new BootGate(this);
    connect(m_bootGate, &BootGate::clusterWarmChanged, this, [this]() {
        BOOT_MARK("cluster warm");
        if (m_clusterWarmFallback)
            m_clusterWarmFallback->stop();
        startAddressDatabase();
        evaluateReadyGate("cluster warm");
    });
    ctx->setContextProperty(QStringLiteral("bootGate"), m_bootGate);
}

void Application::seedFromPrefetch(const char *where)
{
    if (!m_prefetch || m_prefetchConsumed)
        return;
    if (!m_prefetch->waitFinished(0))
        return;
    m_prefetchConsumed = true;
    auto *redisRepo = qobject_cast<RedisMdbRepository *>(m_repository.get());
    if (!redisRepo || !m_prefetch->succeeded()) {
        qDebug().noquote() << "prefetch: no result at" << where;
        return;
    }
    const int inserted = redisRepo->seedCache(m_prefetch->take(), true);
    qDebug().noquote() << QStringLiteral("prefetch: seeded %1 channels at %2 (fetched at +%3ms%4)")
        .arg(inserted).arg(QLatin1String(where)).arg(m_prefetch->finishedAtMs())
        .arg(m_prefetch->usedBackup() ? QStringLiteral(", backup") : QString());
}

void Application::uiPresented()
{
    if (m_uiPresented)
        return;
    m_uiPresented = true;

    fadeInOverlay();

    // The address sidecar waits for the cluster (see startAddressDatabase) so
    // the two allocation-heavy phases do not overlap; the fallback covers a
    // cluster that never reports, which must not hold the sidecar.
    m_bootGate->requestWarmCluster();
    if (!m_bootGate->clusterWarm()) {
        m_clusterWarmFallback = new QTimer(this);
        m_clusterWarmFallback->setSingleShot(true);
        connect(m_clusterWarmFallback, &QTimer::timeout, this, [this]() {
            qWarning() << "cluster warm-up did not report within 5s";
            startAddressDatabase();
        });
        m_clusterWarmFallback->start(5000);
    }

    evaluateReadyGate("first frame");
}

void Application::startAddressDatabase()
{
    if (m_addressDatabaseStarted)
        return;
    m_addressDatabaseStarted = true;
    // Keep the sidecar loader off the EGLFS scene-graph setup. On the DBC,
    // overlapping the two allocation-heavy phases intermittently corrupts
    // glibc's heap; queuing guarantees a complete frame has been rendered.
    QTimer::singleShot(0, m_addressDatabaseService, [this]() {
        if (m_pendingRegionalMapPath.isEmpty())
            m_addressDatabaseService->initialize();
        else
            m_addressDatabaseService->setRegionalMbtilesPath(m_pendingRegionalMapPath);
    });
}

void Application::evaluateReadyGate(const char *edge)
{
    auto *repo = m_repository.get();
    const bool link = repo->isConnected();
    const bool data = repo->isDataSeeded();
    const bool cluster = m_bootGate && m_bootGate->clusterWarm();
    qDebug().noquote() << QStringLiteral("ready gate (%1): link=%2 data=%3 frame=%4 cluster=%5")
        .arg(QLatin1String(edge)).arg(link).arg(data).arg(m_uiPresented).arg(cluster);
    // The link is the only condition: vehicle-service turns the kickstand-up
    // event into ready-to-drive on this flag, and the ECU throttles nothing
    // until that happens. Holding it for frame and cluster made drive mode
    // wait on the dashboard's boot; the boot conditions stay in the log only.
    if (!link || m_readyPublished)
        return;
    m_readyPublished = true;
    publishDashboardReady();
}

void Application::publishDashboardReady()
{
    auto *repo = m_repository.get();
#ifdef Q_OS_LINUX
    struct timespec ts = {};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    const qint64 monotonicMs = qint64(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
    repo->set(QStringLiteral("dashboard"), QStringLiteral("ready-at-ms"),
              QString::number(monotonicMs), false);
#endif
    BOOT_MARK("dashboard ready published");
    repo->dashboardReady();
#ifdef Q_OS_LINUX
    if (!m_sdNotified) {
        m_sdNotified = true;
        BOOT_MARK("sd_notify READY=1");
        sdNotifyReady();
    }
#endif
}

void Application::fadeInOverlay()
{
#ifdef Q_OS_LINUX
    auto stopBootAnimation = []() {
        QProcess::startDetached(QStringLiteral("systemctl"),
                                 {QStringLiteral("stop"), QStringLiteral("boot-animation.service")});
        qDebug() << "Boot animation stop requested";
    };

    const bool overlay = qEnvironmentVariable("QT_QPA_EGLFS_INTEGRATION") == QLatin1String("eglfs_fbdev")
        && QFile::exists(QStringLiteral("/sys/class/graphics/fb1/overlay_alpha"));

    // The player gets a bounded chance to reach an exit point on its own.
    // Whatever it does, the reveal below runs and the stop cleans up after it.
    auto *handover = new BootHandover(this);
    connect(handover, &BootHandover::finished, this, [this, overlay, stopBootAnimation](bool exited) {
        qDebug() << "Boot animation handover, player exited:" << exited;
        if (!overlay) {
            stopBootAnimation();
            return;
        }
        auto revealed = [stopBootAnimation](bool visible) {
            if (visible) {
                stopBootAnimation();
            } else {
                qCritical() << "Cannot reveal dashboard overlay; restarting the display application";
                QCoreApplication::exit(1);
            }
        };
        if (m_bootWipe->available()) {
            qDebug() << "Starting boot wipe";
            connect(m_bootWipe, &BootWipe::finished, this, revealed);
            m_bootWipe->start();
            return;
        }
        qDebug() << "Starting live boot crossfade";
        auto *transition = new BootTransition(this);
        connect(transition, &BootTransition::finished, this, revealed);
        transition->start();
    });
    handover->start();
#endif
}

void Application::setupSimulatorAutoDrive()
{
    const int route = qEnvironmentVariable("SCOOTUI_SIM_ROUTE").toInt();
    if (route <= 0)
        return;

    // Drives a saved route on startup so navigation and turn behaviour can be
    // watched without clicking through the simulator panel. Both delays wait
    // for the services behind the route, not for anything on screen.
    const double speed = qEnvironmentVariable("SCOOTUI_SIM_AUTODRIVE").toDouble();
    QTimer::singleShot(3000, this, [this, route, speed] {
        if (!m_simulatorService)
            return;
        if (m_settingsService)
            m_settingsService->updateMode(QStringLiteral("navigation"));
        const double timeScale = qEnvironmentVariable("SCOOTUI_SIM_TIMESCALE").toDouble();
        if (timeScale > 0)
            m_simulatorService->setAutoDriveTimeScale(timeScale);
        m_simulatorService->setVehicleState(QStringLiteral("ready-to-drive"));
        m_simulatorService->loadTestRoute(route);
        if (speed > 0) {
            QTimer::singleShot(2000, this, [this, speed] {
                if (m_simulatorService)
                    m_simulatorService->startAutoDrive(speed);
            });
        }
    });
}

void Application::setupMapCommandChannel()
{
    if (!m_mapDownloadService || !m_repository)
        return;

    // Map updates could only be started by a human in the settings menu, which
    // made the whole path untestable without standing at the vehicle and
    // impossible to drive from a fleet tool. Commands arrive on the
    // scootui:command channel:
    //
    //   redis-cli publish scootui:command map-check
    //   redis-cli publish scootui:command map-download
    //   redis-cli publish scootui:command map-cancel
    //   redis-cli publish scootui:command map-reload
    //
    m_mapCommandSubscriptionId = m_repository->subscribe(
        QStringLiteral("scootui:command"),
        [this](const QString &, const QString &msg) {
        const QString cmd = msg.trimmed();
        if (cmd == QLatin1String("map-check")) {
            qInfo() << "Map: check requested over scootui:command";
            QMetaObject::invokeMethod(m_mapDownloadService,
                                      &MapDownloadService::checkForUpdatesNow,
                                      Qt::QueuedConnection);
        } else if (cmd == QLatin1String("map-download")) {
            qInfo() << "Map: download requested over scootui:command";
            QMetaObject::invokeMethod(this, [this] {
                double lat = 0.0, lng = 0.0;
                if (m_gpsStore && m_gpsStore->latitude() != 0.0) {
                    lat = m_gpsStore->latitude();
                    lng = m_gpsStore->longitude();
                }
                m_mapDownloadService->startDownload(lat, lng, true, true);
            }, Qt::QueuedConnection);
        } else if (cmd == QLatin1String("map-cancel")) {
            qInfo() << "Map: cancel requested over scootui:command";
            QMetaObject::invokeMethod(m_mapDownloadService,
                                      &MapDownloadService::cancel,
                                      Qt::QueuedConnection);
        } else if (cmd == QLatin1String("map-reload")) {
            // Swapping map.mbtiles by hand otherwise needs a service restart.
            qInfo() << "Map: reloading mbtiles over scootui:command";
            if (m_mapService) {
                QMetaObject::invokeMethod(m_mapService,
                                          &MapService::reloadMbtiles,
                                          Qt::QueuedConnection);
            }
        } else if (!cmd.isEmpty()) {
            qWarning() << "Map: unknown scootui:command" << cmd;
        }
    });

    // The service only reported progress to the screen, so a check that ran
    // while nobody was looking left no trace. Mirror the interesting
    // transitions to the journal.
    static const char *kStatusNames[] = {
        "idle", "checking-updates", "locating", "downloading",
        "installing", "done", "error"
    };
    connect(m_mapDownloadService, &MapDownloadService::statusChanged, this, [this] {
        const int s = m_mapDownloadService->status();
        const char *name = (s >= 0 && s < int(std::size(kStatusNames)))
            ? kStatusNames[s] : "unknown";
        qInfo().nospace() << "Map: status " << name
                          << " region=" << m_mapDownloadService->regionName();
    });
    connect(m_mapDownloadService, &MapDownloadService::updateCheckCompleted, this,
            [](MapDownloadService::UpdateCheckResult result) {
        qInfo() << "Map: update check finished:" << result;
    });
    connect(m_mapDownloadService, &MapDownloadService::downloadComplete, this, [this] {
        qInfo() << "Map: download complete, region" << m_mapDownloadService->regionName();
    });
    connect(m_mapDownloadService, &MapDownloadService::errorMessageChanged, this, [this] {
        const QString err = m_mapDownloadService->errorMessage();
        if (!err.isEmpty())
            qWarning() << "Map: error:" << err;
    });
}

void Application::setupScreenshotWatcher()
{
    const QString dir = qEnvironmentVariable("SCOOTUI_SCREENSHOT_DIR");
    if (dir.isEmpty())
        return;

    QDir().mkpath(dir);
    auto *watcher = new QFileSystemWatcher(this);
    if (!watcher->addPath(dir)) {
        qWarning() << "Screenshot watcher: cannot watch" << dir;
        return;
    }

    connect(watcher, &QFileSystemWatcher::directoryChanged, this, [this, dir](const QString &) {
        const QString request = dir + QStringLiteral("/request");
        if (!QFile::exists(request))
            return;
        QFile::remove(request);

        QQuickWindow *window = nullptr;
        const auto windows = QGuiApplication::topLevelWindows();
        for (auto *w : windows) {
            auto *qw = qobject_cast<QQuickWindow*>(w);
            if (qw && qw->title() == QLatin1String("ScootUI")) {
                window = qw;
                break;
            }
        }
        if (!window) {
            qWarning() << "Screenshot watcher: no dashboard window";
            return;
        }

        const QImage img = window->grabWindow();
        const QString path = dir + QStringLiteral("/shot-")
            + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"))
            + QStringLiteral(".png");
        if (img.save(path))
            qDebug() << "Screenshot saved to" << path;
        else
            qWarning() << "Screenshot: failed to save" << path;
    });

    qDebug() << "Screenshot watcher active on" << dir << "(touch 'request' to grab)";
}

void Application::setupSignalHandlers()
{
#ifdef Q_OS_LINUX
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, s_sigTermFd) == 0) {
        m_sigTermNotifier = new QSocketNotifier(s_sigTermFd[1],
                                                 QSocketNotifier::Read, this);
        connect(m_sigTermNotifier, &QSocketNotifier::activated, this, [this]() {
            char tmp;
            const ssize_t bytesRead = ::read(s_sigTermFd[1], &tmp, sizeof(tmp));
            (void)bytesRead;
            qDebug() << "SIGTERM received";
            if (m_shutdownStore) {
                m_shutdownStore->forceBlackout();
            }
            // The forced-blackout fade is 600ms. Quit one frame later so
            // teardown fits inside systemd's 3s stop timeout and leaves time
            // for the DBC to halt before vehicle-service cuts power at 4s.
            QTimer::singleShot(700, &QCoreApplication::quit);
        });

        struct sigaction sa;
        sa.sa_handler = sigTermHandler;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = 0;
        sigaction(SIGTERM, &sa, nullptr);

        qDebug() << "SIGTERM handler installed";
    }
#endif
}

// BootTimer's Q_OBJECT class is defined inline above; AUTOMOC needs
// this include to pick it up from the .cpp.
#include "Application.moc"
