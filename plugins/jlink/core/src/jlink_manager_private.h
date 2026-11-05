#ifndef JLINK_MANAGER_PRIVATE_H
#define JLINK_MANAGER_PRIVATE_H

#include <QObject>

#include "jlink_manager.h"

class QThread;
class JLinkWorker;

class JLinkManager::Private : public QObject
{
    Q_OBJECT
public:
    explicit Private(JLinkManager *owner);
    ~Private() override;

    void start();
    void stop();
    bool isListening() const;

signals:
    void probeRequested(const JLinkConfig &config);
    void flashRequested(const JLinkConfig &config, const QString &hexPath);

private slots:
    void do_probeFinished(bool success, const JLinkProbeInfo &info,
                          const QString &message, const QString &log);
    void do_flashFinished(bool success, const QString &message,
                          const QString &log);

private:
    JLinkManager *owner = nullptr;
    QThread *thread = nullptr;
    JLinkWorker *worker = nullptr;
    bool listening = false;
};

#endif // JLINK_MANAGER_PRIVATE_H
