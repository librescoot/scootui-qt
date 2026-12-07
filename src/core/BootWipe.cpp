#include "BootWipe.h"

#include <QDebug>
#include <QEasingCurve>
#include <QFile>
#include <QQuickWindow>
#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>
#include <memory>
#include <utility>

static bool writeAttribute(const QString &path, const QByteArray &value)
{
    QFile file(path);
    const QByteArray line = value + '\n';
    return file.open(QIODevice::WriteOnly) && file.write(line) == line.size() && file.flush();
}

BootWipe::BootWipe(QObject *parent, QString alphaPath, QString pixelAlphaPath, int durationMs)
    : QObject(parent), m_alphaPath(std::move(alphaPath)), m_pixelAlphaPath(std::move(pixelAlphaPath))
{
    m_animation.setStartValue(0.0);
    m_animation.setEndValue(1.0);
    m_animation.setDuration(durationMs);
    m_animation.setEasingCurve(QEasingCurve::InOutQuad);
    connect(&m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        setProgress(value.toReal());
    });
    connect(&m_animation, &QVariantAnimation::finished, this, [this] {
        // Only an uncovered frame may stay on screen in global alpha mode,
        // where the cover's transparent pixels would show black.
        afterPresented([this] { finish(true); });
    });

    m_timeout.setSingleShot(true);
    m_timeout.setInterval(durationMs + 2000);
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        qWarning() << "Boot wipe timed out";
        finish(false);
    });
}

void BootWipe::setWindow(QQuickWindow *window)
{
    m_window = window;
}

bool BootWipe::available() const
{
    return m_window && m_window->format().alphaBufferSize() >= 8 && QFile::exists(m_pixelAlphaPath);
}

void BootWipe::start()
{
    if (m_started)
        return;
    m_started = true;
    m_timeout.start();
    setProgress(0);
    afterPresented([this] {
        if (!writeAttribute(m_pixelAlphaPath, "1") || !writeAttribute(m_alphaPath, "255")) {
            qWarning() << "Boot wipe cannot switch the overlay to pixel alpha";
            finish(false);
            return;
        }
        m_animation.start();
    });
}

void BootWipe::setProgress(qreal progress)
{
    if (qFuzzyCompare(m_progress, progress))
        return;
    m_progress = progress;
    emit progressChanged();
    if (m_window)
        m_window->update();
}

void BootWipe::afterPresented(std::function<void()> next)
{
    if (!m_window) {
        next();
        return;
    }
    // A frame already in flight may predate the change; the second swap has it.
    auto frames = std::make_shared<int>(0);
    auto connection = std::make_shared<QMetaObject::Connection>();
    *connection = connect(m_window, &QQuickWindow::frameSwapped, this,
        [this, frames, connection, next = std::move(next)] {
            if (++*frames < 2) {
                m_window->update();
                return;
            }
            disconnect(*connection);
            next();
        }, Qt::QueuedConnection);
    m_window->update();
}

void BootWipe::finish(bool wiped)
{
    if (m_finished)
        return;
    m_finished = true;
    m_timeout.stop();
    m_animation.stop();
    setProgress(1);
    const bool visible = writeAttribute(m_pixelAlphaPath, "0") && writeAttribute(m_alphaPath, "255");
    if (!wiped)
        qWarning() << "Boot wipe direct reveal:" << visible;
    emit finished(visible);
}

TransparentFill::TransparentFill(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
}

QSGNode *TransparentFill::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGGeometryNode *>(old);
    if (!node) {
        node = new QSGGeometryNode;
        node->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 4));
        node->setFlag(QSGNode::OwnsGeometry);
        auto *material = new QSGFlatColorMaterial;
        material->setColor(Qt::transparent);
        // Unblended, the fill replaces what is below it instead of adding nothing.
        material->setFlag(QSGMaterial::Blending, false);
        node->setMaterial(material);
        node->setFlag(QSGNode::OwnsMaterial);
    }
    QSGGeometry::updateRectGeometry(node->geometry(), boundingRect());
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}
