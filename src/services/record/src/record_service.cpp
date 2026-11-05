#include "record_service.h"
#include "record_log.h"

#include "record_manager.h"

#include <QPointer>
#include <utility>

namespace {
QPointer<RecordService> g_recordLogService;
}

void RecordLog::install(RecordService *service)
{
    g_recordLogService = service;
}

void RecordLog::uninstall(RecordService *service)
{
    if (g_recordLogService == service)
        g_recordLogService = nullptr;
}

RecordService *RecordLog::service()
{
    return g_recordLogService;
}

class RecordService::Private
{
public:
    RecordManager *manager = nullptr;
};

RecordService::RecordService(QObject *parent)
    : QObject(parent), pimpl(new Private)
{
    RecordLog::install(this);
    qRegisterMetaType<RecordEntry>("RecordEntry");
    qRegisterMetaType<QList<RecordEntry>>("QList<RecordEntry>");

    pimpl->manager = new RecordManager(this);
    connect(pimpl->manager, &RecordManager::parseFinished,
            this, [this](QList<RecordData> *records) {
                QList<RecordEntry> entries;
                if (records) {
                    entries.reserve(records->size());
                    for (const RecordData &record : *records) {
                        RecordEntry entry;
                        entry.id = record.id;
                        entry.priority = record.priority;
                        entry.timestamp = record.timestamp;
                        entry.content = record.content;
                        entries.append(std::move(entry));
                    }
                    delete records;
                }
                emit parseFinished(entries);
            });
    connect(pimpl->manager, &RecordManager::parseError,
            this, &RecordService::parseError);
    connect(pimpl->manager, &RecordManager::parseProgress,
            this, &RecordService::parseProgress);
}

RecordService::~RecordService()
{
    stop();
    RecordLog::uninstall(this);
    delete pimpl;
}

void RecordService::start()
{
    pimpl->manager->start();
}

void RecordService::stop()
{
    if (pimpl->manager)
        pimpl->manager->stop();
}

void RecordService::logDebug(const QString &message)
{
    pimpl->manager->logDebug(message);
}

void RecordService::logInfo(const QString &message)
{
    pimpl->manager->logInfo(message);
}

void RecordService::logWarn(const QString &message)
{
    pimpl->manager->logWarn(message);
}

void RecordService::logError(const QString &message)
{
    pimpl->manager->logError(message);
}

void RecordService::parseLogFile(const QString &filePath)
{
    pimpl->manager->parseLogFile(filePath);
}

void RecordService::parseDatabase(const QString &databasePath)
{
    pimpl->manager->parseDatabase(databasePath);
}
