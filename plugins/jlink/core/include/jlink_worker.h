#ifndef JLINK_WORKER_H
#define JLINK_WORKER_H

#include <QByteArray>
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
    void rttStarted(bool success, const QString &message);
    void rttStopped();
    void rttTextReceived(const QByteArray &data);
    void rttSamplesReady(const JLinkRttSampleBatch &batch);
    void rttStatsChanged(const JLinkRttStats &stats);
    void rttError(const QString &message);

public slots:
    void probe(const JLinkConfig &config);
    void flash(const JLinkConfig &config, const QString &hexPath);
    void startRtt(const JLinkConfig &config, int logBufferIndex,
                  int waveBufferIndex, double samplePeriodMs,
                  int firstChannel, int channelCount);
    void stopRtt();
    void writeRtt(int bufferIndex, const QByteArray &data);
    void stop();

private:
    Q_DISABLE_COPY(JLinkWorker)
    class Private;
    Private *pimpl = nullptr;
};

#endif // JLINK_WORKER_H
