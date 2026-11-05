#ifndef RECORD_LOG_H
#define RECORD_LOG_H

#include "record_service.h"

class RECORD_SERVICE_EXPORT RecordLog final
{
public:
    static void install(RecordService *service);
    static void uninstall(RecordService *service);
    static RecordService *service();

private:
    RecordLog() = delete;
};

#define LTM_RECORD_LOG(method, message)                       \
    do {                                                      \
        RecordService *recordLogger = RecordLog::service();   \
        if (recordLogger)                                     \
            recordLogger->method(message);                    \
    } while (false)

#define LOG_DEBUG(message) LTM_RECORD_LOG(logDebug, message)
#define LOG_INFO(message)  LTM_RECORD_LOG(logInfo, message)
#define LOG_WARN(message)  LTM_RECORD_LOG(logWarn, message)
#define LOG_ERROR(message) LTM_RECORD_LOG(logError, message)

#endif // RECORD_LOG_H
