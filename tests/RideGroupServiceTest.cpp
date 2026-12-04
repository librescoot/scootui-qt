#include "services/RideGroupService.h"
#include "repositories/InMemoryMdbRepository.h"
#include "services/RideGroupJson.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <atomic>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QCryptographicHash>
#include <QUuid>
#include <QtTest>
#include <cmath>

namespace {
class Repository : public InMemoryMdbRepository {
public:
  Repository() { set("vehicle", "state", "parked"); }
  QList<QJsonObject> messages;
  void publish(const QString &channel, const QString &payload) override {
    if (channel == "ride-group:activity")
      messages.append(QJsonDocument::fromJson(payload.toUtf8()).object());
    InMemoryMdbRepository::publish(channel, payload);
  }
};
class DeferredRepository : public Repository {
public:
  struct Pending {
    QString channel, message;
    QDeadlineTimer deadline;
    std::function<bool()> permit;
  };
  QList<Pending> pending;
  void publishTransient(const QString &channel, const QString &message,
                        QDeadlineTimer deadline,
                        std::function<bool()> permit) override {
    pending.append({channel, message, deadline, std::move(permit)});
  }
  bool deliver(const Pending &p) {
    if (p.deadline.hasExpired() || !p.permit())
      return false;
    publish(p.channel, p.message);
    return true;
  }
};
class FaultJournal : public RideGroupJournal {
public:
  explicit FaultJournal(const QString &root) : RideGroupJournal(root, false) {}
  std::atomic<bool> fail{false};

protected:
  bool checkpoint(WriteStage) override { return !fail; }
};
bool safe(const QJsonValue &v, double low) {
  return v.isDouble() && v.toDouble() == std::floor(v.toDouble()) &&
         v.toDouble() >= low && v.toDouble() <= 9007199254740991.0;
}
bool uuidOrNull(const QJsonValue &v) {
  return v.isNull() || QUuid::fromString(v.toString()).toString(
                           QUuid::WithoutBraces) == v.toString();
}
// The local-stop state rules of the v2 protocol, as the adapters apply them.
bool localStopValid(const QJsonObject &m) {
  const QStringList keys = {"v", "type", "operation_id", "journal_revision",
                            "phase", "blocked", "expected_generation",
                            "committed_generation", "challenge"};
  if (m.size() != keys.size())
    return false;
  for (const auto &key : keys)
    if (!m.contains(key))
      return false;
  const auto op = m["operation_id"], expected = m["expected_generation"],
             committed = m["committed_generation"];
  const auto revision = m["journal_revision"].toDouble();
  if (m["v"] != 2 || m["type"] != "ride_group_local_stop" ||
      !m["blocked"].isBool() || !safe(m["journal_revision"], 0) ||
      !uuidOrNull(op) || m["challenge"].isNull() ||
      !uuidOrNull(m["challenge"]) ||
      !(expected.isNull() || safe(expected, 0)) ||
      !(committed.isNull() || safe(committed, 0)))
    return false;
  const bool blocked = m["blocked"].toBool();
  const bool advancing = !expected.isNull() && !committed.isNull() &&
                         committed.toDouble() > expected.toDouble();
  const auto phase = m["phase"].toString();
  if (phase == "idle")
    return !blocked && op.isNull() && expected.isNull() && committed.isNull() &&
           revision > 0;
  if (phase == "preparing")
    return blocked && !op.isNull() && expected.isNull() && committed.isNull() &&
           revision > 0;
  if (phase == "prepared")
    return blocked && !op.isNull() && !expected.isNull() &&
           committed.isNull() && revision > 0;
  if (phase == "confirmed")
    return blocked && !op.isNull() && advancing && revision > 0;
  if (phase == "uncertain")
    return blocked &&
           (revision > 0 ? committed.isNull() || advancing
                         : op.isNull() && expected.isNull() &&
                               committed.isNull());
  return false;
}
QString id(int n) {
  return QString("00000000-0000-4000-8000-%1").arg(n, 12, 10, QChar('0'));
}
void send(RideGroupService &service, QJsonObject value) {
  service.receive(
      "ride-group:control",
      QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact)));
}
void sendGrant(RideGroupService &service, Repository &repo, QJsonObject value) {
  service.setMapVisible(false);
  service.setMapVisible(true);
  for (auto i = repo.messages.crbegin(); i != repo.messages.crend(); ++i)
    if ((*i)["type"] == "ride_group_activity" && (*i)["active"].toBool()) {
      value["challenge"] = (*i)["challenge"];
      send(service, value);
      return;
    }
  QFAIL("active challenge missing");
}
QJsonObject lastState(const Repository &repo) {
  for (auto i = repo.messages.crbegin(); i != repo.messages.crend(); ++i)
    if (i->value("type") == "ride_group_local_stop")
      return *i;
  return {};
}
QJsonObject probe(QString adapter, int challenge) {
  return {{"v", 2},
          {"type", "ride_group_local_stop_probe"},
          {"adapter", adapter},
          {"challenge", id(challenge)}};
}
QJsonObject offer(QJsonObject state, QString adapter, int challenge,
                  int fence) {
  return {{"v", 2},
          {"type", "ride_group_local_stop_result"},
          {"adapter", adapter},
          {"operation_id", state["operation_id"]},
          {"journal_revision", state["journal_revision"]},
          {"challenge", id(challenge)},
          {"connection_nonce", id(80)},
          {"result", "offer"},
          {"expected_generation", fence},
          {"committed_generation", QJsonValue(QJsonValue::Null)}};
}
} // namespace
QJsonObject fixture(const QString &name) {
  QFile file(QFINDTESTDATA("data/ride-group/v2/") + name);
  if (!file.open(QIODevice::ReadOnly))
    qFatal("fixture unavailable");
  return QJsonDocument::fromJson(file.readAll()).object();
}
class RideGroupServiceTest : public QObject {
  Q_OBJECT
private slots:
  void peersRequireFreshAuthorityAndRetainTerminals() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    auto grant = fixture("control-grant.json");
    grant["server_time_ms"] = double(QDateTime::currentMSecsSinceEpoch());
    sendGrant(service, repo, grant);
    auto point = fixture("peer-position.json");
    double now = QDateTime::currentMSecsSinceEpoch();
    point["captured_at_ms"] = now - 2000;
    point["received_at_ms"] = now - 100;
    point["server_time_ms"] = now;
    auto publish = [&](QJsonObject p) {
      service.receive(
          "ride-group:peers",
          QString::fromUtf8(QJsonDocument(p).toJson(QJsonDocument::Compact)));
    };
    publish(point);
    QCOMPARE(service.peerCount(), 1);
    auto terminal = fixture("peer-status.json");
    publish(terminal);
    QCOMPARE(service.peerCount(), 0);
    point["captured_at_ms"] = now - 1000;
    point["seq"] = 13;
    publish(point);
    QCOMPARE(service.peerCount(), 0);
    point["peer_transport_epoch"] = 9;
    point["peer_stream_id"] = id(70);
    publish(point);
    QCOMPARE(service.peerCount(), 1);
    service.stopSharing();
    QCOMPARE(service.peerCount(), 0);
    QTRY_VERIFY(!service.busy());
  }
  void futureSampleCannotPoisonFreshSource() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    sendGrant(service, repo, fixture("control-grant.json"));
    auto point = fixture("peer-position.json");
    double now = QDateTime::currentMSecsSinceEpoch();
    point["captured_at_ms"] = now + 100000;
    point["received_at_ms"] = now + 100000;
    point["server_time_ms"] = now;
    service.receive(
        "ride-group:peers",
        QString::fromUtf8(QJsonDocument(point).toJson(QJsonDocument::Compact)));
    QCOMPARE(service.peerCount(), 0);
    point["received_at_ms"] = now;
    service.receive(
        "ride-group:peers",
        QString::fromUtf8(QJsonDocument(point).toJson(QJsonDocument::Compact)));
    QCOMPARE(service.peerCount(), 0);
    point["captured_at_ms"] = now - 1000;
    point["received_at_ms"] = now;
    point["server_time_ms"] = now;
    service.receive(
        "ride-group:peers",
        QString::fromUtf8(QJsonDocument(point).toJson(QJsonDocument::Compact)));
    QCOMPARE(service.peerCount(), 1);
  }
  void predictionRequiresConfidentProducerPair() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    sendGrant(service, repo, fixture("control-grant.json"));
    auto point = fixture("peer-position.json");
    double now = QDateTime::currentMSecsSinceEpoch();
    point["captured_at_ms"] = now - 2500;
    point["received_at_ms"] = now;
    point["server_time_ms"] = now;
    auto publish = [&] {
      service.receive("ride-group:peers",
                      QString::fromUtf8(
                          QJsonDocument(point).toJson(QJsonDocument::Compact)));
    };
    publish();
    point["captured_at_ms"] = now - 500;
    point["seq"] = 13;
    point["lat"] = 52.0002;
    publish();
    QTest::qWait(350);
    auto features = QJsonDocument::fromJson(service.peersGeoJson().toUtf8())
                        .object()["features"]
                        .toArray();
    QCOMPARE(features.size(), 3);
    QVERIFY(features.first()
                .toObject()["properties"]
                .toObject()["estimated"]
                .toBool());
    point["captured_at_ms"] = double(QDateTime::currentMSecsSinceEpoch());
    point["received_at_ms"] = point["captured_at_ms"];
    point["server_time_ms"] = point["captured_at_ms"];
    point["seq"] = 14;
    point["accuracy_m"] = QJsonValue(QJsonValue::Null);
    publish();
    QTest::qWait(350);
    features = QJsonDocument::fromJson(service.peersGeoJson().toUtf8())
                   .object()["features"]
                   .toArray();
    QCOMPARE(features.size(), 1);
    QVERIFY(!features.first()
                 .toObject()["properties"]
                 .toObject()["estimated"]
                 .toBool());
  }
  void queuedIdleCannotOutliveImmediateStopVeto() {
    DeferredRepository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    QVERIFY(!service.blocked());
    QVERIFY(!repo.pending.isEmpty());
    auto idle = repo.pending.last();
    QVERIFY(idle.permit());
    service.stopSharing();
    QVERIFY(!idle.permit());
    QVERIFY(!repo.deliver(idle));
    QTRY_VERIFY(!service.busy());
    auto fresh = repo.pending.last();
    QVERIFY(fresh.permit());
    emit repo.connectionStateChanged(false);
    QVERIFY(!fresh.permit());
    QVERIFY(!repo.deliver(fresh));
  }
  void grantsAndPeersCountWholeActivityRoundTrip() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    auto grant = fixture("control-grant.json");
    auto point = fixture("peer-position.json");
    const auto publishPoint = [&] {
      double now = QDateTime::currentMSecsSinceEpoch();
      point["captured_at_ms"] = now;
      point["received_at_ms"] = now;
      point["server_time_ms"] = now;
      service.receive("ride-group:peers",
                      QString::fromUtf8(
                          QJsonDocument(point).toJson(QJsonDocument::Compact)));
    };
    send(service, grant);
    publishPoint();
    QCOMPARE(service.peerCount(), 0);
    const auto request = [&] {
      service.setMapVisible(false);
      service.setMapVisible(true);
      for (auto i = repo.messages.crbegin(); i != repo.messages.crend(); ++i)
        if ((*i)["type"] == "ride_group_activity" && (*i)["active"].toBool()) {
          grant["challenge"] = (*i)["challenge"];
          return;
        }
    };
    request();
    grant["lease_ttl_ms"] = 20;
    QTest::qWait(30);
    send(service, grant);
    publishPoint();
    QCOMPARE(service.peerCount(), 0);
    request();
    grant["lease_ttl_ms"] = 500;
    QTest::qWait(80);
    send(service, grant);
    point["valid_for_ms"] = 50;
    publishPoint();
    QCOMPARE(service.peerCount(), 0);
    point["valid_for_ms"] = 200;
    publishPoint();
    QCOMPARE(service.peerCount(), 1);
    QTest::qWait(130);
    QCOMPARE(service.peerCount(), 0);
  }
  void backendMixedTransportConformance() {
    auto input = qgetenv("RIDE_GROUP_CONFORMANCE_INPUT");
    if (input.isEmpty())
      QSKIP("cross-repository trace not supplied");
    QFile file(QString::fromUtf8(input));
    QVERIFY(file.open(QIODevice::ReadOnly));
    auto flows = QJsonDocument::fromJson(file.readAll()).array();
    int recipients = 0;
    for (const auto &flow : flows) {
      bool hasPeers = false;
      for (const auto &frame : flow.toArray())
        if (QJsonDocument::fromJson(frame.toString().toUtf8())
                .object()["type"] == "ride_group_peer")
          hasPeers = true;
      if (!hasPeers)
        continue;
      Repository repo;
      repo.set("settings", "ride-group.enabled", "true");
      QTemporaryDir root;
      RideGroupService service(
          &repo, nullptr,
          std::make_shared<RideGroupJournal>(root.path(), false));
      QTRY_VERIFY(!service.busy());
      service.enableSharing();
      QTRY_VERIFY(!service.busy());
      for (const auto &frame : flow.toArray()) {
        auto value =
            QJsonDocument::fromJson(frame.toString().toUtf8()).object();
        if (value["action"] == "grant" || value["action"] == "renew")
          sendGrant(service, repo, value);
        else
          service.receive(value["type"] == "ride_group_peer"
                              ? "ride-group:peers"
                              : "ride-group:control",
                          frame.toString());
      }
      QCOMPARE(service.peerCount(), 5);
      ++recipients;
    }
    QCOMPARE(recipients, 6);
  }
  void clearRevokesOnlyTheGrantItNames() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    auto grant = fixture("control-grant.json");
    auto point = fixture("peer-position.json");
    int seq = 12;
    const auto grantWithPeer = [&] {
      sendGrant(service, repo, grant);
      double now = QDateTime::currentMSecsSinceEpoch();
      point["seq"] = seq++;
      point["captured_at_ms"] = now - 100 + seq;
      point["received_at_ms"] = now;
      point["server_time_ms"] = now;
      point["transport_epoch"] = grant["transport_epoch"];
      point["stream_id"] = grant["stream_id"];
      service.receive(
          "ride-group:peers",
          QString::fromUtf8(QJsonDocument(point).toJson(QJsonDocument::Compact)));
    };
    grantWithPeer();
    QCOMPARE(service.peerCount(), 1);
    send(service, fixture("control-status.json"));
    QCOMPARE(service.peerCount(), 1);
    auto clear = grant;
    clear["action"] = "clear";
    clear["lease_ttl_ms"] = 0;
    clear["cadence_ms"] = QJsonValue(QJsonValue::Null);
    clear["peers"] = QJsonArray{};
    const auto ignored = [&](const char *key, QJsonValue value) {
      auto stale = clear;
      stale[key] = value;
      send(service, stale);
      return service.peerCount() == 1;
    };
    QVERIFY(ignored("revision", 3));
    QVERIFY(ignored("transport_epoch", 5));
    QVERIFY(ignored("consent_generation", 7));
    QVERIFY(ignored("stream_id", id(70)));
    QVERIFY(ignored("session_id", id(71)));
    QVERIFY(ignored("member_id", id(72)));
    QVERIFY(ignored("connection_nonce", id(73)));
    send(service, clear);
    QCOMPARE(service.peerCount(), 0);
    grant["transport_epoch"] = 7;
    grant["stream_id"] = id(74);
    grantWithPeer();
    QCOMPARE(service.peerCount(), 1);
    QVERIFY(ignored("stream_id", id(74)));
    clear["transport_epoch"] = 8;
    clear["stream_id"] = id(75);
    clear["revision"] = 5;
    send(service, clear);
    QCOMPARE(service.peerCount(), 0);
  }
  void failedStopSaveRecoversWithoutLiftingTheVeto() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    auto journal = std::make_shared<FaultJournal>(root.path());
    RideGroupService service(&repo, nullptr, journal);
    QTRY_VERIFY(!service.busy());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    QVERIFY(!service.blocked());
    journal->fail = true;
    service.stopSharing();
    QTRY_VERIFY(!service.busy());
    QVERIFY(!service.storageAvailable());
    QVERIFY(service.blocked());
    journal->fail = false;
    QTRY_VERIFY_WITH_TIMEOUT(
        service.storageAvailable() && !service.busy() &&
            service.phase() == "preparing",
        5000);
    QVERIFY(service.blocked());
  }
  void persistentJournalFailureRetriesWithBackoff() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    QVERIFY(QDir(root.path()).mkpath("scootui/ride-group"));
    QFile(root.path() + "/scootui").setPermissions(QFile::ReadOwner |
                                                   QFile::WriteOwner |
                                                   QFile::ExeOwner);
    QFile(root.path() + "/scootui/ride-group")
        .setPermissions(QFile::ReadOwner | QFile::WriteOwner |
                        QFile::ExeOwner);
    QFile corrupt(root.path() + "/scootui/ride-group/stop.json");
    QVERIFY(corrupt.open(QIODevice::WriteOnly));
    corrupt.write("{");
    corrupt.close();
    corrupt.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QSignalSpy changes(&service, &RideGroupService::changed);
    QTest::qWait(3500);
    QVERIFY(!service.storageAvailable());
    QVERIFY(service.blocked());
    QVERIFY(changes.count() >= 2);
    QVERIFY(changes.count() <= 8);
    QVERIFY(corrupt.remove());
    QTRY_VERIFY_WITH_TIMEOUT(service.storageAvailable(), 6000);
    QVERIFY(service.blocked());
  }
  void stopDuringEnableSaveWins() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    service.enableSharing();
    QVERIFY(service.busy());
    service.stopSharing();
    QTRY_VERIFY(!service.busy() && service.phase() == "preparing");
    QVERIFY(service.blocked());
  }
  void activityRepeatsWithinThreeSecondsOfTheLastFrame() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    QTest::qWait(1500);
    QElapsedTimer clock;
    clock.start();
    QList<qint64> sent;
    auto subscription = repo.subscribe(
        "ride-group:activity", [&](const QString &, const QString &message) {
          auto value = QJsonDocument::fromJson(message.toUtf8()).object();
          if (value["type"] == "ride_group_activity" && value["active"].toBool())
            sent.append(clock.elapsed());
        });
    service.setMapVisible(true);
    QTRY_VERIFY_WITH_TIMEOUT(sent.size() >= 3, 8000);
    repo.unsubscribe("ride-group:activity", subscription);
    for (int i = 1; i < sent.size(); ++i) {
      QVERIFY2(sent[i] - sent[i - 1] >= 3000,
               qPrintable(QString::number(sent[i] - sent[i - 1])));
      QVERIFY2(sent[i] - sent[i - 1] <= 3300,
               qPrintable(QString::number(sent[i] - sent[i - 1])));
    }
  }
  void vetoedIdleStateConforms() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    {
      auto journal = std::make_shared<RideGroupJournal>(root.path(), false);
      QVERIFY(journal->load().ok);
      QVERIFY(journal->save({{"format", 1},
                             {"revision", 1},
                             {"blocked", false},
                             {"operation_id", QJsonValue(QJsonValue::Null)},
                             {"phase", "idle"},
                             {"expected_generation", QJsonValue(QJsonValue::Null)},
                             {"committed_generation", QJsonValue(QJsonValue::Null)}}));
    }
    QFile record(root.path() + "/scootui/ride-group/stop.json");
    QVERIFY(record.open(QIODevice::WriteOnly | QIODevice::Truncate));
    record.write("{\"format\":1,\"revision\":9007199254740991,\"blocked\":false,"
                 "\"operation_id\":null,\"phase\":\"idle\","
                 "\"expected_generation\":null,\"committed_generation\":null}");
    record.close();
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy() && service.storageAvailable());
    QVERIFY(!service.blocked());
    service.stopSharing();
    QVERIFY(service.blocked());
    send(service, probe("mqtt", 10));
    const auto state = lastState(repo);
    QCOMPARE(state["challenge"].toString(), id(10));
    QVERIFY2(localStopValid(state),
             QJsonDocument(state).toJson(QJsonDocument::Compact).constData());
    QVERIFY(state["blocked"].toBool());
  }
  void freshnessIgnoresTheLocalWallClock() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    sendGrant(service, repo, fixture("control-grant.json"));
    auto point = fixture("peer-position.json");
    int seq = 12;
    const auto accepted = [&](double server, double captured) {
      point["seq"] = seq++;
      point["captured_at_ms"] = captured;
      point["received_at_ms"] = server - 50;
      point["server_time_ms"] = server;
      service.receive(
          "ride-group:peers",
          QString::fromUtf8(QJsonDocument(point).toJson(QJsonDocument::Compact)));
      return service.peerCount() == 1;
    };
    const double hour = 3600000, now = QDateTime::currentMSecsSinceEpoch();
    // The server clock is an hour behind, then an hour ahead of this DBC.
    QVERIFY(accepted(now - hour, now - hour - 1000));
    QVERIFY(accepted(now + hour, now + hour - 1000));
    // Producer fix up to two seconds ahead of the server, as it admits.
    QVERIFY(accepted(now + hour + 10, now + hour + 1500));
    service.stopSharing();
    QTRY_VERIFY(!service.busy());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    sendGrant(service, repo, fixture("control-grant.json"));
    QVERIFY(!accepted(now + hour + 20, now + hour + 2500));
    QVERIFY(!accepted(now + hour + 30, now + hour + 30 - 10001));
    QVERIFY(accepted(now + hour + 40, now + hour + 1600));
  }
  void sharedV2Fixtures() {
    const QString dir = QFINDTESTDATA("data/ride-group/v2/");
    QFile manifest(dir + "SHA256SUMS");
    QVERIFY(manifest.open(QIODevice::ReadOnly));
    int verified = 0;
    for (const auto &line : QString::fromUtf8(manifest.readAll()).split('\n')) {
      const auto parts = line.split("  ");
      if (parts.size() != 2)
        continue;
      QFile file(dir + parts[1]);
      QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(parts[1]));
      QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(
                                       file.readAll(), QCryptographicHash::Sha256)
                                       .toHex()),
               parts[0]);
      ++verified;
    }
    QVERIFY(verified >= 60);
    const auto bytes = [&](const QString &name) {
      QFile file(dir + name);
      if (!file.open(QIODevice::ReadOnly))
        qFatal("fixture unavailable");
      return file.readAll();
    };
    QJsonObject parsed;
    for (const auto *name :
         {"invalid-duplicate-top-level.json", "invalid-duplicate-nested-peer.json",
          "invalid-float-version.json", "invalid-unpaired-surrogate.json"})
      QVERIFY2(!RideGroupJson::parse(bytes(name), parsed), name);
    for (const auto *name : {"local-stop-idle.json", "local-stop-preparing.json",
                             "local-stop-prepared.json", "local-stop-confirmed.json",
                             "local-stop-uncertain.json",
                             "local-stop-uncertain-fence-only.json",
                             "local-stop-uncertain-provisional.json"})
      QVERIFY2(localStopValid(fixture(name)), name);
    for (const auto *name : {"invalid-local-stop-unblocked.json",
                             "invalid-local-stop-provisional-id.json"})
      QVERIFY2(!localStopValid(fixture(name)), name);
    const auto activityKeys = fixture("ipc-discovery-activity.json").keys();
    // Each grant fixture is consumed unchanged except for the live challenge.
    // The peer fixture keeps its own server timestamps.
    for (const auto *name :
         {"control-grant.json", "control-canonical-strings.json",
          "control-unicode-escaped.json", "control-grant-max-empty.json",
          "control-grant-max-label-fit.json", "invalid-control-extra.json"}) {
      Repository repo;
      repo.set("settings", "ride-group.enabled", "true");
      QTemporaryDir root;
      RideGroupService service(
          &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
      QTRY_VERIFY(!service.busy());
      service.enableSharing();
      QTRY_VERIFY(!service.busy());
      const auto grant = fixture(name);
      sendGrant(service, repo, grant);
      auto point = fixture("peer-position.json");
      const auto descriptor = grant["peers"].toArray().first().toObject();
      for (const auto *key : {"session_id", "revision", "transport_epoch", "stream_id"})
        point[key] = grant[key];
      point["peer_id"] = descriptor["peer_id"];
      point["palette_index"] = descriptor["palette_index"];
      point["label"] = descriptor["label"];
      const auto deliver = [&](QJsonObject value, const char *channel) {
        service.receive(channel, QString::fromUtf8(QJsonDocument(value).toJson(
                                     QJsonDocument::Compact)));
      };
      deliver(point, "ride-group:peers");
      const bool valid = QString(name) != "invalid-control-extra.json";
      QVERIFY2(service.peerCount() == (valid ? 1 : 0), name);
      for (const auto &m : repo.messages) {
        if (m["type"] == "ride_group_activity")
          QCOMPARE(m.keys(), activityKeys);
        if (m["type"] == "ride_group_local_stop")
          QVERIFY2(localStopValid(m),
                   QJsonDocument(m).toJson(QJsonDocument::Compact).constData());
      }
      if (!valid)
        continue;
      auto status = fixture("control-status.json");
      status["challenge"] = repo.messages.last()["challenge"];
      deliver(status, "ride-group:control");
      for (const auto *stop : {"control-stop-committed.json", "control-stop-error.json",
                               "control-stop-superseded.json"})
        deliver(fixture(stop), "ride-group:control");
      QVERIFY2(service.peerCount() == 1, name);
      // A repeated grant for the same challenge still finds it after the status.
      auto again = grant;
      again["challenge"] = status["challenge"];
      deliver(again, "ride-group:control");
      point["seq"] = point["seq"].toDouble() + 1;
      point["captured_at_ms"] = point["captured_at_ms"].toDouble() + 1;
      deliver(point, "ride-group:peers");
      QVERIFY2(service.peerCount() == 1, name);
      auto clear = grant;
      clear["action"] = "clear";
      clear["challenge"] = status["challenge"];
      clear["lease_ttl_ms"] = 0;
      clear["cadence_ms"] = QJsonValue(QJsonValue::Null);
      clear["peers"] = QJsonArray{};
      deliver(clear, "ride-group:control");
      QVERIFY2(service.peerCount() == 0, name);
    }
  }
  void activityIsNotRepeatedByHashPollsOrVisibilityRefresh() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    service.setMapVisible(true);
    const auto activities = [&] {
      int count = 0;
      for (const auto &m : repo.messages)
        if (m["type"] == "ride_group_activity")
          ++count;
      return count;
    };
    QVERIFY(repo.messages.last()["active"].toBool());
    const int before = activities();
    for (int i = 0; i < 5; ++i) {
      repo.requestAll("vehicle");
      service.setMapVisible(true);
    }
    QCOMPARE(activities(), before);
    service.setMapVisible(false);
    QCOMPARE(activities(), before + 1);
    QVERIFY(!repo.messages.last()["active"].toBool());
    repo.requestAll("vehicle");
    QCOMPARE(activities(), before + 1);
    repo.set("vehicle", "state", "stand-by");
    service.setMapVisible(true);
    QCOMPARE(activities(), before + 1);
    repo.set("vehicle", "state", "parked");
    QCOMPARE(activities(), before + 2);
    QVERIFY(repo.messages.last()["active"].toBool());
  }
  void defaultOffDoesNotCreateStorage() {
    Repository repo;
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QVERIFY(!service.enabled());
    QVERIFY(service.blocked());
    QVERIFY(!QFile::exists(root.path() + "/scootui/ride-group/owner.lock"));
    service.enableSharing();
    QVERIFY(repo.messages.isEmpty());
  }
  void missingStorageNeedsExplicitEnable() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    QVERIFY(service.blocked());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    QVERIFY(!service.blocked());
    QCOMPARE(service.phase(), QString("idle"));
  }
  void firstOfferPersistsImmutableFence() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    service.stopSharing();
    QVERIFY(service.blocked());
    QTRY_VERIFY(!service.busy());
    QCOMPARE(service.phase(), QString("preparing"));
    send(service, probe("mqtt", 10));
    auto preparing = lastState(repo);
    QCOMPARE(preparing["challenge"].toString(), id(10));
    send(service, offer(preparing, "mqtt", 10, 7));
    send(service, probe("uplink", 11));
    auto provisional = lastState(repo);
    QCOMPARE(provisional["phase"].toString(), QString("uncertain"));
    QCOMPARE(provisional["journal_revision"].toInt(), 0);
    send(service, offer(preparing, "uplink", 11, 9));
    QTRY_VERIFY(!service.busy());
    QCOMPARE(service.phase(), QString("prepared"));
    send(service, probe("mqtt", 12));
    auto prepared = lastState(repo);
    QCOMPARE(prepared["expected_generation"].toInt(), 7);
    QVERIFY(prepared["blocked"].toBool());
  }
  void recoveredPreparingNeverOffers() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    {
      auto journal = std::make_shared<RideGroupJournal>(root.path(), false);
      QVERIFY(journal->load().ok);
      QVERIFY(journal->save(
          {{"format", 1},
           {"revision", 1},
           {"blocked", true},
           {"operation_id", id(1)},
           {"phase", "preparing"},
           {"expected_generation", QJsonValue(QJsonValue::Null)},
           {"committed_generation", QJsonValue(QJsonValue::Null)}}));
    }
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    QCOMPARE(service.phase(), QString("uncertain"));
    send(service, probe("mqtt", 10));
    auto state = lastState(repo);
    QCOMPARE(state["phase"].toString(), QString("uncertain"));
    send(service, offer(state, "mqtt", 10, 7));
    QVERIFY(!service.busy());
    QCOMPARE(service.phase(), QString("uncertain"));
  }
  void committedReceiptPersistsAndRemainsBlocked() {
    Repository repo;
    repo.set("settings", "ride-group.enabled", "true");
    QTemporaryDir root;
    RideGroupService service(
        &repo, nullptr, std::make_shared<RideGroupJournal>(root.path(), false));
    QTRY_VERIFY(!service.busy());
    service.stopSharing();
    QTRY_VERIFY(!service.busy());
    send(service, probe("mqtt", 10));
    send(service, offer(lastState(repo), "mqtt", 10, 7));
    QTRY_VERIFY(!service.busy());
    send(service, probe("uplink", 11));
    auto state = lastState(repo);
    auto receipt = offer(state, "uplink", 11, 8);
    receipt["result"] = "committed";
    receipt["committed_generation"] = 9;
    send(service, receipt);
    QVERIFY(!service.busy());
    receipt["expected_generation"] = 7;
    receipt["committed_generation"] = 8;
    send(service, receipt);
    QTRY_VERIFY(!service.busy());
    QCOMPARE(service.phase(), QString("confirmed"));
    QVERIFY(service.blocked());
    service.enableSharing();
    QTRY_VERIFY(!service.busy());
    QVERIFY(!service.blocked());
  }
};
QTEST_GUILESS_MAIN(RideGroupServiceTest)
#include "RideGroupServiceTest.moc"
