#include "camera_manager.h"
#include "camera_manager_private.h"
#include "camera_worker.h"

#include <QThread>

CameraManager::Private::Private(CameraManager *parent)
    : QObject(parent), m_manager(parent)
{
    m_worker = new CameraWorker;
    m_thread = new QThread(this);
    m_worker->moveToThread(m_thread);

    connect(m_worker, &CameraWorker::cameraFrameReady,
            this, &Private::do_cameraFrameReady);
    connect(m_worker, &CameraWorker::cameraOpened,
            this, &Private::do_cameraOpened);
    connect(m_worker, &CameraWorker::cameraClosed,
            this, &Private::do_cameraClosed);
    connect(m_worker, &CameraWorker::cameraError,
            this, &Private::do_cameraError);
    connect(m_worker, &CameraWorker::cameraOnlineChanged,
            this, &Private::do_cameraOnlineChanged);

    connect(this, &Private::openCamera, m_worker, &CameraWorker::open);
    connect(this, &Private::closeCamera, m_worker, &CameraWorker::close);
}

CameraManager::Private::~Private()
{
    stop();
    delete m_worker;
    m_worker = nullptr;
}

void CameraManager::Private::start()
{
    if (m_thread && !m_thread->isRunning())
        m_thread->start();
}

void CameraManager::Private::stop()
{
    if (m_thread && m_thread->isRunning()) {
        QMetaObject::invokeMethod(
            m_worker, &CameraWorker::close, Qt::BlockingQueuedConnection);
        m_thread->quit();
        m_thread->wait();
    }
}

void CameraManager::Private::open(const CameraConfig &config)
{
    emit openCamera(config);
}

void CameraManager::Private::close()
{
    emit closeCamera();
}

void CameraManager::Private::do_cameraFrameReady(
    const QImage &image, quint32 frameId, quint64 timestampMs, int jpegSize)
{
    emit m_manager->cameraFrameReady(image, frameId, timestampMs, jpegSize);
}

void CameraManager::Private::do_cameraOpened(bool success, const QString &msg)
{
    emit m_manager->cameraOpened(success, msg);
}

void CameraManager::Private::do_cameraClosed()
{
    emit m_manager->cameraClosed();
}

void CameraManager::Private::do_cameraError(const QString &msg)
{
    emit m_manager->cameraError(msg);
}

void CameraManager::Private::do_cameraOnlineChanged(bool online)
{
    emit m_manager->cameraOnlineChanged(online);
}

CameraManager::CameraManager(QObject *parent)
    : QObject(parent), pimpl(new Private(this))
{
}

CameraManager::~CameraManager() = default;

void CameraManager::start()                          { pimpl->start(); }
void CameraManager::stop()                           { pimpl->stop(); }
void CameraManager::open(const CameraConfig &config) { pimpl->open(config); }
void CameraManager::close()                          { pimpl->close(); }
