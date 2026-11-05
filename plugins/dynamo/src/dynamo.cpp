#include "dynamo.h"

#include "dynamo_protocol.h"
#include "modbus_master.h"
#include "modbus_protocol.h"

#include <QCoreApplication>
#include <QMetaObject>
#include <QQueue>
#include <QSerialPort>
#include <QThread>
#include <QTimer>
#include <QtEndian>

namespace {

constexpr int kPollMs = 33;

// LC-6001 寄存器（每个参数占两个 16 位寄存器）。
constexpr quint16 kSetCurrentReg    = 0x0008;
constexpr quint16 kDebugEnableReg   = 0x0010;
constexpr quint16 kControlModeReg   = 0x002A;
constexpr quint16 kTorqueTargetReg  = 0x002C;
constexpr quint16 kPidStartSpeedReg = 0x0038;
constexpr quint16 kPidEndSpeedReg   = 0x003A;
const QByteArray kEncoderPrefix = QByteArray::fromHex("FF8100");
const QByteArray kEncoderFaultPrefix = QByteArray::fromHex("FF8103");

QByteArray int32Payload(qint32 value)
{
    QByteArray payload(4, Qt::Uninitialized);
    qToBigEndian<qint32>(value, reinterpret_cast<uchar *>(payload.data()));
    return payload;
}

ModbusConfig writeConfig(quint16 startReg)
{
    ModbusConfig config;
    config.slave = 0x01;
    config.func  = 0x10;
    config.startReg = startReg;
    config.quantity = 2;
    return config;
}

}

class DynamoWorker final : public QObject
{
    Q_OBJECT
public:
    explicit DynamoWorker(QObject *parent = nullptr) : QObject(parent) {}
    ~DynamoWorker() override { shutdown(); }

public slots:
    void initialize();
    void shutdown();
    void open(const DynamoConfig &config);
    void close();
    void startTorqueTest(int targetTorque, int pidStartSpeed, int pidEndSpeed);
    void startStallTest(int currentMa);
    void stopOutput();

signals:
    void openFinished(bool success, const QString &message);
    void closed();
    void errorOccurred(const QString &message);
    void valuesChanged(const QList<double> &values);
    void controlFinished(bool success, const QString &message);
    void refreshPortsRequested();

private:
    struct ControlWrite
    {
        quint16 startReg = 0;
        qint32 value = 0;
    };

    enum class ControlAction
    {
        None,
        TorqueStart,
        StallStart,
        Stop
    };

    enum PortIndex
    {
        Port_Torque = 0,
        Port_Encoder,
        Port_Count
    };

    struct RuntimeState
    {
        QByteArray encoderBuffer;
        DynamoMeasurement meas;
        QQueue<ControlWrite> controlQueue;
        QString controlSuccess;
        double angle = 0.0;
        bool open = false;
        bool hasMeasurement = false;
        bool hasAngle = false;
        bool readPending = false;
        bool controlBusy = false;
        bool outputActive = false;
        bool controlEnablesOutput = false;
        ControlAction controlAction = ControlAction::None;
        int pendingPidStartSpeed = -1;
        int pendingPidEndSpeed = -1;
        int lastPidStartSpeed = -1;
        int lastPidEndSpeed = -1;
        int pollCount = 0;

        void reset() { *this = RuntimeState{}; }
    };

    void createObjects();
    QString openPort(QSerialPort *port, const QString &name, qint32 baud);
    void failOpen(const QString &message);
    void closePorts(bool notify);
    void handleTorqueResponse();
    void handleEncoderData();
    void pollOnce();
    void pollEncoder();
    void requestMeasurement();
    void publishLatest();
    void enqueueControl(const QList<ControlWrite> &writes,
                        const QString &successMessage,
                        bool enablesOutput, ControlAction action);
    void sendNextControl();
    void writeEmergencyStop();
    void abortControl(const QString &message);

    QSerialPort *m_ports[Port_Count] = {};
    ModbusMaster *m_modbus = nullptr;
    DynamoProtocol *m_protocol = nullptr;
    QTimer *m_pollTimer = nullptr;
    RuntimeState m_state;
};

void DynamoWorker::initialize()
{
    if (m_ports[Port_Torque])
        return;
    createObjects();
    m_pollTimer->start();
}

void DynamoWorker::shutdown()
{
    closePorts(false);
    delete m_pollTimer;
    m_pollTimer = nullptr;
    delete m_modbus;
    m_modbus = nullptr;
    delete m_protocol;
    m_protocol = nullptr;
    for (QSerialPort *&port : m_ports) {
        delete port;
        port = nullptr;
    }
}

void DynamoWorker::createObjects()
{
    for (QSerialPort *&port : m_ports)
        port = new QSerialPort(this);
    m_modbus      = new ModbusMaster(this);
    m_protocol    = new DynamoProtocol;
    m_pollTimer   = new QTimer(this);
    m_pollTimer->setTimerType(Qt::PreciseTimer);
    m_pollTimer->setInterval(kPollMs);

    connect(m_pollTimer, &QTimer::timeout, this, &DynamoWorker::pollOnce);
    connect(m_ports[Port_Encoder], &QSerialPort::readyRead,
            this, &DynamoWorker::handleEncoderData);
    connect(m_ports[Port_Torque], &QSerialPort::readyRead,
            this, &DynamoWorker::handleTorqueResponse);

    m_modbus->setSendCallback([this](const QByteArray &bytes) {
        QSerialPort *port = m_ports[Port_Torque];
        if (port && port->isOpen())
            port->write(bytes);
    });
    connect(m_modbus, &ModbusMaster::modbusResponse,
            this, [this](const ModbusConfig &config, const QByteArray &data) {
                if (config.func == 0x10) {
                    if (!m_state.controlBusy)
                        return;
                    m_state.controlBusy = false;
                    if (!m_state.controlQueue.isEmpty()) {
                        sendNextControl();
                        return;
                    }
                    m_state.outputActive = m_state.controlEnablesOutput;
                    if (m_state.controlAction == ControlAction::TorqueStart) {
                        m_state.lastPidStartSpeed = m_state.pendingPidStartSpeed;
                        m_state.lastPidEndSpeed   = m_state.pendingPidEndSpeed;
                    }
                    m_state.controlAction = ControlAction::None;
                    emit controlFinished(true, m_state.controlSuccess);
                    return;
                }
                if (config.func != 0x03 || config.startReg != 0x0000)
                    return;
                m_state.readPending = false;
                const QString error =
                    m_protocol->decodeMeasure(data, m_state.meas);
                if (!error.isEmpty()) {
                    emit errorOccurred(error);
                    return;
                }
                m_state.hasMeasurement = true;
            });
    connect(m_modbus, &ModbusMaster::modbusException,
            this, [this](const ModbusConfig &, uint8_t code) {
                const QString message = QStringLiteral("LC-6001 Modbus 异常，代码 %1").arg(code);
                if (m_state.controlBusy)
                    abortControl(message);
                else {
                    m_state.readPending = false;
                    emit errorOccurred(message);
                }
            });
    connect(m_modbus, &ModbusMaster::modbusTimeout,
            this, [this](int missCount) {
                if (m_state.controlBusy) {
                    abortControl(QStringLiteral("控制命令写入超时"));
                    return;
                }
                m_state.readPending = false;
                if (missCount == 1 || missCount % 10 == 0) {
                    emit errorOccurred(QStringLiteral("LC-6001 通讯超时，连续 %1 次").arg(missCount));
                }
                if (m_state.outputActive && missCount >= 3)
                    closePorts(true);
            });

    const QString portNames[Port_Count] = {
        QStringLiteral("LC-6001"), QStringLiteral("编码器")
    };
    for (int i = 0; i < Port_Count; ++i) {
        QSerialPort *port = m_ports[i];
        const QString name = portNames[i];
        connect(port, &QSerialPort::errorOccurred, this,
                [this, port, name](QSerialPort::SerialPortError error) {
                    if (error == QSerialPort::NoError
                        || error == QSerialPort::TimeoutError)
                        return;
                    closePorts(true);
                    emit errorOccurred(
                        QStringLiteral("%1串口错误：%2")
                            .arg(name, port->errorString()));
                });
    }
}

void DynamoWorker::open(const DynamoConfig &config)
{
    closePorts(false);
    if (config.torquePort.isEmpty() || config.encoderPort.isEmpty()) {
        failOpen(QStringLiteral("请选择两个串口"));
        return;
    }
    if (config.torquePort == config.encoderPort) {
        failOpen(QStringLiteral("两个设备不能使用同一个串口"));
        return;
    }

    const struct PortSpec {
        int index;
        QString name;
        QString device;
        qint32 baud;
    } ports[] = {
        {Port_Torque,  QStringLiteral("LC-6001"), config.torquePort,  19200},
        {Port_Encoder, QStringLiteral("编码器"),  config.encoderPort, 500000}
    };
    for (const PortSpec &port : ports) {
        const QString error =
            openPort(m_ports[port.index], port.device, port.baud);
        if (!error.isEmpty()) {
            failOpen(QStringLiteral("打开 %1 失败：%2")
                         .arg(port.name, error));
            return;
        }
    }

    m_state.reset();
    m_state.open = true;

    pollOnce();
    emit openFinished(true, QStringLiteral("设备已连接"));
}

void DynamoWorker::close()
{
    closePorts(true);
}

void DynamoWorker::startTorqueTest(int targetTorque, int pidStartSpeed, int pidEndSpeed)
{
    if (!m_state.open) {
        emit controlFinished(false, QStringLiteral("设备未连接"));
        return;
    }
    if (m_state.controlBusy || !m_state.controlQueue.isEmpty()) {
        emit controlFinished(false, QStringLiteral("上一条控制命令尚未完成"));
        return;
    }
    if (targetTorque == 0 || pidStartSpeed < 0 || pidEndSpeed < 0) {
        emit controlFinished(false, QStringLiteral("恒转矩参数无效"));
        return;
    }
    QList<ControlWrite> writes = {{kControlModeReg, 3}};
    if (pidStartSpeed != m_state.lastPidStartSpeed)
        writes.append({kPidStartSpeedReg, pidStartSpeed});
    if (pidEndSpeed != m_state.lastPidEndSpeed)
        writes.append({kPidEndSpeedReg, pidEndSpeed});
    writes.append({kTorqueTargetReg, targetTorque});
    writes.append({kDebugEnableReg, 1});

    m_state.pendingPidStartSpeed = pidStartSpeed;
    m_state.pendingPidEndSpeed   = pidEndSpeed;
    enqueueControl(writes, QStringLiteral("恒转矩测试已启动"), true, ControlAction::TorqueStart);
}

void DynamoWorker::startStallTest(int currentMa)
{
    if (!m_state.open) {
        emit controlFinished(false, QStringLiteral("设备未连接"));
        return;
    }
    if (m_state.controlBusy || !m_state.controlQueue.isEmpty()) {
        emit controlFinished(false, QStringLiteral("上一条控制命令尚未完成"));
        return;
    }
    if (currentMa <= 0) {
        emit controlFinished(false, QStringLiteral("堵转电流必须大于 0"));
        return;
    }
    enqueueControl(
        {{kControlModeReg, 1}, {kSetCurrentReg, currentMa}},
        QStringLiteral("堵转测试已启动"), true,
        ControlAction::StallStart);
}

void DynamoWorker::stopOutput()
{
    if (!m_state.open) {
        emit controlFinished(false, QStringLiteral("设备未连接"));
        return;
    }
    m_state.controlQueue.clear();
    enqueueControl(
        {{kDebugEnableReg, 0}, {kSetCurrentReg, 0}},
        QStringLiteral("输出已停止"), false, ControlAction::Stop);
}

QString DynamoWorker::openPort(QSerialPort *port, const QString &name, qint32 baud)
{
    port->setPortName(name);
    port->setBaudRate(baud);
    port->setDataBits(QSerialPort::Data8);
    port->setParity(QSerialPort::NoParity);
    port->setStopBits(QSerialPort::OneStop);
    port->setFlowControl(QSerialPort::NoFlowControl);
    if (!port->open(QIODevice::ReadWrite))
        return port->errorString();
    port->clear(QSerialPort::AllDirections);
    return {};
}

void DynamoWorker::failOpen(const QString &message)
{
    closePorts(false);
    emit openFinished(false, message);
}

void DynamoWorker::closePorts(bool notify)
{
    const bool wasOpen = m_state.open;
    if (wasOpen)
        writeEmergencyStop();
    if (m_modbus)
        m_modbus->stop();
    for (QSerialPort *port : m_ports) {
        if (port && port->isOpen())
            port->close();
    }
    m_state.reset();
    if (wasOpen && notify)
        emit closed();
}

void DynamoWorker::handleTorqueResponse()
{
    if (m_modbus)
        m_modbus->receive(m_ports[Port_Torque]->readAll());
}

void DynamoWorker::handleEncoderData()
{
    QByteArray &buffer = m_state.encoderBuffer;
    buffer.append(m_ports[Port_Encoder]->readAll());
    while (buffer.size() >= kEncoderPrefix.size()) {
        const int marker = buffer.indexOf(kEncoderPrefix);
        const int fault  = buffer.indexOf(kEncoderFaultPrefix);
        if (fault >= 0 && (marker < 0 || fault < marker)) {
            buffer.remove(0, fault + kEncoderFaultPrefix.size());
            emit errorOccurred(QStringLiteral("编码器返回错误状态"));
            continue;
        }

        if (marker < 0) {
            buffer = buffer.right(kEncoderPrefix.size() - 1);
            return;
        }
        if (marker > 0)
            buffer.remove(0, marker);
        if (buffer.size() < 8)
            return;

        const QByteArray frame = buffer.left(8);
        buffer.remove(0, 8);
        double angle = 0.0;
        const QString error = m_protocol->decodeAngle(frame, angle);
        if (!error.isEmpty()) {
            emit errorOccurred(error);
            continue;
        }
        m_state.angle = angle;
        m_state.hasAngle = true;
    }
}

void DynamoWorker::pollOnce()
{
    if (++m_state.pollCount >= 30) {
        m_state.pollCount = 0;
        emit refreshPortsRequested();
    }
    if (!m_state.open)
        return;

    pollEncoder();
    requestMeasurement();
    publishLatest();
}

void DynamoWorker::pollEncoder()
{
    QSerialPort *port = m_ports[Port_Encoder];
    if (port && port->isOpen()) {
        const char request = char(0x02);
        port->write(&request, 1);
    }
}

void DynamoWorker::requestMeasurement()
{
    if (!m_state.open || m_state.readPending || m_state.controlBusy
        || !m_state.controlQueue.isEmpty() || !m_modbus) {
        return;
    }

    ModbusConfig config;
    config.slave = 0x01;
    config.func  = 0x03;
    config.startReg = 0x0000;
    config.quantity = 6;
    m_state.readPending = true;
    m_modbus->send(config, QByteArray());
}

void DynamoWorker::publishLatest()
{
    if (!m_state.open || !m_state.hasMeasurement || !m_state.hasAngle)
        return;
    emit valuesChanged({m_state.meas.torque,
                        m_state.meas.speed,
                        m_state.meas.power,
                        m_state.angle});
}

void DynamoWorker::enqueueControl(const QList<ControlWrite> &writes, const QString &successMessage,
                                bool enablesOutput, ControlAction action)
{
    m_state.controlSuccess = successMessage;
    m_state.controlEnablesOutput = enablesOutput;
    m_state.controlAction = action;
    for (const ControlWrite &write : writes)
        m_state.controlQueue.enqueue(write);
    sendNextControl();
}

void DynamoWorker::sendNextControl()
{
    QSerialPort *port = m_ports[Port_Torque];
    if (m_state.controlBusy || m_state.controlQueue.isEmpty() || !port
        || !port->isOpen() || !m_modbus)
        return;
    const ControlWrite write = m_state.controlQueue.dequeue();
    m_state.controlBusy = true;
    m_modbus->send(writeConfig(write.startReg), int32Payload(write.value));
}

void DynamoWorker::writeEmergencyStop()
{
    QSerialPort *port = m_ports[Port_Torque];
    if (!port || !port->isOpen())   return;

    // 绕过 Modbus 队列，尽量在关闭串口前直接发送停止命令。
    ModbusProtocol protocol;
    const QList<ControlWrite> writes = {
        {kDebugEnableReg, 0}, {kSetCurrentReg, 0}};
    for (const ControlWrite &write : writes) {
        const QByteArray frame = protocol.package(
            writeConfig(write.startReg), int32Payload(write.value));
        if (!frame.isEmpty()) {
            port->write(frame);
            port->waitForBytesWritten(50);
        }
    }
}

void DynamoWorker::abortControl(const QString &message)
{
    m_state.controlQueue.clear();
    m_state.controlBusy = false;
    emit controlFinished(false, message);
    closePorts(true);
    emit errorOccurred(message);
}

class DynamoManager::Private
{
public:
    explicit Private(DynamoManager *owner) : owner(owner), worker(new DynamoWorker), thread(new QThread(owner))
    {
        worker->moveToThread(thread);
        QObject::connect(worker, &DynamoWorker::openFinished, owner, &DynamoManager::openFinished);
        QObject::connect(worker, &DynamoWorker::closed, owner, &DynamoManager::closed);
        QObject::connect(worker, &DynamoWorker::errorOccurred,   owner, &DynamoManager::errorOccurred);
        QObject::connect(worker, &DynamoWorker::valuesChanged,   owner, &DynamoManager::valuesChanged);
        QObject::connect(worker, &DynamoWorker::controlFinished, owner, &DynamoManager::controlFinished);
        QObject::connect(worker, &DynamoWorker::refreshPortsRequested, owner, &DynamoManager::refreshPortsRequested);
    }

    ~Private()
    {
        stop();
        delete worker;
        worker = nullptr;
    }

    void start()
    {
        if (running)    return;
        if (worker->thread() != thread)
            worker->moveToThread(thread);
        thread->start();
        QMetaObject::invokeMethod(worker, &DynamoWorker::initialize,
            Qt::BlockingQueuedConnection);
        running = true;
    }

    void stop()
    {
        if (!running) return;
        QMetaObject::invokeMethod(worker, &DynamoWorker::shutdown,
            Qt::BlockingQueuedConnection);
        QMetaObject::invokeMethod(worker,
            [this]() {
                worker->moveToThread(QCoreApplication::instance()->thread());
            }, Qt::BlockingQueuedConnection);
        thread->quit();
        thread->wait();
        running = false;
    }

    DynamoManager *owner = nullptr;
    DynamoWorker *worker = nullptr;
    QThread *thread = nullptr;
    bool running = false;
};

DynamoManager::DynamoManager(QObject *parent) : QObject(parent), pimpl(new Private(this))
{
    qRegisterMetaType<DynamoConfig>("DynamoConfig");
    qRegisterMetaType<QList<double>>("QList<double>");
}

DynamoManager::~DynamoManager() { delete pimpl; }
void DynamoManager::start() { pimpl->start(); }
void DynamoManager::stop()  { pimpl->stop(); }

void DynamoManager::open(const DynamoConfig &config)
{
    QMetaObject::invokeMethod(pimpl->worker, [worker = pimpl->worker, config]() {
            worker->open(config);}, Qt::QueuedConnection);
}

void DynamoManager::close()
{
    QMetaObject::invokeMethod(pimpl->worker, &DynamoWorker::close, Qt::QueuedConnection);
}

void DynamoManager::startTorqueTest(int targetTorque, int pidStartSpeed, int pidEndSpeed)
{
    QMetaObject::invokeMethod(pimpl->worker,
        [worker = pimpl->worker, targetTorque, pidStartSpeed, pidEndSpeed]() {
            worker->startTorqueTest(targetTorque, pidStartSpeed, pidEndSpeed);
        }, Qt::QueuedConnection);
}

void DynamoManager::startStallTest(int currentMa)
{
    QMetaObject::invokeMethod(pimpl->worker, [worker = pimpl->worker, currentMa]() {
            worker->startStallTest(currentMa);
        }, Qt::QueuedConnection);
}

void DynamoManager::stopOutput()
{
    QMetaObject::invokeMethod(pimpl->worker, &DynamoWorker::stopOutput, Qt::QueuedConnection);
}

#include "dynamo.moc"
