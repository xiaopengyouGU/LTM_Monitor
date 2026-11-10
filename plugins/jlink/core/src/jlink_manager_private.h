#ifndef JLINK_MANAGER_PRIVATE_H
#define JLINK_MANAGER_PRIVATE_H

#include <QObject>
#include <atomic>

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
    bool isRttRunning() const;

signals:
    void probeRequested(const JLinkConfig &config);
    void flashRequested(const JLinkConfig &config, const QString &hexPath);
    void rttStartRequested(const JLinkConfig &config, int logBufferIndex,
                           int waveBufferIndex, double samplePeriodMs,
                           int firstChannel, int channelCount);
    void rttStopRequested();
    void rttWriteRequested(int bufferIndex, const QByteArray &data);

private slots:
    void do_probeFinished(bool success, const JLinkProbeInfo &info,
                          const QString &message, const QString &log);
    void do_flashFinished(bool success, const QString &message,
                          const QString &log);
    void do_rttStarted(bool success, const QString &message);
    void do_rttStopped();

private:
    JLinkManager *owner = nullptr;
    QThread *thread = nullptr;
    JLinkWorker *worker = nullptr;
    bool listening = false;
    std::atomic_bool rttRunning = false;
};

#endif // JLINK_MANAGER_PRIVATE_H
