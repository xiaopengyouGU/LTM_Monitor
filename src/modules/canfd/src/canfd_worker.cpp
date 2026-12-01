#include "canfd_worker.h"
#include "canfd_controller.h"

#include <QDateTime>
#include <QTimer>

namespace
{
    const int kOnlineCheckMs = 250;      // 在线状态采样周期（ms）
    const int kMaxRecover    = 20;       // 掉线后自动重连的最大尝试次数（约 5s）
    const int kSelfCheckMs   = 3000;     // 打开后多久打印一次链路自检
}

CanfdWorker::CanfdWorker(QObject *parent)
    : QObject(parent)
{
    m_controller = new CanfdController(this);   // 与 worker 同线程

    m_timer = new QTimer(this);                 // 轮询接收定时器
    // Windows 默认定时器精度 15.6ms，CoarseTimer 会把 5ms 拉长成 15.6ms；
    // 1kHz 遥测必须用 PreciseTimer（内部会提升系统定时器分辨率）。
    m_timer->setTimerType(Qt::PreciseTimer);
    m_timer->setInterval(m_config.pollIntervalMs);
    m_timer->setSingleShot(false);              // 定时器周期调用
    m_timer->stop();
    connect(m_timer, &QTimer::timeout, this, &CanfdWorker::do_poll_timeout);

    // 发送任务定时器：工作在 Worker 线程，高频发送不占用 UI 线程
    m_sendTimer = new QTimer(this);
    m_sendTimer->setTimerType(Qt::PreciseTimer);
    m_sendTimer->setSingleShot(false);
    m_sendTimer->stop();
    connect(m_sendTimer, &QTimer::timeout, this, &CanfdWorker::do_sendTimer_timeout);

    connect(m_controller, &CanfdController::opened, this, &CanfdWorker::do_controllerOpened);
    connect(m_controller, &CanfdController::closed, this, &CanfdWorker::do_controllerClosed);
    connect(m_controller, &CanfdController::errorOccurred, this, &CanfdWorker::do_controllerError);
}

CanfdWorker::~CanfdWorker() = default;

void CanfdWorker::start()
{
    if (m_opened)
        m_timer->start(m_config.pollIntervalMs);
}

void CanfdWorker::stop()
{
    m_timer->stop();
}

void CanfdWorker::setPollInterval(int ms)
{
    if (ms < MIN_POLL_TIME)
        ms = MIN_POLL_TIME;
    m_config.pollIntervalMs = ms;
    if (m_opened)
        m_timer->start(ms);
}

void CanfdWorker::open(const CanfdConfig &config)
{
    close();                        // 先复位
    m_config = config;
    m_controller->open(config);     // 结果通过 opened 信号返回
}

void CanfdWorker::close()
{
    m_timer->stop();
    m_sendTimer->stop();
    m_sendRemain = 0;
    m_opened = false;
    m_offlineCount = 0;
    m_recoverAttempts = 0;
    m_online = true;
    m_controller->close();          // 内部根据实际状态决定是否发 closed 信号
}

void CanfdWorker::send(const CanfdFrame &frame)
{
    if (!m_opened) {
        emit canfdError(QString("CAN-FD 设备未打开"));
        return;
    }
    // 发送失败不再回显为“已发送”，避免表格里出现根本没上总线的帧
    if (!tryTransmit(frame))
        return;
    CanfdFrame f = frame;
    f.timestampEpochMs = QDateTime::currentMSecsSinceEpoch();
    emit framesSent({f});
}

// 发送失败的处理：先做一次“复位通道 + 重发”自救（覆盖总线关闭），
// 仍然失败就把驱动原始状态全部打进日志，便于判断是链路坏了还是总线坏了。
bool CanfdWorker::tryTransmit(const CanfdFrame &frame)
{
    if (m_controller->transmit(frame.channel, frame, true))
        return true;

    uint8_t tec = 0, rec = 0, reg = 0;
    const bool hasStatus = m_controller->channelStatus(frame.channel, tec, rec, reg);
    const uint32_t err = m_controller->channelErrorCode(frame.channel);
    const QString counters = hasStatus ? QString("TEC=%1 REC=%2").arg(tec).arg(rec)
                                       : QStringLiteral("TEC/REC=不支持");
    if (err != 0)
        emit canfdBusError(err, frame.channel);

    if (m_config.autoRecover && m_controller->resetChannel(frame.channel)
        && m_controller->transmit(frame.channel, frame, true)) {
        emit canfdError(QString("通道%1 发送失败(错误=0x%2 %3)，已复位通道并重发成功")
                            .arg(frame.channel + 1).arg(err, 0, 16).arg(counters));
        return true;
    }

    // 第三级自救：驱动会话被搞挂（总线关闭 0x20 / IsDeviceOnLine 变 0）时，
    // 复位通道也救不回来，只能整机重开。重开后重发一次。
    if (m_config.autoRecover && m_controller->restart()
        && m_controller->transmit(frame.channel, frame, true)) {
        emit canfdError(QString("通道%1 发送失败(错误=0x%2 %3)，已重新打开设备并重发成功")
                            .arg(frame.channel + 1).arg(err, 0, 16).arg(counters));
        m_offlineCount = 0;
        m_recoverAttempts = 0;
        m_online = true;
        emit canfdOnlineChanged(true);
        return true;
    }

    emit canfdError(QString("通道%1 发送失败：错误=0x%2 %3；%4")
                        .arg(frame.channel + 1).arg(err, 0, 16).arg(counters)
                        .arg(m_controller->linkDiagnostic()));
    return false;
}

void CanfdWorker::do_controllerOpened(bool success, const QString &msg)
{
    m_opened = success;
    if (success) {
        m_online = true;                            // 重置在线状态和计数器
        m_offlineCount = 0;
        m_recoverAttempts = 0;
        m_tickCount = 0;
        m_timer->start(m_config.pollIntervalMs);
        QTimer::singleShot(kSelfCheckMs, this, &CanfdWorker::do_linkSelfCheck);
    }
    emit canfdOpened(success, msg);
}

void CanfdWorker::do_controllerClosed()
{
    m_opened = false;
    m_timer->stop();
    emit canfdClosed();
}

void CanfdWorker::do_controllerError(const QString &msg)
{
    emit canfdError(msg);
}

// 打开 3s 后打一次链路自检：能否收到帧、驱动队列里还有多少、错误计数是多少。
void CanfdWorker::do_linkSelfCheck()
{
    if (!m_opened)
        return;
    // 有些固件要等一会儿才把 bus-off 状态报出来，这里再兜一次自动恢复
    const int fixed = m_controller->recoverBusOff();
    if (fixed > 0)
        emit canfdError(QString("检测到 %1 个通道总线关闭，已自动 ResetCAN+StartCAN").arg(fixed));
    emit canfdError(QString("CAN-FD 链路自检：%1").arg(m_controller->linkDiagnostic()));
}

// 设备在线检测：连续多次判离线才认账，避免高负载下单次采样误报“掉线”。
void CanfdWorker::updateConnectionState()
{
    if (m_controller->isDeviceOnline()) {
        m_offlineCount = 0;
        m_recoverAttempts = 0;
        if (!m_online) {
            m_online = true;
            emit canfdOnlineChanged(true);
            emit canfdError(QStringLiteral("CAN-FD 设备已恢复在线"));
        }
        return;
    }

    const int confirm = m_config.offlineConfirmCount < 1 ? 1 : m_config.offlineConfirmCount;
    if (++m_offlineCount < confirm)
        return;

    if (m_online) {                       // 首次确认掉线，对外发布一次
        m_online = false;
        emit canfdOnlineChanged(false);
        emit canfdError(QString("CAN-FD 设备掉线（ZCAN_IsDeviceOnLine=%1，1/2=在线，3=离线，0=错误）；%2")
                            .arg(m_controller->deviceOnlineCode())
                            .arg(m_controller->linkDiagnostic()));
    }

    if (!m_config.autoRecover)
        return;
    if (m_recoverAttempts >= kMaxRecover) {
        if (m_recoverAttempts == kMaxRecover) {     // 只提示一次
            ++m_recoverAttempts;
            emit canfdError(QStringLiteral("CAN-FD 设备掉线，自动重连多次失败，请检查 USB 连接后重新打开"));
        }
        return;
    }

    ++m_recoverAttempts;
    if (m_controller->restart()) {                // 静默重连：不弹“打开成功”对话框
        m_offlineCount = 0;
        m_recoverAttempts = 0;
        m_online = true;
        emit canfdError(QStringLiteral("CAN-FD 设备掉线后已自动重连成功"));
        emit canfdOnlineChanged(true);
        QTimer::singleShot(kSelfCheckMs, this, &CanfdWorker::do_linkSelfCheck);
    }
}

void CanfdWorker::do_poll_timeout()
{
    if (!m_opened)      return;

    // 分频：约每 250ms 采样一次在线状态（不再周期查询通道错误，避免拖累串口链路）
    const int interval = qMax(1, m_config.pollIntervalMs);
    ++m_tickCount;
    if (m_tickCount * interval >= kOnlineCheckMs) {
        m_tickCount = 0;
        updateConnectionState();
    }

    QList<CanfdFrame> frames;                       // 单次轮询的全部帧
    for (int ch = 0; ch < m_controller->channelCount(); ch++) {
        QList<CanfdFrame> batch;
        m_controller->receive(ch, batch);
        frames += batch;
    }
    if (!frames.isEmpty())
        emit canfdDataUpdated(frames);              // 一次信号发一批，避免逐帧跨线程洪峰
}

bool CanfdWorker::isActive()
{
    return m_controller->isActive();
}

uint32_t CanfdWorker::rxFrameCount()
{
    return m_controller->rxFrameCount();
}

uint32_t CanfdWorker::txFrameCount()
{
    return m_controller->txFrameCount();
}

void CanfdWorker::startSend(const CanfdFrame &base, int count, int intervalMs, bool idInc)
{
    m_sendTimer->stop();
    m_sendBase = base;
    m_sendId = base.rawId();
    m_idInc = idInc;
    m_sendRemain = count;

    if (!m_opened) {
        emit canfdError(QString("CAN-FD 设备未打开"));
        m_sendRemain = 0;
        return;
    }

    if (intervalMs <= 0) {
        // 间隔 0：立即连发，整批一次发送、一次回显（只回显真正发出去的帧）
        QList<CanfdFrame> sent;
        while (m_sendRemain > 0) {
            CanfdFrame f;
            if (sendOneFrame(f))
                sent.append(f);
        }
        if (!sent.isEmpty())
            emit framesSent(sent);
    } else {
        CanfdFrame f;                               // 先发第一帧并回显
        if (sendOneFrame(f))
            emit framesSent({f});
        if (m_sendRemain > 0)
            m_sendTimer->start(intervalMs);         // 再按间隔继续
    }
}

void CanfdWorker::stopSend()
{
    m_sendTimer->stop();
    m_sendRemain = 0;
}

void CanfdWorker::do_sendTimer_timeout()
{
    if (m_sendRemain <= 0) {
        m_sendTimer->stop();
        return;
    }
    CanfdFrame f;
    if (sendOneFrame(f))
        emit framesSent({f});
    if (m_sendRemain <= 0)
        m_sendTimer->stop();
}

bool CanfdWorker::sendOneFrame(CanfdFrame &out)
{
    CanfdFrame f = m_sendBase;
    f.id = CANFD_MAKE_ID(m_sendId, f.isEff(), 0, 0);
    bool ok = false;
    if (m_opened) {
        ok = tryTransmit(f);
        if (ok)
            f.timestampEpochMs = QDateTime::currentMSecsSinceEpoch();   // 发送时刻的系统时间
    }
    if (m_idInc)
        m_sendId++;
    m_sendRemain--;
    out = f;
    return ok;
}
