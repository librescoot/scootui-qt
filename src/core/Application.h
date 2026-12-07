#pragma once

#include <QObject>
#include <QQmlApplicationEngine>
#include <memory>

class MdbRepository;
class GpsStore;
class VehicleStore;
class SettingsStore;
class InternetStore;
class AutoThemeService;
class SettingsService;
class BootThemeService;
class NavigationService;
class Translations;
class InputHandler;
class ShutdownStore;
class QSocketNotifier;
class ToastService;
class NotificationService;
class SoundCueService;
class MapService;
class RideGroupService;
class LowTemperatureMonitor;
class LowSocMonitor;
class OtaMonitor;
class BluetoothHealthMonitor;
class HandlebarLockMonitor;
class BackupBatteryMonitor;
class ChargingSystemMonitor;
class NavigationAvailabilityService;
class SavedLocationsService;
class RecentDestinationsService;
class SerialNumberService;
class AddressDatabaseService;
class SystemInfoService;
class TripHistoryService;
class DoctorService;
class SimulatorService;
class MapDownloadService;
class UpdateChannelService;
class CloudPairingService;
class RoadInfoService;
class OdometerMilestoneService;
class DataPartition;
class HmiLatencyMonitor;
class QQuickWindow;

class BootPrefetch;
class AmbientLightProbe;
class BootGate;
class BootWipe;
class ScreenPreloader;
class QTimer;

class Application : public QObject
{
    Q_OBJECT

public:
    explicit Application(QObject *parent = nullptr);
    ~Application();

    bool initialize(QQmlApplicationEngine &engine);
    // Call once the first frame is actually on screen. Hands the display over
    // from boot-animation and, together with the Redis connect, gates the
    // systemd READY=1. Idempotent.
    void uiPresented();
    void observeWindow(QQuickWindow *window);
    // Drops the C++-owned QML components. Must run before the engine dies, and
    // never after. Idempotent.
    void releaseQmlComponents();
    void shutdownBackgroundWorkers();
    bool isSimulatorMode() const { return m_simulatorMode; }
    bool isInMemoryBackend() const { return m_inMemoryBackend; }

    void setBootPrefetch(BootPrefetch *prefetch) { m_prefetch = prefetch; }
    void setAmbientLightProbe(AmbientLightProbe *probe) { m_ambientLightProbe = probe; }
    // Insert-only, so calling it at several points is safe; the first call
    // that finds a result consumes it.
    void seedFromPrefetch(const char *where);
    void applyStartupTheme();

private:
    void fadeInOverlay();
    // dashboard[ready] is published as soon as the repository link is up, and
    // re-published after every reconnect: vehicle-service gates ready-to-drive
    // on it, so it must not wait for the UI to finish booting. The remaining
    // boot conditions (data seeded, frame, warm cluster) are logged alongside
    // for diagnostics but do not hold the publish back.
    void evaluateReadyGate(const char *edge);
    void publishDashboardReady();
    void startAddressDatabase();
    void createStores(QQmlApplicationEngine &engine);
    void registerContextProperties(QQmlApplicationEngine &engine);
    void setupSignalHandlers();
    // Dev aid, off unless SCOOTUI_SCREENSHOT_DIR is set: watches that directory
    // and grabs the dashboard window whenever a file named "request" appears
    // there. The DBC scans out through KMS, so /dev/fb0 shows the console
    // framebuffer rather than the panel and cannot be used to capture the UI.
    void setupScreenshotWatcher();
    void setupSimulatorAutoDrive();
    void setupMapCommandChannel();
    // Re-point the mbtiles-backed services at /data/maps/map.mbtiles. Safe to
    // call repeatedly (each service's reload is idempotent); driven by the
    // file watcher and by NavigationAvailabilityService::localMapsBecameAvailable
    // so a late /data mount recovers the map + road-info, not just the flag.
    void reloadMapServices();
    // Starts the map download only while parked/stand-by, so a mid-ride
    // update never triggers a large cellular download or a valhalla restart
    // during navigation. Self-gates on the auto-download setting, update
    // availability, download-service idle status, and vehicle state, so it's
    // safe to call opportunistically from multiple signals.
    void maybeAutoDownloadMaps();
    // Runs the periodic map update check when the setting, connectivity,
    // installed maps and cadence all allow it. Cheap and idempotent, so it is
    // safe to call from every signal that could make those conditions true.
    void maybeCheckForMapUpdates();

    std::unique_ptr<MdbRepository> m_repository;
    AutoThemeService *m_autoThemeService = nullptr;
    SettingsService *m_settingsService = nullptr;
    BootThemeService *m_bootThemeService = nullptr;
    NavigationService *m_navigationService = nullptr;
    Translations *m_translations = nullptr;
    InputHandler *m_inputHandler = nullptr;
    ShutdownStore *m_shutdownStore = nullptr;
    QSocketNotifier *m_sigTermNotifier = nullptr;
    ToastService *m_toastService = nullptr;
    NotificationService *m_notificationService = nullptr;
    SoundCueService *m_soundCueService = nullptr;
    MapService *m_mapService = nullptr;
    RideGroupService *m_rideGroupService = nullptr;
    LowTemperatureMonitor *m_lowTempMonitor = nullptr;
    LowSocMonitor *m_lowSocMonitor = nullptr;
    OtaMonitor *m_otaMonitor = nullptr;
    BluetoothHealthMonitor *m_bleHealthMonitor = nullptr;
    HandlebarLockMonitor *m_handlebarLockMonitor = nullptr;
    BackupBatteryMonitor *m_backupBatteryMonitor = nullptr;
    ChargingSystemMonitor *m_chargingSystemMonitor = nullptr;
    NavigationAvailabilityService *m_navAvailability = nullptr;
    SavedLocationsService *m_savedLocationsService = nullptr;
    RecentDestinationsService *m_recentDestinationsService = nullptr;
    SerialNumberService *m_serialNumberService = nullptr;
    AddressDatabaseService *m_addressDatabaseService = nullptr;
    SystemInfoService *m_systemInfoService = nullptr;
    TripHistoryService *m_tripHistoryService = nullptr;
    DoctorService *m_doctorService = nullptr;
    SimulatorService *m_simulatorService = nullptr;
    MapDownloadService *m_mapDownloadService = nullptr;
    UpdateChannelService *m_updateChannelService = nullptr;
    CloudPairingService *m_cloudPairingService = nullptr;
    RoadInfoService *m_roadInfoService = nullptr;
    OdometerMilestoneService *m_odometerMilestoneService = nullptr;
    DataPartition *m_dataPartition = nullptr;
    HmiLatencyMonitor *m_latencyMonitor = nullptr;
    // Stashed for maybeAutoDownloadMaps(), which needs to be reachable from
    // several connects (updateAvailableChanged, vehicleStore::stateChanged,
    // and the startup check) without duplicating its gating logic in each.
    GpsStore *m_gpsStore = nullptr;
    VehicleStore *m_vehicleStore = nullptr;
    SettingsStore *m_settingsStore = nullptr;
    InternetStore *m_internetStore = nullptr;
    bool m_simulatorMode = false;
    bool m_inMemoryBackend = false;
    BootPrefetch *m_prefetch = nullptr;
    AmbientLightProbe *m_ambientLightProbe = nullptr;
    bool m_prefetchConsumed = false;
    QString m_backendDescription;
    quint64 m_mapCommandSubscriptionId = 0;
    // "", "map-download" or "map-install": the hold last requested from vehicle-service.
    QString m_mapDownloadHold;
    QTimer *m_mapInstallHeartbeat = nullptr;
    BootGate *m_bootGate = nullptr;
    BootWipe *m_bootWipe = nullptr;
    ScreenPreloader *m_screenPreloader = nullptr;
    QTimer *m_clusterWarmFallback = nullptr;
    bool m_uiPresented = false;
    bool m_readyPublished = false;
    bool m_sdNotified = false;
    bool m_addressDatabaseStarted = false;
    QString m_pendingRegionalMapPath;
    QList<QObject*> m_stores;
};
