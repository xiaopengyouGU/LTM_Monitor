#ifndef CAMERA_MANAGER_H
#define CAMERA_MANAGER_H

#include <QImage>
#include <QObject>
#include "camera_def.h"

#if defined(CAMERA_STATIC)
#  define CAMERA_EXPORT
#elif defined(CAMERA_LIBRARY)
#  define CAMERA_EXPORT Q_DECL_EXPORT
#else
#  define CAMERA_EXPORT Q_DECL_IMPORT
#endif

class CAMERA_EXPORT CameraManager : public QObject
{
    Q_OBJECT
public:
    explicit CameraManager(QObject *parent = nullptr);
    ~CameraManager();

    void start();
    void stop();
    void open(const CameraConfig &config);
    void close();

signals:
    void cameraFrameReady(const QImage &image, quint32 frameId,
                          quint64 timestampMs, int jpegSize);
    void cameraOpened(bool success, const QString &msg);
    void cameraClosed();
    void cameraError(const QString &msg);
    void cameraOnlineChanged(bool online);

private:
    Q_DISABLE_COPY(CameraManager)
    class Private;
    Private *pimpl = nullptr;
};

#endif // CAMERA_MANAGER_H
