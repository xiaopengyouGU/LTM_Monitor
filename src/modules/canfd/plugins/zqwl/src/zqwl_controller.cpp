#include "zqwl_controller.h"

#include "zlgcan.h"

#include <QLibrary>
#include <QStringList>

#include <cstring>
#include <vector>

namespace
{
    const int kMaxBatch = 512;

#define CHECK_RECEIVE_COUNT(count, apiName)                                  \
    do {                                                                      \
        if ((count) == 0xFFFFFFFFU)                                           \
            return QStringLiteral(apiName " 失败");                           \
        if ((count) > uint32_t(kMaxBatch))                                    \
            (count) = uint32_t(kMaxBatch);                                    \
    } while (false)

    typedef struct tagZqwlChannelErrInfo
    {
        UINT error_code;
        BYTE passive_ErrData[3];
        BYTE arLost_ErrData;
    } ZqwlChannelErrInfo;

    struct ZqwlApi
    {
        using OpenDeviceFn = DEVICE_HANDLE (FUNC_CALL *)(UINT, UINT, UINT);
        using CloseDeviceFn = UINT (FUNC_CALL *)(DEVICE_HANDLE);
        using GetDeviceInfoFn = UINT (FUNC_CALL *)(DEVICE_HANDLE, ZCAN_DEVICE_INFO *);
        using IsDeviceOnLineFn = UINT (FUNC_CALL *)(DEVICE_HANDLE);
        using InitCanFn = CHANNEL_HANDLE (FUNC_CALL *)(DEVICE_HANDLE, UINT, ZCAN_CHANNEL_INIT_CONFIG *);
        using StartCanFn = UINT (FUNC_CALL *)(CHANNEL_HANDLE);
        using TransmitFn = UINT (FUNC_CALL *)(CHANNEL_HANDLE, ZCAN_Transmit_Data *, UINT);
        using ReceiveFn = UINT (FUNC_CALL *)(CHANNEL_HANDLE, ZCAN_Receive_Data *, UINT, int);
        using TransmitFdFn = UINT (FUNC_CALL *)(CHANNEL_HANDLE, ZCAN_TransmitFD_Data *, UINT);
        using ReceiveFdFn = UINT (FUNC_CALL *)(CHANNEL_HANDLE, ZCAN_ReceiveFD_Data *, UINT, int);
        using GetIPropertyFn = IProperty *(FUNC_CALL *)(DEVICE_HANDLE);
        using ReleaseIPropertyFn = UINT (FUNC_CALL *)(IProperty *);
        using ReadChannelErrInfoFn = UINT (FUNC_CALL *)(CHANNEL_HANDLE, ZqwlChannelErrInfo *);

        OpenDeviceFn openDevice = nullptr;
        CloseDeviceFn closeDevice = nullptr;
        GetDeviceInfoFn getDeviceInfo = nullptr;
        IsDeviceOnLineFn isDeviceOnLine = nullptr;
        InitCanFn initCan = nullptr;
        StartCanFn startCan = nullptr;
        TransmitFn transmit = nullptr;
        ReceiveFn receive = nullptr;
        TransmitFdFn transmitFd = nullptr;
        ReceiveFdFn receiveFd = nullptr;
        GetIPropertyFn getIProperty = nullptr;
        ReleaseIPropertyFn releaseIProperty = nullptr;
        ReadChannelErrInfoFn readChannelErrInfo = nullptr;
    };
}

class ZqwlController::Private
{
public:
    QLibrary library;
    ZqwlApi api;
    CanfdConfig config;
    QString lastError;
    QStringList warnings;

    DEVICE_HANDLE device = INVALID_DEVICE_HANDLE;
    CHANNEL_HANDLE channels[2] = {
        INVALID_CHANNEL_HANDLE, INVALID_CHANNEL_HANDLE
    };
    IProperty *property = nullptr;
    int channelCount = 0;
    bool open = false;

    uint32_t rxTotal = 0;
    uint32_t txTotal = 0;

    template<typename T>
    bool resolve(const char *name, T &function)
    {
        function = reinterpret_cast<T>(library.resolve(name));
        return function != nullptr;
    }

    QString loadDriver(const QString &directory)
    {
        QStringList candidates;
        if (!config.driverPath.isEmpty())
            candidates.append(config.driverPath);
        candidates.append(
            directory + QStringLiteral("/lib/zlgcan.dll"));

        QStringList errors;
        for (const QString &path : candidates) {
            library.setFileName(path);
            if (!library.load()) {
                errors.append(QStringLiteral("%1：%2")
                                  .arg(path, library.errorString()));
                library.unload();
                continue;
            }

            api = ZqwlApi();
            QStringList missing;
            if (!resolve("ZCAN_OpenDevice", api.openDevice))
                missing.append(QStringLiteral("ZCAN_OpenDevice"));
            if (!resolve("ZCAN_CloseDevice", api.closeDevice))
                missing.append(QStringLiteral("ZCAN_CloseDevice"));
            if (!resolve("ZCAN_GetDeviceInf", api.getDeviceInfo))
                missing.append(QStringLiteral("ZCAN_GetDeviceInf"));
            if (!resolve("ZCAN_IsDeviceOnLine", api.isDeviceOnLine))
                missing.append(QStringLiteral("ZCAN_IsDeviceOnLine"));
            if (!resolve("ZCAN_InitCAN", api.initCan))
                missing.append(QStringLiteral("ZCAN_InitCAN"));
            if (!resolve("ZCAN_StartCAN", api.startCan))
                missing.append(QStringLiteral("ZCAN_StartCAN"));
            if (!resolve("ZCAN_Transmit", api.transmit))
                missing.append(QStringLiteral("ZCAN_Transmit"));
            if (!resolve("ZCAN_Receive", api.receive))
                missing.append(QStringLiteral("ZCAN_Receive"));
            if (!resolve("ZCAN_TransmitFD", api.transmitFd))
                missing.append(QStringLiteral("ZCAN_TransmitFD"));
            if (!resolve("ZCAN_ReceiveFD", api.receiveFd))
                missing.append(QStringLiteral("ZCAN_ReceiveFD"));
            if (!resolve("GetIProperty", api.getIProperty))
                missing.append(QStringLiteral("GetIProperty"));
            if (!resolve("ReleaseIProperty", api.releaseIProperty))
                missing.append(QStringLiteral("ReleaseIProperty"));
            if (!missing.isEmpty()) {
                errors.append(QStringLiteral("%1：缺少 %2")
                                  .arg(path, missing.join(QStringLiteral("、"))));
                library.unload();
                continue;
            }
            resolve("ZCAN_ReadChannelErrInfo", api.readChannelErrInfo);
            return {};
        }
        return QStringLiteral("zlgcan.dll 加载失败：\n%1")
            .arg(errors.join(QLatin1Char('\n')));
    }

    bool setProperty(const QString &path, const QString &value)
    {
        if (!property || !property->SetValue) {
            lastError = QStringLiteral("IProperty 不可用");
            return false;
        }
        const QByteArray key = path.toUtf8();
        const QByteArray data = value.toUtf8();
        if (property->SetValue(key.constData(), data.constData()) != 1) {
            lastError = QStringLiteral("设置属性失败：%1 = %2")
                .arg(path, value);
            return false;
        }
        return true;
    }

    bool applyBaudConfig()
    {
        for (int i = 0; i < channelCount; ++i) {
            const QString prefix = QString::number(i) + QLatin1Char('/');
            if (!setProperty(prefix + QStringLiteral("canfd_standard"),
                             QString::number(config.canfdStandard))) {
                return false;
            }
            if (config.customBaud) {
                if (!setProperty(prefix + QStringLiteral("baud_rate_custom"),
                                 config.customBaudValue)) {
                    return false;
                }
            } else if (!setProperty(
                           prefix + QStringLiteral("canfd_abit_baud_rate"),
                           QString::number(config.abitBaud))
                       || !setProperty(
                           prefix + QStringLiteral("canfd_dbit_baud_rate"),
                           QString::number(config.dbitBaud))) {
                return false;
            }
            if (!setProperty(prefix + QStringLiteral("initenal_resistance"),
                             config.resistance[i] ? QStringLiteral("1")
                                                  : QStringLiteral("0"))) {
                warnings.append(
                    QStringLiteral("通道%1 终端电阻设置被忽略").arg(i + 1));
            }
        }
        return true;
    }

};

ZqwlController::ZqwlController(QObject *parent)
    : CanfdController(1, parent), pimpl(new Private)
{
}

ZqwlController::~ZqwlController()
{
    close();
    delete pimpl;
}

QString ZqwlController::open(const CanfdConfig &config)
{
    if (config.vendor != vendor())
        return QStringLiteral("Controller vendor 不匹配");

    close();
    pimpl->config = config;
    pimpl->warnings.clear();
    pimpl->channelCount =
        config.channels < 1 ? 1 : (config.channels > 2 ? 2 : config.channels);

    QString error = pimpl->loadDriver(packageDirectory());
    if (!error.isEmpty())
        return error;

    pimpl->device = pimpl->api.openDevice(
        config.deviceType, config.deviceIndex, 0);
    if (pimpl->device == INVALID_DEVICE_HANDLE) {
        close();
        return QStringLiteral("ZCAN_OpenDevice 失败");
    }
    pimpl->property = pimpl->api.getIProperty(pimpl->device);
    if (!pimpl->property) {
        error = QStringLiteral("GetIProperty 失败");
        close();
        return error;
    }
    if (!pimpl->applyBaudConfig()) {
        error = pimpl->lastError;
        close();
        return error;
    }

    ZCAN_CHANNEL_INIT_CONFIG init;
    std::memset(&init, 0, sizeof(init));
    init.can_type = TYPE_CANFD;
    init.canfd.acc_mask = 0xFFFFFFFFU;
    for (int i = 0; i < pimpl->channelCount; ++i) {
        pimpl->channels[i] = pimpl->api.initCan(pimpl->device, i, &init);
        if (pimpl->channels[i] == INVALID_CHANNEL_HANDLE) {
            error = QStringLiteral("ZCAN_InitCAN 失败（通道 %1）").arg(i);
            close();
            return error;
        }
    }
    for (int i = 0; i < pimpl->channelCount; ++i) {
        if (pimpl->api.startCan(pimpl->channels[i]) != STATUS_OK) {
            error = QStringLiteral("ZCAN_StartCAN 失败（通道 %1）").arg(i);
            close();
            return error;
        }
    }

    pimpl->open = true;
    pimpl->rxTotal = 0;
    pimpl->txTotal = 0;
    return {};
}

QString ZqwlController::close()
{
    if (pimpl->property) {
        pimpl->api.releaseIProperty(pimpl->property);
        pimpl->property = nullptr;
    }
    if (pimpl->device != INVALID_DEVICE_HANDLE) {
        pimpl->api.closeDevice(pimpl->device);
        pimpl->device = INVALID_DEVICE_HANDLE;
    }
    for (CHANNEL_HANDLE &channel : pimpl->channels)
        channel = INVALID_CHANNEL_HANDLE;
    if (pimpl->library.isLoaded())
        pimpl->library.unload();
    pimpl->api = ZqwlApi();
    pimpl->open = false;
    return {};
}

bool ZqwlController::isOpen() const
{
    return pimpl->open;
}

bool ZqwlController::isActive()
{
    if (!pimpl->open || pimpl->device == INVALID_DEVICE_HANDLE)
        return false;
    const uint32_t status = pimpl->api.isDeviceOnLine(pimpl->device);
    return status == STATUS_ONLINE || status == STATUS_OK;
}

int ZqwlController::channelCount() const
{
    return pimpl->channelCount;
}

QString ZqwlController::transmit(const CanfdFrame &frame)
{
    if (!pimpl->open)
        return QStringLiteral("设备未打开");
    if (frame.channel >= pimpl->channelCount
        || pimpl->channels[frame.channel] == INVALID_CHANNEL_HANDLE) {
        return QStringLiteral("无效通道号：%1").arg(frame.channel);
    }

    const CHANNEL_HANDLE handle = pimpl->channels[frame.channel];
    CanfdFrame wireFrame = frame;
    const QString payloadError = preparePayload(wireFrame);
    if (!payloadError.isEmpty())
        return payloadError;

    if (!frame.isFd) {
        ZCAN_Transmit_Data data;
        std::memset(&data, 0, sizeof(data));
        data.frame.can_id = frame.id;
        data.frame.can_dlc = wireFrame.len;
        if (wireFrame.len > 0) {
            std::memcpy(data.frame.data, wireFrame.data.constData(),
                        wireFrame.len);
        }
        data.transmit_type = wireFrame.transmitType;
        if (pimpl->api.transmit(handle, &data, 1) != 1)
            return QStringLiteral("ZCAN_Transmit 失败");
        ++pimpl->txTotal;
        return {};
    }

    ZCAN_TransmitFD_Data data;
    std::memset(&data, 0, sizeof(data));
    data.frame.can_id = frame.id;
    data.frame.len = wireFrame.len;
    data.frame.flags = frame.flags & 0x0FU;
    if (wireFrame.len > 0) {
        std::memcpy(data.frame.data, wireFrame.data.constData(),
                    wireFrame.len);
    }
    data.transmit_type = wireFrame.transmitType;
    if (pimpl->api.transmitFd(handle, &data, 1) != 1)
        return QStringLiteral("ZCAN_TransmitFD 失败");
    ++pimpl->txTotal;
    return {};
}

QString ZqwlController::receive(int channel, QList<CanfdFrame> &frames)
{
    frames.clear();
    if (!pimpl->open)
        return QStringLiteral("设备未打开");
    if (channel < 0 || channel >= pimpl->channelCount
        || pimpl->channels[channel] == INVALID_CHANNEL_HANDLE) {
        return QStringLiteral("无效通道号：%1").arg(channel);
    }

    static std::vector<ZCAN_Receive_Data> canBuffer(kMaxBatch);
    static std::vector<ZCAN_ReceiveFD_Data> fdBuffer(kMaxBatch);
    const CHANNEL_HANDLE handle = pimpl->channels[channel];

    uint32_t count = pimpl->api.receive(handle, canBuffer.data(), kMaxBatch, 0);
    CHECK_RECEIVE_COUNT(count, "ZCAN_Receive");
    for (uint32_t i = 0; i < count; ++i) {
        CanfdFrame frame;
        frame.id  = canBuffer[i].frame.can_id;
        frame.len = canBuffer[i].frame.can_dlc;
        frame.channel = uint8_t(channel);
        frame.timestampUs = canBuffer[i].timestamp;
        frame.data = QByteArray(
            reinterpret_cast<const char *>(canBuffer[i].frame.data), frame.len);
        frames.append(frame);
    }

    count = pimpl->api.receiveFd(handle, fdBuffer.data(), kMaxBatch, 0);
    CHECK_RECEIVE_COUNT(count, "ZCAN_ReceiveFD");
    for (uint32_t i = 0; i < count; ++i) {
        CanfdFrame frame;
        frame.id    = fdBuffer[i].frame.can_id;
        frame.len   = fdBuffer[i].frame.len;
        frame.flags = fdBuffer[i].frame.flags;
        frame.channel = uint8_t(channel);
        frame.isFd = true;
        frame.timestampUs = fdBuffer[i].timestamp;
        frame.data = QByteArray(
            reinterpret_cast<const char *>(fdBuffer[i].frame.data), frame.len);
        frames.append(frame);
    }

    // 该 zlgcan.dll 实际返回主机 epoch 毫秒（头文件注释与实际行为不一致）。
    for (CanfdFrame &frame : frames) {
        const qint64 epochMs = qint64(frame.timestampUs);
        if (epochMs > 0) {
            frame.timestampUs = uint64_t(epochMs * 1000);
            frame.timestampEpochMs = epochMs;
        } else {
            frame.timestampUs = 0;
            frame.timestampEpochMs = 0;
        }
    }
    pimpl->rxTotal += uint32_t(frames.size());
    return {};
}

uint32_t ZqwlController::channelErrorCode(int channel)
{
    if (!pimpl->open || channel < 0 || channel >= pimpl->channelCount
        || !pimpl->api.readChannelErrInfo) {
        return 0;
    }
    ZqwlChannelErrInfo error;
    std::memset(&error, 0, sizeof(error));
    return pimpl->api.readChannelErrInfo(
               pimpl->channels[channel], &error) == STATUS_OK
            ? error.error_code : 0;
}

QString ZqwlController::deviceInfo() const
{
    if (!pimpl->open)   return {};
    ZCAN_DEVICE_INFO info;
    std::memset(&info, 0, sizeof(info));
    if (pimpl->api.getDeviceInfo(pimpl->device, &info) != STATUS_OK)    return {};
    return QStringLiteral("%1 SN:%2")
        .arg(QString::fromLocal8Bit(
                 reinterpret_cast<const char *>(info.str_hw_Type)),
             QString::fromLocal8Bit(
                 reinterpret_cast<const char *>(info.str_Serial_Num)));
}
