#include "pcan_controller.h"

#ifndef NOMINMAX
#  define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "PCANBasic.h"

#include <QLibrary>
#include <QStringList>

#include <cstring>

namespace
{
    const quint32 kDeviceClock = 80000000U;

    struct PcanApi
    {
        using InitializeFDFn =
            TPCANStatus (__stdcall *)(TPCANHandle, TPCANBitrateFD);
        using UninitializeFn =
            TPCANStatus (__stdcall *)(TPCANHandle);
        using GetStatusFn =
            TPCANStatus (__stdcall *)(TPCANHandle);
        using ReadFDFn =
            TPCANStatus (__stdcall *)(TPCANHandle, TPCANMsgFD *,
                                     TPCANTimestampFD *);
        using WriteFDFn =
            TPCANStatus (__stdcall *)(TPCANHandle, TPCANMsgFD *);
        using GetValueFn =
            TPCANStatus (__stdcall *)(TPCANHandle, TPCANParameter,
                                     void *, DWORD);
        using SetValueFn =
            TPCANStatus (__stdcall *)(TPCANHandle, TPCANParameter,
                                     void *, DWORD);
        using GetErrorTextFn =
            TPCANStatus (__stdcall *)(TPCANStatus, WORD, LPSTR);

        InitializeFDFn initializeFD = nullptr;
        UninitializeFn uninitialize = nullptr;
        GetStatusFn getStatus = nullptr;
        ReadFDFn readFD = nullptr;
        WriteFDFn writeFD = nullptr;
        GetValueFn getValue = nullptr;
        SetValueFn setValue = nullptr;
        GetErrorTextFn getErrorText = nullptr;
    };

    quint32 parseRate(const QString &text)
    {
        QString value = text.trimmed().toLower();
        double multiplier = 1.0;
        if (value.endsWith(QLatin1Char('m'))) {
            multiplier = 1000000.0;
            value.chop(1);
        } else if (value.endsWith(QLatin1Char('k'))) {
            multiplier = 1000.0;
            value.chop(1);
        }
        bool ok = false;
        const double rate = value.toDouble(&ok);
        return ok && rate > 0.0 ? quint32(std::llround(rate * multiplier)) : 0U;
    }

}

class PcanController::Private
{
public:
    QLibrary library;
    PcanApi api;
    CanfdConfig config;
    TPCANHandle channels[2] = {PCAN_NONEBUS, PCAN_NONEBUS};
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
        candidates.append(directory + QStringLiteral("/lib/PCANBasic.dll"));

        QStringList errors;
        for (const QString &path : candidates) {
            library.setFileName(path);
            if (!library.load()) {
                errors.append(QStringLiteral("%1：%2")
                                  .arg(path, library.errorString()));
                library.unload();
                continue;
            }

            api = PcanApi();
            QStringList missing;
            if (!resolve("CAN_InitializeFD", api.initializeFD))
                missing.append(QStringLiteral("CAN_InitializeFD"));
            if (!resolve("CAN_Uninitialize", api.uninitialize))
                missing.append(QStringLiteral("CAN_Uninitialize"));
            if (!resolve("CAN_GetStatus", api.getStatus))
                missing.append(QStringLiteral("CAN_GetStatus"));
            if (!resolve("CAN_ReadFD", api.readFD))
                missing.append(QStringLiteral("CAN_ReadFD"));
            if (!resolve("CAN_WriteFD", api.writeFD))
                missing.append(QStringLiteral("CAN_WriteFD"));
            if (!resolve("CAN_GetValue", api.getValue))
                missing.append(QStringLiteral("CAN_GetValue"));
            if (!resolve("CAN_SetValue", api.setValue))
                missing.append(QStringLiteral("CAN_SetValue"));
            if (!resolve("CAN_GetErrorText", api.getErrorText))
                missing.append(QStringLiteral("CAN_GetErrorText"));
            if (!missing.isEmpty()) {
                errors.append(QStringLiteral("%1：缺少 %2")
                                  .arg(path, missing.join(QStringLiteral("、"))));
                library.unload();
                continue;
            }
            return {};
        }
        api = PcanApi();
        return QStringLiteral("PCANBasic.dll 加载失败：\n%1")
            .arg(errors.join(QLatin1Char('\n')));
    }

    QString errorText(TPCANStatus status) const
    {
        char buffer[MAX_LENGTH_VERSION_STRING] = {};
        if (api.getErrorText
            && api.getErrorText(status, 0, buffer) == PCAN_ERROR_OK) {
            return QStringLiteral("%1（0x%2）")
                .arg(QString::fromLocal8Bit(buffer))
                .arg(quint32(status), 0, 16);
        }
        return QStringLiteral("PCAN 错误 0x%1")
            .arg(quint32(status), 0, 16);
    }

    QString bitrateString() const
    {
        quint32 nominalBaud = config.abitBaud;
        quint32 dataBaud = config.dbitBaud;
        if (config.customBaud) {
            const QString custom = config.customBaudValue.trimmed();
            if (custom.startsWith(QStringLiteral("f_clock="),
                                  Qt::CaseInsensitive)) {
                return custom;
            }
            const QStringList rates = custom.split(QLatin1Char(','));
            if (rates.size() == 2) {
                nominalBaud = parseRate(rates.at(0));
                dataBaud = parseRate(rates.at(1));
            }
        }
        CanfdBitTimingConst nominalLimits;
        nominalLimits.tseg1Min = 1;
        nominalLimits.tseg1Max = 255;
        nominalLimits.tseg2Min = 1;
        nominalLimits.tseg2Max = 64;
        nominalLimits.sjwMax = 64;
        nominalLimits.brpMin = 1;
        nominalLimits.brpMax = 1024;

        CanfdBitTimingConst dataLimits = nominalLimits;
        dataLimits.tseg1Max = 63;
        dataLimits.tseg2Max = 16;
        dataLimits.sjwMax = 16;

        CanfdBitTiming nominal;
        CanfdBitTiming data;
        QString error = makeBitTiming(
            nominalBaud, kDeviceClock, nominalLimits, 0.80, 80, nominal);
        if (!error.isEmpty())
            return error;
        error = makeBitTiming(
            dataBaud, kDeviceClock, dataLimits, 0.80, 40, data);
        if (!error.isEmpty())
            return error;

        return QStringLiteral(
                   "f_clock=%1,nom_brp=%2,nom_tseg1=%3,nom_tseg2=%4,"
                   "nom_sjw=%5,data_brp=%6,data_tseg1=%7,data_tseg2=%8,"
                   "data_sjw=%9")
            .arg(kDeviceClock)
            .arg(nominal.brp)
            .arg(nominal.propSeg + nominal.phaseSeg1)
            .arg(nominal.phaseSeg2)
            .arg(nominal.sjw)
            .arg(data.brp)
            .arg(data.propSeg + data.phaseSeg1)
            .arg(data.phaseSeg2)
            .arg(data.sjw);
    }

    TPCANHandle firstChannel() const
    {
        if (config.deviceType <= 1)
            return PCAN_USBBUS1;
        if (config.deviceType >= PCAN_USBBUS1
            && config.deviceType <= PCAN_USBBUS8) {
            return TPCANHandle(config.deviceType);
        }
        return PCAN_NONEBUS;
    }
};

PcanController::PcanController(QObject *parent) : CanfdController(2, parent), pimpl(new Private) {}

PcanController::~PcanController()
{
    close();
    delete pimpl;
}

QString PcanController::open(const CanfdConfig &config)
{
    if (config.vendor != vendor())
        return QStringLiteral("Controller vendor 不匹配");
    if (config.canfdStandard != CANFD_STANDARD_ISO)
        return QStringLiteral("PCAN-Basic 当前仅支持 ISO CAN-FD");

    close();
    resetEpochCalibration();
    pimpl->config = config;
    pimpl->channelCount = config.channels < 1 ? 1 : (config.channels > 2 ? 2 : config.channels);

    QString error = pimpl->loadDriver(packageDirectory());
    if (!error.isEmpty())   return error;

    const TPCANHandle first = pimpl->firstChannel();
    if (first == PCAN_NONEBUS) {
        close();
        return QStringLiteral("无效的 PCAN 设备类型：%1").arg(config.deviceType);
    }

    DWORD features = 0;
    TPCANStatus status = pimpl->api.getValue(
        first, PCAN_CHANNEL_FEATURES, &features, sizeof(features));
    if (status != PCAN_ERROR_OK) {
        error = QStringLiteral("PCAN 通道不可用：%1")
            .arg(pimpl->errorText(status));
        close();
        return error;
    }
    if ((features & FEATURE_FD_CAPABLE) == 0) {
        close();
        return QStringLiteral("该 PCAN 通道不支持 CAN-FD");
    }

    QByteArray bitrate = pimpl->bitrateString().toLatin1();
    if (bitrate.isEmpty()) {
        close();
        return QStringLiteral("PCAN 波特率配置为空");
    }

    for (int i = 0; i < pimpl->channelCount; ++i) {
        const TPCANHandle handle = TPCANHandle(first + i);
        status = pimpl->api.initializeFD(handle, bitrate.data());
        if (status != PCAN_ERROR_OK) {
            error = QStringLiteral("PCAN 通道 %1 打开失败：%2")
                .arg(i + 1).arg(pimpl->errorText(status));
            close();
            return error;
        }
        pimpl->channels[i] = handle;

        DWORD autoReset = PCAN_PARAMETER_OFF;
        status = pimpl->api.setValue(
            handle, PCAN_BUSOFF_AUTORESET, &autoReset, sizeof(autoReset));
        if (status != PCAN_ERROR_OK) {
            error = QStringLiteral("PCAN 通道 %1 无法关闭总线自动复位：%2")
                .arg(i + 1).arg(pimpl->errorText(status));
            close();
            return error;
        }
    }

    pimpl->open = true;
    pimpl->rxTotal = 0;
    pimpl->txTotal = 0;
    return {};
}

QString PcanController::close()
{
    QString result;
    if (pimpl->api.uninitialize) {
        for (TPCANHandle &channel : pimpl->channels) {
            if (channel == PCAN_NONEBUS)
                continue;
            const TPCANStatus status = pimpl->api.uninitialize(channel);
            if (status != PCAN_ERROR_OK && result.isEmpty())
                result = pimpl->errorText(status);
            channel = PCAN_NONEBUS;
        }
    }

    if (pimpl->library.isLoaded())
        pimpl->library.unload();
    pimpl->api = PcanApi();
    pimpl->open = false;
    return result;
}

bool PcanController::isOpen() const
{
    return pimpl->open;
}

bool PcanController::isActive()
{
    if (!pimpl->open || pimpl->channels[0] == PCAN_NONEBUS)
        return false;
    const TPCANStatus status = pimpl->api.getStatus(pimpl->channels[0]);
    const quint32 unavailable =
        PCAN_ERROR_ILLHANDLE | PCAN_ERROR_NODRIVER
        | PCAN_ERROR_INITIALIZE | PCAN_ERROR_ILLMODE
        | PCAN_ERROR_REGTEST | PCAN_ERROR_UNKNOWN;
    return (quint32(status) & unavailable) == 0;
}

int PcanController::channelCount() const
{
    return pimpl->channelCount;
}

QString PcanController::transmit(const CanfdFrame &frame)
{
    if (!pimpl->open)
        return QStringLiteral("设备未打开");
    if (frame.channel >= pimpl->channelCount
        || pimpl->channels[frame.channel] == PCAN_NONEBUS) {
        return QStringLiteral("无效通道号：%1").arg(frame.channel);
    }

    CanfdFrame wireFrame = frame;
    const QString payloadError = preparePayload(wireFrame);
    if (!payloadError.isEmpty())
        return payloadError;

    TPCANMsgFD message;
    std::memset(&message, 0, sizeof(message));
    message.ID = frame.rawId();
    if (frame.isEff())
        message.MSGTYPE |= PCAN_MESSAGE_EXTENDED;
    if (frame.isRtr())
        message.MSGTYPE |= PCAN_MESSAGE_RTR;
    if (frame.isFd) {
        message.MSGTYPE |= PCAN_MESSAGE_FD;
        if (frame.brs())
            message.MSGTYPE |= PCAN_MESSAGE_BRS;
        message.DLC = lengthToDlc(wireFrame.len);
    } else {
        message.DLC = wireFrame.len;
    }
    if (!wireFrame.data.isEmpty()) {
        std::memcpy(message.DATA, wireFrame.data.constData(),
                    qMin(wireFrame.data.size(), 64));
    }

    const TPCANStatus status =
        pimpl->api.writeFD(pimpl->channels[frame.channel], &message);
    if (status != PCAN_ERROR_OK)
        return QStringLiteral("PCAN 发送失败：%1").arg(pimpl->errorText(status));
    ++pimpl->txTotal;
    return {};
}

QString PcanController::receive(int channel, QList<CanfdFrame> &frames)
{
    frames.clear();
    if (!pimpl->open)
        return QStringLiteral("设备未打开");
    if (channel < 0 || channel >= pimpl->channelCount
        || pimpl->channels[channel] == PCAN_NONEBUS) {
        return QStringLiteral("无效通道号：%1").arg(channel);
    }

    const TPCANHandle handle = pimpl->channels[channel];
    while (frames.size() < receiveBatchLimit) {
        TPCANMsgFD message;
        TPCANTimestampFD timestampUs = 0;
        std::memset(&message, 0, sizeof(message));
        const TPCANStatus status =
            pimpl->api.readFD(handle, &message, &timestampUs);
        if (status == PCAN_ERROR_QRCVEMPTY)
            break;
        if (status != PCAN_ERROR_OK)
            return QStringLiteral("PCAN 接收失败：%1")
                .arg(pimpl->errorText(status));

        const quint8 ignoredTypes =
            PCAN_MESSAGE_ECHO | PCAN_MESSAGE_ERRFRAME | PCAN_MESSAGE_STATUS;
        if ((message.MSGTYPE & ignoredTypes) != 0)
            continue;

        CanfdFrame frame;
        frame.id = CANFD_MAKE_ID(
            message.ID,
            (message.MSGTYPE & PCAN_MESSAGE_EXTENDED) != 0,
            (message.MSGTYPE & PCAN_MESSAGE_RTR) != 0, false);
        frame.len = quint8(dlcToLength(message.DLC));
        frame.flags = (message.MSGTYPE & PCAN_MESSAGE_BRS) ? 1U : 0U;
        frame.channel = quint8(channel);
        frame.isFd = (message.MSGTYPE & PCAN_MESSAGE_FD) != 0;
        frame.timestampUs = timestampUs;
        frame.timestampEpochMs =
            deviceUsToEpochMs(qint64(timestampUs));
        frame.data = QByteArray(
            reinterpret_cast<const char *>(message.DATA), frame.len);
        frames.append(frame);
    }

    pimpl->rxTotal += uint32_t(frames.size());
    return {};
}

uint32_t PcanController::channelErrorCode(int channel)
{
    if (!pimpl->open || channel < 0 || channel >= pimpl->channelCount
        || pimpl->channels[channel] == PCAN_NONEBUS) {
        return 0;
    }
    const quint32 status = quint32(
        pimpl->api.getStatus(pimpl->channels[channel]));
    return status & PCAN_ERROR_ANYBUSERR;
}

QString PcanController::deviceInfo() const
{
    if (!pimpl->open || pimpl->channels[0] == PCAN_NONEBUS)
        return {};

    char hardware[MAX_LENGTH_HARDWARE_NAME] = {};
    pimpl->api.getValue(
        pimpl->channels[0], PCAN_HARDWARE_NAME,
        hardware, sizeof(hardware));

    char firmware[MAX_LENGTH_VERSION_STRING] = {};
    pimpl->api.getValue(
        pimpl->channels[0], PCAN_FIRMWARE_VERSION,
        firmware, sizeof(firmware));

    const QString name = QString::fromLocal8Bit(hardware).trimmed();
    const QString version = QString::fromLocal8Bit(firmware).trimmed();
    if (name.isEmpty())
        return QStringLiteral("PCAN-USB FD");
    if (version.isEmpty())
        return name;
    return QStringLiteral("%1  固件 %2").arg(name, version);
}
