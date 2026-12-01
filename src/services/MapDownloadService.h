#pragma once

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QFile>
#include <QCryptographicHash>
#include <QFutureWatcher>
#include <QThreadPool>
#include <QVariantMap>
#include <functional>
#include "models/Enums.h"
#include "models/MapMetadata.h"
#include "utils/ZstdDecompressor.h"
#include "utils/HDiffPatcher.h"
#include "utils/MapDeltaPatcher.h"

class MdbRepository;

class MapDownloadService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int status READ status NOTIFY statusChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString regionName READ regionName NOTIFY regionNameChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY updateAvailableChanged)
    // Per-set flags so the setup screen offers only the side that changed.
    Q_PROPERTY(bool displayUpdateAvailable READ displayUpdateAvailable NOTIFY updateTargetsChanged)
    Q_PROPERTY(bool routingUpdateAvailable READ routingUpdateAvailable NOTIFY updateTargetsChanged)
    Q_PROPERTY(qint64 downloadedBytes READ downloadedBytes NOTIFY progressChanged)
    Q_PROPERTY(qint64 totalBytes READ totalBytes NOTIFY progressChanged)
    Q_PROPERTY(bool hasPartialDisplayDownload READ hasPartialDisplayDownload NOTIFY partialStateChanged)
    Q_PROPERTY(bool hasPartialRoutingDownload READ hasPartialRoutingDownload NOTIFY partialStateChanged)
    Q_PROPERTY(qint64 estimatedDisplayBytes READ estimatedDisplayBytes NOTIFY estimatesChanged)
    Q_PROPERTY(qint64 estimatedRoutingBytes READ estimatedRoutingBytes NOTIFY estimatesChanged)
    // What is installed, keyed exactly as the `maps` Redis hash is, so the
    // info screen and MDB-side consumers cannot show different things.
    Q_PROPERTY(QVariantMap mapInfo READ collectMapState NOTIFY mapInfoChanged)

public:
    struct DeltaChoice {
        QString url, digest, baseDigest, baseVersion;
        qint64 size = 0;
    };

    enum class UpdateCheckResult { UpToDate, UpdateAvailable, Failed, Unavailable, Cancelled };
    Q_ENUM(UpdateCheckResult)

    bool canCheckForUpdates() const {
        return !m_checkInProgress && (m_status == ScootEnums::MapDownloadStatus::Idle
                                     || m_status == ScootEnums::MapDownloadStatus::Error);
    }

    // repo may be null (desktop builds without a repository). When it is set,
    // every change to the on-disk metadata is mirrored into the `maps` hash so
    // MDB-side consumers can read what is installed without touching the DBC.
    explicit MapDownloadService(MdbRepository *repo = nullptr, QObject *parent = nullptr,
                                const QString &storageDirectory = {});

    int status() const { return static_cast<int>(m_status); }
    double progress() const { return m_progress; }
    QString regionName() const { return m_regionName; }
    QString errorMessage() const { return m_errorMessage; }
    bool updateAvailable() const { return m_updateAvailable; }
    bool displayUpdateAvailable() const { return m_metadata.displayUpdateAvailable; }
    bool routingUpdateAvailable() const { return m_metadata.routingUpdateAvailable; }
    qint64 downloadedBytes() const { return m_downloadedBytes; }
    qint64 totalBytes() const { return m_totalBytes; }
    bool hasPartialDisplayDownload() const;
    bool hasPartialRoutingDownload() const;
    qint64 estimatedDisplayBytes() const { return m_estimatedDisplayBytes; }
    qint64 estimatedRoutingBytes() const { return m_estimatedRoutingBytes; }

    Q_INVOKABLE void resolveRegion(double lat, double lng);
    Q_INVOKABLE void startDownload(double lat, double lng, bool needsDisplay, bool needsRouting);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void checkForUpdates();
    // Same, but resolves the region from a GPS fix first when it isn't known
    // yet. Maps installed by the flasher come with no metadata at all, so
    // without this an update check has nothing to look up in the manifest.
    Q_INVOKABLE void checkForUpdatesAt(double lat, double lng);
    // Check using whatever the service can work out on its own: the known
    // region, else a digest match, else the position provider's fix.
    Q_INVOKABLE void checkForUpdatesNow();

    // Supplies a GPS fix when one is available. Returns false when there is
    // none, in which case the check falls back to identifying the region by
    // tile digest.
    void setPositionProvider(std::function<bool(double &, double &)> fn) {
        m_positionProvider = std::move(fn);
    }

    // Files on disk, not bookkeeping: maps installed by the flasher are just as
    // installed as ones this service downloaded.
    bool hasMapsInstalled() const;
    bool hasRoutingTilesInstalled() const;
    bool hasResolvedRegion() const { return !m_resolvedSlug.isEmpty(); }
    // Re-read /data/maps/metadata.json. The constructor runs before /data is
    // mounted, so its read always comes back empty; call this once the
    // partition is available. No-op while a download or check is in flight.
    void reloadMetadata();
    // ISO-8601 UTC, empty when this vehicle has never completed a check.
    QString lastUpdateCheck() const { return m_metadata.lastUpdateCheck; }
    bool shouldCheckForUpdates() const;

    // Re-publish the `maps` hash. Called on every Redis reconnect, because the
    // MDB's valkey keeps nothing across a reboot and the dashboard is the only
    // thing that can restate what is installed.
    void publishToRedis();

    // The installed-map facts, keyed as the `maps` hash fields are. Absent
    // fields are simply missing from the map rather than present and empty.
    QVariantMap collectMapState() const;

signals:
    void statusChanged();
    void progressChanged();
    void regionNameChanged();
    void errorMessageChanged();
    void updateAvailableChanged();
    void updateTargetsChanged();
    void partialStateChanged();
    void estimatesChanged();
    void downloadComplete();
    // Rejected busy requests produce no completion for the running check.
    void updateCheckCompleted(MapDownloadService::UpdateCheckResult result);
    void mapInfoChanged();

private:
    friend class MapDownloadServiceTest;
    void setStatus(ScootEnums::MapDownloadStatus s);
    void setError(const QString &msg);
    void finishUpdateCheck(UpdateCheckResult result);

    // Save metadata.json and mirror it into Redis. Every mutation of
    // m_metadata goes through here: a save that skips the publish leaves the
    // hash describing tiles that are no longer installed.
    void persistMetadata();

    // Pipeline stages
    void doResolveSlug(double lat, double lng);
    void fetchEstimates();
    void doFetchReleases(bool needsDisplay, bool needsRouting);
    void doDownloadFile(const QString &url, const QString &destPath, const QString &digest,
                        qint64 expectedSize, bool isDisplay);
    void doVerify(const QString &filePath, const QString &expectedDigest,
                  const QString &destPath, bool isDisplay);
    void doInstall(const QString &tempPath, const QString &destPath, bool isDisplay,
                   const QString &digest = {});
    // Decompression of a routing archive, off the GUI thread. The output is
    // verified against the uncompressed digest before installation.
    void startDecompressInstall(const QString &compressedPath, const QString &destPath);
    void startDeltaInstall(const QString &patchPath, const QString &destPath);
    void startMapDeltaInstall(const QString &patchPath, const QString &destPath);
    void startDisplayDownload();
    bool isDeltaPart(bool isDisplay, const QString &path) const;
    // Removes every part of one side except those the current asset would
    // resume; all of them once that side is done.
    void pruneStaleParts(bool isDisplay);
    void fallbackDelta(bool isDisplay, const QString &reason);
    // Tail of doInstall: the atomic rename plus the metadata bookkeeping that
    // follows it. Always runs on the thread that owns this object.
    void finishInstall(const QString &installSource, const QString &destPath, bool isDisplay,
                       const QString &digest);
    // Picks the compressed or the plain transfer and drops the other path's
    // leftover .part. Both places that begin the routing download go through here.
    void startRoutingDownload();
    void doFinishAll();

    void fetchTilesManifest(std::function<void(const QJsonObject &)> callback);

    // Removes worker scratch left by an interrupted process. Only safe while
    // no operation is running.
    void sweepStaleScratch();
    void computeMissingDigests();
    // Record map files that are on disk but absent from metadata.json, so their
    // digests get computed and later update checks have something to compare.
    void adoptInstalledMaps();
    // Identify the installed region by matching our digests against every
    // region in the manifest. Works whenever the installed tiles are still the
    // published ones, which is the case right after provisioning.
    bool adoptRegionFromManifest(const QJsonObject &manifest);

    // Helpers
    QString displayNameForSlug(const QString &slug) const;
    QString mapsDir() const;
    QString downloadDir() const;
    QString displayPartPath() const;
    QString routingPartPath() const;
    QString routingCompressedPartPath() const;
    QString routingDeltaPartPath() const;
    QString displayDeltaPartPath() const;
    QString displayDestPath() const;
    QString routingDestPath() const;
    bool hasEnoughDiskSpace(qint64 needed) const;
    void seedEstimatesFromMetadata();
    bool isCurrentOperation(quint64 generation) const {
        return generation == m_operationGeneration && !m_cancelled;
    }

    QString m_storageDirectory;
    QString m_metadataPath;
    MdbRepository *m_repo = nullptr;
    QNetworkAccessManager *m_nam;
    QNetworkReply *m_currentReply = nullptr;
    QFile *m_currentFile = nullptr;
    bool m_cancelled = false;
    // Incremented for every accepted operation and cancellation. Async
    // callbacks capture their generation and cannot mutate a later operation.
    quint64 m_operationGeneration = 0;
    // Set while an update check is waiting on region resolution to finish.
    bool m_pendingUpdateCheck = false;
    bool m_checkInProgress = false;
    std::function<bool(double &, double &)> m_positionProvider;
    // Non-null only while a routing archive is being decompressed on a worker
    // thread. cancel() uses it to ask that worker to stop.
    QFutureWatcher<ZstdDecompressor::Outcome> *m_decompressWatcher = nullptr;
    QFutureWatcher<HDiffPatcher::Outcome> *m_deltaWatcher = nullptr;
    QFutureWatcher<MapDeltaPatcher::Outcome> *m_mapDeltaWatcher = nullptr;
    // Owned so the low CPU priority of a delta rebuild stays on its own thread.
    QThreadPool m_patchPool;

    ScootEnums::MapDownloadStatus m_status = ScootEnums::MapDownloadStatus::Idle;
    double m_progress = 0.0;
    QString m_regionName;
    QString m_errorMessage;
    bool m_updateAvailable = false;
    qint64 m_downloadedBytes = 0;
    qint64 m_totalBytes = 0;
    // Sum of fully-installed file sizes in the current download session.
    // Carried across files so multi-pack downloads don't reset to 0% mid-way.
    qint64 m_completedBytes = 0;
    qint64 m_estimatedDisplayBytes = 0;
    qint64 m_estimatedRoutingBytes = 0;

    // Current download state
    QString m_resolvedSlug;
    MapMetadata m_metadata;

    // Track what's been requested and what's done
    bool m_needsDisplay = false;
    bool m_needsRouting = false;
    bool m_displayDone = false;
    bool m_routingDone = false;

    // GitHub release info
    struct AssetInfo {
        // Always the uncompressed artifact: what ends up on disk.
        QString url;
        QString digest;
        QString version;
        qint64 size = 0;
        // Set only when the manifest offers a compressed variant in a codec
        // this build understands. When set, the download fetches these and
        // decompresses to `size` bytes at install time.
        QString compressedUrl;
        QString compressedDigest;
        qint64 compressedSize = 0;
        QString deltaUrl;
        QString deltaDigest;
        QString deltaBaseDigest;
        QString deltaBaseVersion;
        qint64 deltaSize = 0;

        bool useDelta() const { return !deltaUrl.isEmpty(); }
        void clearDelta() { deltaUrl.clear(); deltaDigest.clear(); deltaBaseDigest.clear();
                            deltaBaseVersion.clear(); deltaSize = 0; }
        void applyDelta(const DeltaChoice &c) {
            deltaUrl = c.url; deltaDigest = c.digest; deltaBaseDigest = c.baseDigest;
            deltaBaseVersion = c.baseVersion; deltaSize = c.size;
        }
        bool useCompressed() const { return !compressedUrl.isEmpty(); }
    };
    AssetInfo m_displayAsset;
    AssetInfo m_routingAsset;

    // sha256 of a compressed routing archive that arrived intact and still
    // would not decode. Set for the rest of the session so doFetchReleases()
    // can decline the same artifact when the manifest offers it again; a newly
    // published one has a different digest and is tried normally.
    QString m_rejectedCompressedDigest;
    QString m_rejectedDeltaDigest;

    bool m_hashingDisplay = false;
    bool m_hashingRouting = false;
};
