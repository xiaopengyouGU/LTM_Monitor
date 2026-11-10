#include "jlink_worker.h"

#include "jlink_api.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QTimer>
#include <QtEndian>
#include <cstring>
#include <memory>

class JLinkWorker::Private
{
public:
    static constexpr int kTextReadBytes = 16 * 1024;
    static constexpr int kWaveReadBytes = 64 * 1024;
    static constexpr int kMaxPollBytes = 256 * 1024;
    static constexpr int kMaxBatchFrames = 4096;

    explicit Private(JLinkWorker *owner) : owner(owner) {}

    void setup();
    QString log(const JLinkProbeInfo &info) const;
    void stopRtt(bool notify);
    void pollRtt();
    void resetPendingWave();
    void appendWaveFrame(const char *frame);
    void processWaveBytes(const char *data, int size);
    void flushWaveBatch();
    void flushText();
    void publishStats();

    JLinkWorker *owner = nullptr;
    bool busy = false;
    bool rttRunning = false;
    int rttLogBufferIndex = 0;
    int rttWaveBufferIndex = 1;
    double rttPeriodMs = 1.0;
    int rttFirstChannel = 24;
    int rttChannelCount = 4;
    quint64 rttTextBytes = 0;
    quint64 rttWaveBytes = 0;
    quint64 rttFrames = 0;
    quint64 rttSampleIndex = 0;
    qint64 lastStatsMs = 0;
    qint64 lastDataFlushMs = 0;
    QElapsedTimer runtimeClock;
    QByteArray pendingText;
    QByteArray pendingWaveBytes;
    QByteArray textReadBuffer =
        QByteArray(kTextReadBytes, Qt::Uninitialized);
    QByteArray waveReadBuffer =
        QByteArray(kWaveReadBytes, Qt::Uninitialized);
    JLinkRttSampleBatch pendingWave;
    std::unique_ptr<JLinkApi> rttApi;
    QTimer *rttTimer = nullptr;
};

void JLinkWorker::Private::setup()
{
    rttTimer = new QTimer(owner);
    rttTimer->setTimerType(Qt::CoarseTimer);
    rttTimer->setInterval(15);
    QObject::connect(rttTimer, &QTimer::timeout,
                     owner, [this]() { pollRtt(); });
}

QString JLinkWorker::Private::log(const JLinkProbeInfo &info) const
{
    QStringList lines;
    if (!info.serialNumber.isEmpty())
        lines << QStringLiteral("J-Link S/N: %1").arg(info.serialNumber);
    if (!info.hardwareVersion.isEmpty())
        lines << QStringLiteral("Hardware version: %1").arg(info.hardwareVersion);
    if (!info.targetDevice.isEmpty())
        lines << QStringLiteral("Target device: %1").arg(info.targetDevice);
    if (!info.coreName.isEmpty())
        lines << QStringLiteral("Core family: %1").arg(info.coreName);
    if (info.idcode != 0)
        lines << QStringLiteral("IDCODE: 0x%1")
                     .arg(formatJLinkIdCode(info.idcode));
    return lines.join(QLatin1Char('\n'));
}

void JLinkWorker::Private::flushText()
{
    if (pendingText.isEmpty())
        return;
    emit owner->rttTextReceived(pendingText);
    pendingText.clear();
}

void JLinkWorker::Private::resetPendingWave()
{
    pendingWave = JLinkRttSampleBatch{};
    pendingWave.sourceId = QStringLiteral("ltm.jlink.rtt");
    pendingWave.firstChannel = rttFirstChannel;
    pendingWave.channelCount = rttChannelCount;
    pendingWave.times.reserve(kMaxBatchFrames);
    pendingWave.values.reserve(kMaxBatchFrames * rttChannelCount);
}

void JLinkWorker::Private::flushWaveBatch()
{
    if (pendingWave.times.isEmpty())
        return;
    emit owner->rttSamplesReady(pendingWave);
    pendingWave.times.clear();
    pendingWave.values.clear();
}

void JLinkWorker::Private::appendWaveFrame(const char *frame)
{
    pendingWave.times.append(
        double(rttSampleIndex) * double(rttPeriodMs) / 1000.0);
    for (int channel = 0; channel < rttChannelCount; ++channel) {
        quint32 bits = 0;
        std::memcpy(&bits,
                    frame + channel * int(sizeof(float)),
                    sizeof(bits));
        bits = qFromLittleEndian(bits);
        float value = 0.0f;
        std::memcpy(&value, &bits, sizeof(value));
        pendingWave.values.append(value);
    }
    ++rttSampleIndex;
    ++rttFrames;
    if (pendingWave.times.size() >= kMaxBatchFrames)
        flushWaveBatch();
}

void JLinkWorker::Private::processWaveBytes(const char *data, int size)
{
    if (!data || size <= 0)
        return;

    const int frameBytes = rttChannelCount * int(sizeof(float));
    int offset = 0;
    if (!pendingWaveBytes.isEmpty()) {
        const int take = qMin(frameBytes - pendingWaveBytes.size(), size);
        pendingWaveBytes.append(data, take);
        offset += take;
        if (pendingWaveBytes.size() < frameBytes)
            return;
        appendWaveFrame(pendingWaveBytes.constData());
        pendingWaveBytes.clear();
    }

    while (size - offset >= frameBytes) {
        appendWaveFrame(data + offset);
        offset += frameBytes;
    }
    if (offset < size)
        pendingWaveBytes.append(data + offset, size - offset);
}

void JLinkWorker::Private::publishStats()
{
    const qint64 now = runtimeClock.isValid() ? runtimeClock.elapsed() : 0;
    if (lastStatsMs > 0 && now - lastStatsMs < 500)
        return;
    lastStatsMs = now;

    JLinkRttStats stats;
    stats.textBytes = rttTextBytes;
    stats.waveBytes = rttWaveBytes;
    stats.frames = rttFrames;
    emit owner->rttStatsChanged(stats);
}

void JLinkWorker::Private::pollRtt()
{
    if (!rttRunning || !rttApi)
        return;

    QString error;
    int totalText = 0;
    while (totalText < 4 * kTextReadBytes) {
        const int count = rttApi->readRtt(
            rttLogBufferIndex, textReadBuffer.data(),
            textReadBuffer.size(), &error);
        if (count < 0) {
            stopRtt(true);
            emit owner->rttError(error);
            return;
        }
        if (count == 0)
            break;
        totalText += count;
        rttTextBytes += quint64(count);
        pendingText.append(textReadBuffer.constData(), count);
        if (pendingText.size() >= 128 * 1024)
            flushText();
        if (count < textReadBuffer.size())
            break;
    }

    int totalWave = 0;
    while (totalWave < kMaxPollBytes) {
        const int count = rttApi->readRtt(
            rttWaveBufferIndex, waveReadBuffer.data(),
            waveReadBuffer.size(), &error);
        if (count < 0) {
            stopRtt(true);
            emit owner->rttError(error);
            return;
        }
        if (count == 0)
            break;
        totalWave += count;
        rttWaveBytes += quint64(count);
        processWaveBytes(waveReadBuffer.constData(), count);
        if (count < waveReadBuffer.size())
            break;
    }

    const qint64 now = runtimeClock.elapsed();
    if (now - lastDataFlushMs >= 32) {
        flushText();
        flushWaveBatch();
        lastDataFlushMs = now;
    }
    publishStats();
}

void JLinkWorker::Private::stopRtt(bool notify)
{
    if (!rttRunning)
        return;

    rttTimer->stop();
    flushText();
    flushWaveBatch();
    if (rttApi)
        rttApi->stopRtt();
    rttApi.reset();
    pendingWaveBytes.clear();
    rttRunning = false;
    publishStats();
    if (notify)
        emit owner->rttStopped();
}

JLinkWorker::JLinkWorker(QObject *parent)
    : QObject(parent), pimpl(new Private(this))
{
    pimpl->setup();
}

JLinkWorker::~JLinkWorker()
{
    delete pimpl;
}

void JLinkWorker::probe(const JLinkConfig &config)
{
    if (pimpl->busy || pimpl->rttRunning) {
        emit probeFinished(false, {}, QStringLiteral("J-Link 正在执行其他操作"), {});
        return;
    }

    pimpl->busy = true;
    JLinkApi api;
    JLinkProbeInfo info;
    QString error;
    const bool success = api.probe(config, &info, &error);
    pimpl->busy = false;
    emit probeFinished(
        success, info,
        success ? QStringLiteral("J-Link 连接成功") : error,
        pimpl->log(info));
}

void JLinkWorker::flash(const JLinkConfig &config, const QString &hexPath)
{
    if (pimpl->busy || pimpl->rttRunning) {
        emit flashFinished(false, QStringLiteral("J-Link 正在执行其他操作"), {});
        return;
    }
    const QFileInfo hex(hexPath);
    if (!hex.isFile()
        || hex.suffix().compare(QStringLiteral("hex"), Qt::CaseInsensitive) != 0) {
        emit flashFinished(false, QStringLiteral("请选择有效的 HEX 文件"), {});
        return;
    }

    pimpl->busy = true;
    JLinkApi api;
    QString error;
    const bool success = api.flash(config, hex.absoluteFilePath(), &error);
    pimpl->busy = false;
    emit flashFinished(success,
                       success ? QStringLiteral("HEX 烧录成功") : error,
                       success ? QStringLiteral("Download / reset / run OK")
                               : QStringLiteral("HEX 烧录失败：%1").arg(error));
}

void JLinkWorker::stop()
{
    pimpl->stopRtt(false);
}

void JLinkWorker::startRtt(const JLinkConfig &config, int logBufferIndex,
                           int waveBufferIndex, double samplePeriodMs,
                           int firstChannel, int channelCount)
{
    if (pimpl->busy || pimpl->rttRunning) {
        emit rttStarted(false, QStringLiteral("J-Link 正在执行其他操作"));
        return;
    }
    if (logBufferIndex == waveBufferIndex) {
        emit rttStarted(false,
                        QStringLiteral("日志和波形必须使用不同的 RTT buffer"));
        return;
    }

    pimpl->busy = true;
    auto api = std::make_unique<JLinkApi>();
    QString error;
    if (!api->startRtt(config, &error)) {
        pimpl->busy = false;
        emit rttStarted(false, error);
        return;
    }

    pimpl->rttApi = std::move(api);
    pimpl->rttLogBufferIndex = qMax(0, logBufferIndex);
    pimpl->rttWaveBufferIndex = qMax(0, waveBufferIndex);
    pimpl->rttPeriodMs = qMax(0.1, samplePeriodMs);
    pimpl->rttFirstChannel = qBound(0, firstChannel, 31);
    pimpl->rttChannelCount = qBound(1, channelCount, 32);
    pimpl->rttTextBytes = 0;
    pimpl->rttWaveBytes = 0;
    pimpl->rttFrames = 0;
    pimpl->rttSampleIndex = 0;
    pimpl->lastStatsMs = 0;
    pimpl->lastDataFlushMs = 0;
    pimpl->runtimeClock.start();
    pimpl->pendingText.clear();
    pimpl->pendingWaveBytes.clear();
    pimpl->pendingWaveBytes.reserve(
        pimpl->rttChannelCount * int(sizeof(float)));
    pimpl->resetPendingWave();
    pimpl->rttRunning = true;
    pimpl->busy = false;
    emit rttStarted(true, QStringLiteral("RTT 已启动"));
    pimpl->rttTimer->start();
}

void JLinkWorker::stopRtt()
{
    pimpl->stopRtt(true);
}

void JLinkWorker::writeRtt(int bufferIndex, const QByteArray &data)
{
    if (!pimpl->rttRunning || !pimpl->rttApi)
        return;
    QString error;
    if (!pimpl->rttApi->writeRtt(bufferIndex, data, &error))
        emit rttError(error);
}
