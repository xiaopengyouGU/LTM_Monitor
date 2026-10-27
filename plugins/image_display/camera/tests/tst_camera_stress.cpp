#include "camera_manager.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QImage>
#include <QPainter>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

namespace {

constexpr quint32 kFrameCount = 300;
constexpr auto kBoundary = "ltm-stress-boundary";

QByteArray makeJpeg()
{
    QImage image(640, 480, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    for (int y = 0; y < image.height(); y += 16)
        painter.fillRect(0, y, image.width(), 8,
                         QColor((y * 3) % 255, (y * 5) % 255, 180));
    painter.end();

    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "JPG", 85))
        return {};
    return jpeg;
}

QByteArray makePart(const QByteArray &jpeg)
{
    return QByteArrayLiteral("--") + kBoundary + QByteArrayLiteral("\r\n")
        + QByteArrayLiteral("Content-Type: image/jpeg\r\nContent-Length: ")
        + QByteArray::number(jpeg.size()) + QByteArrayLiteral("\r\n\r\n")
        + jpeg + QByteArrayLiteral("\r\n");
}

}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QByteArray jpeg = makeJpeg();
    if (jpeg.isEmpty())
        return 77;

    QByteArray stream =
        QByteArrayLiteral("HTTP/1.1 200 OK\r\n")
        + QByteArrayLiteral("Content-Type: multipart/x-mixed-replace; boundary=")
        + kBoundary + QByteArrayLiteral("\r\n\r\n");
    const QByteArray part = makePart(jpeg);
    stream.reserve(stream.size() + int(kFrameCount) * part.size());
    for (quint32 i = 0; i < kFrameCount; ++i)
        stream.append(part);

    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0))
        return 2;

    CameraManager manager;
    manager.start();
    manager.start();

    quint32 received = 0;
    quint32 lastFrameId = 0;
    bool hasFrame = false;
    bool completionScheduled = false;
    QObject::connect(&manager, &CameraManager::cameraFrameReady,
                     &app, [&](const QImage &image, quint32 frameId,
                               quint64, int jpegSize) {
        if (image.size() != QSize(640, 480) || jpegSize != jpeg.size()) {
            app.exit(3);
            return;
        }
        if (hasFrame && frameId <= lastFrameId) {
            app.exit(4);
            return;
        }
        hasFrame = true;
        lastFrameId = frameId;
        ++received;
        if (frameId == kFrameCount - 1 && !completionScheduled) {
            completionScheduled = true;
            QTimer::singleShot(300, &app, [&]() {
                app.exit(received <= 40 ? 0 : 6);
            });
        }
    });

    QObject::connect(&server, &QTcpServer::newConnection, &app, [&]() {
        QTcpSocket *client = server.nextPendingConnection();
        for (int offset = 0; offset < stream.size(); offset += 32768) {
            const QByteArray chunk = stream.mid(offset, 32768);
            QTimer::singleShot(0, client, [client, chunk]() {
                client->write(chunk);
            });
        }
    });

    QTimer::singleShot(20000, &app, [&app]() { app.exit(5); });
    QTimer::singleShot(0, &app, [&]() {
        CameraConfig config;
        config.url = QStringLiteral("http://127.0.0.1:%1/stream")
                         .arg(server.serverPort());
        manager.open(config);
    });

    const int result = app.exec();
    manager.stop();
    return result;
}
