#include "data_hub_worker.h"
#include "serial.h"
#include "canfd.h"
#include "ethernet.h"
#include "justfloat_protocol.h"
#include "ltm_protocol.h"

#include <cstring>
#include <QDateTime>
#include <QHash>
#include <QThread>
#include <QTimer>
#include <chrono>
#include <cmath>
#include <utility>

using namespace std::chrono;

namespace {

const char kHexTable[] = "0123456789ABCDEF";

QString toHexPrefixed(quint64 value)
{
    char digits[16];
    int count = 0;
    do {
        digits[count++] = kHexTable[value & 0xF];
        value >>= 4;
    } while (value);

    char buffer[18] = {'0', 'x'};
    for (int i = 0; i < count; ++i)
        buffer[2 + i] = digits[count - 1 - i];
    return QString::fromLatin1(buffer, count + 2);
}

int dlcIndex(int length)
{
    if (length <= 8)    return length;
    return qMin(15, 8 + ((length - 8 + 3) >> 2));
}

DHubCanfdFrame toServiceFrame(const CanfdFrame &frame)
{
    DHubCanfdFrame result;
    result.id  = frame.id;
    result.len = frame.len;
    result.flags = frame.flags;
    result.channel = frame.channel;
    result.isFd = frame.isFd;
    result.transmitType = frame.transmitType;
    result.data = frame.data;
    return result;
}

CanfdFrame toNativeFrame(const DHubCanfdFrame &frame)
{
    CanfdFrame result;
    result.id  = frame.id;
    result.len = frame.len;
    result.flags = frame.flags;
    result.channel = frame.channel;
    result.isFd = frame.isFd;
    result.transmitType = frame.transmitType;
    result.data = frame.data;
    return result;
}

QList<DHubCanfdControllerInfo> toServiceControllers(
    const QList<CanfdControllerInfo> &controllers)
{
    QList<DHubCanfdControllerInfo> result;
    result.reserve(controllers.size());
    for (const CanfdControllerInfo &controller : controllers) {
        DHubCanfdControllerInfo item;
        item.vendor = controller.vendor;
        item.displayName = controller.displayName;
        item.version = controller.version;
        for (const CanfdDeviceInfo &device : controller.devices) {
            item.devices.append(
                {device.deviceType, device.channels, device.name});
        }
        result.append(item);
    }
    return result;
}

DHubCanfdFrameRow toFrameRow(const CanfdFrame &frame, bool isTx)
{
    static const QString dlcText[16] = {
        QStringLiteral("0"), QStringLiteral("1"), QStringLiteral("2"),
        QStringLiteral("3"), QStringLiteral("4"), QStringLiteral("5"),
        QStringLiteral("6"), QStringLiteral("7"), QStringLiteral("8"),
        QStringLiteral("9"), QStringLiteral("10"), QStringLiteral("11"),
        QStringLiteral("12"), QStringLiteral("13"), QStringLiteral("14"),
        QStringLiteral("15")
    };

    thread_local qint64 cachedEpochMs = -1;
    thread_local QString cachedSysTime;

    DHubCanfdFrameRow row;
    if (frame.timestampEpochMs <= 0) {
        row.sysTime = QStringLiteral("-");
    } else {
        if (frame.timestampEpochMs != cachedEpochMs) {
            cachedEpochMs = frame.timestampEpochMs;
            cachedSysTime = QDateTime::fromMSecsSinceEpoch(frame.timestampEpochMs)
                                .toString(QStringLiteral("HH:mm:ss.zzz"));
        }
        row.sysTime = cachedSysTime;
    }
    row.devTime = frame.timestampUs == 0 ? QStringLiteral("-")
                                         : toHexPrefixed(frame.timestampUs);
    row.channel = frame.channel == 0 ? QStringLiteral("1") : QStringLiteral("2");
    row.direction = isTx ? QStringLiteral("Tx") : QStringLiteral("Rx");
    row.id = toHexPrefixed(frame.rawId());
    row.frameFormat = frame.isEff() ? QStringLiteral("扩展帧") : QStringLiteral("标准帧");
    row.frameType = frame.isRtr() ? QStringLiteral("远程帧")   : QStringLiteral("数据帧");
    row.canfdType = !frame.isFd ? QStringLiteral("CAN")
                        : (frame.brs() ? QStringLiteral("CAN-FD加速")
                                       : QStringLiteral("CAN-FD"));
    row.dlc = dlcText[dlcIndex(frame.len)];

    const int length = qMin<int>(frame.len, 64);
    const int available = qMin(length, frame.data.size());
    char data[4 + 64 * 3 - 1];
    data[0] = char('0' + length / 10);
    data[1] = char('0' + length % 10);
    data[2] = '|';
    data[3] = ' ';
    int pos = 4;
    const uchar *bytes = reinterpret_cast<const uchar *>(frame.data.constData());
    for (int i = 0; i < available; ++i) {
        if (i > 0)
            data[pos++] = ' ';
        data[pos++] = kHexTable[bytes[i] >> 4];
        data[pos++] = kHexTable[bytes[i] & 0xF];
    }
    row.data = QString::fromLatin1(data, pos);
    return row;
}

} // namespace

template<typename Function>
static void runInHubThread(QObject *hub, Function &&task)
{
    if (QThread::currentThread() == hub->thread())
        std::forward<Function>(task)();
    else
        QMetaObject::invokeMethod(
            hub, std::forward<Function>(task), Qt::QueuedConnection);
}

// 单调时钟（double ms）：与 chart 模块 DataStorage 内部时间戳同源。
// 只测间隔/节流，不受系统时间修改（NTP/手动改时间）影响。
static double steadyMs()
{
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

// ============================================================
// 私有实现（Pimpl）：缓冲/映射表/排水定时器/节流
// ============================================================
class DHubWorker::Private
{
public:
    explicit Private(DHubWorker *hub) : hub(hub) {}

    void initialize();
    void shutdown();
    static constexpr int CURVES_SIZE = MAX_CHANNEL_SIZE;   // 支持的曲线数量
    static constexpr int MIN_PERIOD = 47;                  // 至少间隔 47ms 发送一次数据到 UI主线程
    static constexpr int CANFD_BUF_MAX = 256;              // CAN-FD 入站缓冲上限（有界，防内存膨胀）
    static constexpr int CANFD_DRAIN_THRESHOLD = 128;      // 缓冲达到该数量立即排水（应对突发）
    static constexpr int CANFD_DRAIN_MS = 32;              // 排水定时器周期（应对涓流）
    static constexpr int CHANNEL_BATCH_MS = 15;            // 通道数据聚合周期
    static constexpr quint64 CANFD_STALE_US = 1000000;      // 积压帧阈值：与最新帧时间戳差 >1s 视为历史积压
    static constexpr double SERIAL_MIN_DELTA_MS = 2.5;
    static constexpr double NETWORK_MIN_DELTA_MS = 1.0;
    static constexpr double EXTERNAL_STREAM_GAP_SEC = 1.0;

    struct ExternalTimeline
    {
        bool initialized = false;
        double inputLastSec = -1.0;
        double outputLastSec = -1.0;
        double offsetSec = 0.0;
    };

    void clearCanfd();
    void setUpgradeMode(bool on);                              // 仅 data_thread 访问（槽运行在工作线程）
    void setSerialOnline(bool on) { m_serialOnline = on; }
    void setEthernetOnline(bool on) { m_ethernetOnline = on; }
    void setSerialProtocol(int type) { m_serialProtocol = type; }
    void sendLtm(uint8_t type, const QByteArray &data);
    void startPeriodSendLtm(uint8_t type, const QByteArray &data, int intervalMs);
    void stopPeriodSendLtm();
    void do_periodLtmTimeout();

    void do_serialDataUpdated(const QByteArray &bytes);
    void do_ethernetDataUpdated(const QByteArray &bytes);
    void do_canfdDataUpdated(const QList<CanfdFrame> &frames);
    void do_canfdFramesSent(const QList<CanfdFrame> &frames);
    void do_canfdDrain();                                       // 排水：解码并写入图表
    void appendCanfdFrame(const CanfdFrame &frame, int &dropped);
    void handleLtmFrame(uint8_t type, const QByteArray &data, quint64 canfdTsUs = 0, bool ethernetSource = false);  // LTM 帧统一处理；网口使用独立主机时间基准
    double nextHostFrameTime(bool ethernetSource, double nowMs);
    void appendChannelSample(int channel, double time, double value);
    void maybeFlushChannelBatch(double nowMs);
    void flushChannelBatch();
    void notifyUiValues(double nowMs);
    void notifyChannelActuals(double nowMs);
    void connectTransports();

    DHubWorker *hub = nullptr;
    QList<double> m_channelValues;         // 各通道最新值（中转站 -> 图表控制器实际值列）
    QList<ChannelData> m_pendingChannels;  // 按通道聚合的多点数据
    quint32 m_pendingChannelMask = 0;
    int m_pendingChannelCount = 0;
    double m_lastChannelFlushMs = -1.0;

    // CAN-FD 缓冲与解码（槽与定时器同在 data_thread，无需加锁）
    QList<CanfdFrame>   m_canBuf;
    QList<CanfdFrame>   m_canDrainBuf;
    QList<CanfdFrame>   m_canTxBuf;
    int                 m_canHead = 0;
    int                 m_canCount = 0;
    int                 m_canDrainHead = 0;
    int                 m_canDrainCount = 0;
    quint64             m_canBufMaxTs = 0;
    quint64             m_canDrainMaxTs = 0;
    QTimer             *m_canDrainTimer = nullptr;
    LtmProtocol         ltmCanfd;          // LTM-over-CANFD：0x100 载荷重组解析（components 公共组件）
    LtmProtocol         ltmSerial;         // 串口 LTM 帧解析（上层组合点）
    LtmProtocol         ltmEthernet;       // 网口 LTM 帧解析（与串口状态隔离）
    JustFloatProtocol    justFloat;        // VOFA+ JustFloat 流解析
    int                 m_serialProtocol = Prot_LTM;  // 串口协议模式
    QTimer             *m_periodLtmTimer = nullptr;   // LTM 周期发送定时器（双通道路由）
    uint8_t             m_periodLtmType  = 0;
    QByteArray          m_periodLtmData;
    uint64_t            m_canfdDropCount = 0;      // CAN-FD 缓冲丢弃帧累计
    bool                m_canUpgradeMode = false;  // UDS 升级模式（仅 data_thread 访问）
    bool                m_canfdTableVisible = false;
    SerialManager      *m_serial = nullptr;
    CanfdManager       *m_canfd = nullptr;
    EthernetManager    *m_ethernet = nullptr;
    bool                m_serialOnline = false;
    bool                m_ethernetOnline = false;
    double              m_timeBaseMs = 0.0;    // DataHub 所有数据源共用的单调时间基准
    double              m_canfdTimeOffsetSec = 0.0;
    quint64             m_canfdBaseUs = 0;
    qint64              m_canfdLastRelUs = 0;
    bool                m_canfdTimeInitialized = false;

    // 节流/时间状态
    double              m_serialMyTime = 0.0;      // 串口帧内部时间（多通道同步）
    double              m_serialFrameLastMs = -1.0;// 上一帧真实到达时刻（ms），时间戳钳制基准
    double              m_netMyTime = 0.0;         // 网口帧内部时间（与串口隔离）
    double              m_netFrameLastMs = -1.0;   // 网口上一帧真实到达时刻（ms）
    double              m_serialTsLast = 0.0;      // 串口实际值节流时间戳
    double              m_channelActualTsLast = 0.0; // 图表通道实际值统一节流时间戳
    QHash<QString, ExternalTimeline> m_externalTimelines;
};

// ============================================================
// 公共接口：全部委托给私有实现
// ============================================================
DHubWorker::DHubWorker(QObject *parent) : QObject(parent), pimpl(new Private(this))
{
    qRegisterMetaType<ChannelData>("ChannelData");
    qRegisterMetaType<QList<ChannelData>>("QList<ChannelData>");
    qRegisterMetaType<DHubSerialConfig>("DHubSerialConfig");
    qRegisterMetaType<DHubCanfdConfig>("DHubCanfdConfig");
    qRegisterMetaType<DHubCanfdDeviceInfo>("DHubCanfdDeviceInfo");
    qRegisterMetaType<QList<DHubCanfdDeviceInfo>>(
        "QList<DHubCanfdDeviceInfo>");
    qRegisterMetaType<DHubCanfdControllerInfo>("DHubCanfdControllerInfo");
    qRegisterMetaType<QList<DHubCanfdControllerInfo>>(
        "QList<DHubCanfdControllerInfo>");
    qRegisterMetaType<DHubEthernetConfig>("DHubEthernetConfig");
    qRegisterMetaType<DHubCanfdFrame>("DHubCanfdFrame");
    qRegisterMetaType<QList<DHubCanfdFrame>>("QList<DHubCanfdFrame>");
    qRegisterMetaType<DHubCanfdFrameRow>("DHubCanfdFrameRow");
    qRegisterMetaType<QList<DHubCanfdFrameRow>>(
        "QList<DHubCanfdFrameRow>");
    qRegisterMetaType<DHubMessageType>("DHubMessageType");

    pimpl->m_channelValues.fill(qQNaN(), Private::CURVES_SIZE);   // 无数据通道显示 "-"
    pimpl->m_pendingChannels.resize(Private::CURVES_SIZE);
    for (int channel = 0; channel < Private::CURVES_SIZE; ++channel)
        pimpl->m_pendingChannels[channel].channel = channel;
    pimpl->m_timeBaseMs = steadyMs();
    pimpl->m_serialTsLast = pimpl->m_timeBaseMs;
    pimpl->m_channelActualTsLast = pimpl->m_serialTsLast;
    pimpl->m_canBuf.resize(Private::CANFD_BUF_MAX);
    pimpl->m_canDrainBuf.resize(Private::CANFD_BUF_MAX);
    pimpl->m_canTxBuf.reserve(Private::CANFD_BUF_MAX);

    // CAN-FD 排水定时器（与槽函数同在 data_thread 中运行）
    QTimer * canDrainTimer = new QTimer(this);
    pimpl->m_canDrainTimer = canDrainTimer;
    canDrainTimer->setInterval(Private::CANFD_DRAIN_MS);
    canDrainTimer->setSingleShot(false);
    canDrainTimer->stop();
    connect(canDrainTimer, &QTimer::timeout, this,
            [this]() { pimpl->do_canfdDrain(); });
    // LTM 周期发送定时器（同在 data_thread，触发时走统一双通道路由）
    QTimer * periodLtmTimer = new QTimer(this);
    pimpl->m_periodLtmTimer = periodLtmTimer;
    periodLtmTimer->setSingleShot(false);
    periodLtmTimer->stop();
    connect(periodLtmTimer, &QTimer::timeout, this,
            [this]() { pimpl->do_periodLtmTimeout(); });
}

void DHubWorker::Private::initialize()
{
    if (m_serial)   return;

    m_serial = new SerialManager(hub);
    m_canfd = new CanfdManager(hub);
    m_ethernet = new EthernetManager(hub);

    connectTransports();

    m_serial->start();
    m_canfd->start();
    m_ethernet->start();
}

void DHubWorker::Private::shutdown()
{
    flushChannelBatch();
    stopPeriodSendLtm();
    m_canDrainTimer->stop();

    if (m_serial)   m_serial->stop();
    if (m_canfd)    m_canfd->stop();
    if (m_ethernet) m_ethernet->stop();

    delete m_serial;
    m_serial = nullptr;
    delete m_canfd;
    m_canfd = nullptr;
    delete m_ethernet;
    m_ethernet = nullptr;
}

void DHubWorker::Private::connectTransports()
{
    if (!m_serial || !m_canfd || !m_ethernet)   return;

    QObject::connect(m_serial, &SerialManager::serialDataUpdated, hub, &DHubWorker::do_serialDataUpdated);
    QObject::connect(m_serial, &SerialManager::serialOpened, hub, &DHubWorker::notifySerialOpened);
    QObject::connect(m_serial, &SerialManager::serialClose, hub,  &DHubWorker::notifySerialClosed);
    QObject::connect(m_serial, &SerialManager::serialPortNumChanged, hub, &DHubWorker::notifySerialPortsChanged);

    QObject::connect(m_canfd, &CanfdManager::canfdDataUpdated, hub, &DHubWorker::do_canfdDataUpdated);
    QObject::connect(m_canfd, &CanfdManager::framesSent,  hub, &DHubWorker::do_canfdFramesSent);
    QObject::connect(m_canfd, &CanfdManager::canfdOpened, hub, &DHubWorker::notifyCanfdOpened);
    QObject::connect(m_canfd, &CanfdManager::canfdClosed, hub, &DHubWorker::notifyCanfdClosed);
    QObject::connect(m_canfd, &CanfdManager::canfdError,  hub, &DHubWorker::notifyCanfdError);
    QObject::connect(m_canfd, &CanfdManager::canfdOnlineChanged, hub, &DHubWorker::notifyCanfdOnlineChanged);
    QObject::connect(m_canfd, &CanfdManager::canfdBusError, hub, &DHubWorker::notifyCanfdBusError);
    QObject::connect(
        m_canfd, &CanfdManager::controllersChanged, hub,
        [this](const QList<CanfdControllerInfo> &controllers) {
            hub->notifyCanfdControllersChanged(
                toServiceControllers(controllers));
        });

    QObject::connect(m_ethernet, &EthernetManager::ethernetDataUpdated, hub, &DHubWorker::do_ethernetDataUpdated);
    QObject::connect(m_ethernet, &EthernetManager::ethernetOnlineChanged,
                     hub, [this](bool online) {
                         m_ethernetOnline = online;
                         emit hub->ethernetOnlineChanged(online);
                     });
    QObject::connect(m_ethernet, &EthernetManager::ethernetOpened, hub, &DHubWorker::notifyEthernetOpened);
    QObject::connect(m_ethernet, &EthernetManager::ethernetClosed, hub, &DHubWorker::notifyEthernetClosed);
    QObject::connect(m_ethernet, &EthernetManager::ethernetError,  hub, &DHubWorker::notifyEthernetError);
}

void DHubWorker::Private::setUpgradeMode(bool on)
{
    m_canUpgradeMode = on;
    if (m_canfd)  m_canfd->setPollInterval(on ? 3 : 20);
}

DHubWorker::~DHubWorker()
{
    shutdown();
    delete pimpl;
}

void DHubWorker::initialize()   { pimpl->initialize(); }
void DHubWorker::shutdown()     { pimpl->shutdown(); }
void DHubWorker::clearCanfd()                          { pimpl->clearCanfd(); }
void DHubWorker::setUpgradeMode(bool active)
{
    runInHubThread(this, [this, active]() { pimpl->setUpgradeMode(active); });
}

void DHubWorker::publishChannelBatch(int firstChannel,
                                        const QList<double> &values)
{
    runInHubThread(this, [this, firstChannel, values]() {
        if (values.isEmpty() || firstChannel < 0
            || firstChannel + values.size() > Private::CURVES_SIZE) {
            return;
        }

        const double now = steadyMs();
        const double time = (now - pimpl->m_timeBaseMs) / 1000.0;

        for (int i = 0; i < values.size(); ++i) {
            const int channel = firstChannel + i;
            pimpl->appendChannelSample(channel, time, values.at(i));
        }
        pimpl->maybeFlushChannelBatch(now);
        pimpl->notifyChannelActuals(now);
    });
}

void DHubWorker::publishChannelSamples(
    const QString &sourceId, int firstChannel, int channelCount,
    const QList<double> &times, const QList<double> &values)
{
    runInHubThread(
        this, [this, sourceId, firstChannel, channelCount, times, values]() {
        if (sourceId.isEmpty() || times.isEmpty() || channelCount <= 0
            || firstChannel < 0
            || firstChannel + channelCount > Private::CURVES_SIZE
            || values.size() != times.size() * channelCount) {
            return;
        }

        const double *timeData = times.constData();
        const double *valueData = values.constData();
        for (int i = 0; i < times.size(); ++i) {
            if (!std::isfinite(timeData[i])
                || (i > 0 && timeData[i] <= timeData[i - 1])) {
                return;
            }
        }

        const double nowMs = steadyMs();
        const double nowSec = (nowMs - pimpl->m_timeBaseMs) / 1000.0;
        Private::ExternalTimeline &timeline =
            pimpl->m_externalTimelines[sourceId];
        const bool restart =
            !timeline.initialized
            || times.first() <= timeline.inputLastSec
            || nowSec - (times.last() + timeline.offsetSec)
                   > Private::EXTERNAL_STREAM_GAP_SEC;
        if (restart)
            timeline.offsetSec = nowSec - times.last();

        double firstOutput = times.first() + timeline.offsetSec;
        if (timeline.outputLastSec >= 0.0
            && firstOutput <= timeline.outputLastSec) {
            timeline.offsetSec +=
                timeline.outputLastSec - firstOutput + 1e-6;
        }

        for (int sample = 0; sample < times.size(); ++sample) {
            const double time =
                timeData[sample] + timeline.offsetSec;
            for (int index = 0; index < channelCount; ++index) {
                pimpl->appendChannelSample(firstChannel + index, time,
                                           valueData[sample * channelCount
                                                     + index]);
            }
        }

        timeline.initialized = true;
        timeline.inputLastSec = times.last();
        timeline.outputLastSec = times.last() + timeline.offsetSec;
        pimpl->maybeFlushChannelBatch(nowMs);
        pimpl->notifyUiValues(nowMs);
    });
}

void DHubWorker::publishConsoleText(const QString &text)
{
    if (!text.isEmpty())
        emit consoleTextReady(text);
}

void DHubWorker::setSerialProtocol(int type)
{
    runInHubThread(this, [this, type]() { pimpl->setSerialProtocol(type); });
}
void DHubWorker::sendLtm(uint8_t type, const QByteArray &data)
{
    runInHubThread(this, [this, type, data]() { pimpl->sendLtm(type, data); });
}

void DHubWorker::openSerial(const DHubSerialConfig &config)
{
    runInHubThread(this, [this, config]() {
        if (!pimpl->m_serial) return;
        SerialConfig native;
        native.port = uint8_t(config.port);
        native.check = uint8_t(config.check);
        native.stop = uint8_t(config.stopBits);
        native.data = uint8_t(config.dataBits);
        native.baud = config.baud;
        pimpl->m_serial->open(native);
    });
}

void DHubWorker::closeSerial()
{
    runInHubThread(this, [this]() {
        if (pimpl->m_serial) pimpl->m_serial->close();
    });
}

void DHubWorker::openCanfd(const DHubCanfdConfig &config)
{
    runInHubThread(this, [=]() {
        if (!pimpl->m_canfd) return;
        CanfdConfig native;
        native.vendor = config.vendor;
        native.deviceType = config.deviceType;
        native.channels = config.channels;
        native.abitBaud = config.abitBaud;
        native.dbitBaud = config.dbitBaud;
        native.canfdStandard = config.canfdStandard;
        pimpl->m_canfd->open(native);
    });
}

void DHubWorker::closeCanfd()
{
    runInHubThread(this, [this]() {
        if (pimpl->m_canfd) pimpl->m_canfd->close();
    });
}

QList<DHubCanfdControllerInfo> DHubWorker::canfdControllers() const
{
    return pimpl->m_canfd
        ? toServiceControllers(pimpl->m_canfd->controllers())
        : QList<DHubCanfdControllerInfo>{};
}

void DHubWorker::rescanCanfdControllers()
{
    runInHubThread(this, [this]() {
        if (pimpl->m_canfd)
            pimpl->m_canfd->rescanControllers();
    });
}

void DHubWorker::openEthernet(const DHubEthernetConfig &config)
{
    runInHubThread(this, [=]() {
        if (!pimpl->m_ethernet) return;
        EthernetConfig native;
        native.host = config.host;
        native.port = config.port;
        native.localAddress = config.localAddress;
        pimpl->m_ethernet->open(native);
    });
}

void DHubWorker::closeEthernet()
{
    runInHubThread(this, [this]() {
        if (pimpl->m_ethernet) pimpl->m_ethernet->close();
    });
}

void DHubWorker::setCanfdTableVisible(bool visible)
{
    runInHubThread(this, [this, visible]() {
        pimpl->m_canfdTableVisible = visible;
        if (!visible)
            pimpl->m_canTxBuf.clear();
    });
}

void DHubWorker::sendStart()                          { sendLtm(Data_CMD_Start, QByteArray()); }
void DHubWorker::sendStop()                           { sendLtm(Data_CMD_Stop, QByteArray()); }
void DHubWorker::sendReset()                          { sendLtm(Data_CMD_Reset, QByteArray()); }
void DHubWorker::sendText(const QByteArray &data)     { sendLtm(Data_CMD_Text, data); }
void DHubWorker::sendTarget(const QByteArray &data)   { sendLtm(Data_Target, data); }
void DHubWorker::sendRawSerial(const QByteArray &data)
{
    runInHubThread(this, [this, data]() {
        if (pimpl->m_serial)
            pimpl->m_serial->send(data);
    });
}
void DHubWorker::sendPidParameters(const QByteArray &data)
{ sendLtm(Data_CMD_Set_PID, data); }
void DHubWorker::sendPidPeriod(const QByteArray &data)
{ sendLtm(Data_CMD_Set_Period, data); }
void DHubWorker::startPeriodSendText(const QByteArray &data, int intervalMs)
{
    runInHubThread(this, [this, data, intervalMs]() {
        pimpl->startPeriodSendLtm(Data_CMD_Text, data, intervalMs);
    });
}
void DHubWorker::stopPeriodSend()
{
    runInHubThread(this, [this]() { pimpl->stopPeriodSendLtm(); });
}

void DHubWorker::sendCanfdBatch(const DHubCanfdFrame &frame, int count,
                             int intervalMs, bool idIncrease)
{
    runInHubThread(this, [=]() {
        if (pimpl->m_canfd)
            pimpl->m_canfd->sendBatch(toNativeFrame(frame), count, intervalMs, idIncrease);
    });
}

void DHubWorker::stopCanfdSend()
{
    runInHubThread(this, [this]() {
        if (pimpl->m_canfd) pimpl->m_canfd->stopSend();
    });
}

void DHubWorker::notifySerialOpened(bool success, const QString &message)
{
    pimpl->setSerialOnline(success);
    emit serialOpened(success, message);
}

void DHubWorker::notifySerialClosed()
{
    pimpl->setSerialOnline(false);
    emit serialClosed();
}

void DHubWorker::notifySerialPortsChanged(const QStringList &ports) { emit serialPortsChanged(ports); }
void DHubWorker::notifyCanfdOpened(bool success, const QString &message) { emit canfdOpened(success, message); }
void DHubWorker::notifyCanfdClosed() { emit canfdClosed(); }
void DHubWorker::notifyCanfdError(const QString &message) { emit canfdError(message); }
void DHubWorker::notifyCanfdOnlineChanged(bool online) { emit canfdOnlineChanged(online); }
void DHubWorker::notifyCanfdBusError(quint32 errorCode, int channel) { emit canfdBusError(errorCode, channel); }
void DHubWorker::notifyCanfdControllersChanged(
    const QList<DHubCanfdControllerInfo> &controllers)
{
    emit canfdControllersChanged(controllers);
}
void DHubWorker::notifyEthernetOpened(bool success, const QString &message) { emit ethernetOpened(success, message); }
void DHubWorker::notifyEthernetClosed() { emit ethernetClosed(); }
void DHubWorker::notifyEthernetError(const QString &message) { emit ethernetError(message); }

void DHubWorker::do_serialDataUpdated(const QByteArray &bytes)       { pimpl->do_serialDataUpdated(bytes); }
void DHubWorker::do_ethernetDataUpdated(const QByteArray &bytes)     { pimpl->do_ethernetDataUpdated(bytes); }
void DHubWorker::do_canfdDataUpdated(const QList<CanfdFrame> &frames)
{ pimpl->do_canfdDataUpdated(frames); }
void DHubWorker::do_canfdFramesSent(const QList<CanfdFrame> &frames)
{ pimpl->do_canfdFramesSent(frames); }

// ============================================================
// 私有实现细节
// ============================================================
void DHubWorker::Private::handleLtmFrame(
    uint8_t type, const QByteArray &data, quint64 canfdTsUs,
    bool ethernetSource)
{
    switch (type)
    {
        case Data_Channel_ALL:                      // 接收单帧多通道数据
        {
            float values[CURVES_SIZE];
            memcpy(values, data.constData(), qMin(data.size(), (qsizetype)sizeof(values)));   // 防止帧长超过数组越界
            const double ts_now = steadyMs();       // 每帧壁钟时刻（节流基准）
            int cnt = (int)data.size() >> 2;        // 除以4字节（float）
            cnt = qMin(cnt, CURVES_SIZE);

            // 记录全部通道最新值（实际值列覆盖全部接收通道）
            for (int i = 0; i < cnt; ++i)
                m_channelValues[i] = values[i];

            // 帧时间戳：
            //   CAN-FD（canfdTsUs > 0）：设备 µs 时间轴对齐到 DataHub 单调时钟
            //   串口/网口：设置最小推进量，避免同一时刻到达的帧时间轴重叠
            double frameTime;
            if (canfdTsUs > 0) {
                const double elapsedSec = (ts_now - m_timeBaseMs) / 1000.0;
                if (!m_canfdTimeInitialized) {
                    m_canfdBaseUs = canfdTsUs;
                    m_canfdLastRelUs = 0;
                    m_canfdTimeOffsetSec = elapsedSec;
                    m_canfdTimeInitialized = true;
                } else if (canfdTsUs < m_canfdBaseUs) {
                    const double lastOutputSec =
                        m_canfdTimeOffsetSec
                        + double(m_canfdLastRelUs) / 1e6;
                    m_canfdBaseUs = canfdTsUs;
                    m_canfdLastRelUs = 0;
                    m_canfdTimeOffsetSec =
                        qMax(elapsedSec, lastOutputSec);
                }

                const quint64 relativeUs =
                    canfdTsUs - m_canfdBaseUs;
                m_canfdLastRelUs =
                    qMax(qint64(relativeUs), m_canfdLastRelUs);
                frameTime = m_canfdTimeOffsetSec
                            + double(m_canfdLastRelUs) / 1e6;
            } else {
                frameTime = nextHostFrameTime(ethernetSource, ts_now);
            }

            // 只投递帧内实际通道（默认 CH0-CH4）：未接收的通道不写入存储，
            // 否则导出/存储会带上 32 列全量通道（且 values[i] 为未初始化垃圾值）
            for (int i = 0; i < cnt; ++i)
                appendChannelSample(i, frameTime, values[i]);
            maybeFlushChannelBatch(ts_now);
            notifyUiValues(ts_now);
            break;
        }
        case Data_CMD_Text:
            emit hub->textOrCommandReceived(DHubMessage_Text, QString(), data);
            break;
        case Data_CMD_Start:                            // 下位机响应启动
            emit hub->textOrCommandReceived(DHubMessage_Start, "下位机启动成功", data);
            break;
        case Data_CMD_Stop:                             // 下位机响应停止
            emit hub->textOrCommandReceived(DHubMessage_Stop, "下位机停机成功", data);
            break;
        case Data_User_Defined:
            emit hub->serialUserDataReceived(data);
            break;
        default: break;
    }
}

double DHubWorker::Private::nextHostFrameTime(
    bool ethernetSource, double nowMs)
{
    const double elapsed = (nowMs - m_timeBaseMs) / 1000.0;
    if (ethernetSource) {
        if (m_netFrameLastMs < 0) {
            m_netMyTime = elapsed;
        } else {
            double dt = nowMs - m_netFrameLastMs;
            if (dt < NETWORK_MIN_DELTA_MS)
                dt = NETWORK_MIN_DELTA_MS;
            m_netMyTime = qMax(elapsed, m_netMyTime + dt / 1000.0);
        }
        m_netFrameLastMs = nowMs;
        return m_netMyTime;
    }

    if (m_serialFrameLastMs < 0) {
        m_serialMyTime = elapsed;
    } else {
        double dt = nowMs - m_serialFrameLastMs;
        if (dt < SERIAL_MIN_DELTA_MS)
            dt = SERIAL_MIN_DELTA_MS;
        m_serialMyTime = qMax(elapsed, m_serialMyTime + dt / 1000.0);
    }
    m_serialFrameLastMs = nowMs;
    return m_serialMyTime;
}

void DHubWorker::Private::appendChannelSample(
    int channel, double time, double value)
{
    const quint32 bit = 1U << channel;
    if ((m_pendingChannelMask & bit) == 0) {
        m_pendingChannelMask |= bit;
        ++m_pendingChannelCount;
    }

    ChannelData &data = m_pendingChannels[channel];
    data.channel = channel;
    data.times.append(time);
    data.values.append(value);
    m_channelValues[channel] = value;
}

void DHubWorker::Private::maybeFlushChannelBatch(double nowMs)
{
    if (m_pendingChannelMask == 0)  return;
    if (m_lastChannelFlushMs >= 0
        && nowMs - m_lastChannelFlushMs < CHANNEL_BATCH_MS) {
        return;
    }

    flushChannelBatch();
    m_lastChannelFlushMs = nowMs;
}

void DHubWorker::Private::flushChannelBatch()
{
    if (m_pendingChannelMask == 0)  return;

    QList<ChannelData> batch;
    batch.reserve(m_pendingChannelCount);
    for (int channel = 0; channel < CURVES_SIZE; ++channel) {
        const quint32 bit = 1U << channel;
        if ((m_pendingChannelMask & bit) == 0)
            continue;

        batch.append(std::move(m_pendingChannels[channel]));
        m_pendingChannels[channel] = ChannelData{};
        m_pendingChannels[channel].channel = channel;
    }
    m_pendingChannelMask = 0;
    m_pendingChannelCount = 0;
    emit hub->channelDataReady(batch);
}

void DHubWorker::Private::notifyUiValues(double nowMs)
{
    if (nowMs - m_serialTsLast >= MIN_PERIOD) {
        m_serialTsLast = nowMs;
        QList<double> pidValues;
        pidValues.reserve(PID_CHANNEL_SIZE);
        for (int i = 0; i < PID_CHANNEL_SIZE; ++i)
            pidValues.append(m_channelValues[i]);
        emit hub->pidValuesChanged(pidValues);
        emit hub->pidActualChanged();
    }
    notifyChannelActuals(nowMs);
}

void DHubWorker::Private::sendLtm(uint8_t type, const QByteArray &data)
{
    /* 路由：串口在线优先，其次 CAN-FD 0x100，最后网口 */
    if (m_serialOnline && m_serial) {
        const QByteArray frame = m_serialProtocol == Prot_LTM
                                     ? ltmSerial.package(type, data) : data;
        m_serial->send(frame);
        return;
    }

    if (m_serialProtocol == Prot_LTM && m_canfd && m_canfd->isActive()) {
        const QByteArray frame = ltmSerial.package(type, data);
        // CAN-FD：直接组装 0x100 帧（64B 分片，不经任何 canfd 协议接口）
        // 长度合法性（需补齐到 0~8/12/16/.../64）由 canfd 模块统一处理，这里不做假设
        int off = 0;
        while (off < frame.size()) {
            const int chunk = qMin(64, frame.size() - off);
            CanfdFrame f;
            f.id    = LTM_CANFD_DATA_ID;
            f.isFd  = true;
            f.flags = 0x01;                                 // BRS 加速
            f.len   = (uint8_t)chunk;
            f.data  = frame.mid(off, chunk);
            m_canfd->send(f);
            off += chunk;
        }
        return;
    }

    if (m_ethernetOnline && m_ethernet) {
        m_ethernet->send(ltmSerial.package(type, data));
        return;
    }

    // 三条通道都不可用：必须明确报错，否则用户只会看到"点了没反应"
    emit hub->canfdError(QStringLiteral("控制台命令未发送：串口未打开、CAN-FD 未就绪（设备不在线或未打开）、网口未连接"));
}

void DHubWorker::Private::startPeriodSendLtm(uint8_t type, const QByteArray &data, int intervalMs)
{
    m_periodLtmTimer->stop();
    m_periodLtmType = type;
    m_periodLtmData = data;
    if (intervalMs <= 0)    return;                 // 非法间隔，仅停止
    m_periodLtmTimer->start(intervalMs);
}

void DHubWorker::Private::stopPeriodSendLtm()
{
    m_periodLtmTimer->stop();
}

void DHubWorker::Private::do_periodLtmTimeout()
{
    sendLtm(m_periodLtmType, m_periodLtmData);      // 走统一传输优先级
}

void DHubWorker::Private::do_serialDataUpdated(const QByteArray &bytes)
{
    /* 串口字节按协议模式分发（上层组合点），每帧独立处理 */
    switch (m_serialProtocol) {
    case Prot_Common:
        handleLtmFrame(Data_CMD_Text, bytes);       // 普通串口：原始字节当文本
        break;
    case Prot_VOFA:
        justFloat.receive(bytes);
        while (true) {
            QList<double> values;
            if (!justFloat.process(values))
                break;
            if (values.isEmpty())
                continue;
            if (values.size() > CURVES_SIZE)
                values.resize(CURVES_SIZE);

            const double now = steadyMs();
            const double frameTime = nextHostFrameTime(false, now);
            for (int channel = 0; channel < values.size(); ++channel)
                appendChannelSample(channel, frameTime, values.at(channel));
            maybeFlushChannelBatch(now);
            notifyUiValues(now);
        }
        break;
    default:                                        // LTM 协议
        ltmSerial.receive(bytes);
        uint8_t type;
        QByteArray data;
        while (ltmSerial.process(type, data))      // 数据解析
            handleLtmFrame(type, data);            // 与 CAN-FD 封装共用同一处理路径
        break;
    }
}

void DHubWorker::Private::do_ethernetDataUpdated(const QByteArray &bytes)
{
    // 网口当前按 LTM/TCP 处理，使用独立解析实例，避免与串口残帧互相污染
    ltmEthernet.receive(bytes);
    uint8_t type;
    QByteArray data;
    while (ltmEthernet.process(type, data))
        handleLtmFrame(type, data, 0, true);
}

/********************************** CAN-FD 中转 ************************************/
void DHubWorker::Private::appendCanfdFrame(
    const CanfdFrame &frame, int &dropped)
{
    if (m_canCount == CANFD_BUF_MAX) {
        m_canBuf[m_canHead] = frame;
        if (++m_canHead == CANFD_BUF_MAX)
            m_canHead = 0;
        ++dropped;
    } else {
        int index = m_canHead + m_canCount;
        if (index >= CANFD_BUF_MAX)
            index -= CANFD_BUF_MAX;
        m_canBuf[index] = frame;
        ++m_canCount;
    }
    if (frame.timestampUs > m_canBufMaxTs)
        m_canBufMaxTs = frame.timestampUs;
}

void DHubWorker::Private::clearCanfd()
{
    m_canBuf.fill(CanfdFrame{}, CANFD_BUF_MAX);
    m_canDrainBuf.fill(CanfdFrame{}, CANFD_BUF_MAX);
    m_canHead = 0;
    m_canCount = 0;
    m_canDrainHead = 0;
    m_canDrainCount = 0;
    m_canBufMaxTs = 0;
    m_canDrainMaxTs = 0;
    m_canTxBuf.clear();
    m_canDrainTimer->stop();
    m_canfdTimeOffsetSec = 0.0;
    m_canfdBaseUs = 0;
    m_canfdLastRelUs = 0;
    m_canfdTimeInitialized = false;
}

void DHubWorker::Private::do_canfdDataUpdated(const QList<CanfdFrame> &frames)
{
    /* 升级模式：仅转发原始帧给 UDS，旁路表格和通道解析；
     * 非升级时 UDS 不活跃，不发，省一次高频跨线程投递 */
    if (m_canUpgradeMode) {
        QList<DHubCanfdFrame> rawFrames;
        rawFrames.reserve(frames.size());
        for (const CanfdFrame &frame : frames)
            rawFrames.append(toServiceFrame(frame));
        emit hub->canfdRawFramesReceived(rawFrames);
        return;
    }

    int dropped = 0;
    for (const CanfdFrame &frame : frames)
        appendCanfdFrame(frame, dropped);
    if (dropped > 0) {
        m_canfdDropCount += dropped;
        emit hub->canfdDropped(dropped, m_canfdDropCount);
    }
    if (m_canCount >= CANFD_DRAIN_THRESHOLD)
        do_canfdDrain();                        // 突发：达到阈值立即排水
    else if (!m_canDrainTimer->isActive())
        m_canDrainTimer->start();               // 涓流：定时器兜底
}

void DHubWorker::Private::do_canfdFramesSent(const QList<CanfdFrame> &frames)
{
    if (!m_canfdTableVisible)
        return;

    for (const CanfdFrame &frame : frames) {
        if (m_canTxBuf.size() >= CANFD_BUF_MAX)
            do_canfdDrain();
        m_canTxBuf.append(frame);
    }
    if (!m_canTxBuf.isEmpty() && !m_canDrainTimer->isActive())
        m_canDrainTimer->start();
}

void DHubWorker::Private::do_canfdDrain()
{
    if (m_canCount == 0 && m_canTxBuf.isEmpty()) {
        m_canDrainTimer->stop();
        return;
    }

    if (m_canCount > 0) {
        m_canBuf.swap(m_canDrainBuf);
        std::swap(m_canHead, m_canDrainHead);
        std::swap(m_canCount, m_canDrainCount);
        std::swap(m_canBufMaxTs, m_canDrainMaxTs);
    }

    // 积压帧过滤：入队时已维护批次最新时间戳，这里直接过滤陈旧 LTM 帧。
    const quint64 maxTs = m_canDrainMaxTs;

    for (int i = 0; i < m_canDrainCount; ++i) {
        int index = m_canDrainHead + i;
        if (index >= CANFD_BUF_MAX)
            index -= CANFD_BUF_MAX;
        const CanfdFrame &frame = m_canDrainBuf[index];
        if (maxTs > 0 && frame.timestampUs > 0
            && frame.timestampUs < maxTs
            && maxTs - frame.timestampUs > CANFD_STALE_US)
            continue;                           // 历史积压帧：丢弃（图表路径）
        // LTM-over-CANFD：0x101 上行帧载荷 = LTM 帧字节流（电机上报）
        // （可跨帧分片，LtmProtocol 按帧头/长度自动重组）
        if (frame.id == LTM_CANFD_SEND_ID) {
            ltmCanfd.receive(frame.data);
            uint8_t ltmType;
            QByteArray ltmData;
            while (ltmCanfd.process(ltmType, ltmData))
                handleLtmFrame(ltmType, ltmData, frame.timestampUs);   // CAN-FD 用设备 µs 时间戳
            continue;                               // 普通 CAN-FD 框不参与 LTM 通道解析
        }
        // 普通 CAN-FD 帧只进入表格；图表通道由 LTM-over-CANFD 或插件显式发布。
    }

    // 表格是纯展示数据，放在通道数据发布之后，避免阻塞图表和 API。
    if (m_canfdTableVisible) {
        if (m_canDrainCount > 0) {
            QList<DHubCanfdFrameRow> rows;
            rows.reserve(m_canDrainCount);
            for (int i = 0; i < m_canDrainCount; ++i) {
                int index = m_canDrainHead + i;
                if (index >= CANFD_BUF_MAX)
                    index -= CANFD_BUF_MAX;
                rows.append(toFrameRow(m_canDrainBuf[index], false));
            }
            emit hub->canfdRowsReceived(rows);
        }
        if (!m_canTxBuf.isEmpty()) {
            QList<DHubCanfdFrameRow> rows;
            rows.reserve(m_canTxBuf.size());
            for (const CanfdFrame &frame : m_canTxBuf)
                rows.append(toFrameRow(frame, true));
            emit hub->canfdRowsSent(rows);
        }
    }

    m_canDrainHead = 0;
    m_canDrainCount = 0;
    m_canDrainMaxTs = 0;
    m_canTxBuf.clear();
    if (m_canCount == 0 && m_canTxBuf.isEmpty())
        m_canDrainTimer->stop();
}

void DHubWorker::Private::notifyChannelActuals(double nowMs)
{
    if (nowMs - m_channelActualTsLast < MIN_PERIOD)
        return;
    m_channelActualTsLast = nowMs;
    emit hub->channelActualChanged(m_channelValues);
}
