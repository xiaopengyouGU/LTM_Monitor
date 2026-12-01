#include "canfd_controller.h"
#include "canfd_driver.h"
#include <QDateTime>
#include <QFileInfo>
#include <QStringList>

#include <cstring>
#include <vector>

namespace
{
    // 单次读取最大帧数：厂商手册建议单次取数不要小于通道缓存（约 2000 帧）。
    // 5Mbps/64B 满负载约 7000 帧/s，20ms 轮询一次就接近 512 帧，故取 1024。
    const int kMaxBatch = 512;        // 单次最多取 512 帧：5ms 轮询 × 1kHz 每轮才 ~5 帧，512 足够
}

class CanfdController::Private
{
public:
    CanfdConfig    config;
    int            channelCount = 0;
    DEVICE_HANDLE  dev = INVALID_DEVICE_HANDLE;
    CHANNEL_HANDLE ch[2] = {INVALID_CHANNEL_HANDLE, INVALID_CHANNEL_HANDLE};
    IProperty     *prop = nullptr;
    CanfdDriver    driver;              // 驱动加载器（QLibrary + ZCAN 函数表）

    const CanfdDriver::Api &api() const { return driver.api(); }
    bool           open = false;
    bool           quiet = false;       // 自动重连期间抑制 opened/closed，避免弹窗打断用户
    QString        lastError;
    QStringList    warnings;            // 非致命属性设置失败的记录
    qint64         epochOffsetMs = 0;   // 设备时间 -> 主机 epoch 的偏移
    bool           epochCalibrated = false;
    uint32_t       rxTotal = 0;         // 累计接收帧数
    uint32_t       txTotal = 0;         // 累计发送帧数

    // ------------------------------------------------------------------
    // 属性读写
    // ------------------------------------------------------------------
    bool setProp(const QString &path, const QString &value) {
        if (!prop || !prop->SetValue) {
            lastError = QString("IProperty 不可用");
            return false;
        }
        QByteArray p = path.toUtf8();
        QByteArray v = value.toUtf8();
        if (prop->SetValue(p.constData(), v.constData()) != 1) {
            lastError = QString("设置属性失败：%1 = %2").arg(path, value);
            return false;
        }
        return true;
    }

    // 只有确认可信的驱动才读取回值：智嵌 zlgcan.dll v1.1.15 的 GetValue 返回野指针，
    // 一解引用就会把进程打崩（实测）。所以按厂商区分——创芯等驱动仍保留回读能力。
    QString getProp(const QString &path) const {
        if (!prop || !prop->GetValue || config.vendor == CANFD_VENDOR_ZQWL)
            return QString();
        QByteArray p = path.toUtf8();
        const char *v = prop->GetValue(p.constData());
        return v ? QString::fromUtf8(v) : QString();
    }

    QString configSummary() const {
        if (!open)
            return QString();
        QStringList parts;
        for (int i = 0; i < channelCount; ++i) {
            const QString p = QString::number(i) + "/";
            QString abit = getProp(p + "canfd_abit_baud_rate");
            QString dbit = getProp(p + "canfd_dbit_baud_rate");
            if (abit.isEmpty())
                abit = config.customBaud ? config.customBaudValue : QString::number(config.abitBaud);
            if (dbit.isEmpty())
                dbit = config.customBaud ? QStringLiteral("-") : QString::number(config.dbitBaud);
            parts << QString("CH%1 仲裁=%2 数据=%3 %4")
                         .arg(i + 1).arg(abit).arg(dbit)
                         .arg(config.canfdStandard == 0 ? "ISO" : "BOSCH");
        }
        return parts.join("；");
    }

    // 波特率/标准/终端电阻：厂商要求必须在 ZCAN_InitCAN 之前设置。
    bool applyBaudConfig() {
        for (int i = 0; i < channelCount; i++) {
            const QString p = QString::number(i) + "/";
            if (!setProp(p + "canfd_standard", QString::number(config.canfdStandard)))
                return false;
            if (config.customBaud) {
                if (!setProp(p + "baud_rate_custom", config.customBaudValue))
                    return false;
            } else {
                if (!setProp(p + "canfd_abit_baud_rate", QString::number(config.abitBaud)))
                    return false;
                if (!setProp(p + "canfd_dbit_baud_rate", QString::number(config.dbitBaud)))
                    return false;
            }
            // 终端电阻是可选属性：智嵌物联等设备不支持，设置失败不能拖垮整个打开流程
            if (!setProp(p + "initenal_resistance", config.resistance[i] ? "1" : "0"))
                warnings << QString("通道%1 终端电阻设置被驱动忽略").arg(i + 1);
        }
        return true;
    }

    // 滤波：厂商要求必须在 ZCAN_InitCAN 之后设置。
    bool applyFilterConfig() {
        if (config.filterMode == 0)
            return true;
        for (int i = 0; i < channelCount; i++) {
            const QString p = QString::number(i) + "/";
            if (!setProp(p + "filter_clear", "0")
                || !setProp(p + "filter_mode", QString::number(config.filterMode))
                || !setProp(p + "filter_start", "0x" + QString::number(config.filterStartId, 16))
                || !setProp(p + "filter_end", "0x" + QString::number(config.filterEndId, 16))
                || !setProp(p + "filter_ack", "0")) {
                warnings << QString("通道%1 滤波设置失败：%2").arg(i + 1).arg(lastError);
                return false;
            }
        }
        return true;
    }
};

CanfdController::CanfdController(QObject *parent)
    : QObject(parent), pimpl(new Private) {}

CanfdController::~CanfdController()
{
    close();
}

bool CanfdController::open(const CanfdConfig &config)
{
    // 关键保护：智嵌分析仪在 close→open 之后上行流会死掉（错误码还是 0x0，只能拔插 USB），
    // 所以“已打开且配置相同”时绝不重开，直接复用当前会话。
    if (pimpl->open && pimpl->config.vendor == config.vendor
        && pimpl->config.driverPath == config.driverPath
        && pimpl->config.deviceType == config.deviceType
        && pimpl->config.deviceIndex == config.deviceIndex
        && pimpl->config.channels == config.channels
        && pimpl->config.abitBaud == config.abitBaud
        && pimpl->config.dbitBaud == config.dbitBaud
        && pimpl->config.canfdStandard == config.canfdStandard
        && pimpl->config.customBaud == config.customBaud
        && pimpl->config.customBaudValue == config.customBaudValue) {
        if (!pimpl->quiet)
            emit opened(true, QString("CAN-FD 已打开（%1 通道），配置未变，复用当前会话")
                                  .arg(pimpl->channelCount));
        return true;
    }

    close();                            // 配置变了或未打开，才重开
    pimpl->config = config;
    pimpl->warnings.clear();
    pimpl->channelCount = config.channels < 1 ? 1 : (config.channels > 2 ? 2 : config.channels);
    const QString driverError = pimpl->driver.load(config);
    if (!driverError.isEmpty()) {
        if (!pimpl->quiet)
            emit opened(false, driverError);
        return false;
    }

    // 1. 打开设备
    pimpl->dev = pimpl->api().openDevice(config.deviceType, config.deviceIndex, 0);
    if (pimpl->dev == INVALID_DEVICE_HANDLE) {
        pimpl->driver.unload();
        if (!pimpl->quiet)
            emit opened(false, QString("ZCAN_OpenDevice 失败（设备类型 %1，设备号 %2）")
                                   .arg(config.deviceType).arg(config.deviceIndex));
        return false;
    }
    pimpl->prop = pimpl->api().getIProperty(pimpl->dev);
    if (!pimpl->prop) {
        close();
        if (!pimpl->quiet)
            emit opened(false, QString("GetIProperty 失败"));
        return false;
    }

    // 2. 波特率/标准/终端电阻（必须在 InitCAN 之前）
    if (!pimpl->applyBaudConfig()) {
        close();
        if (!pimpl->quiet)
            emit opened(false, pimpl->lastError);
        return false;
    }

    // 3. 初始化通道（CAN-FD 模式，硬件不过滤）
    ZCAN_CHANNEL_INIT_CONFIG cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.can_type = TYPE_CANFD;
    cfg.canfd.acc_code = 0;
    cfg.canfd.acc_mask = 0xFFFFFFFFU;
    cfg.canfd.brp = 0;
    cfg.canfd.filter = 0;
    cfg.canfd.mode = 0;

    for (int i = 0; i < pimpl->channelCount; i++) {
        pimpl->ch[i] = pimpl->api().initCan(pimpl->dev, i, &cfg);
        if (pimpl->ch[i] == INVALID_CHANNEL_HANDLE) {
            close();
            if (!pimpl->quiet)
                emit opened(false, QString("ZCAN_InitCAN 失败（通道 %1）").arg(i));
            return false;
        }
    }

    // 4. 滤波（必须在 InitCAN 之后；失败只告警，不影响收发）
    pimpl->applyFilterConfig();

    // 5. 启动通道
    for (int i = 0; i < pimpl->channelCount; i++) {
        if (pimpl->api().startCan(pimpl->ch[i]) != STATUS_OK) {
            close();
            if (!pimpl->quiet)
                emit opened(false, QString("ZCAN_StartCAN 失败（通道 %1）").arg(i));
            return false;
        }
    }

    pimpl->open = true;
    pimpl->epochCalibrated = false;   // 设备重新打开后重新校准时间偏移
    pimpl->rxTotal = 0;               // 计数清零
    pimpl->txTotal = 0;

    // 智嵌分析仪在 close→open 之后经常残留 bus-off(0x20) 状态，表现为“打开成功但一帧都收不到”，
    // 以前只能拔插 USB。这里打开后立刻自检一次，是 bus-off 就 ResetCAN+StartCAN 拉回来。
    const int recovered = recoverBusOff();

    if (!pimpl->quiet) {
        // 弹窗只给一句结论，配置/驱动/告警等细节一律不进提示框，
        // 需要时看 3 秒后的“链路自检”日志即可。
        QString msg = QString("CAN-FD 设备打开成功（%1 通道）").arg(pimpl->channelCount);
        if (recovered > 0)
            msg += QString("，已复位 %1 个总线关闭通道").arg(recovered);
        emit opened(true, msg);
    }
    return true;
}

void CanfdController::close()
{
    if (pimpl->prop) {
        pimpl->api().releaseIProperty(pimpl->prop);
        pimpl->prop = nullptr;
    }
    if (pimpl->dev != INVALID_DEVICE_HANDLE) {
        pimpl->api().closeDevice(pimpl->dev);
        pimpl->dev = INVALID_DEVICE_HANDLE;
    }
    for (auto &h : pimpl->ch)
        h = INVALID_CHANNEL_HANDLE;

    pimpl->driver.unload();

    const bool wasOpen = pimpl->open;
    pimpl->open = false;
    if (wasOpen && !pimpl->quiet)
        emit closed();
}

bool CanfdController::restart()
{
    // 注意：不依赖当前是否 open —— 掉线后设备句柄可能已失效，必须能从缓存配置重建。
    const CanfdConfig cfg = pimpl->config;
    const bool wasQuiet = pimpl->quiet;
    pimpl->quiet = true;                 // 静默重连：不触发 opened/closed（UI 会弹模态框）
    close();
    const bool ok = open(cfg);
    pimpl->quiet = wasQuiet;
    return ok;
}

bool CanfdController::isOpen() const
{
    return pimpl->open;
}

int CanfdController::channelCount() const
{
    return pimpl->channelCount;
}

QString CanfdController::deviceInfo() const
{
    if (!pimpl->open)
        return QString();
    ZCAN_DEVICE_INFO info;
    std::memset(&info, 0, sizeof(info));
    if (pimpl->api().getDeviceInf(pimpl->dev, &info) != STATUS_OK)
        return QString();
    return QString("%1 SN:%2")
        .arg(QString::fromLocal8Bit(reinterpret_cast<const char *>(info.str_hw_Type)))
        .arg(QString::fromLocal8Bit(reinterpret_cast<const char *>(info.str_Serial_Num)));
}

QString CanfdController::configSummary() const
{
    return pimpl->configSummary();
}

bool CanfdController::transmit(uint8_t channel, const CanfdFrame &frame, bool quiet)
{
    if (!pimpl->open) {
        if (!quiet)
            emit errorOccurred(QString("设备未打开，发送失败"));
        return false;
    }
    if (channel >= pimpl->channelCount || pimpl->ch[channel] == INVALID_CHANNEL_HANDLE) {
        if (!quiet)
            emit errorOccurred(QString("无效通道号：%1").arg(channel));
        return false;
    }

    CHANNEL_HANDLE h = pimpl->ch[channel];
    uint8_t frame_len = frame.len;
    if (!frame.isFd) {
        if (frame_len > 8) {
            if (!quiet)
                emit errorOccurred(QString("经典 CAN 帧最多 8 字节"));
            return false;
        }
        ZCAN_Transmit_Data d;
        std::memset(&d, 0, sizeof(d));
        d.frame.can_id = frame.id;
        d.frame.can_dlc = frame_len;
        if (frame_len > 0 && !frame.data.isEmpty())
            std::memcpy(d.frame.data, frame.data.constData(), frame_len);
        d.transmit_type = frame.transmitType;   // 发送方式（0=正常，2=自发自收）
        if (pimpl->api().transmit(h, &d, 1) != 1) {
            if (!quiet)
                emit errorOccurred(QString("ZCAN_Transmit 失败（id=0x%1 len=%2 type=%3）")
                                       .arg(frame.id & CANFD_ID_MASK, 0, 16)
                                       .arg(frame_len).arg(frame.transmitType));
            return false;
        }
        pimpl->txTotal++;
        return true;
    }

    if (frame_len > 64) {
        if (!quiet)
            emit errorOccurred(QString("CAN-FD 帧最多 64 字节"));
        return false;
    }

    // CAN-FD 合法长度约束（0~8/12/16/20/24/32/48/64）在这里统一兜住：
    // 上层按 64 字节切 LTM 流时会出现 11、13 这类非法长度，驱动会直接拒收
    // （ZCAN_TransmitFD 返回 0，界面表现为"点了发送没反应"），必须补零到下一个合法长度。
    static const int kLegalFdLen[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 16, 20, 24, 32, 48, 64};
    QByteArray payload = frame.data.left(frame_len);      // 防止 data 比 len 短
    int legalLen = 64;
    for (int v : kLegalFdLen) {
        if (v >= frame_len) { legalLen = v; break; }
    }
    if (legalLen != frame_len) {
        if (payload.size() > frame_len)
            payload.truncate(frame_len);
        payload.append(legalLen - payload.size(), '\0');
        frame_len = (uint8_t)legalLen;
    }

    ZCAN_TransmitFD_Data d;
    std::memset(&d, 0, sizeof(d));
    d.frame.can_id = frame.id;
    d.frame.len    = frame_len;
    d.frame.flags  = frame.flags & 0x0FU;
    if (frame_len > 0 && !payload.isEmpty())
        std::memcpy(d.frame.data, payload.constData(), frame_len);
    d.transmit_type = frame.transmitType;   // 发送方式（0=正常，2=自发自收）
    if (pimpl->api().transmitFd(h, &d, 1) != 1) {
        if (!quiet)
            emit errorOccurred(QString("ZCAN_TransmitFD 失败（id=0x%1 len=%2 flags=0x%3 type=%4）")
                                   .arg(frame.id & CANFD_ID_MASK, 0, 16)
                                   .arg(frame_len).arg(d.frame.flags, 0, 16).arg(frame.transmitType));
        return false;
    }
    pimpl->txTotal++;

    return true;
}

int CanfdController::receive(int channel, QList<CanfdFrame> &frames)
{
    frames.clear();
    if (!pimpl->open)
        return 0;
    if (channel >= pimpl->channelCount || pimpl->ch[channel] == INVALID_CHANNEL_HANDLE)
        return 0;

    CHANNEL_HANDLE h = pimpl->ch[channel];
    // 5x1024 帧的缓冲放堆上（CAN-FD 80B/帧 + 经典 24B/帧 ≈ 520KB），
    // 只分配一次，避免把这 520KB 塞进 BSS。
    static std::vector<ZCAN_Receive_Data>   canBuf(kMaxBatch);
    static std::vector<ZCAN_ReceiveFD_Data> fdBuf(kMaxBatch);

    // 注意：智嵌 zlgcan.dll v1.1.15 的 ZCAN_GetReceiveNum 实测恒返回 0，
    // 因此绝不能“先查数量、有数才读”，否则永远收不到帧（帧会一直积在驱动里，
    // 最终把发送通道拖死并误报设备离线）。这里每轮无条件取一次，取不到就是 0 帧。
    uint32_t r = pimpl->api().receive(h, canBuf.data(), kMaxBatch, 0);
    if (r == 0xFFFFFFFFU || r > (uint32_t)kMaxBatch)
        r = 0;
    for (uint32_t i = 0; i < r; i++) {
        CanfdFrame frame;
        frame.id  = canBuf[i].frame.can_id;
        frame.len = canBuf[i].frame.can_dlc;
        frame.channel = channel;
        frame.timestampUs = canBuf[i].timestamp;
        frame.data = QByteArray(reinterpret_cast<const char *>(canBuf[i].frame.data), frame.len);
        frames.append(frame);
    }

    r = pimpl->api().receiveFd(h, fdBuf.data(), kMaxBatch, 0);
    if (r == 0xFFFFFFFFU || r > (uint32_t)kMaxBatch)
        r = 0;
    for (uint32_t i = 0; i < r; i++) {
        CanfdFrame frame;
        frame.id    = fdBuf[i].frame.can_id;
        frame.len   = fdBuf[i].frame.len;
        frame.flags = fdBuf[i].frame.flags;
        frame.channel = channel;
        frame.isFd = true;
        frame.timestampUs = fdBuf[i].timestamp;
        frame.data = QByteArray(reinterpret_cast<const char *>(fdBuf[i].frame.data), frame.len);
        frames.append(frame);
    }
    // 时间戳单位自适应（实测各家驱动不一致，必须兼容两家）：
    //   智嵌 zlgcan.dll  → “主机 epoch 毫秒”，约 1.8e12（对应 2026 年）
    //   创芯/周立功手册  → “设备启动后微秒”，数值很小（< 1e11）
    // 上层（DataHub/LTM 时间轴、表格）统一按“微秒”使用；epoch 毫秒另有换算。
    // 之前不区分单位、统一当微秒除 1e6，导致 1 帧只前进 1µs，曲线被压成一条竖线。
    if (!pimpl->epochCalibrated && !frames.isEmpty()) {
        const qint64 last = (qint64)frames.last().timestampUs;
        if (last > 0 && last < 100000000000LL) {
            // 设备相对时间：用本批最新帧校准一次“设备 -> 主机 epoch”偏移（原逻辑保留）
            pimpl->epochOffsetMs = QDateTime::currentMSecsSinceEpoch() - last / 1000;
            pimpl->epochCalibrated = true;
        }
    }
    for (CanfdFrame &f : frames) {
        const qint64 raw = (qint64)f.timestampUs;
        if (raw >= 100000000000000LL) {              // epoch 微秒
            f.timestampUs = (uint64_t)raw;
            f.timestampEpochMs = raw / 1000;
        } else if (raw >= 100000000000LL) {          // epoch 毫秒（智嵌）
            f.timestampUs = (uint64_t)(raw * 1000);  // ms -> us
            f.timestampEpochMs = raw;
        } else {                                     // 设备启动后微秒（创芯 / 手册口径）
            f.timestampUs = (uint64_t)raw;           // 保持不变，LTM 时间轴直接可用
            f.timestampEpochMs = raw / 1000 + pimpl->epochOffsetMs;
        }
    }
    pimpl->rxTotal += (uint32_t)frames.size();

    return frames.size();
}

bool CanfdController::isDeviceOnline() const
{
    const int st = deviceOnlineCode();
    // 不同固件版本返回 STATUS_ONLINE(2) 或 STATUS_OK(1)，两者都视为在线
    return st == STATUS_ONLINE || st == STATUS_OK;
}

int CanfdController::deviceOnlineCode() const
{
    if (!pimpl->open || !pimpl->dev)    return -1;
    return (int)pimpl->api().isDeviceOnLine(pimpl->dev);
}

QString CanfdController::driverPath() const
{
    return pimpl->driver.loadedPath();
}

bool CanfdController::isActive() const
{
    return isDeviceOnline();
}

bool CanfdController::resetChannel(int channel)
{
    if (!pimpl->open || channel < 0 || channel >= pimpl->channelCount)
        return false;
    if (pimpl->ch[channel] == INVALID_CHANNEL_HANDLE || !pimpl->api().resetCan)
        return false;
    // 总线关闭（bus-off）后通道不再收发，必须先复位再启动，否则永远发不出去
    if (pimpl->api().resetCan(pimpl->ch[channel]) != STATUS_OK)
        return false;
    if (pimpl->api().startCan(pimpl->ch[channel]) != STATUS_OK)
        return false;
    pimpl->epochCalibrated = false;     // 复位后设备时间轴重新计时，需重新校准
    return true;
}

int CanfdController::recoverBusOff()
{
    if (!pimpl->open)
        return 0;
    int recovered = 0;
    for (int i = 0; i < pimpl->channelCount; ++i) {
        if (pimpl->ch[i] == INVALID_CHANNEL_HANDLE)
            continue;
        // 读后清零：必须在同一轮里判断并使用
        const uint32_t err = channelErrorCode(i);
        if ((err & CANFD_ERR_BUSOFF) == 0)
            continue;
        if (resetChannel(i))
            ++recovered;
    }
    return recovered;
}

uint32_t CanfdController::rxFrameCount() const
{
    return pimpl->rxTotal;
}

uint32_t CanfdController::txFrameCount() const
{
    return pimpl->txTotal;
}

uint32_t CanfdController::channelErrorCode(int channel) const
{
    if (!pimpl->open || channel >= pimpl->channelCount || pimpl->ch[channel] == INVALID_CHANNEL_HANDLE)
        return 0;
    if (!pimpl->api().readChannelErrInfo)
        return 0;
    CanfdChannelErrInfo err;
    std::memset(&err, 0, sizeof(err));
    if (pimpl->api().readChannelErrInfo(pimpl->ch[channel], &err) != STATUS_OK)
        return 0;
    return err.error_code;
}

bool CanfdController::channelStatus(int channel, uint8_t &tec, uint8_t &rec, uint8_t &regStatus) const
{
    tec = rec = regStatus = 0;
    if (!pimpl->open || channel >= pimpl->channelCount || pimpl->ch[channel] == INVALID_CHANNEL_HANDLE)
        return false;
    if (!pimpl->api().readChannelStatus)
        return false;
    CanfdChannelStatus st;
    std::memset(&st, 0, sizeof(st));
    if (pimpl->api().readChannelStatus(pimpl->ch[channel], &st) != STATUS_OK)
        return false;
    tec = st.regTECounter;
    rec = st.regRECounter;
    regStatus = st.regStatus;
    return true;
}

// 链路自检：把判断"是 USB 掉了、驱动坏了、还是总线上没帧"所需的原始值一次打全。
QString CanfdController::linkDiagnostic()
{
    if (!pimpl->open)
        return QStringLiteral("设备未打开");

    QStringList parts;
    parts << QString("在线=%1").arg(deviceOnlineCode())
          << QString("累计收=%1 发=%2").arg(pimpl->rxTotal).arg(pimpl->txTotal)
          << QString("驱动=%1").arg(QFileInfo(pimpl->driver.loadedPath()).fileName());

    for (int i = 0; i < pimpl->channelCount; ++i) {
        if (pimpl->ch[i] == INVALID_CHANNEL_HANDLE)
            continue;
        const uint32_t canN = pimpl->api().getReceiveNum(pimpl->ch[i], TYPE_CAN);
        const uint32_t fdN  = pimpl->api().getReceiveNum(pimpl->ch[i], TYPE_CANFD);
        uint8_t tec = 0, rec = 0, reg = 0;
        const bool hasStatus = channelStatus(i, tec, rec, reg);
        // 注意：智嵌 zlgcan.dll v1.1.15 没有导出 ZCAN_ReadChannelStatus，
        // 此时 TEC/REC 不可用（不能当成“0 = 无错误”来解读）。
        const QString counters = hasStatus
            ? QString("TEC=%1 REC=%2").arg(tec).arg(rec)
            : QStringLiteral("TEC/REC=不支持");
        parts << QString("CH%1 待收[CAN=%2 FD=%3] %4 错误=0x%5")
                     .arg(i + 1)
                     .arg(canN == 0xFFFFFFFFU ? QStringLiteral("-1") : QString::number(canN))
                     .arg(fdN == 0xFFFFFFFFU ? QStringLiteral("-1") : QString::number(fdN))
                     .arg(counters)
                     .arg(channelErrorCode(i), 0, 16);
    }
    return parts.join("；");
}
