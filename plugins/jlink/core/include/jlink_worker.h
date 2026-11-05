#ifndef JLINK_WORKER_H
#define JLINK_WORKER_H

#include <QObject>

#include "jlink_types.h"

class JLINK_CORE_EXPORT JLinkWorker : public QObject
{
    Q_OBJECT
public:
    explicit JLinkWorker(QObject *parent = nullptr);
    ~JLinkWorker() override;

signals:
    void probeFinished(bool success, const JLinkProbeInfo &info,
                       const QString &message, const QString &log);
    void flashFinished(bool success, const QString &message,
                       const QString &log);

public slots:
    void probe(const JLinkConfig &config);
    void flash(const JLinkConfig &config, const QString &hexPath);
    void stop();

private:
    Q_DISABLE_COPY(JLinkWorker)
    class Private;
    Private *pimpl = nullptr;
};

#endif // JLINK_WORKER_H
