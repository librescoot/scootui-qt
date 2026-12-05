#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

// Signals the boot animation player through its unit's cgroup. A unit that is
// not running has no cgroup directory, so every call is a no-op there.
namespace BootAnimation {

inline QString defaultProcsPath()
{
    return QStringLiteral("/sys/fs/cgroup/system.slice/boot-animation.service/cgroup.procs");
}

QList<qint64> unitPids(const QString &procsPath);

// SIGUSR1: the UI is on its way, the player may leave its opening hold.
// Returns the number of processes signalled.
int cue(const QString &procsPath = defaultProcsPath());

}

// Asks the player to finish at its next exit point (SIGUSR2) and reports once
// it has exited, leaving its last frame in the framebuffer.
class BootHandover : public QObject
{
    Q_OBJECT
public:
    explicit BootHandover(QObject *parent = nullptr,
                          QString procsPath = BootAnimation::defaultProcsPath(),
                          int timeoutMs = 1500);
    ~BootHandover() override;
    void start();

signals:
    // exited is false when the player was still running at the deadline or
    // could not be signalled. Emitted exactly once, synchronously from start()
    // when there is nothing to wait for.
    void finished(bool exited);

private:
    void finish(bool exited);
    void closeAll();

    QString m_procsPath;
    QTimer m_timeout;
    QList<int> m_pidfds;
    int m_waiting = 0;
    bool m_started = false;
    bool m_finished = false;
};
