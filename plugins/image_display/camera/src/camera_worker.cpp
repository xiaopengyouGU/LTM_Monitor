#include "camera_worker.h"

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

namespace {
constexpr qint64 kFrameIntervalMs = 100;
constexpr int kConnectTimeoutMs = 10000;

QUrl normalizeStreamUrl(const QString &text)
{
    QString value = text.trimmed();
    if (!value.contains(QStringLiteral("://")))
        value.prepend(QStringLiteral("http://"));

    QUrl url(value, QUrl::StrictMode);
    if (url.isValid()) {
        if (url.port() < 0)
            url.setPort(8000);
        if (url.path().isEmpty() || url.path() == QStringLiteral("/"))
            url.setPath(QStringLiteral("/stream"));
    }
    return url;
}

}

CameraWorker::CameraWorker(QObject *parent) : QObject(parent)
{
    qRegisterMetaType<CameraConfig>("CameraConfig");

    m_connectTimer = new QTimer(this);
    m_connectTimer->setSingleShot(true);
    m_connectTimer->setInterval(kConnectTimeoutMs);
    m_frameTimer = new QTimer(this);
    m_frameTimer->setSingleShot(true);
    connect(m_connectTimer, &QTimer::timeout,
            this, &CameraWorker::do_connectTimeout);
    connect(m_frameTimer, &QTimer::timeout,
            this, &CameraWorker::emitLatestFrame);
}

CameraWorker::~CameraWorker()
{
    close();
}

void CameraWorker::open(const CameraConfig &config)
{
    close();

    const QUrl url = normalizeStreamUrl(config.url);
    if (!url.isValid() || url.host().isEmpty()) {
        emit cameraOpened(false, QStringLiteral("MJPEG 流地址无效"));
        return;
    }
    if (url.scheme() != QStringLiteral("http")
        && url.scheme() != QStringLiteral("https")) {
        emit cameraOpened(false,
                          QStringLiteral("仅支持 HTTP/HTTPS MJPEG 地址"));
        return;
    }

    QNetworkRequest request(url);
    request.setRawHeader(
        QByteArrayLiteral("Accept"),
        QByteArrayLiteral("multipart/x-mixed-replace, image/jpeg;q=0.9, */*;q=0.1"));
    request.setRawHeader(
        QByteArrayLiteral("User-Agent"),
        QByteArrayLiteral("LTM-Monitor-ImageDisplay/1.0"));
    request.setAttribute(
        QNetworkRequest::CacheLoadControlAttribute,
        QNetworkRequest::AlwaysNetwork);

    // MJPEG 回复会持续占用连接；每次开流使用独立管理器，避免中止后耗尽连接池。
    m_network = new QNetworkAccessManager(this);
    m_frameId = 0;
    m_pendingFrameId = 0;
    m_lastFrameEmitMs = -1;
    m_streamReady = false;
    m_connectPending = true;
    m_pendingJpeg.clear();
    m_parser.clear();
    m_reply = m_network->get(request);
    connect(m_reply, &QNetworkReply::readyRead,
            this, &CameraWorker::do_readyRead);
    connect(m_reply, &QNetworkReply::finished,
            this, &CameraWorker::do_disconnected);
    m_connectTimer->start();
}

void CameraWorker::close()
{
    m_connectTimer->stop();
    m_frameTimer->stop();
    const bool wasReady = m_streamReady;
    m_connectPending = false;
    m_streamReady = false;
    m_pendingJpeg.clear();
    m_parser.clear();

    releaseNetwork();

    if (wasReady) {
        emit cameraOnlineChanged(false);
        emit cameraClosed();
    }
}

void CameraWorker::releaseNetwork()
{
    if (m_reply) {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->blockSignals(true);
        reply->abort();
        reply->deleteLater();
    }

    if (m_network) {
        QNetworkAccessManager *network = m_network;
        m_network = nullptr;
        network->clearConnectionCache();
        network->deleteLater();
    }
}

void CameraWorker::do_readyRead()
{
    if (!m_reply)
        return;

    if (!m_streamReady) {
        const int status =
            m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 0)
            return;
        if (status != 200) {
            abortWithError(
                QStringLiteral("MJPEG HTTP 状态码：%1").arg(status));
            return;
        }

        const QString contentType =
            QString::fromLatin1(m_reply->rawHeader(QByteArrayLiteral("Content-Type")));
        QString parserError;
        const QString boundary =
            MjpegParser::boundaryFromContentType(contentType, &parserError);
        if (boundary.isEmpty()
            || !m_parser.setBoundary(boundary, &parserError)) {
            abortWithError(parserError);
            return;
        }

        m_connectTimer->stop();
        m_connectPending = false;
        m_streamReady = true;
        emit cameraOnlineChanged(true);
        emit cameraOpened(true, QStringLiteral("MaixCAM MJPEG 流已连接"));
    }

    m_parser.append(m_reply->readAll());
    QByteArray jpeg;
    while (true) {
        QString parserError;
        const MjpegParser::Result result =
            m_parser.takeFrame(jpeg, &parserError);
        if (result == MjpegParser::NeedMoreData)
            break;
        if (result == MjpegParser::Error) {
            abortWithError(parserError);
            return;
        }
        m_pendingJpeg = jpeg;
        m_pendingFrameId = m_frameId++;
        scheduleLatestFrame();
    }
}

void CameraWorker::do_disconnected()
{
    if (!m_reply)
        return;

    m_connectTimer->stop();
    m_frameTimer->stop();
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    const bool wasReady = m_streamReady;
    const bool wasPending = m_connectPending;
    const QNetworkReply::NetworkError error = reply->error();
    const QString message = reply->errorString();
    m_streamReady = false;
    m_connectPending = false;
    m_pendingJpeg.clear();
    m_parser.clear();
    reply->deleteLater();

    if (wasReady) {
        emit cameraOnlineChanged(false);
        emit cameraClosed();
        if (error != QNetworkReply::OperationCanceledError)
            emit cameraError(message);
    } else if (wasPending && error != QNetworkReply::OperationCanceledError) {
        emit cameraOpened(false, message);
    }
}

void CameraWorker::do_connectTimeout()
{
    if (m_connectPending && !m_streamReady)
        abortWithError(QStringLiteral("MJPEG 流连接超时"));
}

void CameraWorker::abortWithError(const QString &message)
{
    m_connectTimer->stop();
    m_frameTimer->stop();

    const bool wasReady = m_streamReady;
    m_streamReady = false;
    m_connectPending = false;
    m_pendingJpeg.clear();
    m_parser.clear();

    releaseNetwork();

    if (wasReady) {
        emit cameraOnlineChanged(false);
        emit cameraClosed();
        emit cameraError(message);
    } else {
        emit cameraOpened(false, message);
    }
}

void CameraWorker::scheduleLatestFrame()
{
    if (m_pendingJpeg.isEmpty() || m_frameTimer->isActive()
        || !m_streamReady) {
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 elapsed =
        m_lastFrameEmitMs < 0 ? kFrameIntervalMs : now - m_lastFrameEmitMs;
    if (elapsed >= kFrameIntervalMs) {
        emitLatestFrame();
    } else {
        m_frameTimer->start(int(kFrameIntervalMs - elapsed));
    }
}

void CameraWorker::emitLatestFrame()
{
    if (m_pendingJpeg.isEmpty())
        return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastFrameEmitMs >= 0
        && now - m_lastFrameEmitMs < kFrameIntervalMs) {
        m_frameTimer->start(
            int(kFrameIntervalMs - (now - m_lastFrameEmitMs)));
        return;
    }

    QByteArray jpeg;
    jpeg.swap(m_pendingJpeg);
    const quint32 frameId = m_pendingFrameId;
    m_lastFrameEmitMs = now;

    const QImage image = QImage::fromData(jpeg, "JPG");
    if (image.isNull()) {
        emit cameraError(
            QStringLiteral("JPEG 解码失败，帧号 %1").arg(frameId));
        return;
    }
    emit cameraFrameReady(image, frameId, now, jpeg.size());
}
