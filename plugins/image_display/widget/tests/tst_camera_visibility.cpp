#include "camera.h"
#include "camera_widget.h"

#include <QAbstractSocket>
#include <QApplication>
#include <QBuffer>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QImage>
#include <QLineEdit>
#include <QPushButton>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <functional>

namespace {

bool waitUntil(const std::function<bool()> &condition, int timeoutMs = 3000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return condition();
}

void waitMs(int durationMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < durationMs)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
}

QByteArray makeJpeg()
{
    QImage image(80, 60, QImage::Format_RGB32);
    image.fill(QColor(40, 120, 200));
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    return image.save(&buffer, "JPG", 80) ? jpeg : QByteArray();
}

}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    const QByteArray jpeg = makeJpeg();
    if (jpeg.isEmpty())
        return 2;

    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0))
        return 3;

    CameraManager manager;
    manager.start();
    int frameCount = 0;
    QObject::connect(&manager, &CameraManager::cameraFrameReady,
                     &app, [&](const QImage &, quint32, quint64, int) {
        ++frameCount;
    });

    QObject::connect(&server, &QTcpServer::newConnection, &app, [&]() {
        QTcpSocket *socket = server.nextPendingConnection();
        const QByteArray header =
            QByteArrayLiteral("HTTP/1.1 200 OK\r\n")
            + QByteArrayLiteral("Content-Type: multipart/x-mixed-replace; boundary=test\r\n\r\n");
        const QByteArray part =
            QByteArrayLiteral("--test\r\nContent-Type: image/jpeg\r\nContent-Length: ")
            + QByteArray::number(jpeg.size()) + QByteArrayLiteral("\r\n\r\n")
            + jpeg + QByteArrayLiteral("\r\n");
        socket->write(header);
        auto *sender = new QTimer(socket);
        QObject::connect(sender, &QTimer::timeout, socket, [socket, part]() {
            if (socket->state() == QAbstractSocket::ConnectedState)
                socket->write(part);
        });
        sender->start(50);
    });

    CameraWidget widget;
    widget.connectManager(&manager);
    auto *url = widget.findChild<QLineEdit *>(QStringLiteral("editCameraUrl"));
    auto *connectButton = widget.findChild<QPushButton *>(
        QStringLiteral("btnCameraConnect"));
    if (!url || !connectButton)
        return 4;

    url->setText(
        QStringLiteral("http://127.0.0.1:%1/stream").arg(server.serverPort()));
    widget.show();
    connectButton->click();
    if (!waitUntil([&]() { return frameCount > 0; }))
        return 5;

    widget.hide();
    waitMs(350);
    const int pausedFrameCount = frameCount;
    waitMs(500);
    if (frameCount > pausedFrameCount + 1)
        return 6;

    widget.show();
    if (!waitUntil([&]() { return frameCount > pausedFrameCount + 1; }))
        return 7;

    manager.stop();
    return 0;
}
