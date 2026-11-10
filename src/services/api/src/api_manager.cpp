#include "api_manager.h"
#include "api_manager_private.h"

#include <QMetaObject>

ApiManager::Private::Private(ApiManager *owner, const ApiConfig &config) : owner(owner), config(config)
{
    worker = new ApiWorker;
    thread = new QThread(this);
    worker->moveToThread(thread);

    connect(this, &Private::startWorker,  worker, &ApiWorker::start);
    connect(this, &Private::channelBatch, worker, &ApiWorker::appendChannelData);
    connect(worker, &ApiWorker::serverStarted, this, &Private::do_serverStarted);
    connect(worker, &ApiWorker::dataDropped,   this, &Private::do_dataDropped);
    connect(worker, &ApiWorker::channelBatchReceived, this, &Private::do_channelBatchReceived);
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

void ApiManager::Private::do_serverStarted(bool success, const QString &message,
                                            quint16 value)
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
}

ApiManager::~ApiManager()                                 { delete pimpl; }
void ApiManager::start()                                  { pimpl->start(); }
void ApiManager::stop()                                   { pimpl->stop(); }
bool ApiManager::isRunning() const                        { return pimpl->isRunning(); }
quint16 ApiManager::listenPort() const                    { return pimpl->listenPort(); }
void ApiManager::appendChannelData(const QList<ChannelData> &data)  { pimpl->appendChannelData(data); }
