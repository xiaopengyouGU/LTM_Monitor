#include "canfd_controller.h"

#include <QDateTime>
#include <QFileInfo>
#include <QPluginLoader>

CanfdController::CanfdController(int vendor, QObject *parent) : QObject(parent), m_vendor(vendor) {}

quint32 CanfdController::apiVersion() const {  return CANFD_CONTROLLER_API_VERSION; }
int CanfdController::vendor() const         {  return m_vendor; }
void CanfdController::setPackageDirectory(const QString &directory) {   m_packageDirectory = directory; }
QString CanfdController::packageDirectory() const   {   return m_packageDirectory; }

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

    static const uint8_t kDlcToLength[16] =
        {0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 16, 20, 24, 32, 48, 64};
    uint8_t dlc = frame.len;
    if (dlc > 8)
        dlc = uint8_t(8U + ((dlc - 8U + 3U) >> 2));
    if (dlc > 15)
        dlc = 15;

    const uint8_t wireLength = kDlcToLength[dlc];
    frame.data = frame.data.left(frame.len);
    frame.data.append(wireLength - frame.data.size(), '\0');
    frame.len = wireLength;
    return {};
}

qint64 CanfdController::deviceUsToEpochMs(qint64 timestampUs)
{
    if (timestampUs <= 0)
        return 0;
    if (!m_deviceOffsetReady) {
        m_epochOffsetMs = QDateTime::currentMSecsSinceEpoch() - timestampUs / 1000;
        m_deviceOffsetReady = true;
    }
    return timestampUs / 1000 + m_epochOffsetMs;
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
