#include "camera_widget.h"

#include <QApplication>
#include <QImage>
#include <QLabel>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QWheelEvent>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    QTemporaryDir tempDir;
    if (!tempDir.isValid())
        return 2;

    const QString sourcePath = tempDir.filePath(QStringLiteral("source.png"));
    const QString savedPath = tempDir.filePath(QStringLiteral("saved.jpg"));

    QImage source(160, 90, QImage::Format_RGB32);
    source.fill(QColor(20, 120, 200));
    if (!source.save(sourcePath, "PNG"))
        return 3;

    CameraWidget widget;
    if (widget.hasImage() || widget.saveImageFile(savedPath))
        return 4;
    widget.show();
    app.processEvents();
    if (!widget.loadImageFile(sourcePath) || !widget.hasImage())
        return 5;

    auto *imageLabel = widget.findChild<QLabel *>(
        QStringLiteral("labCameraImage"));
    if (!imageLabel || imageLabel->pixmap().isNull())
        return 6;
    const QSize fittedSize = imageLabel->pixmap().size();

    QWheelEvent wheel(
        QPointF(20, 20), QPointF(20, 20), QPoint(), QPoint(0, 120),
        Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(imageLabel, &wheel);
    if (imageLabel->pixmap().width() <= fittedSize.width())
        return 7;

    QMouseEvent doubleClick(
        QEvent::MouseButtonDblClick, QPointF(20, 20), QPointF(20, 20),
        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(imageLabel, &doubleClick);
    if (imageLabel->pixmap().size() != fittedSize)
        return 8;

    if (!widget.saveImageFile(savedPath))
        return 9;

    const QImage saved(savedPath);
    if (saved.isNull() || saved.size() != source.size())
        return 10;
    return 0;
}
