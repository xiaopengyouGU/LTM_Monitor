#include "api_manager.h"
#include "api_manager_private.h"

#include <QMetaObject>
#include <utility>

ApiManager::Private::Private(ApiManager *owner, const ApiConfig &config) : owner(owner), config(config)
{
    worker = new ApiWorker;
    thread = new QThread(this);
    worker->moveToThread(thread);

    /* Private -> ApiWorker */
    connect(this,   &Private::startWorker,              worker, &ApiWorker::start);
    connect(this,   &Private::channelBatch,             worker, &ApiWorker::appendChannelData);
    connect(this,   &Private::transportStateChanged,    worker, &ApiWorker::updateTransportState);
    connect(this,   &Private::serialPortsUpdated,       worker, &ApiWorker::updateSerialPorts);
    connect(this,   &Private::transportEventAdded,      worker, &ApiWorker::appendTransportEvent);

    /* ApiWorker -> Private */
    connect(worker, &ApiWorker::serverStarted,          this,   &Private::do_serverStarted);
    connect(worker, &ApiWorker::dataDropped,            this,   &Private::do_dataDropped);
    connect(worker, &ApiWorker::channelBatchReceived,   this,   &Private::do_channelBatchReceived);
    connect(worker, &ApiWorker::channelSamplesReceived, owner,
            &ApiManager::channelSamplesReceived);

    /* ApiWorker -> ApiManager (serial) */
    connect(worker, &ApiWorker::serialOpenRequested,            owner, &ApiManager::serialOpenRequested);
    connect(worker, &ApiWorker::serialCloseRequested,           owner, &ApiManager::serialCloseRequested);
    connect(worker, &ApiWorker::serialSendRequested,            owner, &ApiManager::serialSendRequested);
    connect(worker, &ApiWorker::serialProtocolRequested,        owner, &ApiManager::serialProtocolRequested);
    connect(worker, &ApiWorker::serialPeriodSendRequested,      owner, &ApiManager::serialPeriodSendRequested);
    connect(worker, &ApiWorker::serialStopPeriodSendRequested,  owner, &ApiManager::serialStopPeriodSendRequested);

    /* ApiWorker -> ApiManager (canfd) */
    connect(worker, &ApiWorker::canfdOpenRequested,             owner, &ApiManager::canfdOpenRequested);
    connect(worker, &ApiWorker::canfdCloseRequested,            owner, &ApiManager::canfdCloseRequested);
    connect(worker, &ApiWorker::canfdSendRequested,             owner, &ApiManager::canfdSendRequested);
    connect(worker, &ApiWorker::canfdStopSendRequested,         owner, &ApiManager::canfdStopSendRequested);

    /* ApiWorker -> ApiManager (ethernet) */
    connect(worker, &ApiWorker::ethernetOpenRequested,          owner, &ApiManager::ethernetOpenRequested);
    connect(worker, &ApiWorker::ethernetCloseRequested,         owner, &ApiManager::ethernetCloseRequested);

    /* ApiWorker -> ApiManager (ltm) */
    connect(worker, &ApiWorker::ltmStartRequested,              owner, &ApiManager::ltmStartRequested);
    connect(worker, &ApiWorker::ltmStopRequested,               owner, &ApiManager::ltmStopRequested);
    connect(worker, &ApiWorker::ltmResetRequested,              owner, &ApiManager::ltmResetRequested);
    connect(worker, &ApiWorker::ltmTextRequested,               owner, &ApiManager::ltmTextRequested);
    connect(worker, &ApiWorker::ltmTargetRequested,             owner, &ApiManager::ltmTargetRequested);
    connect(worker, &ApiWorker::ltmPidParametersRequested,      owner, &ApiManager::ltmPidParametersRequested);
    connect(worker, &ApiWorker::ltmPidPeriodRequested,          owner, &ApiManager::ltmPidPeriodRequested);
}
ApiManager::Private::~Private()
{
    stop();
    delete worker;
}

void ApiManager::Private::start()
{
    if (thread->isRunning())    return;
    thread->start();
    emit startWorker(config);
}

void ApiManager::Private::stop()
{
    if (!thread || !thread->isRunning())    return;

    QMetaObject::invokeMethod(worker, &ApiWorker::stop, Qt::BlockingQueuedConnection);
    thread->quit();
    thread->wait();
    listening = false;
    port = 0;
}

void ApiManager::Private::appendChannelData(const QList<ChannelData> &data)
{
    if (thread && thread->isRunning())
        emit channelBatch(data);
}

void ApiManager::Private::setTransportState(
    const QString &transport, bool online, const QString &message)
{
    if (thread && thread->isRunning())
        emit transportStateChanged(transport, online, message);
}

void ApiManager::Private::setSerialPorts(const QStringList &ports)
{
    if (thread && thread->isRunning())
        emit serialPortsUpdated(ports);
}

void ApiManager::Private::appendTransportEvent(ApiTransportEvent event)
{
    if (thread && thread->isRunning())
        emit transportEventAdded(std::move(event));
}

void ApiManager::Private::do_serverStarted(bool success, const QString &message, quint16 value)
{
    listening = success;
    port = success ? value : 0;
    emit owner->serverStarted(success, message, value);
}

void ApiManager::Private::do_dataDropped(quint64 total)
{
    emit owner->dataDropped(total);
}

void ApiManager::Private::do_channelBatchReceived(int firstChannel, const QList<double> &values)
{
    emit owner->channelBatchReceived(firstChannel, values);
}

ApiManager::ApiManager(const ApiConfig &config, QObject *parent)
    : QObject(parent), pimpl(new Private(this, config))
{
    qRegisterMetaType<ApiConfig>("ApiConfig");
    qRegisterMetaType<QList<ChannelData>>("QList<ChannelData>");
    qRegisterMetaType<QList<double>>("QList<double>");
    qRegisterMetaType<DHubSerialConfig>("DHubSerialConfig");
    qRegisterMetaType<DHubCanfdConfig>("DHubCanfdConfig");
    qRegisterMetaType<DHubEthernetConfig>("DHubEthernetConfig");
    qRegisterMetaType<DHubCanfdFrame>("DHubCanfdFrame");
    qRegisterMetaType<DHubCanfdFrameRow>("DHubCanfdFrameRow");
    qRegisterMetaType<QList<DHubCanfdFrame>>("QList<DHubCanfdFrame>");
    qRegisterMetaType<QList<DHubCanfdFrameRow>>("QList<DHubCanfdFrameRow>");
    qRegisterMetaType<ApiTransportEvent>("ApiTransportEvent");
}

ApiManager::~ApiManager()                                 { delete pimpl; }
void ApiManager::start()                                  { pimpl->start(); }
void ApiManager::stop()                                   { pimpl->stop(); }
bool ApiManager::isRunning() const                        { return pimpl->isRunning(); }
quint16 ApiManager::listenPort() const                    { return pimpl->listenPort(); }
void ApiManager::appendChannelData(const QList<ChannelData> &data)  { pimpl->appendChannelData(data); }
void ApiManager::setTransportState(const QString &transport, bool online, const QString &message)
{
    pimpl->setTransportState(transport, online, message);
}
void ApiManager::setSerialPorts(const QStringList &ports)
{
    pimpl->setSerialPorts(ports);
}
void ApiManager::appendTransportEvent(ApiTransportEvent event)
{
    pimpl->appendTransportEvent(std::move(event));
}
