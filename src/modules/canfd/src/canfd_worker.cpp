#include "canfd_worker.h"
#include "canfd_controller.h"

#include <QDateTime>
#include <QTimer>

namespace
{
    const int kPrecisePollMs = 3;        // 升级等低周期场景才启用高精度定时器
}

CanfdWorker::CanfdWorker(QObject *parent) : QObject(parent)
{
    m_timer = new QTimer(this);
    m_timer->setTimerType(Qt::CoarseTimer);
    m_timer->setInterval(m_config.pollIntervalMs);
    m_timer->setSingleShot(false);
    m_timer->stop();
    connect(m_timer, &QTimer::timeout, this, &CanfdWorker::do_poll_timeout);

    m_sendTimer = new QTimer(this);
    m_sendTimer->setTimerType(Qt::PreciseTimer);
    m_sendTimer->setSingleShot(false);
    m_sendTimer->stop();
    connect(m_sendTimer, &QTimer::timeout, this, &CanfdWorker::do_sendTimer_timeout);
}

CanfdWorker::~CanfdWorker()
{
    m_timer->stop();
    m_sendTimer->stop();
    unloadController();
}

void CanfdWorker::start()
{
    if (m_opened)   m_timer->start(m_config.pollIntervalMs);
}

void CanfdWorker::stop()
{
    close();
}

void CanfdWorker::setPollInterval(int ms)
{
    if (ms < MIN_POLL_TIME)   ms = MIN_POLL_TIME;
    m_config.pollIntervalMs = ms;
    m_onlineCheckTicks = qMax(1, 1000 / ms);
    m_onlineCheckCount = 0;
    m_timer->setTimerType(ms <= kPrecisePollMs ? Qt::PreciseTimer : Qt::CoarseTimer);
    m_timer->setInterval(ms);
    if (m_opened)   m_timer->start(ms);
}

void CanfdWorker::unloadController()
{
    delete m_controller;
    m_controller = nullptr;
}

void CanfdWorker::open(const CanfdConfig &config, const QString &controllerFile)
{
    close();
    m_config = config;
    m_onlineCheckTicks = qMax(1, 1000 / m_config.pollIntervalMs);
    m_onlineCheckCount = 0;
    m_timer->setTimerType(m_config.pollIntervalMs <= kPrecisePollMs
                            ? Qt::PreciseTimer : Qt::CoarseTimer);
    m_timer->setInterval(m_config.pollIntervalMs);

    unloadController();             /* 先卸载控制器 */
    QString error;
    m_controller = CanfdController::create(controllerFile, config.vendor, error);
    if (m_controller)       error = m_controller->open(config);
    if (!error.isEmpty()) {
        unloadController();
        m_opened = false;
        emit canfdOpened(false, error);
        return;
    }

    m_opened = true;
    m_online = true;
    m_onlineCheckCount = 0;
    m_channelErrors[0] = {};
    m_channelErrors[1] = {};
    m_rxTotal = 0;
    m_txTotal = 0;
    m_timer->start(m_config.pollIntervalMs);
    emit canfdOpened(true, QStringLiteral("CAN-FD 设备打开成功（%1 通道）").arg(m_controller->channelCount()));
}

void CanfdWorker::close()
{
    const bool wasOpen = m_opened;
    m_timer->stop();
    m_sendTimer->stop();
    m_sendRemain = 0;
    m_opened = false;
    m_online = true;
    m_onlineCheckCount = 0;

    QString error;
    if (m_controller && m_controller->isOpen())     error = m_controller->close();
    unloadController();

    if (!error.isEmpty())   emit canfdError(error);
    if (wasOpen)            emit canfdClosed();
}

void CanfdWorker::send(const CanfdFrame &frame)
{
    if (!m_opened || !m_controller) {
        emit canfdError(QStringLiteral("CAN-FD 设备未打开"));
        return;
    }

    const QString error = m_controller->transmit(frame);
    if (!error.isEmpty()) {
        emit canfdError(error);
        return;
    }

    CanfdFrame sent = frame;
    sent.timestampEpochMs = QDateTime::currentMSecsSinceEpoch();
    ++m_txTotal;
    emit framesSent({sent});
}

void CanfdWorker::do_poll_timeout()
{
    if (!m_opened || !m_controller)     return;

    // 复用轮询定时器做热插拔检测：按预计算节拍约每 1s 检查一次。
    if (++m_onlineCheckCount >= m_onlineCheckTicks) {
        m_onlineCheckCount = 0;
        const bool online = m_controller->isActive();
        if (online != m_online) {           /* 出现掉线无需多次上报 */
            m_online = online;
            emit canfdOnlineChanged(online);
        }

        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        for (int ch = 0; ch < m_controller->channelCount() && ch < 2; ++ch) {
            const uint32_t err = m_controller->channelErrorCode(ch);
            if (err == 0)       continue;
            ChannelErrorState &state = m_channelErrors[ch];
            if (err != state.code || (now - state.reportedAt >= 60000)) {
                state.code = err;
                state.reportedAt = now;
                emit canfdBusError(err, ch);
            }
        }
    }

    QList<CanfdFrame> frames;
    for (int ch = 0; ch < m_controller->channelCount(); ++ch) {
        QList<CanfdFrame> batch;
        const QString error = m_controller->receive(ch, batch);     /* 批量读取数据帧 */
        if (!error.isEmpty()) {
            emit canfdError(error);
            continue;
        }
        frames += batch;
    }
    if (!frames.isEmpty()) {
        m_rxTotal += uint32_t(frames.size());
        emit canfdDataUpdated(frames);
    }
}

bool CanfdWorker::isActive()
{
    return m_controller && m_controller->isOpen() && m_controller->isActive();
}

uint32_t CanfdWorker::rxFrameCount()
{
    return m_rxTotal;
}

uint32_t CanfdWorker::txFrameCount()
{
    return m_txTotal;
}

void CanfdWorker::startSend(const CanfdFrame &base, int count, int intervalMs, bool idInc)
{
    m_sendTimer->stop();
    m_sendBase = base;
    m_sendId   = base.rawId();
    m_idInc    = idInc;
    m_sendRemain = count;

    if (!m_opened || !m_controller) {
        emit canfdError(QStringLiteral("CAN-FD 设备未打开"));
        m_sendRemain = 0;
        return;
    }

    if (intervalMs <= 0) {              /* 连续发送数据帧 */
        QList<CanfdFrame> sent;
        while (m_sendRemain > 0) {
            CanfdFrame frame;
            if (sendOneFrame(frame))    sent.append(frame);
        }
        if (!sent.isEmpty())            emit framesSent(sent);
    } else {                            /* 定时发送帧，并将发送帧回显 */
        CanfdFrame frame;
        if (sendOneFrame(frame))        emit framesSent({frame});
        if (m_sendRemain > 0)           m_sendTimer->start(intervalMs);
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
    CanfdFrame frame;
    if (sendOneFrame(frame))        emit framesSent({frame});
    if (m_sendRemain <= 0)          m_sendTimer->stop();
}

bool CanfdWorker::sendOneFrame(CanfdFrame &out)     /* 尝试发送一帧 */
{
    CanfdFrame frame = m_sendBase;
    frame.id = CANFD_MAKE_ID(m_sendId, frame.isEff(), 0, 0);

    bool ok = false;
    if (m_opened && m_controller) {
        const QString error = m_controller->transmit(frame);
        if (error.isEmpty()) {
            frame.timestampEpochMs = QDateTime::currentMSecsSinceEpoch();
            ++m_txTotal;
            ok = true;
        } else {
            emit canfdError(error);
        }
    }
    if (m_idInc)    ++m_sendId;
    --m_sendRemain;
    out = frame;
    return ok;
}
