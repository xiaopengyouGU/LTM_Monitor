#ifndef JLINK_MANAGER_H
#define JLINK_MANAGER_H

#include <QByteArray>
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
    void startRtt(const JLinkConfig &config, int logBufferIndex,
                  int waveBufferIndex, double samplePeriodMs,
                  int firstChannel, int channelCount);
    void stopRtt();
    bool writeRtt(int bufferIndex, const QByteArray &data);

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

private:
    Q_DISABLE_COPY(JLinkManager)
    class Private;
    Private *pimpl = nullptr;
};

#endif // JLINK_MANAGER_H
