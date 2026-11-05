#ifndef JLINK_MANAGER_H
#define JLINK_MANAGER_H

#include <QObject>

#include "jlink_types.h"

class JLINK_CORE_EXPORT JLinkManager : public QObject
{
    Q_OBJECT
public:
    explicit JLinkManager(QObject *parent = nullptr);
    ~JLinkManager() override;

    void start();
    void stop();

public slots:
    void probe(const JLinkConfig &config);
    void flash(const JLinkConfig &config, const QString &hexPath);

signals:
    void probeFinished(bool success, const JLinkProbeInfo &info,
                       const QString &message, const QString &log);
    void flashFinished(bool success, const QString &message,
                       const QString &log);

private:
    Q_DISABLE_COPY(JLinkManager)
    class Private;
    Private *pimpl = nullptr;
};

#endif // JLINK_MANAGER_H
