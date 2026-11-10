#include "jlink_manager.h"
#include "jlink_manager_private.h"
#include "jlink_worker.h"

#include <QMetaObject>
#include <QThread>

JLinkManager::Private::Private(JLinkManager *owner)
    : owner(owner)
{
    qRegisterMetaType<JLinkConfig>("JLinkConfig");
    qRegisterMetaType<JLinkProbeInfo>("JLinkProbeInfo");
    qRegisterMetaType<JLinkRttSampleBatch>("JLinkRttSampleBatch");
    qRegisterMetaType<JLinkRttStats>("JLinkRttStats");

    worker = new JLinkWorker;
    thread = new QThread(this);
    worker->moveToThread(thread);

    connect(this, &Private::probeRequested, worker, &JLinkWorker::probe);
    connect(this, &Private::flashRequested, worker, &JLinkWorker::flash);
    connect(this, &Private::rttStartRequested, worker, &JLinkWorker::startRtt);
    connect(this, &Private::rttStopRequested, worker, &JLinkWorker::stopRtt);
    connect(this, &Private::rttWriteRequested, worker, &JLinkWorker::writeRtt);
    connect(worker, &JLinkWorker::probeFinished,
            this, &Private::do_probeFinished);
    connect(worker, &JLinkWorker::flashFinished,
            this, &Private::do_flashFinished);
    connect(worker, &JLinkWorker::rttStarted,
            this, &Private::do_rttStarted);
    connect(worker, &JLinkWorker::rttStopped,
            this, &Private::do_rttStopped);
    connect(worker, &JLinkWorker::rttTextReceived,
            owner, &JLinkManager::rttTextReceived, Qt::QueuedConnection);
    connect(worker, &JLinkWorker::rttSamplesReady,
            owner, &JLinkManager::rttSamplesReady, Qt::QueuedConnection);
    connect(worker, &JLinkWorker::rttStatsChanged,
            owner, &JLinkManager::rttStatsChanged, Qt::QueuedConnection);
    connect(worker, &JLinkWorker::rttError,
            owner, &JLinkManager::rttError, Qt::QueuedConnection);
}

JLinkManager::Private::~Private()
{
    stop();
    delete worker;
}

void JLinkManager::Private::start()
{
    if (thread->isRunning())
        return;
    thread->start();
    listening = true;
}

void JLinkManager::Private::stop()
{
    listening = false;
    rttRunning = false;
    if (!thread || !thread->isRunning())
        return;
    QMetaObject::invokeMethod(worker, &JLinkWorker::stop,
                              Qt::BlockingQueuedConnection);
    thread->quit();
    thread->wait();
}

bool JLinkManager::Private::isListening() const
{
    return listening;
}

bool JLinkManager::Private::isRttRunning() const
{
    return rttRunning.load();
}

void JLinkManager::Private::do_probeFinished(
    bool success, const JLinkProbeInfo &info,
    const QString &message, const QString &log)
{
    emit owner->probeFinished(success, info, message, log);
}

void JLinkManager::Private::do_flashFinished(
    bool success, const QString &message, const QString &log)
{
    emit owner->flashFinished(success, message, log);
}

void JLinkManager::Private::do_rttStarted(bool success,
                                          const QString &message)
{
    rttRunning = success;
    emit owner->rttStarted(success, message);
}

void JLinkManager::Private::do_rttStopped()
{
    rttRunning = false;
    emit owner->rttStopped();
}

JLinkManager::JLinkManager(QObject *parent)
    : QObject(parent), pimpl(new Private(this))
{
}

JLinkManager::~JLinkManager()
{
    delete pimpl;
}

void JLinkManager::start()
{
    pimpl->start();
}

void JLinkManager::stop()
{
    pimpl->stop();
}

void JLinkManager::probe(const JLinkConfig &config)
{
    if (!pimpl->isListening()) {
        emit probeFinished(false, {}, QStringLiteral("JLink 线程未启动"), {});
        return;
    }
    emit pimpl->probeRequested(config);
}

void JLinkManager::flash(const JLinkConfig &config, const QString &hexPath)
{
    if (!pimpl->isListening()) {
        emit flashFinished(false, QStringLiteral("JLink 线程未启动"), {});
        return;
    }
    emit pimpl->flashRequested(config, hexPath);
}

void JLinkManager::startRtt(const JLinkConfig &config, int logBufferIndex,
                            int waveBufferIndex, double samplePeriodMs,
                            int firstChannel, int channelCount)
{
    if (!pimpl->isListening()) {
        emit rttStarted(false, QStringLiteral("JLink 线程未启动"));
        return;
    }
    emit pimpl->rttStartRequested(config, logBufferIndex, waveBufferIndex,
                                  samplePeriodMs, firstChannel, channelCount);
}

void JLinkManager::stopRtt()
{
    if (pimpl->isListening())
        emit pimpl->rttStopRequested();
}

bool JLinkManager::writeRtt(int bufferIndex, const QByteArray &data)
{
    if (!pimpl->isListening() || !pimpl->isRttRunning() || data.isEmpty())
        return false;
    emit pimpl->rttWriteRequested(bufferIndex, data);
    return true;
}
