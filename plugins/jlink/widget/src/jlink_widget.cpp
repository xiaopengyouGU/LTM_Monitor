#include "jlink_widget.h"
#include "ui_jlink_widget.h"

#include "jlink_manager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QSettings>

namespace {

QString bundledJLinkDll()
{
    return QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("plugins/JLink_x64.dll"));
}

QSettings settings()
{
    return QSettings(QSettings::IniFormat, QSettings::UserScope,
                     QStringLiteral("LTM"), QStringLiteral("JLinkPlugin"));
}

} // namespace

class JLinkWidget::Private
{
public:
    explicit Private(JLinkWidget *owner) : owner(owner) {}

    void setup();
    void loadSettings();
    void saveSettings() const;
    JLinkConfig currentConfig() const;
    void setBusy(bool busy);
    void setRttBusy(bool busy);
    void updateControls();
    void appendLog(const QString &text, bool always = false);

    JLinkWidget *owner = nullptr;
    Ui::JLinkWidget *ui = nullptr;
    JLinkManager *manager = nullptr;
    bool busy = false;
    bool connected = false;
    bool rttRunning = false;
};

void JLinkWidget::Private::setup()
{
    ui = new Ui::JLinkWidget;
    ui->setupUi(owner);
    ui->rttConfigLayout->setColumnStretch(0, 0);
    ui->rttConfigLayout->setColumnStretch(1, 1);
    ui->rttConfigLayout->setColumnStretch(2, 0);
    ui->rttConfigLayout->setColumnStretch(3, 1);
    ui->connectionGrid->setColumnStretch(0, 0);
    ui->connectionGrid->setColumnStretch(1, 1);
    ui->connectionGrid->setColumnStretch(2, 0);
    ui->connectionGrid->setColumnStretch(3, 1);
    ui->flashLayout->setColumnStretch(0, 1);
    ui->flashLayout->setColumnStretch(1, 1);
    ui->flashLayout->setColumnStretch(2, 1);
    ui->flashLayout->setColumnStretch(3, 0);
    ui->comboInterface->addItems({QStringLiteral("SWD"), QStringLiteral("JTAG")});
    ui->comboDevice->setEditable(true);
    ui->comboDevice->setInsertPolicy(QComboBox::NoInsert);
    ui->comboDevice->lineEdit()->setPlaceholderText(
        QStringLiteral("例如 STM32G474RB"));
    loadSettings();

    connect(ui->btnConnect, &QPushButton::clicked,
            owner, [this]() { owner->connectTarget(); });
    connect(ui->btnBrowseHex, &QToolButton::clicked,
            owner, [this]() { owner->browseHex(); });
    connect(ui->btnFlash, &QPushButton::clicked,
            owner, [this]() { owner->flashHex(); });
    connect(ui->btnToggleRtt, &QPushButton::clicked,
            owner, [this]() { owner->toggleRtt(); });
    connect(ui->chkConsoleIo, &QCheckBox::toggled,
            owner, &JLinkWidget::onConsoleIoChanged);
    updateControls();
}

void JLinkWidget::Private::loadSettings()
{
    QSettings store = settings();
    const QString device = store.value(QStringLiteral("device")).toString();
    if (!device.isEmpty()) {
        ui->comboDevice->addItem(device);
        ui->comboDevice->setCurrentText(device);
    }
    ui->comboInterface->setCurrentText(
        store.value(QStringLiteral("interface"), QStringLiteral("SWD")).toString());
    ui->spinSpeed->setValue(
        store.value(QStringLiteral("speedKhz"), 4000).toInt());
    ui->editHexPath->setText(
        store.value(QStringLiteral("hexPath")).toString());
    ui->spinLogBuffer->setValue(
        store.value(QStringLiteral("rttLogBuffer"), 0).toInt());
    ui->spinWaveBuffer->setValue(
        store.value(QStringLiteral("rttWaveBuffer"), 1).toInt());
    ui->spinSamplePeriod->setValue(
        store.value(QStringLiteral("rttSamplePeriodMs"), 1.0).toDouble());
    ui->spinStartChannel->setValue(
        store.value(QStringLiteral("rttStartChannel"), 24).toInt());
    ui->spinChannelCount->setValue(
        store.value(QStringLiteral("rttChannelCount"), 4).toInt());
}

void JLinkWidget::Private::saveSettings() const
{
    QSettings store = settings();
    store.setValue(QStringLiteral("device"), ui->comboDevice->currentText().trimmed());
    store.setValue(QStringLiteral("interface"), ui->comboInterface->currentText());
    store.setValue(QStringLiteral("speedKhz"), ui->spinSpeed->value());
    store.setValue(QStringLiteral("hexPath"), ui->editHexPath->text().trimmed());
    store.setValue(QStringLiteral("rttLogBuffer"),
                   ui->spinLogBuffer->value());
    store.setValue(QStringLiteral("rttWaveBuffer"),
                   ui->spinWaveBuffer->value());
    store.setValue(QStringLiteral("rttSamplePeriodMs"),
                   ui->spinSamplePeriod->value());
    store.setValue(QStringLiteral("rttStartChannel"),
                   ui->spinStartChannel->value());
    store.setValue(QStringLiteral("rttChannelCount"),
                   ui->spinChannelCount->value());
}

JLinkConfig JLinkWidget::Private::currentConfig() const
{
    JLinkConfig config;
    config.dllPath = bundledJLinkDll();
    config.device = ui->comboDevice->currentText().trimmed();
    config.interfaceName = ui->comboInterface->currentText();
    config.speedKhz = ui->spinSpeed->value();
    return config;
}

void JLinkWidget::Private::setBusy(bool value)
{
    busy = value;
    updateControls();
}

void JLinkWidget::Private::setRttBusy(bool value)
{
    busy = value;
    updateControls();
}

void JLinkWidget::Private::updateControls()
{
    const bool idle = !busy && !rttRunning;
    ui->btnConnect->setEnabled(idle);
    ui->btnFlash->setEnabled(idle && connected);
    ui->btnBrowseHex->setEnabled(idle);
    ui->comboDevice->setEnabled(idle);
    ui->comboInterface->setEnabled(idle);
    ui->spinSpeed->setEnabled(idle);
    ui->spinLogBuffer->setEnabled(idle);
    ui->spinWaveBuffer->setEnabled(idle);
    ui->spinSamplePeriod->setEnabled(idle);
    ui->spinStartChannel->setEnabled(idle);
    ui->spinChannelCount->setEnabled(idle);
    ui->btnToggleRtt->setEnabled(!busy && connected);
    ui->btnToggleRtt->setText(
        rttRunning ? QStringLiteral("停止 RTT")
                   : QStringLiteral("启动 RTT"));
    ui->chkConsoleIo->setEnabled(!busy && rttRunning);
}

void JLinkWidget::Private::appendLog(const QString &text, bool always)
{
    if (text.trimmed().isEmpty())
        return;
    const QString time = QDateTime::currentDateTime().toString(
        QStringLiteral("HH:mm:ss"));
    emit owner->logMessage(
        QStringLiteral("[%1] %2\n").arg(time, text), always);
}

JLinkWidget::JLinkWidget(QWidget *parent)
    : QWidget(parent), pimpl(new Private(this))
{
    pimpl->setup();
}

JLinkWidget::~JLinkWidget()
{
    pimpl->saveSettings();
    if (pimpl->manager)
        pimpl->manager->stop();
    delete pimpl->ui;
    delete pimpl;
}

void JLinkWidget::connectManager(JLinkManager *manager)
{
    if (!manager)
        return;
    pimpl->manager = manager;
    connect(manager, &JLinkManager::probeFinished,
            this, &JLinkWidget::onProbeFinished);
    connect(manager, &JLinkManager::flashFinished,
            this, &JLinkWidget::onFlashFinished);
    connect(manager, &JLinkManager::rttStarted,
            this, &JLinkWidget::onRttStarted);
    connect(manager, &JLinkManager::rttStopped,
            this, &JLinkWidget::onRttStopped);
    connect(manager, &JLinkManager::rttStatsChanged,
            this, &JLinkWidget::onRttStatsChanged);
    connect(manager, &JLinkManager::rttError,
            this, &JLinkWidget::onRttError);
}

bool JLinkWidget::consoleIoEnabled() const
{
    return pimpl->rttRunning && pimpl->ui->chkConsoleIo->isChecked();
}

void JLinkWidget::browseHex()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择 HEX 固件"),
        QFileInfo(pimpl->ui->editHexPath->text()).absolutePath(),
        QStringLiteral("HEX 固件 (*.hex)"));
    if (!path.isEmpty())
        pimpl->ui->editHexPath->setText(path);
}

void JLinkWidget::connectTarget()
{
    if (!pimpl->manager || pimpl->busy || pimpl->rttRunning)
        return;
    const JLinkConfig config = pimpl->currentConfig();
    if (!QFileInfo(config.dllPath).isFile()) {
        QMessageBox::warning(this, QStringLiteral("J-Link"),
                             QStringLiteral("插件目录缺少 JLink_x64.dll"));
        return;
    }
    pimpl->saveSettings();
    pimpl->setBusy(true);
    pimpl->appendLog(QStringLiteral("开始连接 J-Link"));
    pimpl->manager->probe(config);
}

void JLinkWidget::flashHex()
{
    if (!pimpl->manager || pimpl->busy || pimpl->rttRunning)
        return;
    const JLinkConfig config = pimpl->currentConfig();
    if (!QFileInfo(config.dllPath).isFile()) {
        QMessageBox::warning(this, QStringLiteral("J-Link"),
                             QStringLiteral("插件目录缺少 JLink_x64.dll"));
        return;
    }
    if (config.device.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("J-Link"),
                             QStringLiteral("烧录前请填写目标芯片型号"));
        return;
    }
    const QString hex = pimpl->ui->editHexPath->text().trimmed();
    if (!QFileInfo(hex).isFile()) {
        QMessageBox::warning(this, QStringLiteral("J-Link"),
                             QStringLiteral("请选择有效的 HEX 文件"));
        return;
    }
    pimpl->saveSettings();
    pimpl->setBusy(true);
    pimpl->appendLog(QStringLiteral("开始烧录 HEX：%1").arg(hex));
    pimpl->manager->flash(config, hex);
}

void JLinkWidget::toggleRtt()
{
    if (!pimpl->manager || pimpl->busy)
        return;
    if (pimpl->rttRunning) {
        pimpl->setRttBusy(true);
        pimpl->ui->labRttState->setText(QStringLiteral("正在停止 RTT..."));
        pimpl->manager->stopRtt();
        return;
    }
    if (!pimpl->connected) {
        QMessageBox::information(this, QStringLiteral("RTT"),
                                 QStringLiteral("请先连接并识别目标芯片"));
        return;
    }

    const JLinkConfig config = pimpl->currentConfig();
    if (config.device.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("RTT"),
                             QStringLiteral("RTT 需要填写目标芯片型号"));
        return;
    }
    if (pimpl->ui->spinLogBuffer->value()
        == pimpl->ui->spinWaveBuffer->value()) {
        QMessageBox::warning(
            this, QStringLiteral("RTT"),
            QStringLiteral("日志和波形必须使用不同的 RTT Buffer"));
        return;
    }

    pimpl->saveSettings();
    pimpl->setRttBusy(true);
    pimpl->ui->labRttState->setText(QStringLiteral("正在启动 RTT..."));
    pimpl->appendLog(QStringLiteral("启动 RTT"));
    pimpl->manager->startRtt(
        config, pimpl->ui->spinLogBuffer->value(),
        pimpl->ui->spinWaveBuffer->value(),
        pimpl->ui->spinSamplePeriod->value(),
        pimpl->ui->spinStartChannel->value(),
        pimpl->ui->spinChannelCount->value());
}

void JLinkWidget::onProbeFinished(bool success, const JLinkProbeInfo &info,
                                  const QString &message, const QString &log)
{
    pimpl->connected = success;
    pimpl->setBusy(false);
    pimpl->appendLog(message, true);
    pimpl->appendLog(log);
    if (!success) {
        pimpl->ui->labDeviceName->setText(QStringLiteral("Device Name：--"));
        pimpl->ui->labIdCode->setText(QStringLiteral("IDCODE：--"));
        pimpl->ui->labCoreInfo->setText(QStringLiteral("内核：--"));
        pimpl->ui->labDebugger->setText(QStringLiteral("调试器：--"));
        return;
    }

    const QString serial = info.serialNumber.isEmpty()
                               ? QStringLiteral("--")
                               : info.serialNumber;
    const QString hardware = info.hardwareVersion.isEmpty()
                                 ? QStringLiteral("--")
                                 : info.hardwareVersion;
    const QString device = info.targetDevice.isEmpty()
                               ? QStringLiteral("未配置")
                               : info.targetDevice;
    const QString core = info.coreName.isEmpty()
                             ? QStringLiteral("--")
                             : info.coreName;
    pimpl->ui->labDebugger->setText(
        QStringLiteral("调试器：J-Link S/N %1 | HW %2").arg(serial, hardware));
    pimpl->ui->labDeviceName->setText(
        QStringLiteral("Device Name：%1").arg(device));
    pimpl->ui->labIdCode->setText(
        info.idcode == 0
            ? QStringLiteral("IDCODE：--")
            : QStringLiteral("IDCODE：0x%1")
                  .arg(formatJLinkIdCode(info.idcode)));
    pimpl->ui->labCoreInfo->setText(
        QStringLiteral("内核：%1").arg(core));
}

void JLinkWidget::onFlashFinished(bool success, const QString &message,
                                  const QString &log)
{
    pimpl->setBusy(false);
    pimpl->appendLog(message, true);
    pimpl->appendLog(log);
    if (success)
        QMessageBox::information(this, QStringLiteral("J-Link"), message);
    else
        QMessageBox::critical(this, QStringLiteral("J-Link"), message);
}

void JLinkWidget::onRttStarted(bool success, const QString &message)
{
    pimpl->rttRunning = success;
    pimpl->setRttBusy(false);
    pimpl->ui->labRttState->setStyleSheet(
        success ? QStringLiteral("color:#2e7d32;")
                : QStringLiteral("color:#c62828;"));
    pimpl->ui->labRttState->setText(message);
    pimpl->appendLog(message, true);
}

void JLinkWidget::onRttStopped()
{
    pimpl->rttRunning = false;
    if (pimpl->ui->chkConsoleIo->isChecked())
        pimpl->ui->chkConsoleIo->setChecked(false);
    pimpl->setRttBusy(false);
    pimpl->ui->labRttState->setStyleSheet(QStringLiteral("color:#666666;"));
    pimpl->ui->labRttState->setText(QStringLiteral("未启动"));
    pimpl->appendLog(QStringLiteral("RTT 已停止"), true);
}

void JLinkWidget::onRttStatsChanged(const JLinkRttStats &stats)
{
    pimpl->ui->labRttStats->setText(
        QStringLiteral("%1 帧 | 文本 %2 B | 波形 %3 B")
            .arg(stats.frames).arg(stats.textBytes).arg(stats.waveBytes));
}

void JLinkWidget::onRttError(const QString &message)
{
    pimpl->ui->labRttState->setStyleSheet(QStringLiteral("color:#c62828;"));
    pimpl->ui->labRttState->setText(message);
    pimpl->appendLog(message, true);
}

void JLinkWidget::onConsoleIoChanged(bool enabled)
{
    emit consoleIoChanged(enabled);
    pimpl->appendLog(
        enabled ? QStringLiteral("RTT 控制台收发已启用")
                : QStringLiteral("RTT 控制台收发已关闭"),
        true);
}
