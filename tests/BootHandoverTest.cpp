#include <QtTest>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <unistd.h>

#include "core/BootHandover.h"

// Stands in for the player: a shell that logs the signals it receives.
class FakePlayer
{
public:
    // onHandover is the shell run on SIGUSR2; empty ignores the signal.
    FakePlayer(const QTemporaryDir &dir, const QByteArray &onHandover)
        : m_log(dir.filePath(QStringLiteral("log"))),
          m_procs(dir.filePath(QStringLiteral("cgroup.procs")))
    {
        const QString ready = dir.filePath(QStringLiteral("ready"));
        const QByteArray script =
            "trap 'echo cue >> \"$1\"' USR1\n"
            "trap '" + onHandover + "' USR2\n"
            "sleep 30 & child=$!\n"
            ": > \"$2\"\n"
            "while :; do wait $child; done\n";
        m_process.start(QStringLiteral("/bin/sh"),
                        {QStringLiteral("-c"), QString::fromUtf8(script), QStringLiteral("player"),
                         m_log, ready});
        if (!m_process.waitForStarted() || !QTest::qWaitFor([&] { return QFile::exists(ready); }))
            return;
        QFile procs(m_procs);
        if (procs.open(QIODevice::WriteOnly))
            procs.write(QByteArray::number(m_process.processId()) + "\n");
    }

    ~FakePlayer()
    {
        m_process.kill();
        m_process.waitForFinished();
    }

    QString procsPath() const { return m_procs; }
    bool running() { return !m_process.waitForFinished(0) && m_process.state() == QProcess::Running; }

    QByteArray log() const
    {
        QFile file(m_log);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

private:
    QString m_log;
    QString m_procs;
    QProcess m_process;
};

class BootHandoverTest : public QObject
{
    Q_OBJECT
private:
    static const QByteArray exitOnHandover;

private slots:
    void cueLeavesPlayerRunning()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FakePlayer player(dir, exitOnHandover);
        QCOMPARE(BootAnimation::cue(player.procsPath()), 1);
        QTRY_COMPARE(player.log(), QByteArray("cue\n"));
        QVERIFY(player.running());
    }

    void handoverFinishesWhenPlayerExits()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FakePlayer player(dir, "echo handover >> \"$1\"; sleep 0.2; kill $child; exit 0");
        BootHandover handover(nullptr, player.procsPath(), 5000);
        QSignalSpy finished(&handover, &BootHandover::finished);
        QElapsedTimer elapsed;
        elapsed.start();
        handover.start();
        handover.start();
        QCOMPARE(finished.size(), 0);
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(elapsed.elapsed() >= 150);
        QCOMPARE(finished.first().first().toBool(), true);
        QCOMPARE(player.log(), QByteArray("handover\n"));
        QTRY_VERIFY(!player.running());
        QTest::qWait(50);
        QCOMPARE(finished.size(), 1);
    }

    void deadlineReleasesAStuckPlayer()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        FakePlayer player(dir, QByteArray());
        BootHandover handover(nullptr, player.procsPath(), 150);
        QSignalSpy finished(&handover, &BootHandover::finished);
        QElapsedTimer elapsed;
        elapsed.start();
        handover.start();
        QCOMPARE(finished.size(), 0);
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(elapsed.elapsed() >= 150);
        QVERIFY(elapsed.elapsed() < 1000);
        QCOMPARE(finished.first().first().toBool(), false);
        QVERIFY(player.running());
    }

    void nothingToWaitFor_data()
    {
        QTest::addColumn<QByteArray>("procs");
        QProcess gone;
        gone.start(QStringLiteral("/bin/true"), QStringList());
        QVERIFY(gone.waitForStarted());
        const qint64 pid = gone.processId();
        QVERIFY(gone.waitForFinished());

        QTest::newRow("unit not running") << QByteArray("absent");
        QTest::newRow("empty cgroup") << QByteArray("\n");
        QTest::newRow("player already gone") << QByteArray::number(pid) + "\n";
    }

    void nothingToWaitFor()
    {
        QFETCH(QByteArray, procs);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("cgroup.procs"));
        if (procs != "absent") {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(procs);
        }
        QCOMPARE(BootAnimation::cue(path), 0);
        BootHandover handover(nullptr, path, 5000);
        QSignalSpy finished(&handover, &BootHandover::finished);
        handover.start();
        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished.first().first().toBool(), true);
    }

    void refusedSignalDoesNotWait()
    {
        if (::geteuid() == 0)
            QSKIP("root may signal any process");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("cgroup.procs"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("1\n");
        file.close();
        BootHandover handover(nullptr, path, 5000);
        QSignalSpy finished(&handover, &BootHandover::finished);
        handover.start();
        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished.first().first().toBool(), false);
    }
};

const QByteArray BootHandoverTest::exitOnHandover =
    "echo handover >> \"$1\"; kill $child; exit 0";

QTEST_GUILESS_MAIN(BootHandoverTest)
#include "BootHandoverTest.moc"
