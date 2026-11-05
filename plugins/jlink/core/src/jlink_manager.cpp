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

    worker = new JLinkWorker;
    thread = new QThread(this);
    worker->moveToThread(thread);

    connect(this, &Private::probeRequested, worker, &JLinkWorker::probe);
    connect(this, &Private::flashRequested, worker, &JLinkWorker::flash);
    connect(worker, &JLinkWorker::probeFinished,
            this, &Private::do_probeFinished);
    connect(worker, &JLinkWorker::flashFinished,
            this, &Private::do_flashFinished);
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
