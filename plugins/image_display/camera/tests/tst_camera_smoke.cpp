#include "camera_manager.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QImage>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

namespace {

constexpr auto kBoundary = "ltm-smoke-boundary";

QByteArray makeJpeg()
{
    QImage image(32, 24, QImage::Format_RGB32);
    image.fill(QColor(30, 120, 210));

    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "JPG", 85))
        return {};
    return jpeg;
}

QByteArray partWithLength(const QByteArray &jpeg)
{
    return QByteArrayLiteral("--") + kBoundary + QByteArrayLiteral("\r\n")
        + QByteArrayLiteral("Content-Type: image/jpeg\r\nContent-Length: ")
        + QByteArray::number(jpeg.size()) + QByteArrayLiteral("\r\n\r\n")
        + jpeg + QByteArrayLiteral("\r\n");
}

QByteArray partWithoutLength(const QByteArray &jpeg)
{
    return QByteArrayLiteral("--") + kBoundary + QByteArrayLiteral("\r\n")
        + QByteArrayLiteral("Content-Type: image/jpeg\r\n\r\n")
        + jpeg + QByteArrayLiteral("\r\n");
}

}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    const QByteArray jpeg = makeJpeg();
    if (jpeg.isEmpty())
        return 77;

    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0))
        return 2;

    CameraManager manager;
    manager.start();
    manager.start();

    int received = 0;
    QObject::connect(&manager, &CameraManager::cameraFrameReady,
                     &app, [&](const QImage &image, quint32 frameId,
                               quint64, int jpegSize) {
        if (image.size() != QSize(32, 24) || jpegSize != jpeg.size())
            app.exit(3);
        if (frameId != quint32(received))
            app.exit(4);
        if (++received == 2)
            app.exit(0);
    });

    QObject::connect(&server, &QTcpServer::newConnection, &app,
                     [&]() {
        QTcpSocket *client = server.nextPendingConnection();
        const QByteArray response =
            QByteArrayLiteral("HTTP/1.1 200 OK\r\n")
            + QByteArrayLiteral("Content-Type: multipart/x-mixed-replace; boundary=")
            + kBoundary + QByteArrayLiteral("\r\n\r\n")
            + partWithoutLength(jpeg)
            + partWithLength(jpeg);

        const QByteArray first = response.left(27);
        const QByteArray rest = response.mid(27);
        QTimer::singleShot(0, client, [client, first]() {
            client->write(first);
        });
        QTimer::singleShot(30, client, [client, rest]() {
            client->write(rest);
        });
    });

    QTimer::singleShot(5000, &app, [&app]() { app.exit(5); });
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
