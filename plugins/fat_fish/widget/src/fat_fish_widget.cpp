#include "fat_fish_widget.h"

#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>

namespace {
#ifdef FAT_FISH_LARGE_VARIANT
constexpr int DefaultDisplayExtent = 416;
#else
constexpr int DefaultDisplayExtent = 312;
#endif
constexpr int MinimumDisplayExtent = 156;
}

FatFishWidget::FatFishWidget(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle(QStringLiteral("大肥鱼"));
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);
    setAutoFillBackground(false);

    m_image.load(QStringLiteral(":/fat_fish/icons/fat_fish.png"));
    const QSize preferred = m_image.isNull()
                                ? QSize(DefaultDisplayExtent,
                                        DefaultDisplayExtent * 13 / 16)
                                : m_image.size().scaled(
                                      DefaultDisplayExtent,
                                      DefaultDisplayExtent,
                                      Qt::KeepAspectRatio);
    resize(preferred);
    setMinimumSize(preferred.scaled(MinimumDisplayExtent,
                                    MinimumDisplayExtent,
                                    Qt::KeepAspectRatio));

    QFont widgetFont = font();
    widgetFont.setPointSize(11);
    setFont(widgetFont);
    updateWindowMask();
}

QSize FatFishWidget::sizeHint() const
{
    return m_image.isNull()
               ? QSize(DefaultDisplayExtent, DefaultDisplayExtent * 13 / 16)
               : m_image.size().scaled(DefaultDisplayExtent,
                                       DefaultDisplayExtent,
                                       Qt::KeepAspectRatio);
}

void FatFishWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if (m_image.isNull())
        return;

    painter.drawPixmap(imageTarget(), m_image);
}

void FatFishWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateWindowMask();
}

QRect FatFishWidget::imageTarget() const
{
    const QSize imageSize = m_image.size().scaled(
        size(), Qt::KeepAspectRatio);
    return QRect((width() - imageSize.width()) / 2,
                 (height() - imageSize.height()) / 2,
                 imageSize.width(), imageSize.height());
}

void FatFishWidget::updateWindowMask()
{
    if (m_image.isNull()) {
        clearMask();
        return;
    }

    QPixmap shaped(size());
    shaped.fill(Qt::transparent);
    QPainter painter(&shaped);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawPixmap(imageTarget(), m_image);
    painter.end();
    setMask(QRegion(shaped.mask()));
}

void FatFishWidget::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);
    QAction *closeAction = menu.addAction(QStringLiteral("关闭"));
    if (menu.exec(event->globalPos()) == closeAction)
        close();
    event->accept();
}

void FatFishWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragOffset =
            event->globalPosition().toPoint() - frameGeometry().topLeft();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void FatFishWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging && (event->buttons() & Qt::LeftButton)) {
        move(event->globalPosition().toPoint() - m_dragOffset);
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void FatFishWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = false;
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}
