#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QString>

#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

#include <functional>

// The DBC loses power without syncing (locking the scooter cuts dashboard
// power outright), so anything that has to survive goes through these.
namespace FileOps {

inline bool syncFile(const QString &path)
{
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    const bool synced = ::fsync(fd) == 0;
    return ::close(fd) == 0 && synced;
}

// A rename only reaches storage once the directory holding the new name is synced.
inline bool syncDirectory(const QString &path)
{
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0)
        return false;
    const bool synced = ::fsync(fd) == 0;
    return ::close(fd) == 0 && synced;
}

// Moves an already-written file over dest. After a power cut dest is either
// the old file or the complete new one. Both paths must share a filesystem.
inline bool durableRename(const QString &source, const QString &dest)
{
    return syncFile(source)
        && ::rename(QFile::encodeName(source).constData(), QFile::encodeName(dest).constData()) == 0
        && syncDirectory(QFileInfo(dest).absolutePath());
}

inline bool writeFileDurably(const QString &path, const QByteArray &contents)
{
    const QString dir = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(dir))
        return false;
    // An uncommitted QSaveFile removes its temporary file on destruction.
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(contents) != contents.size() || !f.flush()
        || ::fsync(f.handle()) != 0)
        return false;
    return f.commit() && syncDirectory(dir);
}

// Lowercase hex sha256 of a file. Empty when it cannot be opened or read, or
// when cancelled() returns true between blocks.
inline QString sha256File(const QString &path, const std::function<bool()> &cancelled = {})
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buf(1 << 16, Qt::Uninitialized);
    for (;;) {
        if (cancelled && cancelled())
            return {};
        const qint64 n = f.read(buf.data(), buf.size());
        if (n < 0)
            return {};
        if (n == 0)
            break;
        hash.addData(QByteArrayView(buf.constData(), n));
    }
    return QString::fromLatin1(hash.result().toHex());
}

}  // namespace FileOps
