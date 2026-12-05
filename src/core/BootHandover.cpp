#include "BootHandover.h"

#include <QDebug>
#include <QFile>
#include <QSocketNotifier>
#include <utility>

#ifdef Q_OS_LINUX
#include <cerrno>
#include <csignal>
#include <cstring>
#include <sys/syscall.h>
#include <unistd.h>
#endif

QList<qint64> BootAnimation::unitPids(const QString &procsPath)
{
    QList<qint64> pids;
    QFile file(procsPath);
    if (!file.open(QIODevice::ReadOnly))
        return pids;
    for (const QByteArray &line : file.readAll().split('\n')) {
        const qint64 pid = line.trimmed().toLongLong();
        if (pid > 0)
            pids.append(pid);
    }
    return pids;
}

int BootAnimation::cue(const QString &procsPath)
{
    int signalled = 0;
#ifdef Q_OS_LINUX
    for (const qint64 pid : unitPids(procsPath)) {
        if (::kill(static_cast<pid_t>(pid), SIGUSR1) == 0)
            ++signalled;
    }
#else
    Q_UNUSED(procsPath);
#endif
    return signalled;
}

BootHandover::BootHandover(QObject *parent, QString procsPath, int timeoutMs)
    : QObject(parent), m_procsPath(std::move(procsPath))
{
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(timeoutMs);
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        qWarning() << "Boot animation still running at the handover deadline";
        finish(false);
    });
}

BootHandover::~BootHandover()
{
    closeAll();
}

void BootHandover::start()
{
    if (m_started)
        return;
    m_started = true;

#ifdef Q_OS_LINUX
    bool refused = false;
    for (const qint64 pid : BootAnimation::unitPids(m_procsPath)) {
        // A pidfd turns readable when its process exits, so the wait costs
        // nothing until then and cannot be fooled by a reused pid.
        const int fd = static_cast<int>(::syscall(SYS_pidfd_open, static_cast<pid_t>(pid), 0));
        if (fd < 0) {
            if (errno != ESRCH) {
                qWarning() << "Boot handover cannot watch pid" << pid << std::strerror(errno);
                refused = true;
            }
            continue;
        }
        if (::syscall(SYS_pidfd_send_signal, fd, SIGUSR2, nullptr, 0) != 0) {
            const int error = errno;
            ::close(fd);
            if (error != ESRCH) {
                qWarning() << "Boot handover cannot signal pid" << pid << std::strerror(error);
                refused = true;
            }
            continue;
        }
        m_pidfds.append(fd);
        auto *notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
        connect(notifier, &QSocketNotifier::activated, this, [this, notifier] {
            notifier->setEnabled(false);
            if (--m_waiting == 0)
                finish(true);
        });
    }
    // A player that did not get the request never exits on its own.
    if (refused) {
        finish(false);
        return;
    }
    m_waiting = m_pidfds.size();
#endif

    if (m_waiting == 0) {
        finish(true);
        return;
    }
    m_timeout.start();
}

void BootHandover::finish(bool exited)
{
    if (m_finished)
        return;
    m_finished = true;
    m_timeout.stop();
    closeAll();
    emit finished(exited);
}

void BootHandover::closeAll()
{
    const auto notifiers = findChildren<QSocketNotifier *>(Qt::FindDirectChildrenOnly);
    for (QSocketNotifier *notifier : notifiers) {
        notifier->setEnabled(false);
        notifier->deleteLater();
    }
#ifdef Q_OS_LINUX
    for (const int fd : std::as_const(m_pidfds))
        ::close(fd);
#endif
    m_pidfds.clear();
}
