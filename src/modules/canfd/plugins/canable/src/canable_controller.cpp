#include "canable_controller.h"

#include "canable_timestamp.h"

#include <QLibrary>
#include <QStringList>
#include <QtEndian>

#include <cstring>

#ifndef LIBUSB_CALL
#  define LIBUSB_CALL __stdcall
#endif

namespace
{
    const int kUsbTimeoutMs = 1;
    const quint16 kCanableVid = 0x1D50;
    const quint16 kCanablePid = 0x606F;
    const quint8 kEndpointIn = 0x81;
    const quint8 kEndpointOut = 0x02;
    const int kInterfaceNumber = 0;

    const quint32 kModeReset = 0;
    const quint32 kModeStart = 1;

    const quint32 kFeatureHardwareTimestamp = 1U << 4;
    const quint32 kFeatureFd = 1U << 8;
    const quint32 kFeatureExtendedTiming = 1U << 10;

    const quint8 kFlagOverflow = 1U << 0;
    const quint8 kFlagFd = 1U << 1;
    const quint8 kFlagBrs = 1U << 2;
    const quint32 kEchoIdRx = 0xFFFFFFFFU;

    const quint32 kErrorTxTimeout = 0x00000001U;
    const quint32 kErrorBusOff = 0x00000040U;
    const quint32 kErrorBusError = 0x00000080U;

    struct LibusbDeviceDescriptor
    {
        quint8  bLength;
        quint8  bDescriptorType;
        quint16 bcdUSB;
        quint8  bDeviceClass;
        quint8  bDeviceSubClass;
        quint8  bDeviceProtocol;
        quint8  bMaxPacketSize0;
        quint16 idVendor;
        quint16 idProduct;
        quint16 bcdDevice;
        quint8  iManufacturer;
        quint8  iProduct;
        quint8  iSerialNumber;
        quint8  bNumConfigurations;
    };
    static_assert(sizeof(LibusbDeviceDescriptor) == 18,
                  "libusb device descriptor ABI mismatch");

    struct BtConstExtended
    {
        quint32 feature = 0;
        quint32 fclk = 0;
        CanfdBitTimingConst nominal;
        CanfdBitTimingConst data;
    };

    struct DeviceConfig
    {
        quint8  reserved[3] = {};
        quint8  channelCount = 0;
        quint32 softwareVersion = 0;
        quint32 hardwareVersion = 0;
    };

    struct LibusbApi
    {
        using Context = void;
        using Device = void;
        using DeviceHandle = void;

        using InitFn = int (LIBUSB_CALL *)(Context **);
        using ExitFn = void (LIBUSB_CALL *)(Context *);
        using GetDeviceListFn =
            qptrdiff (LIBUSB_CALL *)(Context *, Device ***);
        using FreeDeviceListFn = void (LIBUSB_CALL *)(Device **, int);
        using GetDeviceDescriptorFn =
            int (LIBUSB_CALL *)(Device *, LibusbDeviceDescriptor *);
        using OpenFn =
            int (LIBUSB_CALL *)(Device *, DeviceHandle **);
        using CloseFn = void (LIBUSB_CALL *)(DeviceHandle *);
        using ClaimInterfaceFn =
            int (LIBUSB_CALL *)(DeviceHandle *, int);
        using ReleaseInterfaceFn =
            int (LIBUSB_CALL *)(DeviceHandle *, int);
        using ControlTransferFn =
            int (LIBUSB_CALL *)(DeviceHandle *, quint8, quint8, quint16,
                                quint16, unsigned char *, quint16,
                                unsigned int);
        using BulkTransferFn =
            int (LIBUSB_CALL *)(DeviceHandle *, unsigned char,
                                unsigned char *, int, int *, unsigned int);
        using GetStringDescriptorFn =
            int (LIBUSB_CALL *)(DeviceHandle *, quint8, unsigned char *, int);

        InitFn init = nullptr;
        ExitFn exit = nullptr;
        GetDeviceListFn getDeviceList = nullptr;
        FreeDeviceListFn freeDeviceList = nullptr;
        GetDeviceDescriptorFn getDeviceDescriptor = nullptr;
        OpenFn open = nullptr;
        CloseFn close = nullptr;
        ClaimInterfaceFn claimInterface = nullptr;
        ReleaseInterfaceFn releaseInterface = nullptr;
        ControlTransferFn controlTransfer = nullptr;
        BulkTransferFn bulkTransfer = nullptr;
        GetStringDescriptorFn getStringDescriptor = nullptr;
    };

    quint32 readLe32(const char *data)
    {
        quint32 value = 0;
        std::memcpy(&value, data, sizeof(value));
        return qFromLittleEndian(value);
    }

    void writeLe32(QByteArray &data, int offset, quint32 value)
    {
        value = qToLittleEndian(value);
        std::memcpy(data.data() + offset, &value, sizeof(value));
    }

    CanfdBitTimingConst decodeTimingConst(const char *data)
    {
        CanfdBitTimingConst result;
        result.tseg1Min = readLe32(data + 0);
        result.tseg1Max = readLe32(data + 4);
        result.tseg2Min = readLe32(data + 8);
        result.tseg2Max = readLe32(data + 12);
        result.sjwMax = readLe32(data + 16);
        result.brpMin = readLe32(data + 20);
        result.brpMax = readLe32(data + 24);
        result.brpInc = qMax(1U, readLe32(data + 28));
        return result;
    }

    BtConstExtended decodeBtConstExtended(const QByteArray &data)
    {
        BtConstExtended result;
        result.feature = readLe32(data.constData());
        result.fclk = readLe32(data.constData() + 4);
        result.nominal = decodeTimingConst(data.constData() + 8);
        result.data = decodeTimingConst(data.constData() + 40);
        return result;
    }

    DeviceConfig decodeDeviceConfig(const QByteArray &data)
    {
        DeviceConfig result;
        std::memcpy(result.reserved, data.constData(), 3);
        result.channelCount = quint8(data.at(3));
        result.softwareVersion = readLe32(data.constData() + 4);
        result.hardwareVersion = readLe32(data.constData() + 8);
        return result;
    }

}

class CanableController::Private
{
public:
    QLibrary library;
    LibusbApi api;
    LibusbApi::Context *context = nullptr;
    LibusbApi::DeviceHandle *handle = nullptr;
    CanfdConfig config;
    CanableTimestamp timestamp;
    QString product;
    QString serial;
    QByteArray rxBuffer;
    quint32 softwareVersion = 0;
    quint32 hardwareVersion = 0;
    quint32 nextEchoId = 1;
    quint32 pendingErrors = 0;
    bool claimed = false;
    bool started = false;
    bool open = false;
    bool deviceLost = false;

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
            directory + QStringLiteral("/lib/libusb-1.0.dll"));

        QStringList errors;
        for (const QString &path : candidates) {
            library.setFileName(path);
            if (!library.load()) {
                errors.append(QStringLiteral("%1：%2")
                                  .arg(path, library.errorString()));
                library.unload();
                continue;
            }

            api = LibusbApi();
            QStringList missing;
            if (!resolve("libusb_init", api.init))
                missing.append(QStringLiteral("libusb_init"));
            if (!resolve("libusb_exit", api.exit))
                missing.append(QStringLiteral("libusb_exit"));
            if (!resolve("libusb_get_device_list", api.getDeviceList))
                missing.append(QStringLiteral("libusb_get_device_list"));
            if (!resolve("libusb_free_device_list", api.freeDeviceList))
                missing.append(QStringLiteral("libusb_free_device_list"));
            if (!resolve("libusb_get_device_descriptor",
                         api.getDeviceDescriptor)) {
                missing.append(QStringLiteral("libusb_get_device_descriptor"));
            }
            if (!resolve("libusb_open", api.open))
                missing.append(QStringLiteral("libusb_open"));
            if (!resolve("libusb_close", api.close))
                missing.append(QStringLiteral("libusb_close"));
            if (!resolve("libusb_claim_interface", api.claimInterface))
                missing.append(QStringLiteral("libusb_claim_interface"));
            if (!resolve("libusb_release_interface",
                         api.releaseInterface)) {
                missing.append(QStringLiteral("libusb_release_interface"));
            }
            if (!resolve("libusb_control_transfer", api.controlTransfer))
                missing.append(QStringLiteral("libusb_control_transfer"));
            if (!resolve("libusb_bulk_transfer", api.bulkTransfer))
                missing.append(QStringLiteral("libusb_bulk_transfer"));
            if (!resolve("libusb_get_string_descriptor_ascii",
                         api.getStringDescriptor)) {
                missing.append(
                    QStringLiteral("libusb_get_string_descriptor_ascii"));
            }
            if (!missing.isEmpty()) {
                errors.append(QStringLiteral("%1：缺少 %2")
                                  .arg(path, missing.join(QStringLiteral("、"))));
                library.unload();
                continue;
            }
            return {};
        }
        api = LibusbApi();
        return QStringLiteral("libusb-1.0.dll 加载失败：\n%1")
            .arg(errors.join(QLatin1Char('\n')));
    }

    QString errorText(int error) const
    {
        const char *name = "LIBUSB_ERROR_OTHER";
        switch (error) {
        case -1:  name = "LIBUSB_ERROR_IO"; break;
        case -2:  name = "LIBUSB_ERROR_INVALID_PARAM"; break;
        case -3:  name = "LIBUSB_ERROR_ACCESS"; break;
        case -4:  name = "LIBUSB_ERROR_NO_DEVICE"; break;
        case -5:  name = "LIBUSB_ERROR_NOT_FOUND"; break;
        case -6:  name = "LIBUSB_ERROR_BUSY"; break;
        case -7:  name = "LIBUSB_ERROR_TIMEOUT"; break;
        case -8:  name = "LIBUSB_ERROR_OVERFLOW"; break;
        case -9:  name = "LIBUSB_ERROR_PIPE"; break;
        case -10: name = "LIBUSB_ERROR_INTERRUPTED"; break;
        case -11: name = "LIBUSB_ERROR_NO_MEM"; break;
        case -12: name = "LIBUSB_ERROR_NOT_SUPPORTED"; break;
        default: break;
        }
        return QStringLiteral("%1（%2）").arg(QString::fromLatin1(name)).arg(error);
    }

    int controlOut(quint8 request, quint16 value, quint16 index,
                   QByteArray &data, unsigned int timeoutMs = 1000)
    {
        return api.controlTransfer(
            handle, 0x41, request, value, index,
            reinterpret_cast<unsigned char *>(data.data()),
            quint16(data.size()), timeoutMs);
    }

    int controlIn(quint8 request, quint16 value, quint16 index,
                  QByteArray &data, unsigned int timeoutMs = 1000)
    {
        return api.controlTransfer(
            handle, 0xC1, request, value, index,
            reinterpret_cast<unsigned char *>(data.data()),
            quint16(data.size()), timeoutMs);
    }

    QString setHostFormat()
    {
        QByteArray data(4, '\0');
        writeLe32(data, 0, 0x0000BEEFU);
        const int result = controlOut(
            0, 1, kInterfaceNumber, data);
        return result != data.size()
            ? QStringLiteral("设置 CANable USB 字节序失败：%1")
                  .arg(errorText(result))
            : QString();
    }

    QString readDeviceConfig()
    {
        QByteArray data(12, '\0');
        const int result = controlIn(5, 1, kInterfaceNumber, data);
        if (result != data.size()) {
            return QStringLiteral("读取 CANable 设备信息失败：%1")
                .arg(errorText(result));
        }
        const DeviceConfig device = decodeDeviceConfig(data);
        softwareVersion = device.softwareVersion;
        hardwareVersion = device.hardwareVersion;
        return {};
    }

    QString readExtendedTiming(BtConstExtended &extended)
    {
        QByteArray data(72, '\0');
        const int result = controlIn(11, 0, 0, data);
        if (result != data.size()) {
            return QStringLiteral("读取 CANable CAN-FD 时序能力失败：%1")
                .arg(errorText(result));
        }
        extended = decodeBtConstExtended(data);
        return {};
    }

    QString setMode(quint32 mode, quint32 flags)
    {
        QByteArray data(8, '\0');
        writeLe32(data, 0, mode);
        writeLe32(data, 4, flags);
        const int result = controlOut(2, 0, 0, data);
        return result != data.size()
            ? QStringLiteral("设置 CANable 模式失败：%1").arg(errorText(result))
            : QString();
    }

    QString startChannel(const BtConstExtended &extended)
    {
        CanfdBitTiming nominal;
        CanfdBitTiming dataTiming;
        QString error = makeBitTiming(
            config.abitBaud, extended.fclk, extended.nominal,
            0.80, 40, nominal);
        if (!error.isEmpty())
            return error;
        error = makeBitTiming(
            config.dbitBaud, extended.fclk, extended.data,
            0.75, 16, dataTiming);
        if (!error.isEmpty())
            return error;

        error = setMode(kModeReset, 0);
        if (!error.isEmpty())
            return error;

        QByteArray timing = packTiming(nominal);
        int result = controlOut(1, 0, 0, timing);
        if (result != timing.size()) {
            return QStringLiteral("设置 CANable 仲裁段时序失败：%1")
                .arg(errorText(result));
        }

        timing = packTiming(dataTiming);
        result = controlOut(10, 0, 0, timing);
        if (result != timing.size()) {
            return QStringLiteral("设置 CANable 数据段时序失败：%1")
                .arg(errorText(result));
        }

        error = setMode(
            kModeStart, kFeatureFd | kFeatureHardwareTimestamp);
        started = error.isEmpty();
        return error;
    }

    void readIdentity(quint8 productIndex, quint8 serialIndex)
    {
        unsigned char buffer[128] = {};
        if (productIndex
            && api.getStringDescriptor(
                   handle, productIndex, buffer, sizeof(buffer)) > 0) {
            product = QString::fromLatin1(
                reinterpret_cast<const char *>(buffer)).trimmed();
        }
        std::memset(buffer, 0, sizeof(buffer));
        if (serialIndex
            && api.getStringDescriptor(
                   handle, serialIndex, buffer, sizeof(buffer)) > 0) {
            serial = QString::fromLatin1(
                reinterpret_cast<const char *>(buffer)).trimmed();
        }
    }
};

CanableController::CanableController(QObject *parent) : CanfdController(3, parent), pimpl(new Private) {}

CanableController::~CanableController()
{
    close();
    delete pimpl;
}

QString CanableController::open(const CanfdConfig &config)
{
    if (config.vendor != vendor())
        return QStringLiteral("Controller vendor 不匹配");
    if (config.canfdStandard != CANFD_STANDARD_ISO)
        return QStringLiteral("CANable CandleLight 当前仅支持 ISO CAN-FD");

    close();
    resetEpochCalibration();
    pimpl->config = config;
    pimpl->timestamp.reset();

    QString error = pimpl->loadDriver(packageDirectory());
    if (!error.isEmpty())
        return error;

    int result = pimpl->api.init(&pimpl->context);
    if (result < 0) {
        error = QStringLiteral("libusb 初始化失败：%1")
            .arg(pimpl->errorText(result));
        close();
        return error;
    }

    LibusbApi::Device **devices = nullptr;
    const qptrdiff count = pimpl->api.getDeviceList(
        pimpl->context, &devices);
    if (count < 0) {
        error = QStringLiteral("枚举 USB 设备失败：%1")
            .arg(pimpl->errorText(int(count)));
        close();
        return error;
    }

    LibusbDeviceDescriptor selected = {};
    int matched = 0;
    for (qptrdiff i = 0; i < count; ++i) {
        LibusbDeviceDescriptor descriptor = {};
        if (pimpl->api.getDeviceDescriptor(
                devices[i], &descriptor) < 0) {
            continue;
        }
        if (qFromLittleEndian(descriptor.idVendor) != kCanableVid
            || qFromLittleEndian(descriptor.idProduct) != kCanablePid) {
            continue;
        }
        if (matched++ != config.deviceIndex)
            continue;

        result = pimpl->api.open(devices[i], &pimpl->handle);
        if (result >= 0) {
            selected = descriptor;
            break;
        }
        error = QStringLiteral("打开 CANable 失败：%1")
            .arg(pimpl->errorText(result));
        pimpl->handle = nullptr;
    }
    pimpl->api.freeDeviceList(devices, 1);

    if (!pimpl->handle) {
        close();
        return error.isEmpty()
            ? QStringLiteral("未找到 CANable gs_usb 设备（1D50:606F）")
            : error;
    }

    result = pimpl->api.claimInterface(pimpl->handle, kInterfaceNumber);
    if (result < 0) {
        error = QStringLiteral("占用 CANable USB 接口失败：%1")
            .arg(pimpl->errorText(result));
        close();
        return error;
    }
    pimpl->claimed = true;
    pimpl->readIdentity(selected.iProduct, selected.iSerialNumber);

    error = pimpl->setHostFormat();
    if (error.isEmpty())
        error = pimpl->readDeviceConfig();

    BtConstExtended extended;
    if (error.isEmpty())
        error = pimpl->readExtendedTiming(extended);
    if (error.isEmpty()
        && (extended.feature
            & (kFeatureFd | kFeatureHardwareTimestamp
               | kFeatureExtendedTiming))
               != (kFeatureFd | kFeatureHardwareTimestamp
                   | kFeatureExtendedTiming)) {
        error = QStringLiteral(
            "CANable 固件未声明 CAN-FD、扩展时序或硬件时间戳能力");
    }
    if (error.isEmpty())
        error = pimpl->startChannel(extended);

    if (!error.isEmpty()) {
        close();
        return error;
    }

    QByteArray currentTimestamp(4, '\0');
    if (pimpl->controlIn(6, 0, 0, currentTimestamp)
        == currentTimestamp.size()) {
        pimpl->timestamp.extend(readLe32(currentTimestamp.constData()));
    }
    pimpl->open = true;
    pimpl->deviceLost = false;
    pimpl->pendingErrors = 0;
    pimpl->nextEchoId = 1;
    pimpl->rxBuffer.clear();
    return {};
}

QString CanableController::close()
{
    if (pimpl->started && pimpl->api.controlTransfer) {
        QByteArray data(8, '\0');
        writeLe32(data, 4, 0);
        pimpl->controlOut(2, 0, 0, data, 100);
    }
    pimpl->started = false;
    pimpl->open = false;

    if (pimpl->handle && pimpl->claimed && pimpl->api.releaseInterface)
        pimpl->api.releaseInterface(pimpl->handle, kInterfaceNumber);
    pimpl->claimed = false;

    if (pimpl->handle && pimpl->api.close)
        pimpl->api.close(pimpl->handle);
    pimpl->handle = nullptr;

    if (pimpl->context && pimpl->api.exit)
        pimpl->api.exit(pimpl->context);
    pimpl->context = nullptr;

    if (pimpl->library.isLoaded())
        pimpl->library.unload();
    pimpl->api = LibusbApi();
    pimpl->timestamp.reset();
    pimpl->rxBuffer.clear();
    pimpl->deviceLost = false;
    pimpl->pendingErrors = 0;
    return {};
}

bool CanableController::isOpen() const
{
    return pimpl->open;
}

bool CanableController::isActive()
{
    if (!pimpl->open || pimpl->deviceLost || !pimpl->handle)
        return false;

    QByteArray currentTimestamp(4, '\0');
    const int result = pimpl->controlIn(
        6, 0, 0, currentTimestamp, 100);
    if (result != currentTimestamp.size()) {
        pimpl->deviceLost = true;
        return false;
    }
    pimpl->timestamp.extend(readLe32(currentTimestamp.constData()));
    return true;
}

int CanableController::channelCount() const
{
    return 1;
}

QString CanableController::transmit(const CanfdFrame &frame)
{
    if (!pimpl->open || !pimpl->handle)
        return QStringLiteral("设备未打开");
    if (frame.channel != 0)
        return QStringLiteral("无效通道号：%1").arg(frame.channel);

    CanfdFrame wireFrame = frame;
    const QString payloadError = preparePayload(wireFrame);
    if (!payloadError.isEmpty())
        return payloadError;

    QByteArray packet(80, '\0');
    writeLe32(packet, 0, pimpl->nextEchoId++);
    if (pimpl->nextEchoId == kEchoIdRx)
        pimpl->nextEchoId = 1;
    writeLe32(packet, 4, frame.id);
    packet[8] = char(frame.isFd
                         ? lengthToDlc(wireFrame.len)
                         : wireFrame.len);
    packet[9] = 0;
    quint8 flags = 0;
    if (frame.isFd)
        flags |= kFlagFd;
    if (frame.brs())
        flags |= kFlagBrs;
    packet[10] = char(flags);
    if (!wireFrame.data.isEmpty()) {
        std::memcpy(packet.data() + 12, wireFrame.data.constData(),
                    qMin(wireFrame.data.size(), 64));
    }

    int transferred = 0;
    const int result = pimpl->api.bulkTransfer(
        pimpl->handle, kEndpointOut,
        reinterpret_cast<unsigned char *>(packet.data()),
        packet.size(), &transferred, 1000);
    if (result < 0) {
        if (result == -4)
            pimpl->deviceLost = true;
        return QStringLiteral("CANable 发送失败：%1")
            .arg(pimpl->errorText(result));
    }
    if (transferred != packet.size()) {
        return QStringLiteral("CANable 发送长度异常：%1/%2")
            .arg(transferred).arg(packet.size());
    }
    return {};
}

QString CanableController::receive(int channel, QList<CanfdFrame> &frames)
{
    frames.clear();
    if (!pimpl->open || !pimpl->handle)
        return QStringLiteral("设备未打开");
    if (channel != 0)
        return QStringLiteral("无效通道号：%1").arg(channel);

    QByteArray chunk(512, '\0');
    while (frames.size() < receiveBatchLimit) {
        int transferred = 0;
        const int result = pimpl->api.bulkTransfer(
            pimpl->handle, kEndpointIn,
            reinterpret_cast<unsigned char *>(chunk.data()),
            chunk.size(), &transferred, kUsbTimeoutMs);
        if (result == -7)
            break;
        if (result < 0) {
            if (result == -4)
                pimpl->deviceLost = true;
            return QStringLiteral("CANable 接收失败：%1")
                .arg(pimpl->errorText(result));
        }
        if (transferred == 0)
            break;
        pimpl->rxBuffer.append(chunk.constData(), transferred);
        if (pimpl->rxBuffer.size() > 4096) {
            pimpl->rxBuffer.clear();
            return QStringLiteral("CANable 接收重组缓冲溢出");
        }

        while (pimpl->rxBuffer.size() >= 12
               && frames.size() < receiveBatchLimit) {
            const uchar *header =
                reinterpret_cast<const uchar *>(pimpl->rxBuffer.constData());
            const quint8 flags = header[10];
            const bool isFd = (flags & kFlagFd) != 0;
            const int frameLength = isFd ? 80 : 24;
            if (pimpl->rxBuffer.size() < frameLength)
                break;

            const QByteArray packet = pimpl->rxBuffer.left(frameLength);
            pimpl->rxBuffer.remove(0, frameLength);
            const uchar *raw =
                reinterpret_cast<const uchar *>(packet.constData());
            const quint32 echoId = readLe32(packet.constData());
            if (echoId != kEchoIdRx)
                continue;

            if (flags & kFlagOverflow)
                pimpl->pendingErrors |= kErrorBusError;

            const quint32 canId = readLe32(packet.constData() + 4);
            if (canId & CANFD_ERR_FLAG) {
                const quint32 errorClass = canId & CANFD_ID_MASK;
                pimpl->pendingErrors |= errorClass;
                if (errorClass & kErrorTxTimeout)
                    pimpl->pendingErrors |= kErrorBusError;
                if (errorClass & kErrorBusOff)
                    pimpl->pendingErrors |= kErrorBusOff;
            }

            const int length = isFd
                ? dlcToLength(quint8(raw[8]))
                : qMin<int>(raw[8], 8);
            const int timestampOffset = isFd ? 76 : 20;
            CanfdFrame frame;
            frame.id = canId;
            frame.len = quint8(length);
            frame.flags = (flags & kFlagBrs) ? 1U : 0U;
            frame.channel = 0;
            frame.isFd = isFd;
            const quint32 rawTimestamp =
                readLe32(packet.constData() + timestampOffset);
            frame.timestampUs = pimpl->timestamp.extend(rawTimestamp);
            frame.timestampEpochMs =
                deviceUsToEpochMs(qint64(frame.timestampUs));
            frame.data = QByteArray(packet.constData() + 12, length);
            frames.append(frame);
        }
    }
    return {};
}

uint32_t CanableController::channelErrorCode(int channel)
{
    if (!pimpl->open || channel != 0)
        return 0;
    const quint32 errors = pimpl->pendingErrors;
    pimpl->pendingErrors = 0;
    return errors;
}

QString CanableController::deviceInfo() const
{
    if (!pimpl->open)
        return {};
    const QString name = pimpl->product.isEmpty()
        ? QStringLiteral("CANable 2.0") : pimpl->product;
    QStringList details{name};
    if (!pimpl->serial.isEmpty())
        details.append(QStringLiteral("SN:%1").arg(pimpl->serial));
    details.append(QStringLiteral("FW:0x%1")
                       .arg(pimpl->softwareVersion, 0, 16));
    details.append(QStringLiteral("HW:0x%1")
                       .arg(pimpl->hardwareVersion, 0, 16));
    return details.join(QLatin1Char(' '));
}
