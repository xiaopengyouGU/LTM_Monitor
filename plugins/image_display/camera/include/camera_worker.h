#ifndef CAMERA_WORKER_H
#define CAMERA_WORKER_H

#include <QImage>
#include <QObject>
#include <QByteArray>
#include "camera_def.h"
#include "mjpeg_parser.h"

#if defined(CAMERA_STATIC)
#  define CAMERA_EXPORT
#elif defined(CAMERA_LIBRARY)
#  define CAMERA_EXPORT Q_DECL_EXPORT
#else
#  define CAMERA_EXPORT Q_DECL_IMPORT
#endif

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

class CAMERA_EXPORT CameraWorker : public QObject
{
    Q_OBJECT
public:
    explicit CameraWorker(QObject *parent = nullptr);
    ~CameraWorker();

signals:
    void cameraFrameReady(const QImage &image, quint32 frameId,
                          quint64 timestampMs, int jpegSize);
    void cameraOpened(bool success, const QString &msg);
    void cameraClosed();
    void cameraError(const QString &msg);
    void cameraOnlineChanged(bool online);

public slots:
    void open(const CameraConfig &config);
    void close();

private slots:
    void do_disconnected();
    void do_readyRead();
    void do_connectTimeout();

private:
    void abortWithError(const QString &message);
    void releaseNetwork();
    void scheduleLatestFrame();
    void emitLatestFrame();

    QNetworkAccessManager *m_network = nullptr;
    QNetworkReply         *m_reply = nullptr;
    QTimer                *m_connectTimer = nullptr;
    QTimer                *m_frameTimer = nullptr;
    QByteArray             m_pendingJpeg;
    quint32                m_frameId = 0;
    quint32                m_pendingFrameId = 0;
    qint64                 m_lastFrameEmitMs = -1;
    bool                   m_connectPending = false;
    bool                   m_streamReady = false;
    MjpegParser            m_parser;
};

#endif // CAMERA_WORKER_H
