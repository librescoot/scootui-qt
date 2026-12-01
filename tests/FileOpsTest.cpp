#include <QtTest>
#include <QCryptographicHash>
#include <QTemporaryDir>

#include "utils/FileOps.h"

class FileOpsTest : public QObject
{
    Q_OBJECT

private slots:
    void sha256MatchesAcrossBlocks();
    void sha256EmptyWhenUnreadable();
    void sha256EmptyWhenCancelled();
};

void FileOpsTest::sha256MatchesAcrossBlocks()
{
    QTemporaryDir d;
    QVERIFY(d.isValid());
    QByteArray data;
    for (int i = 0; i < 200000; ++i)
        data.append(char(i * 31));
    QFile f(d.filePath("blob"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(data), data.size());
    f.close();
    QCOMPARE(FileOps::sha256File(f.fileName()),
             QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()));
}

void FileOpsTest::sha256EmptyWhenUnreadable()
{
    QVERIFY(FileOps::sha256File(QStringLiteral("/nonexistent/blob")).isEmpty());
#ifdef Q_OS_LINUX
    // Opens fine, then every read at offset 0 fails with EIO.
    QVERIFY(FileOps::sha256File(QStringLiteral("/proc/self/mem")).isEmpty());
#endif
}

void FileOpsTest::sha256EmptyWhenCancelled()
{
    QTemporaryDir d;
    QVERIFY(d.isValid());
    QFile f(d.filePath("blob"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QByteArray(1 << 17, 'x'));
    f.close();
    int polls = 0;
    QVERIFY(FileOps::sha256File(f.fileName(), [&polls] { return ++polls > 1; }).isEmpty());
    QCOMPARE(polls, 2);
}

QTEST_GUILESS_MAIN(FileOpsTest)
#include "FileOpsTest.moc"
