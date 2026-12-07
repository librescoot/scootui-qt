#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>
#include <QVariantAnimation>

#include <functional>

class QQuickWindow;

// Reveals the dashboard over the boot animation's last frame, top down behind a
// scan line, using the overlay plane's per-pixel alpha. Below the line the UI
// draws transparent pixels (TransparentFill), so the primary plane shows
// through until the line has passed. Afterwards the plane is left opaque in
// global alpha mode, as after the crossfade.
class BootWipe : public QObject
{
    Q_OBJECT
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)
public:
    explicit BootWipe(QObject *parent = nullptr,
                      QString alphaPath = QStringLiteral("/sys/class/graphics/fb1/overlay_alpha"),
                      QString pixelAlphaPath = QStringLiteral("/sys/class/graphics/fb1/overlay_pixel_alpha"),
                      int durationMs = 450);

    void setWindow(QQuickWindow *window);
    bool available() const;
    void start();
    qreal progress() const { return m_progress; }

signals:
    void progressChanged();
    void finished(bool visible);

private:
    void setProgress(qreal progress);
    void afterPresented(std::function<void()> next);
    void finish(bool wiped);

    QString m_alphaPath;
    QString m_pixelAlphaPath;
    QPointer<QQuickWindow> m_window;
    QVariantAnimation m_animation;
    QTimer m_timeout;
    qreal m_progress = 1;
    bool m_started = false;
    bool m_finished = false;
};

// Writes fully transparent pixels over whatever is below it, alpha included.
class TransparentFill : public QQuickItem
{
    Q_OBJECT
public:
    explicit TransparentFill(QQuickItem *parent = nullptr);

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
};
