#include "canfd_controller.h"

#include <QDateTime>
#include <QFileInfo>
#include <QPluginLoader>
#include <QtEndian>

#include <cmath>
#include <cstring>
#include <limits>

namespace
{
    const quint8 kDlcToLength[16] =
        {0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 16, 20, 24, 32, 48, 64};

    void writeLe32(QByteArray &data, int offset, quint32 value)
    {
        value = qToLittleEndian(value);
        std::memcpy(data.data() + offset, &value, sizeof(value));
    }
}

CanfdController::CanfdController(int vendor, QObject *parent) : QObject(parent), m_vendor(vendor) {}

quint32 CanfdController::apiVersion() const {  return CANFD_CONTROLLER_API_VERSION; }
int CanfdController::vendor() const         {  return m_vendor; }
void CanfdController::setPackageDirectory(const QString &directory) {   m_packageDirectory = directory; }
QString CanfdController::packageDirectory() const   {   return m_packageDirectory; }

quint8 CanfdController::lengthToDlc(int length)
{
    if (length <= 8)
        return quint8(qBound(0, length, 8));
    if (length <= 12)       return 9;
    if (length <= 16)       return 10;
    if (length <= 20)       return 11;
    if (length <= 24)       return 12;
    if (length <= 32)       return 13;
    if (length <= 48)       return 14;
    return 15;
}

int CanfdController::dlcToLength(quint8 dlc)
{
    return kDlcToLength[qMin<quint8>(dlc, 15)];
}

QString CanfdController::makeBitTiming(
    quint32 baud, quint32 fclk, const CanfdBitTimingConst &limits,
    double samplePoint, int targetTicks, CanfdBitTiming &timing)
{
    if (baud == 0 || fclk == 0)
        return QStringLiteral("CAN-FD 时钟或波特率无效");

    samplePoint = qBound(0.5, samplePoint, 0.95);
    double bestError = std::numeric_limits<double>::max();
    double bestScore = bestError;

    const quint32 brpMin = qMax(1U, limits.brpMin);
    const quint32 brpMax = qMax(brpMin, limits.brpMax);
    const quint32 brpInc = qMax(1U, limits.brpInc);
    const int tseg1Min = qMax(1U, limits.tseg1Min);
    const int tseg1Max = qMax(quint32(tseg1Min), limits.tseg1Max);
    const int tseg2Min = qMax(1U, limits.tseg2Min);
    const int tseg2Max = qMax(quint32(tseg2Min), limits.tseg2Max);
    const int sjwMax = qMax(1U, limits.sjwMax);

    for (quint32 brp = brpMin;
         brp <= brpMax; brp += brpInc) {
        const double rawTicks = fclk / (double(baud) * brp);
        const int rounded = int(std::llround(rawTicks));
        for (int total = rounded - 1; total <= rounded + 1; ++total) {
            if (total < 4)
                continue;

            int phase2 = int(std::llround((total - 1)
                                          * (1.0 - samplePoint)));
            phase2 = qBound(tseg2Min, phase2, tseg2Max);
            const int tseg1 = total - 1 - phase2;
            if (tseg1 < tseg1Min || tseg1 > tseg1Max)
                continue;

            const int sjw = qBound(1, phase2, sjwMax);
            const double actual =
                fclk / (double(brp) * (1 + tseg1 + phase2));
            const double error = std::fabs(actual - baud) / baud;
            const double score =
                error * 1000000.0
                + std::abs(total - targetTicks) * 0.001;
            if (score >= bestScore)
                continue;

            bestScore = score;
            bestError = error;
            timing.propSeg = 1;
            timing.phaseSeg1 = quint32(tseg1 - 1);
            timing.phaseSeg2 = quint32(phase2);
            timing.sjw = quint32(sjw);
            timing.brp = brp;
        }
    }

    if (!timing.brp)
        return QStringLiteral("无法为 %1 bit/s 生成 CAN-FD 时序").arg(baud);
    if (bestError > 0.005) {
        return QStringLiteral("CAN-FD 无法在 0.5% 误差内生成 %1 bit/s 时序")
            .arg(baud);
    }
    return {};
}

QByteArray CanfdController::packTiming(const CanfdBitTiming &timing)
{
    QByteArray data(20, '\0');
    writeLe32(data, 0, timing.propSeg);
    writeLe32(data, 4, timing.phaseSeg1);
    writeLe32(data, 8, timing.phaseSeg2);
    writeLe32(data, 12, timing.sjw);
    writeLe32(data, 16, timing.brp);
    return data;
}

QString CanfdController::preparePayload(CanfdFrame &frame)
{
    if (!frame.isFd) {
        if (frame.len > 8)
            return QStringLiteral("经典 CAN 帧最多 8 字节");
        frame.data = frame.data.left(frame.len);
        frame.data.append(frame.len - frame.data.size(), '\0');
        return {};
    }

    if (frame.len > 64)
        return QStringLiteral("CAN-FD 帧最多 64 字节");

    const int wireLength = dlcToLength(lengthToDlc(frame.len));
    frame.data = frame.data.left(frame.len);
    frame.data.append(wireLength - frame.data.size(), '\0');
    frame.len = quint8(wireLength);
    return {};
}

qint64 CanfdController::deviceUsToEpochMs(quint64 timestampUs)
{
    if (timestampUs == 0)
        return 0;
    const qint64 timestampMs = qint64(timestampUs / 1000);
    if (!m_deviceOffsetReady) {
        m_epochOffsetMs = QDateTime::currentMSecsSinceEpoch() - timestampMs;
        m_deviceOffsetReady = true;
    }
    return timestampMs + m_epochOffsetMs;
}

void CanfdController::resetEpochCalibration()
{
    m_epochOffsetMs = 0;
    m_deviceOffsetReady = false;
}

namespace
{
    class LoadedCanfdController final : public CanfdController
    {
    public:
        LoadedCanfdController(QPluginLoader *loader, CanfdController *controller)
            : CanfdController(controller->vendor()) , m_loader(loader) , m_controller(controller) {}

        ~LoadedCanfdController() override
        {
            if (m_controller)       m_controller->close();
            m_controller = nullptr;
            if (m_loader) {
                m_loader->unload();
                delete m_loader;
                m_loader = nullptr;
            }
        }

        QString open(const CanfdConfig &config) override
        {
            return m_controller->open(config);
        }

        QString close() override
        {
            return m_controller->close();
        }

        bool isOpen() const override
        {
            return m_controller->isOpen();
        }

        bool isActive() override
        {
            return m_controller->isActive();
        }

        int channelCount() const override
        {
            return m_controller->channelCount();
        }

        QString transmit(const CanfdFrame &frame) override
        {
            return m_controller->transmit(frame);
        }

        QString receive(int channel, QList<CanfdFrame> &frames) override
        {
            return m_controller->receive(channel, frames);
        }

        uint32_t channelErrorCode(int channel) override
        {
            return m_controller->channelErrorCode(channel);
        }

        QString deviceInfo() const override
        {
            return m_controller->deviceInfo();
        }

    private:
        QPluginLoader   *m_loader = nullptr;
        CanfdController *m_controller = nullptr;
    };
}

CanfdController *CanfdController::create(const QString &filePath, int expectedVendor, QString &error)
{
    error.clear();
    auto *loader = new QPluginLoader(filePath);
    QObject *instance = loader->instance();
    auto *controller = dynamic_cast<CanfdController *>(instance);
    if (!instance || !controller) {
        error = QStringLiteral("%1：%2").arg(QFileInfo(filePath).fileName(), loader->errorString());
        loader->unload();
        delete loader;
        return nullptr;
    }
    if (controller->apiVersion() != CANFD_CONTROLLER_API_VERSION
        || controller->vendor() != expectedVendor) {
        error = QStringLiteral("%1：Controller 接口版本或 vendor 不匹配").arg(QFileInfo(filePath).fileName());
        loader->unload();
        delete loader;
        return nullptr;
    }

    controller->setPackageDirectory(QFileInfo(filePath).absolutePath());
    return new LoadedCanfdController(loader, controller);
}
