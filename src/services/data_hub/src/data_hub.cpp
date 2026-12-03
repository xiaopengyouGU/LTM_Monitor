#include "data_hub.h"
#include "data_hub_worker.h"

#include <QCoreApplication>
#include <QMetaObject>
#include <QMutex>
#include <QThread>
#include <utility>

class DataHub::Private
{
public:
    DataHub *owner = nullptr;
    QThread *thread = nullptr;
    DHubWorker *hub = nullptr;
    QMutex consoleInputMutex;
    QString consoleInputSource;
    DHubConsoleInputHandler consoleInputHandler;
};

DataHub::DataHub(QObject *parent) : QObject(parent), pimpl(new Private)
{
    pimpl->owner = this;
    pimpl->thread = new QThread(this);
    pimpl->hub = new DHubWorker;

    connect(pimpl->hub, &DHubWorker::serialOpened, this, &DataHub::serialOpened);
    connect(pimpl->hub, &DHubWorker::serialClosed, this, &DataHub::serialClosed);
    connect(pimpl->hub, &DHubWorker::serialPortsChanged, this, &DataHub::serialPortsChanged);
    connect(pimpl->hub, &DHubWorker::canfdOpened,  this, &DataHub::canfdOpened);
    connect(pimpl->hub, &DHubWorker::canfdClosed,  this, &DataHub::canfdClosed);
    connect(pimpl->hub, &DHubWorker::canfdError,   this, &DataHub::canfdError);
    connect(pimpl->hub, &DHubWorker::canfdOnlineChanged, this, &DataHub::canfdOnlineChanged);
    connect(pimpl->hub, &DHubWorker::canfdBusError,  this, &DataHub::canfdBusError);
    connect(pimpl->hub, &DHubWorker::canfdControllersChanged,
            this, &DataHub::canfdControllersChanged);
    connect(pimpl->hub, &DHubWorker::canfdDropped,   this, &DataHub::canfdDropped);
    connect(pimpl->hub, &DHubWorker::ethernetOpened, this, &DataHub::ethernetOpened);
    connect(pimpl->hub, &DHubWorker::ethernetClosed, this, &DataHub::ethernetClosed);
    connect(pimpl->hub, &DHubWorker::ethernetError,  this, &DataHub::ethernetError);
    connect(pimpl->hub, &DHubWorker::ethernetOnlineChanged,  this, &DataHub::ethernetOnlineChanged);
    connect(pimpl->hub, &DHubWorker::serialUserDataReceived, this, &DataHub::serialUserDataReceived);
    connect(pimpl->hub, &DHubWorker::textOrCommandReceived,  this, &DataHub::textOrCommandReceived);
    connect(pimpl->hub, &DHubWorker::canfdRawFramesReceived, this, &DataHub::canfdRawFramesReceived, Qt::DirectConnection);
    connect(pimpl->hub, &DHubWorker::canfdRowsReceived, this, &DataHub::canfdRowsReceived, Qt::DirectConnection);
    connect(pimpl->hub, &DHubWorker::canfdRowsSent,     this, &DataHub::canfdRowsSent,     Qt::DirectConnection);
    connect(pimpl->hub, &DHubWorker::channelDataReady,  this, &DataHub::channelDataReady,  Qt::DirectConnection);
    connect(pimpl->hub, &DHubWorker::consoleTextReady,
            this, &DataHub::consoleTextReady, Qt::QueuedConnection);
    connect(pimpl->hub, &DHubWorker::channelActualChanged,   this, &DataHub::channelActualChanged, Qt::DirectConnection);
    connect(pimpl->hub, &DHubWorker::pidActualChanged,  this, &DataHub::pidActualChanged,  Qt::DirectConnection);
    connect(pimpl->hub, &DHubWorker::pidValuesChanged,  this, &DataHub::pidValuesChanged,  Qt::DirectConnection);
}

DataHub::~DataHub()
{
    stop();
    delete pimpl->hub;
    pimpl->hub = nullptr;
    delete pimpl;
}

bool DataHub::start(QString *error)
{
    if (pimpl->thread->isRunning())
        return true;

    if (pimpl->hub->thread() != pimpl->thread)
        pimpl->hub->moveToThread(pimpl->thread);
    pimpl->thread->start();
    DHubWorker *hub = pimpl->hub;
    if (!QMetaObject::invokeMethod(
            hub, [hub]() { hub->initialize(); },
            Qt::BlockingQueuedConnection)) {
        if (error)
            *error = QStringLiteral("DataHub 初始化失败");
        pimpl->thread->quit();
        pimpl->thread->wait();
        return false;
    }
    return true;
}

void DataHub::stop()
{
    if (!pimpl->thread || !pimpl->thread->isRunning())
        return;

    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(hub, &DHubWorker::shutdown,
                              Qt::BlockingQueuedConnection);
    QMetaObject::invokeMethod(
        hub,
        [hub]() {
            hub->moveToThread(QCoreApplication::instance()->thread());
        },
        Qt::BlockingQueuedConnection);
    pimpl->thread->quit();
    pimpl->thread->wait();
}

void DataHub::openSerial(const DHubSerialConfig &config)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub, [hub, config]() { hub->openSerial(config); },
        Qt::QueuedConnection);
}

void DataHub::closeSerial()
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(hub, [hub]() { hub->closeSerial(); },
                              Qt::QueuedConnection);
}

void DataHub::openCanfd(const DHubCanfdConfig &config)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(hub, [hub, config]() { hub->openCanfd(config); },
                              Qt::QueuedConnection);
}

void DataHub::closeCanfd()
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(hub, [hub]() { hub->closeCanfd(); },
                              Qt::QueuedConnection);
}

QList<DHubCanfdControllerInfo> DataHub::canfdControllers() const
{
    QList<DHubCanfdControllerInfo> result;
    if (pimpl->thread->isRunning()) {
        DHubWorker *hub = pimpl->hub;
        QMetaObject::invokeMethod(
            hub, &DHubWorker::canfdControllers,
            Qt::BlockingQueuedConnection, &result);
    }
    return result;
}

void DataHub::rescanCanfdControllers()
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub, [hub]() { hub->rescanCanfdControllers(); },
        Qt::QueuedConnection);
}

void DataHub::openEthernet(const DHubEthernetConfig &config)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub, [hub, config]() { hub->openEthernet(config); },
        Qt::QueuedConnection);
}

void DataHub::closeEthernet()
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(hub, [hub]() { hub->closeEthernet(); },
                              Qt::QueuedConnection);
}

void DataHub::setCanfdTableVisible(bool visible)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub, [hub, visible]() { hub->setCanfdTableVisible(visible); },
        Qt::QueuedConnection);
}

void DataHub::sendStart()
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(hub, [hub]() { hub->sendStart(); },
                              Qt::QueuedConnection);
}

void DataHub::sendStop()
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(hub, [hub]() { hub->sendStop(); },
                              Qt::QueuedConnection);
}

void DataHub::sendReset()
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(hub, [hub]() { hub->sendReset(); }, Qt::QueuedConnection);
}

void DataHub::sendText(const QByteArray &data)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(hub, [hub, data]() { hub->sendText(data); }, Qt::QueuedConnection);
}

void DataHub::sendTarget(const QByteArray &data)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(hub, [hub, data]() { hub->sendTarget(data); }, Qt::QueuedConnection);
}

void DataHub::sendRawSerial(const QByteArray &data)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub, [hub, data]() { hub->sendRawSerial(data); }, Qt::QueuedConnection);
}

void DataHub::sendPidParameters(const QByteArray &data)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub, [hub, data]() { hub->sendPidParameters(data); }, Qt::QueuedConnection);
}

void DataHub::sendPidPeriod(const QByteArray &data)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub, [hub, data]() { hub->sendPidPeriod(data); }, Qt::QueuedConnection);
}

void DataHub::sendCanfdBatch(const DHubCanfdFrame &frame, int count,
                                    int intervalMs, bool idIncrease)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub,
        [hub, frame, count, intervalMs, idIncrease]() {
            hub->sendCanfdBatch(frame, count, intervalMs, idIncrease);
        },
        Qt::QueuedConnection);
}

void DataHub::stopCanfdSend()
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(hub, [hub]() { hub->stopCanfdSend(); }, Qt::QueuedConnection);
}

void DataHub::startPeriodSendText(const QByteArray &data, int intervalMs)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub,
        [hub, data, intervalMs]() {
            hub->startPeriodSendText(data, intervalMs);
        },
        Qt::QueuedConnection);
}

void DataHub::stopPeriodSend()
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(hub, [hub]() { hub->stopPeriodSend(); }, Qt::QueuedConnection);
}

void DataHub::setSerialProtocol(int protocol)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub, [hub, protocol]() { hub->setSerialProtocol(protocol); }, Qt::QueuedConnection);
}

void DataHub::setUpgradeMode(bool active)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub, [hub, active]() { hub->setUpgradeMode(active); }, Qt::QueuedConnection);
}

void DataHub::publishChannelBatch(int firstChannel, const QList<double> &values)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub, [hub, firstChannel, values]() {
            hub->publishChannelBatch(firstChannel, values);
        },
        Qt::QueuedConnection);
}

void DataHub::publishChannelSamples(
    const QString &sourceId, int firstChannel, int channelCount,
    const QList<double> &times, const QList<double> &values)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub, [hub, sourceId, firstChannel, channelCount, times, values]() {
            hub->publishChannelSamples(
                sourceId, firstChannel, channelCount, times, values);
        },
        Qt::QueuedConnection);
}

void DataHub::publishConsoleText(const QString &text)
{
    DHubWorker *hub = pimpl->hub;
    QMetaObject::invokeMethod(
        hub, [hub, text]() { hub->publishConsoleText(text); }, Qt::QueuedConnection);
}

void DataHub::setConsoleInputHandler(const QString &sourceId, DHubConsoleInputHandler handler)
{
    if (sourceId.isEmpty()) return;

    QMutexLocker locker(&pimpl->consoleInputMutex);
    if (!handler) {
        if (pimpl->consoleInputSource == sourceId) {
            pimpl->consoleInputSource.clear();
            pimpl->consoleInputHandler = {};
        }
        return;
    }
    pimpl->consoleInputSource = sourceId;
    pimpl->consoleInputHandler = std::move(handler);
}

void DataHub::clearConsoleInputHandler(const QString &sourceId)
{
    QMutexLocker locker(&pimpl->consoleInputMutex);
    if (pimpl->consoleInputSource == sourceId) {
        pimpl->consoleInputSource.clear();
        pimpl->consoleInputHandler = {};
    }
}

bool DataHub::sendConsoleInput(const QByteArray &data)
{
    DHubConsoleInputHandler handler;
    {
        QMutexLocker locker(&pimpl->consoleInputMutex);
        handler = pimpl->consoleInputHandler;
    }

    if (handler && handler(data))   return true;

    sendText(data);
    return false;
}
