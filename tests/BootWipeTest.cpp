#include <QtTest>
#include <QFile>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "core/BootWipe.h"

class BootWipeTest : public QObject
{
    Q_OBJECT
private:
    static QByteArray contents(const QString &path)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return {};
        return file.readAll();
    }

    static bool put(const QString &path, const QByteArray &value)
    {
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(value) == value.size();
    }

private slots:
    void wipesInPixelAlphaAndLeavesTheOverlayOpaque()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString alpha = dir.filePath(QStringLiteral("alpha"));
        const QString pixel = dir.filePath(QStringLiteral("pixel"));
        QVERIFY(put(alpha, "0\n"));
        QVERIFY(put(pixel, "0\n"));

        QQuickWindow window;
        window.resize(48, 48);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        BootWipe wipe(nullptr, alpha, pixel, 60);
        wipe.setWindow(&window);
        QByteArray pixelWhileMoving;
        QByteArray alphaWhileMoving;
        QList<qreal> progress;
        connect(&wipe, &BootWipe::progressChanged, this, [&] {
            progress << wipe.progress();
            if (wipe.progress() > 0 && wipe.progress() < 1 && pixelWhileMoving.isEmpty()) {
                pixelWhileMoving = contents(pixel);
                alphaWhileMoving = contents(alpha);
            }
        });
        QSignalSpy finished(&wipe, &BootWipe::finished);
        wipe.start();
        QCOMPARE(wipe.progress(), 0.0);
        QCOMPARE(contents(pixel), QByteArray("0\n"));

        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(finished.first().first().toBool(), true);
        QCOMPARE(pixelWhileMoving, QByteArray("1\n"));
        QCOMPARE(alphaWhileMoving, QByteArray("255\n"));
        QCOMPARE(contents(pixel), QByteArray("0\n"));
        QCOMPARE(contents(alpha), QByteArray("255\n"));
        QCOMPARE(wipe.progress(), 1.0);
        QVERIFY(progress.size() > 2);
    }

    void failedSwitchUncoversAtOnce()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QQuickWindow window;
        window.resize(48, 48);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        BootWipe wipe(nullptr, dir.filePath(QStringLiteral("missing/alpha")),
                      dir.filePath(QStringLiteral("missing/pixel")), 60);
        wipe.setWindow(&window);
        QSignalSpy finished(&wipe, &BootWipe::finished);
        wipe.start();
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(finished.first().first().toBool(), false);
        QCOMPARE(wipe.progress(), 1.0);
    }
};

QTEST_MAIN(BootWipeTest)
#include "BootWipeTest.moc"
