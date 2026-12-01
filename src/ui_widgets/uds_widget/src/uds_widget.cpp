#include "uds_widget.h"
#include "ui_uds_widget.h"
#include "record_log.h"
#include "uds_server.h"
#include "ltm_protocol.h"

#include <cstring>
#include <QDateTime>
#include <QFileDialog>
#include <QMessageBox>
#include <QTimer>

// ============================================================
// 传输层常量（CAN-FD / ISO-TP SF_CanFD）
// ============================================================
static constexpr int IAP_RESET_DELAY_MS = 1000;   // IAP：发复位指令后等 BootLoader 就绪再启动升级
// CAN-FD：App 收到请求 ID 上的任何一帧都会软复位进 BootLoader，因此触发帧必须单独发，
// 且要等 BootLoader 起来（CAN 重新初始化约 0.5~1s）再开始 UDS 请求。
static constexpr int CANFD_BOOT_SETTLE_MS = 1200;

// ============================================================
// 私有实现（Pimpl）：UI / 协议引擎 / 传输层全部收敛于此
// ============================================================
class UdsWidget::Private
{
public:
    explicit Private(UdsWidget *uds) : uds(uds) {}

    void setup();                       // UI 创建 + 协议引擎接线
    void connectHub(DataHub *hub);
    void setProtocol(int index);
    void onSelect();                    // 选择固件
    void onStart();                     // 开始升级
    void onStop();                      // 停止升级
    void onClear();                     // 清除升级日志输出
    void onFrameReceived(const QList<DHubCanfdFrame> &frames);
    void log(const QString &msg);       // 日志输出（时间戳 + 界面 + 记录模块）
    bool sendUds(const QByteArray &payload);        // 打包 SF_CanFD 单帧并发送
    void finish(bool ok, const QString &msg);       // 升级结束：恢复轮询/按钮/中转站

    bool parseHexId(const QString &s, quint32 &id); // 解析 "0x7F0"
    bool parseHexAddr(const QString &s, quint32 &addr);

    UdsWidget      *uds = nullptr;
    Ui::UdsWidget  *ui = nullptr;
    DataHub *m_hub = nullptr;
    LtmProtocol     m_ltm;               // LTM 帧解析（IAP 响应重组）
    UdsServer      *m_server  = nullptr;    // 协议引擎组件（硬件无关）

    quint32        m_reqId    = 0x7F0;
    quint32        m_respId   = 0x7F1;
    QByteArray     m_firmware;
    bool           m_canfdOnline = false;
    bool           m_serialOnline = false;
};

void UdsWidget::Private::setup()
{
    ui = new Ui::UdsWidget;
    ui->setupUi(uds);

    ui->btnStop->setEnabled(false);

    // 协议引擎信号 → 界面/传输层（lambda 以 uds 为接收上下文，随控件销毁自动断开）
    m_server = new UdsServer(uds);
    connect(m_server, &UdsServer::sendRequest, uds,
            [this](const QByteArray &payload) { sendUds(payload); });
    connect(m_server, &UdsServer::progressChanged, uds,
            [this](int percent, const QString &text) {
                ui->progress->setValue(percent);
                ui->labelState->setText(text);
            });
    connect(m_server, &UdsServer::logMessage, uds,
            [this](const QString &msg) { log(msg); });
    connect(m_server, &UdsServer::finished, uds,
            [this](bool ok, const QString &msg) { finish(ok, msg); });
}

void UdsWidget::Private::connectHub(DataHub *hub)
{
    m_hub = hub;
    if (!m_hub)
        return;

    connect(m_hub, &DataHub::serialOpened, uds,
            [this](bool success, const QString &) {
                m_serialOnline = success;
            });
    connect(m_hub, &DataHub::serialClosed, uds,
            [this]() { m_serialOnline = false; });
    connect(m_hub, &DataHub::canfdOnlineChanged, uds,
            [this](bool online) { m_canfdOnline = online; });
    connect(m_hub, &DataHub::canfdOpened, uds,
            [this](bool success, const QString &) {
                m_canfdOnline = success;
            });
    connect(m_hub, &DataHub::canfdClosed, uds,
            [this]() { m_canfdOnline = false; });
    connect(m_hub, &DataHub::serialUserDataReceived, uds,
            [this](const QByteArray &data) {
                m_server->onResponse(data);
            });
}

void UdsWidget::Private::setProtocol(int index)
{
    ui->comboProt->setCurrentIndex(index);      // 0=CAN-FD / 1=LTM 协议
}

void UdsWidget::Private::onSelect()
{
    const QString file = QFileDialog::getOpenFileName(uds, "选择固件", QString(),
                                                      "固件文件 (*.bin);;所有文件 (*)");
    if (file.isEmpty()) return;
    ui->editFile->setText(file);
    log("选择固件: " + file);
}

void UdsWidget::Private::onStart()
{
    // 按所选协议检查传输通道：0=CAN-FD / 1=LTM 协议
    const int protocol = ui->comboProt->currentIndex();
    if (protocol == 1) {
        if (!m_hub || !m_serialOnline) {
            QMessageBox::warning(uds, "UDS 升级", "串口通道未绑定");
            return;
        }
    } else {
        if (!m_hub || !m_canfdOnline) {
            QMessageBox::warning(uds, "UDS 升级", "CAN-FD 设备未打开");
            return;
        }
    }

    // 读取配置：请求/响应 ID、App 起始地址 → 传入协议引擎
    quint32 reqId = 0, respId = 0, appBase = 0;
    if (!parseHexId(ui->editReqId->text(), reqId)   ||
        !parseHexId(ui->editRespId->text(), respId) ||
        !parseHexAddr(ui->editAppBase->text(), appBase)) {
        QMessageBox::warning(uds, "UDS 升级", "ID / 地址格式错误，应为 0x 开头十六进制");
        return;
    }
    m_reqId  = reqId;
    m_respId = respId;
    m_server->setAppBase(appBase);

    QFile file(ui->editFile->text());
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(uds, "UDS 升级", "请先选择固件文件");
        return;
    }
    m_firmware = file.readAll();
    file.close();

    if (m_firmware.isEmpty()) {
        QMessageBox::warning(uds, "UDS 升级", "固件文件为空");
        return;
    }
    log(QString("开始升级：固件 %1 字节，App 起始 0x%2")
            .arg(m_firmware.size())
            .arg(QString::number(appBase, 16).rightJustified(8, '0')));

    m_server->setChunkSize(protocol == 1 ? 100 : 60);   // LTM 载荷上限 128-SID-序号 / CAN-FD 单帧 62
    emit uds->upgradeActiveChanged(true);       // 通知中转站旁路显示，只转发原始帧给 UDS

    ui->btnStart->setEnabled(false);
    ui->btnStop->setEnabled(true);
    ui->progress->setValue(0);

    if (protocol == 1) {
        // IAP：先发复位指令，App 软复位到 BootLoader；等其 UART 就绪再启动 UDS 升级。
        // App 未运行 / BootLoader 已驻留时，复位帧被忽略，无副作用。
        m_hub->sendRawSerial(m_ltm.package(Data_CMD_Reset, QByteArray()));
        QTimer::singleShot(IAP_RESET_DELAY_MS, uds,
                           [this]() { m_server->start(m_firmware); });
    } else {
        // CAN-FD：App 对请求 ID 上的任何一帧都会 ltm_sys_reset()，所以这一帧必然被 App 吃掉，
        // 不能当 UDS 请求用。先单独发一帧触发复位，等 BootLoader 的 CAN 重新初始化完成，
        // 再开始 0x10 01 / 0x10 02 ... 否则第一次请求一定撞在“板子正在复位”的空窗期上。
        DHubCanfdFrame trigger;
        trigger.id    = m_reqId;
        trigger.isFd  = true;
        trigger.flags = 0x01;                    // BRS 加速
        trigger.len   = 8;
        trigger.data  = QByteArray(8, '\0');     // 内容无意义，App 只看 ID
        m_hub->sendCanfdBatch(trigger, 1, 0, false);
        log(QString("已发送 BootLoader 触发帧（0x%1），等待 %2 ms 后开始 UDS")
                .arg(QString::number(m_reqId, 16).toUpper())
                .arg(CANFD_BOOT_SETTLE_MS));
        QTimer::singleShot(CANFD_BOOT_SETTLE_MS, uds,
                           [this]() { m_server->start(m_firmware); });
    }
}

void UdsWidget::Private::onStop()
{
    m_server->stop();
}

void UdsWidget::Private::onClear()
{
    ui->logView->clear();
}

bool UdsWidget::Private::sendUds(const QByteArray &payload)
{
    // LTM 协议通道：UDS PDU 包进 Data_User_Defined 帧（帧打包由串口协议层完成）
    if (ui->comboProt->currentIndex() == 1) {
        if (!m_hub) return false;
        m_hub->sendRawSerial(m_ltm.package(Data_User_Defined, payload));
        return true;
    }

    if (!m_hub) return false;

    DHubCanfdFrame frame;
    frame.id    = m_reqId;                                // 请求 ID（标准帧）
    frame.isFd  = true;
    frame.flags = 0x01;                                   // BRS 加速

    // SF_CanFD 帧长度补全到 DLC 槽大小（8/12/16/20/24/32/48/64）：
    // 非 DLC 字节数（如 13）发送时尾部会被固件清零，与手动发送接口的补 0 行为一致
    int frameLen = payload.size() + 2;
    if (frameLen > 8) {
        static const uint8_t s_dlcLen[16] = {0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64};
        uint8_t dlc = (uint8_t)(8 + ((frameLen - 8 + 3) >> 2));
        if (dlc > 15) dlc = 15;
        frameLen = s_dlcLen[dlc];                       /* 13 → 16，62 → 64 */
    }
    frame.len = uint8_t(frameLen);
    frame.data.resize(frameLen);                        /* 后部自动补 0 */
    frame.data[0] = char(0x00);
    frame.data[1] = char(payload.size());
    memcpy(frame.data.data() + 2, payload.constData(), payload.size());
    m_hub->sendCanfdBatch(frame, 1, 0, false);

    return true;
}

void UdsWidget::Private::onFrameReceived(const QList<DHubCanfdFrame> &frames)
{
    if (!m_server->isActive()) return;

    for (const DHubCanfdFrame &frame : frames) {
        if (frame.rawId() != m_respId) continue;         // 只处理本机响应 ID

        // 解析 SF_CanFD：PCI=0x00，长度在 data[1]
        if (frame.data.size() < 2 || uint8_t(frame.data[0]) != 0x00)
            continue;
        const int len = uint8_t(frame.data[1]);
        if (len + 2 > frame.data.size()) continue;

        m_server->onResponse(frame.data.mid(2, len));
        if (!m_server->isActive()) break;                // 升级已结束（成功/失败），不再处理后续帧
    }
}

void UdsWidget::Private::finish(bool ok, const QString &msg)
{
    emit uds->upgradeActiveChanged(false);      /* 恢复中转站正常显示 */

    ui->btnStart->setEnabled(true);
    ui->btnStop->setEnabled(false);
    ui->progress->setValue(ok ? 100 : ui->progress->value());
    ui->labelState->setText(ok ? "完成" : "失败");

    const QString line = QString("%1 %2").arg(ok ? "[OK]" : "[FAIL]").arg(msg);
    if (ok) LOG_INFO(line);
    else    LOG_ERROR(line);
}

// ============================================================
// 工具
// ============================================================
bool UdsWidget::Private::parseHexId(const QString &s, quint32 &id)
{
    bool ok = false;
    const QString t = s.trimmed();
    const quint32 v = t.toUInt(&ok, 0);                 // 0x 前缀自动识别
    if (!ok || v > 0x7FF) return false;
    id = v;
    return true;
}

bool UdsWidget::Private::parseHexAddr(const QString &s, quint32 &addr)
{
    bool ok = false;
    const QString t = s.trimmed();
    const quint32 v = t.toUInt(&ok, 0);
    if (!ok || v == 0) return false;
    addr = v;
    return true;
}

void UdsWidget::Private::log(const QString &msg)
{
    const QString line = QDateTime::currentDateTime().toString("HH:mm:ss.zzz ") + msg;
    ui->logView->appendPlainText(line);
    LOG_INFO(msg);                              // 升级日志同时写入记录模块
}

// ============================================================
// 公共接口：委托给私有实现
// ============================================================
UdsWidget::UdsWidget(QWidget *parent)
    : QWidget(parent)
    , pimpl(new Private(this))
{
    pimpl->setup();
}

UdsWidget::~UdsWidget()
{
    delete pimpl;
}

void UdsWidget::connectHub(DataHub *hub)
{
    pimpl->connectHub(hub);
}

void UdsWidget::setProtocol(int index)
{
    pimpl->setProtocol(index);
}

void UdsWidget::onFrameReceived(const QList<DHubCanfdFrame> &frames)
{
    pimpl->onFrameReceived(frames);
}

void UdsWidget::on_btnSelect_clicked() { pimpl->onSelect(); }
void UdsWidget::on_btnStart_clicked()  { pimpl->onStart(); }
void UdsWidget::on_btnStop_clicked()   { pimpl->onStop(); }
void UdsWidget::on_btnClear_clicked()  { pimpl->onClear(); }
