#include "dynamo_widget.h"

#include "ui_dynamo_widget.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QGridLayout>
#include <QHideEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMessageBox>
#include <QSerialPortInfo>
#include <QSaveFile>
#include <QShowEvent>

namespace {

QString defaultConfigPath() {
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("config/dynamo.json"));
}

QString portLabel(const QSerialPortInfo &info) {
    return info.portName() + (info.description().isEmpty()
               ? QString() : QStringLiteral(" - ") + info.description());
}
}

class DynamoWidget::Private
{
public:
    explicit Private(DynamoWidget *owner) : owner(owner) {}
    ~Private() { delete ui; }

    void setup();
    void loadSettings();
    void saveSettings() const;
    void setStatus(const QString &text);
    void setControlsEnabled(bool enabled);
    void updateModeControls();
    QStringList availablePorts() const;
    DynamoConfig config() const;
    QJsonObject configJson() const;
    bool applyConfigJson(const QJsonObject &object);
    QString readConfigFile(const QString &path, QJsonObject &object) const;
    QString writeConfigFile(const QString &path,
                            const QJsonObject &object) const;

    struct Readings {
        double torque = 0.0;
        double speed = 0.0;
        double power = 0.0;
        double position = 0.0;
    };

    struct WidgetState {
        QStringList lastPorts;
        Readings readings;
        bool connected = false;
        bool busy = false;
        bool controlBusy = false;
        bool threadPaused = false;
    };

    DynamoWidget *owner = nullptr;
    Ui::DynamometerWidget *ui = nullptr;
    DynamoManager *manager = nullptr;
    WidgetState state;
};

void DynamoWidget::Private::setup()
{
    ui = new Ui::DynamometerWidget;
    ui->setupUi(owner);

    QFont font = owner->font();
    font.setPointSize(11);
    owner->setFont(font);

    for (int column = 0; column < 4; ++column)
        ui->gridLayout->setColumnStretch(column, 1);
    ui->labLC->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    ui->labEnc->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    ui->comboLC->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    ui->comboEnc->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);

    connect(ui->btnConnect,     &QPushButton::clicked, owner, &DynamoWidget::connectDevice);
    connect(ui->btnDisconnect,  &QPushButton::clicked, owner, &DynamoWidget::disconnectDevice);
    connect(ui->btnTarget,      &QPushButton::clicked, owner, &DynamoWidget::applyTarget);
    connect(ui->btnActual,      &QPushButton::clicked, owner, &DynamoWidget::showActual);
    connect(ui->btnImport,      &QPushButton::clicked, owner, &DynamoWidget::importConfig);
    connect(ui->btnExport,      &QPushButton::clicked, owner, &DynamoWidget::exportConfig);
    connect(ui->comboMode, qOverload<int>(&QComboBox::currentIndexChanged), owner, [this]() { updateModeControls(); });

    owner->refreshPorts();
    loadSettings();
    updateModeControls();
    setControlsEnabled(false);
    setStatus(QStringLiteral("未连接"));
}

void DynamoWidget::Private::loadSettings()
{
    QJsonObject object;
    if (readConfigFile(defaultConfigPath(), object).isEmpty())
        applyConfigJson(object);
}

void DynamoWidget::Private::saveSettings() const
{
    const QString error = writeConfigFile(defaultConfigPath(), configJson());
    if (!error.isEmpty())
        qWarning("Dynamo config save failed: %s", qPrintable(error));
}

void DynamoWidget::Private::setStatus(const QString &text)
{
    owner->setWindowTitle(QStringLiteral("插件 - LC-6001 测功机 - %1").arg(text));
    owner->setToolTip(text);
}

void DynamoWidget::Private::setControlsEnabled(bool enabled)
{
    ui->btnConnect->setEnabled(!state.connected && !state.busy);
    ui->btnDisconnect->setEnabled(state.connected);
    ui->btnImport->setEnabled(!state.connected);
    ui->btnExport->setEnabled(!state.connected);
    ui->groupConfig->setEnabled(
        enabled && state.connected && !state.controlBusy);
}

void DynamoWidget::Private::updateModeControls()
{
    const bool torqueMode = ui->comboMode->currentIndex() == 0;
    ui->comboUnit->setCurrentText(
        torqueMode ? QStringLiteral("mN") : QStringLiteral("mA"));
}

QStringList DynamoWidget::Private::availablePorts() const
{
    QStringList result;
    for (const QSerialPortInfo &info : QSerialPortInfo::availablePorts()) {
        result.append(info.portName() + QLatin1Char('|')
                      + portLabel(info));
    }
    return result;
}

DynamoConfig DynamoWidget::Private::config() const
{
    DynamoConfig value;
    value.torquePort = ui->comboLC->currentData().toString();
    value.encoderPort = ui->comboEnc->currentData().toString();
    return value;
}

QJsonObject DynamoWidget::Private::configJson() const
{
    return {
        {QStringLiteral("schema"), QStringLiteral("ltm.lc6001.v1")},
        {QStringLiteral("lcPort"), ui->comboLC->currentData().toString()},
        {QStringLiteral("encoderPort"), ui->comboEnc->currentData().toString()},
        {QStringLiteral("channel"), ui->spinStartCH->value()},
        {QStringLiteral("mode"), ui->comboMode->currentIndex()},
        {QStringLiteral("unit"), ui->comboUnit->currentText()},
        {QStringLiteral("test"), ui->comboTest->currentIndex()},
        {QStringLiteral("startSpeed"), ui->spinStartSpeed->value()},
        {QStringLiteral("endSpeed"), ui->spinEndCH->value()},
        {QStringLiteral("target"), ui->editTarget->text().toDouble()}
    };
}

bool DynamoWidget::Private::applyConfigJson(const QJsonObject &object)
{
    const QString lcPort      = object.value(QStringLiteral("lcPort")).toString();
    const QString encoderPort = object.value(QStringLiteral("encoderPort")).toString();
    const int lcIndex = ui->comboLC->findData(lcPort);
    const int encoderIndex = ui->comboEnc->findData(encoderPort);
    if (lcIndex < 0 || encoderIndex < 0)
        return false;

    ui->comboLC->setCurrentIndex(lcIndex);
    ui->comboEnc->setCurrentIndex(encoderIndex);
    ui->spinStartCH->setValue(qBound(10, object.value(QStringLiteral("channel")).toInt(10), 28));
    ui->comboMode->setCurrentIndex(qBound(0, object.value(QStringLiteral("mode")).toInt(), 1));
    ui->comboTest->setCurrentIndex(qBound(0, object.value(QStringLiteral("test")).toInt(), 1));
    const int unitIndex = ui->comboUnit->findText(object.value(QStringLiteral("unit")).toString());
    if (unitIndex >= 0)
        ui->comboUnit->setCurrentIndex(unitIndex);
    ui->spinStartSpeed->setValue(object.value(QStringLiteral("startSpeed")).toInt(5));
    ui->spinEndCH->setValue(object.value(QStringLiteral("endSpeed")).toInt(5));
    ui->editTarget->setText(QString::number(object.value(QStringLiteral("target")).toDouble()));
    updateModeControls();
    return true;
}

QString DynamoWidget::Private::readConfigFile(
    const QString &path, QJsonObject &object) const {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return file.errorString();

    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
        return parseError.errorString();

    object = document.object();
    return {};
}

QString DynamoWidget::Private::writeConfigFile(const QString &path, const QJsonObject &object) const
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return QStringLiteral("无法创建配置目录");

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(object).toJson(QJsonDocument::Indented)) < 0
        || !file.commit())
        return file.errorString();

    return {};
}

DynamoWidget::DynamoWidget(QWidget *parent) : QWidget(parent), pimpl(new Private(this))
{
    pimpl->setup();
    setAttribute(Qt::WA_DeleteOnClose, false);
}

DynamoWidget::~DynamoWidget()
{
    pimpl->saveSettings();
    if (pimpl->manager)
        pimpl->manager->stop();
    delete pimpl;
}

void DynamoWidget::connectManager(DynamoManager *manager)
{
    if (!manager || pimpl->manager == manager)
        return;
    if (pimpl->manager)
        disconnect(pimpl->manager, nullptr, this, nullptr);
    pimpl->manager = manager;
    connect(manager, &DynamoManager::openFinished,      this, &DynamoWidget::onOpenFinished);
    connect(manager, &DynamoManager::closed, this, &DynamoWidget::onClosed);
    connect(manager, &DynamoManager::errorOccurred,     this, &DynamoWidget::onError);
    connect(manager, &DynamoManager::valuesChanged,     this, &DynamoWidget::onValuesChanged);
    connect(manager, &DynamoManager::controlFinished,   this, &DynamoWidget::onControlFinished);
    connect(manager, &DynamoManager::refreshPortsRequested, this, &DynamoWidget::refreshPorts);
}

int DynamoWidget::firstChannel() const
{
    return pimpl->ui->spinStartCH->value();
}

void DynamoWidget::refreshPorts()
{
    auto &state = pimpl->state;
    auto *ui = pimpl->ui;
    const QStringList ports = pimpl->availablePorts();
    if (ports == state.lastPorts)
        return;
    state.lastPorts = ports;

    const QString lcPort = ui->comboLC->currentData().toString();
    const QString encoderPort = ui->comboEnc->currentData().toString();
    ui->comboLC->clear();
    ui->comboEnc->clear();
    for (const QString &entry : ports) {
        const QStringList parts = entry.split(QLatin1Char('|'));
        if (parts.size() != 2)
            continue;
        ui->comboLC->addItem(parts.at(1), parts.at(0));
        ui->comboEnc->addItem(parts.at(1), parts.at(0));
    }

    const int lcIndex = ui->comboLC->findData(lcPort);
    if (lcIndex >= 0)
        ui->comboLC->setCurrentIndex(lcIndex);
    const int encoderIndex = ui->comboEnc->findData(encoderPort);
    if (encoderIndex >= 0)
        ui->comboEnc->setCurrentIndex(encoderIndex);
}

void DynamoWidget::connectDevice()
{
    auto &state = pimpl->state;
    if (!pimpl->manager || state.busy || state.connected)
        return;
    const DynamoConfig config = pimpl->config();
    if (config.torquePort.isEmpty() || config.encoderPort.isEmpty()
        || config.torquePort == config.encoderPort) {
        QMessageBox::warning(
            this, QStringLiteral("LC-6001 测功机"),
            QStringLiteral("请选择两个不同的有效串口"));
        return;
    }

    pimpl->saveSettings();
    state.busy = true;
    pimpl->setControlsEnabled(false);
    pimpl->setStatus(QStringLiteral("正在连接"));
    pimpl->manager->open(config);
}

void DynamoWidget::disconnectDevice()
{
    auto &state = pimpl->state;
    if (!pimpl->manager || !state.connected || state.busy)
        return;
    state.busy = true;
    pimpl->setControlsEnabled(true);
    pimpl->setStatus(QStringLiteral("正在断开"));
    pimpl->manager->close();
}

void DynamoWidget::applyTarget()
{
    auto &state = pimpl->state;
    auto *ui = pimpl->ui;
    if (!pimpl->manager || !state.connected || state.controlBusy)
        return;

    bool ok = false;
    const double entered = ui->editTarget->text().toDouble(&ok);
    if (!ok || entered == 0.0) {
        QMessageBox::warning(
            this, QStringLiteral("LC-6001 测功机"),
            QStringLiteral("请输入有效的非零目标值"));
        return;
    }

    const bool torqueMode = ui->comboMode->currentIndex() == 0;
    state.controlBusy = true;
    pimpl->setControlsEnabled(true);
    if (torqueMode) {
        const QString unit = ui->comboUnit->currentText();
        if (unit == QStringLiteral("mA")) {
            state.controlBusy = false;
            pimpl->setControlsEnabled(true);
            QMessageBox::warning(
                this, QStringLiteral("LC-6001 测功机"),
                QStringLiteral("恒转矩模式请选择 mN 或 N"));
            return;
        }
        const double factor = (unit == QStringLiteral("N") ? 1000.0 : 1.0);
        const int startSpeed = ui->spinStartSpeed->value();
        const int endSpeed = ui->spinEndCH->value();
        if (endSpeed <= startSpeed) {
            state.controlBusy = false;
            pimpl->setControlsEnabled(true);
            QMessageBox::warning(this, QStringLiteral("LC-6001 测功机"),
                QStringLiteral("结束转速必须大于起始转速"));
            return;
        }
        pimpl->setStatus(QStringLiteral("正在下发恒转矩目标"));
        pimpl->manager->startTorqueTest(qRound(entered * factor), startSpeed, endSpeed);
        return;
    }

    if (ui->comboUnit->currentText() != QStringLiteral("mA")) {
        state.controlBusy = false;
        pimpl->setControlsEnabled(true);
        QMessageBox::warning( this, QStringLiteral("LC-6001 测功机"),
            QStringLiteral("堵转测试的单位必须为 mA"));
        return;
    }
    pimpl->setStatus(QStringLiteral("正在下发堵转电流"));
    pimpl->manager->startStallTest(qRound(entered));
}

void DynamoWidget::showActual()
{
    auto *ui = pimpl->ui;
    const auto &readings = pimpl->state.readings;
    const bool torqueMode = ui->comboMode->currentIndex() == 0;
    ui->editActual->setText(torqueMode ? QString::number(readings.torque, 'f', 3)
                  + QLatin1Char(' ')
                  + ui->comboUnit->currentText()
                  : QStringLiteral("-- mA"));
}

void DynamoWidget::importConfig()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("导入配置"), QString(),
        QStringLiteral("JSON 配置 (*.json)"));
    if (path.isEmpty())
        return;

    QJsonObject object;
    const QString readError = pimpl->readConfigFile(path, object);
    if (!readError.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("导入配置"),
            QStringLiteral("无法读取配置文件：\n%1").arg(readError));
        return;
    }
    if (!pimpl->applyConfigJson(object)) {
        QMessageBox::warning(this, QStringLiteral("导入配置"),
            QStringLiteral("配置内容无效或串口不存在"));
        return;
    }
    pimpl->saveSettings();
    pimpl->setStatus(QStringLiteral("配置已导入"));
}

void DynamoWidget::exportConfig()
{
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出配置"),
        QStringLiteral("lc6001_config.json"),
        QStringLiteral("JSON 配置 (*.json)"));
    if (path.isEmpty())
        return;

    const QString error = pimpl->writeConfigFile(path, pimpl->configJson());
    if (!error.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("导出配置"),
            QStringLiteral("无法写入配置文件：\n%1").arg(error));
        return;
    }
    pimpl->setStatus(QStringLiteral("配置已导出"));
}

void DynamoWidget::onOpenFinished(bool success, const QString &message)
{
    auto &state = pimpl->state;
    state.busy = false;
    state.connected = success;
    pimpl->setControlsEnabled(success);
    pimpl->setStatus(message);
}

void DynamoWidget::onClosed()
{
    auto &state = pimpl->state;
    state.busy = false;
    state.connected = false;
    state.controlBusy = false;
    pimpl->setControlsEnabled(false);
    pimpl->setStatus(QStringLiteral("已断开"));
}

void DynamoWidget::onError(const QString &message)
{
    pimpl->setStatus(message);
}

void DynamoWidget::onValuesChanged(const QList<double> &values)
{
    if (values.size() != 4) return;

    auto &readings = pimpl->state.readings;
    auto *ui = pimpl->ui;
    readings.torque   = values.at(DynamoValue_Torque);
    readings.speed    = values.at(DynamoValue_Speed);
    readings.power    = values.at(DynamoValue_Power);
    readings.position = values.at(DynamoValue_Position);
    ui->editTe->setText(QString::number(readings.torque, 'f', 3));
    ui->editSpeed->setText(QString::number(readings.speed, 'f', 3));
    ui->editPower->setText(QString::number(readings.power, 'f', 3));
    ui->editPos->setText(QString::number(readings.position, 'f', 3));
}

void DynamoWidget::onControlFinished(bool, const QString &message)
{
    auto &state = pimpl->state;
    state.controlBusy = false;
    pimpl->setControlsEnabled(state.connected);
    pimpl->setStatus(message);
}

void DynamoWidget::hideEvent(QHideEvent *event)
{
    auto &state = pimpl->state;
    if (pimpl->manager && !state.connected) {
        pimpl->manager->stop();
        state.threadPaused = true;
    }
    QWidget::hideEvent(event);
}

void DynamoWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    auto &state = pimpl->state;
    refreshPorts();
    if (pimpl->manager && state.threadPaused) {
        pimpl->manager->start();
        state.threadPaused = false;
    }
}
