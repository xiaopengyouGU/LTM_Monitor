#ifndef RECORD_SERVICE_H
#define RECORD_SERVICE_H

#include <QObject>

#include "record_entry.h"

#if defined(RECORD_SERVICE_LIBRARY)
#  define RECORD_SERVICE_EXPORT Q_DECL_EXPORT
#else
#  define RECORD_SERVICE_EXPORT Q_DECL_IMPORT
#endif

class RECORD_SERVICE_EXPORT RecordService : public QObject
{
    Q_OBJECT
public:
    explicit RecordService(QObject *parent = nullptr);
    ~RecordService() override;

public slots:
    void start();
    void stop();
    void logDebug(const QString &message);
    void logInfo(const QString &message);
    void logWarn(const QString &message);
    void logError(const QString &message);
    void parseLogFile(const QString &filePath);
    void parseDatabase(const QString &databasePath);

signals:
    void parseFinished(const QList<RecordEntry> &entries);
    void parseError(const QString &message);
    void parseProgress(int current, int total);

private:
    Q_DISABLE_COPY(RecordService)
    class Private;
    Private *pimpl = nullptr;
};

#endif // RECORD_SERVICE_H
