#include "camera_manager.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QEventLoop>
#include <QImage>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

namespace {

constexpr int kCycleCount = 20;
constexpr auto kBoundary = "ltm-reconnect-boundary";

QByteArray makeStreamResponse()
{
    QImage image(32, 24, QImage::Format_RGB32);
    image.fill(QColor(30, 120, 210));

    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "JPG", 85))
        return {};

    const QByteArray part =
        QByteArrayLiteral("--") + kBoundary + QByteArrayLiteral("\r\n")
        + QByteArrayLiteral("Content-Type: image/jpeg\r\nContent-Length: ")
        + QByteArray::number(jpeg.size()) + QByteArrayLiteral("\r\n\r\n")
        + jpeg + QByteArrayLiteral("\r\n");
    return QByteArrayLiteral("HTTP/1.1 200 OK\r\n")
        + QByteArrayLiteral("Content-Type: multipart/x-mixed-replace; boundary=")
        + kBoundary + QByteArrayLiteral("\r\n\r\n") + part;
}

}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QByteArray response = makeStreamResponse();
    if (response.isEmpty())
        return 77;

    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0))
        return 2;

    QObject::connect(&server, &QTcpServer::newConnection, &app, [&]() {
        QTcpSocket *socket = server.nextPendingConnection();
        socket->write(response);

        auto *frames = new QTimer(socket);
        QObject::connect(frames, &QTimer::timeout, socket,
                         [socket, part = response.mid(response.indexOf("--"))]() {
            if (socket->state() == QAbstractSocket::ConnectedState)
                socket->write(part);
        });
        frames->start(50);
    });

    CameraManager manager;
    manager.start();
    CameraConfig config;
    config.url = QStringLiteral("http://127.0.0.1:%1/stream")
                     .arg(server.serverPort());

    for (int cycle = 0; cycle < kCycleCount; ++cycle) {
        QEventLoop wait;
        bool received = false;
        QString error;

        const auto frameConnection = QObject::connect(
            &manager, &CameraManager::cameraFrameReady, &wait,
            [&](const QImage &, quint32, quint64, int) {
                received = true;
                wait.quit();
            });
        const auto openedConnection = QObject::connect(
            &manager, &CameraManager::cameraOpened, &wait,
            [&](bool success, const QString &message) {
                if (!success) {
                    error = message;
                    wait.quit();
                }
            });

        QTimer timeout;
        timeout.setSingleShot(true);
        QObject::connect(&timeout, &QTimer::timeout, &wait, &QEventLoop::quit);
        timeout.start(3000);

        manager.open(config);
        wait.exec();
        QObject::disconnect(frameConnection);
        QObject::disconnect(openedConnection);

        if (!received || !error.isEmpty()) {
            manager.stop();
            return 3;
        }

        manager.close();
        QEventLoop pause;
        QTimer::singleShot(5, &pause, &QEventLoop::quit);
        pause.exec();
    }

    manager.stop();
    return 0;
}
