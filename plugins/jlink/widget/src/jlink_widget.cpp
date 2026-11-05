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
    void setBusy(bool busy, const QString &message);
    void appendLog(const QString &text);

    JLinkWidget *owner = nullptr;
    Ui::JLinkWidget *ui = nullptr;
    JLinkManager *manager = nullptr;
    bool busy = false;
};

void JLinkWidget::Private::setup()
{
    ui = new Ui::JLinkWidget;
    ui->setupUi(owner);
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
}

void JLinkWidget::Private::saveSettings() const
{
    QSettings store = settings();
    store.setValue(QStringLiteral("device"), ui->comboDevice->currentText().trimmed());
    store.setValue(QStringLiteral("interface"), ui->comboInterface->currentText());
    store.setValue(QStringLiteral("speedKhz"), ui->spinSpeed->value());
    store.setValue(QStringLiteral("hexPath"), ui->editHexPath->text().trimmed());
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

void JLinkWidget::Private::setBusy(bool value, const QString &message)
{
    busy = value;
    ui->btnConnect->setEnabled(!value);
    ui->btnFlash->setEnabled(!value);
    ui->btnBrowseHex->setEnabled(!value);
    ui->comboDevice->setEnabled(!value);
    ui->comboInterface->setEnabled(!value);
    ui->spinSpeed->setEnabled(!value);
    ui->labConnectState->setText(message);
}

void JLinkWidget::Private::appendLog(const QString &text)
{
    if (text.trimmed().isEmpty())
        return;
    const QString time = QDateTime::currentDateTime().toString(
        QStringLiteral("HH:mm:ss"));
    ui->plainTextLog->appendPlainText(
        QStringLiteral("[%1] %2").arg(time, text));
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
    if (!pimpl->manager || pimpl->busy)
        return;
    const JLinkConfig config = pimpl->currentConfig();
    if (!QFileInfo(config.dllPath).isFile()) {
        QMessageBox::warning(this, QStringLiteral("J-Link"),
                             QStringLiteral("插件目录缺少 JLink_x64.dll"));
        return;
    }
    pimpl->saveSettings();
    pimpl->setBusy(true, QStringLiteral("正在连接..."));
    pimpl->appendLog(QStringLiteral("开始连接 J-Link"));
    pimpl->manager->probe(config);
}

void JLinkWidget::flashHex()
{
    if (!pimpl->manager || pimpl->busy)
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
    pimpl->setBusy(true, QStringLiteral("正在烧录..."));
    pimpl->appendLog(QStringLiteral("开始烧录 HEX：%1").arg(hex));
    pimpl->manager->flash(config, hex);
}

void JLinkWidget::onProbeFinished(bool success, const JLinkProbeInfo &info,
                                  const QString &message, const QString &log)
{
    pimpl->setBusy(false, message);
    pimpl->appendLog(log);
    if (!success) {
        pimpl->ui->labConnectState->setStyleSheet(
            QStringLiteral("color:#c62828;"));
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
    pimpl->ui->labConnectState->setStyleSheet(
        QStringLiteral("color:#2e7d32;"));
}

void JLinkWidget::onFlashFinished(bool success, const QString &message,
                                  const QString &log)
{
    pimpl->setBusy(false, message);
    pimpl->appendLog(log);
    pimpl->ui->labConnectState->setStyleSheet(
        success ? QStringLiteral("color:#2e7d32;")
                : QStringLiteral("color:#c62828;"));
    if (success)
        QMessageBox::information(this, QStringLiteral("J-Link"), message);
    else
        QMessageBox::critical(this, QStringLiteral("J-Link"), message);
}
