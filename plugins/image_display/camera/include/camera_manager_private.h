#ifndef CAMERA_MANAGER_PRIVATE_H
#define CAMERA_MANAGER_PRIVATE_H

#include "camera_manager.h"

class CameraWorker;
class QThread;

class CAMERA_EXPORT CameraManager::Private : public QObject
{
    Q_OBJECT
public:
    explicit Private(CameraManager *parent);
    ~Private();

    void start();
    void stop();
    void open(const CameraConfig &config);
    void close();

signals:
    void openCamera(const CameraConfig &config);
    void closeCamera();

private slots:
    void do_cameraFrameReady(const QImage &image, quint32 frameId,
                             quint64 timestampMs, int jpegSize);
    void do_cameraOpened(bool success, const QString &msg);
    void do_cameraClosed();
    void do_cameraError(const QString &msg);
    void do_cameraOnlineChanged(bool online);

private:
    CameraManager *m_manager = nullptr;
    QThread       *m_thread = nullptr;
    CameraWorker  *m_worker = nullptr;
};

#endif // CAMERA_MANAGER_PRIVATE_H
