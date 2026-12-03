#include "canfd_manager.h"
#include "canfd_manager_private.h"
#include "canfd_worker.h"

#include <QCoreApplication>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QPluginLoader>
#include <QSet>
#include <QThread>

#include <algorithm>

namespace
{
    QString defaultPluginDirectory()
    {
        return QCoreApplication::applicationDirPath() + QStringLiteral("/canfd/plugins");
    }

    CanfdDeviceInfo decodeDevice(const QJsonObject &object)
    {
        CanfdDeviceInfo device;
        device.deviceType = object.value(QStringLiteral("deviceType")).toInt();
        device.channels   = object.value(QStringLiteral("channels")).toInt(1);
        device.name       = object.value(QStringLiteral("name")).toString();
        return device;
    }
}

CanfdManager::Private::Private(CanfdManager *parent) : QObject(parent), m_manager(parent)
{
    static const bool registered = []() {
        qRegisterMetaType<CanfdFrame>("CanfdFrame");
        qRegisterMetaType<CanfdConfig>("CanfdConfig");
        qRegisterMetaType<QList<CanfdFrame>>("QList<CanfdFrame>");
        qRegisterMetaType<CanfdControllerInfo>("CanfdControllerInfo");
        qRegisterMetaType<QList<CanfdControllerInfo>>("QList<CanfdControllerInfo>");
        return true;
    }();
    Q_UNUSED(registered);

    m_worker    = new CanfdWorker;
    data_thread = new QThread(this);
    m_worker->moveToThread(data_thread);

    connect(m_worker, &CanfdWorker::canfdDataUpdated,   this, &Private::do_canfdDataUpdated);
    connect(m_worker, &CanfdWorker::canfdOpened,        this, &Private::do_canfdOpened);
    connect(m_worker, &CanfdWorker::canfdClosed,        this, &Private::do_canfdClosed);
    connect(m_worker, &CanfdWorker::canfdError,         this, &Private::do_canfdError);
    connect(m_worker, &CanfdWorker::framesSent,         this, &Private::do_framesSent);
    connect(m_worker, &CanfdWorker::canfdOnlineChanged, this, &Private::do_canfdOnlineChanged);
    connect(m_worker, &CanfdWorker::canfdBusError,      this, &Private::do_canfdBusError);

    connect(this, &Private::openCanfd,      m_worker,  &CanfdWorker::open);
    connect(this, &Private::closeCanfd,     m_worker, &CanfdWorker::close);
    connect(this, &Private::sendCanfd,      m_worker,  &CanfdWorker::send);
    connect(this, &Private::sendBatchCanfd, m_worker, &CanfdWorker::startSend);
    connect(this, &Private::stopSendCanfd,  m_worker, &CanfdWorker::stopSend);
    connect(this, &Private::setPollIntervalCanfd, m_worker, &CanfdWorker::setPollInterval);
    connect(data_thread, &QThread::started, m_worker, &CanfdWorker::start);
}

CanfdManager::Private::~Private()
{
    stop();
    delete m_worker;
}

void CanfdManager::Private::start()
{
    if (pluginDirectory.isEmpty())
        pluginDirectory = defaultPluginDirectory();
    scanControllers();
    data_thread->start();
}

void CanfdManager::Private::stop()
{
    if (data_thread->isRunning()) {
        QMetaObject::invokeMethod(
            m_worker, &CanfdWorker::stop, Qt::BlockingQueuedConnection);
    }
    data_thread->quit();
    data_thread->wait();
}

void CanfdManager::Private::setPluginDirectory(const QString &directory)
{
    if (data_thread->isRunning())       emit closeCanfd();
    pluginDirectory = directory;
    scanControllers();
}

void CanfdManager::Private::rescanControllers()
{
    scanControllers();
}

QList<CanfdControllerInfo> CanfdManager::Private::controllerList() const
{
    return controllers;
}

void CanfdManager::Private::scanControllers()
{
    QList<CanfdControllerInfo> found;
    QSet<int> vendors;

    QDirIterator iterator(
        pluginDirectory, QStringList{QStringLiteral("*.dll")},
        QDir::Files, QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        QPluginLoader probe(path);
        const QJsonObject root = probe.metaData();
        if (root.value(QStringLiteral("IID")).toString()
            != QStringLiteral(CanfdController_iid)) {
            continue;
        }

        QJsonObject metadata =  root.value(QStringLiteral("MetaData")).toObject();
        if (metadata.isEmpty()) metadata = root;

        CanfdControllerInfo info;
        info.vendor   = metadata.value(QStringLiteral("vendor")).toInt(-1);
        info.displayName = metadata.value(QStringLiteral("name")).toString();
        info.version  = metadata.value(QStringLiteral("version")).toString();
        info.filePath = QFileInfo(path).absoluteFilePath();
        const int apiVersion = metadata.value(QStringLiteral("apiVersion")).toInt();
        if (info.vendor < 0 || info.displayName.isEmpty()
            || apiVersion != CANFD_CONTROLLER_API_VERSION
            || vendors.contains(info.vendor)) {
            continue;
        }

        const QJsonArray devices = metadata.value(QStringLiteral("devices")).toArray();
        for (const QJsonValue &value : devices) {
            if (!value.isObject())
                continue;
            const CanfdDeviceInfo device = decodeDevice(value.toObject());
            if (device.deviceType >= 0 && device.channels > 0
                && !device.name.isEmpty()) {
                info.devices.append(device);
            }
        }
        if (info.devices.isEmpty())     continue;

        vendors.insert(info.vendor);
        found.append(info);
    }

    std::sort(found.begin(), found.end(),
              [](const CanfdControllerInfo &a, const CanfdControllerInfo &b) {
                  return a.vendor < b.vendor;
              });
    controllers = found;
    emit m_manager->controllersChanged(controllers);
}

void CanfdManager::Private::open(const CanfdConfig &config)
{
    for (const CanfdControllerInfo &controller : controllers) {
        if (controller.vendor == config.vendor) {
            emit openCanfd(config, controller.filePath);
            return;
        }
    }
    emit m_manager->canfdOpened(
        false, QStringLiteral("未找到 vendor=%1 的 CAN-FD Controller 插件").arg(config.vendor));
}

void CanfdManager::Private::close()
{
    emit closeCanfd();
}

void CanfdManager::Private::send(const CanfdFrame &frame)
{
    emit sendCanfd(frame);
}

void CanfdManager::Private::sendBatch(const CanfdFrame &base, int count, int intervalMs, bool idInc)
{
    emit sendBatchCanfd(base, count, intervalMs, idInc);
}

void CanfdManager::Private::stopSend()
{
    emit stopSendCanfd();
}

void CanfdManager::Private::setPollInterval(int ms)
{
    emit setPollIntervalCanfd(ms);
}

void CanfdManager::Private::do_canfdDataUpdated(const QList<CanfdFrame> &frames)
{
    emit m_manager->canfdDataUpdated(frames);
}

void CanfdManager::Private::do_canfdOpened(bool success, const QString &msg)
{
    emit m_manager->canfdOpened(success, msg);
}

void CanfdManager::Private::do_canfdClosed()
{
    emit m_manager->canfdClosed();
}

void CanfdManager::Private::do_canfdError(const QString &msg)
{
    emit m_manager->canfdError(msg);
}

void CanfdManager::Private::do_framesSent(const QList<CanfdFrame> &frames)
{
    emit m_manager->framesSent(frames);
}

void CanfdManager::Private::do_canfdOnlineChanged(bool online)
{
    emit m_manager->canfdOnlineChanged(online);
}

void CanfdManager::Private::do_canfdBusError(uint32_t errCode, int channel)
{
    emit m_manager->canfdBusError(errCode, channel);
}

bool CanfdManager::Private::isActive()
{
    bool result = false;
    if (data_thread->isRunning()) {
        QMetaObject::invokeMethod(
            m_worker, &CanfdWorker::isActive,
            Qt::BlockingQueuedConnection, &result);
    }
    return result;
}

uint32_t CanfdManager::Private::rxFrameCount()
{
    uint32_t result = 0;
    if (data_thread->isRunning()) {
        QMetaObject::invokeMethod(
            m_worker, &CanfdWorker::rxFrameCount,
            Qt::BlockingQueuedConnection, &result);
    }
    return result;
}

uint32_t CanfdManager::Private::txFrameCount()
{
    uint32_t result = 0;
    if (data_thread->isRunning()) {
        QMetaObject::invokeMethod(m_worker, &CanfdWorker::txFrameCount,
            Qt::BlockingQueuedConnection, &result);
    }
    return result;
}

CanfdManager::CanfdManager(QObject *parent) : QObject(parent), pimpl(new Private(this)) {}

CanfdManager::~CanfdManager() = default;

void CanfdManager::start() { pimpl->start(); }
void CanfdManager::stop()  { pimpl->stop(); }
void CanfdManager::setPluginDirectory(const QString &directory)
{
    pimpl->setPluginDirectory(directory);
}
void CanfdManager::rescanControllers() { pimpl->rescanControllers(); }
QList<CanfdControllerInfo> CanfdManager::controllers() const
{
    return pimpl->controllerList();
}
void CanfdManager::open(const CanfdConfig &config) { pimpl->open(config); }
void CanfdManager::close() { pimpl->close(); }
void CanfdManager::send(const CanfdFrame &frame) { pimpl->send(frame); }
void CanfdManager::sendBatch(const CanfdFrame &base, int count, int intervalMs, bool idInc)
{
    pimpl->sendBatch(base, count, intervalMs, idInc);
}
void CanfdManager::stopSend() { pimpl->stopSend(); }
void CanfdManager::setPollInterval(int ms) { pimpl->setPollInterval(ms); }
bool CanfdManager::isActive() { return pimpl->isActive(); }
uint32_t CanfdManager::rxFrameCount() { return pimpl->rxFrameCount(); }
uint32_t CanfdManager::txFrameCount() { return pimpl->txFrameCount(); }
