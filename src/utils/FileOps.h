#pragma once

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QString>

#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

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

}  // namespace FileOps
