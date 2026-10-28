#include "mainwindow.h"
#include "ui_mainwindow.h"

#include "canfd_widget.h"
#include "chart_workspace.h"
#include "console_widget.h"
#include "i_chart_workspace.h"
#include "i_data_hub_service.h"
#include "log_analysis.h"
#include "pid_widget.h"
#include "serial_widget.h"
#include "status_bar.h"
#include "uds_widget.h"
#include "update_checker.h"

#include <QActionGroup>
#include <QAbstractSocket>
#include <QApplication>
#include <QDateTime>
#include <QFileDialog>
#include <QHostAddress>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkInterface>
#include <QProcess>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>

static void setLabelColor(QLabel *label, const QString &color);
static quint32 parseCanfdBaud(const QString &text);
static QStringList localIPv4Addresses();

class MainWindow::Private
{
public:
    Private(MainWindow *owner, const MainWindowDependencies &value)
        : main(owner), dependencies(value) {}
    ~Private();

    void build();
    void buildSerial();
    void buildCanfd();
    void buildEthernet();
    void buildOthers();
    void connectDataHub();
    void showChartPage(int viewIndex);
    void logMessage(int level, const QString &message);

    void doExportFinished(bool success, const QString &message);
    void doSerialPortsChanged(const QStringList &ports);
    void doSerialOpened(bool success, const QString &message);
    void doSerialClosed();
    void doCanfdOpened(bool success, const QString &message);
    void doCanfdClosed();
    void doCanfdError(const QString &message);
    void doCanfdOnlineChanged(bool online);
    void doCanfdBusError(quint32 errorCode, int channel);
    void doCanfdDropped(int dropped, quint64 total);
    void doEthernetOpened(bool success, const QString &message);
    void doEthernetClosed();
    void doEthernetError(const QString &message);
    void doTextOrCommandReceived(DataHubMessageType type, const QString &text,
                                 const QByteArray &data);
    void doIapUpgrade();

    void onBtnSerial();
    void onBtnCanfd();
    void onBtnNet();
    void onBtnStart();
    void onBtnDataExport();
    void onBtnChartShow();
    void onBtnMode();
    void onBtnReset();
    void onBtnClearShow();
    void onBtnStopShow();
    void onActImportDB();
    void onActOpenLog();
    void onActUseIntro();
    void onActShowCanfd(bool checked);
    void onActUds(bool checked);
    void onActTerminalUtf8();
    void onActTerminalGbk();
    void onActCheckUpdate();
    void handleUpdateResult(bool ok, bool hasUpdate,
                            const QString &latest, const QString &message);
    void startOnlineUpdate();

    MainWindow *main = nullptr;
    MainWindowDependencies dependencies;
    Ui::MainWindow *ui = nullptr;

    IDataHubService *dataHub = nullptr;
    IChartWorkspace *chartWorkspace = nullptr;
    StatusBar *status = nullptr;
    SerialWidget *serialWidget = nullptr;
    ConsoleWidget *consoleWidget = nullptr;
    PidWidget *pidWidget = nullptr;
    CanfdWidget *canfdWidget = nullptr;
    UdsWidget *udsWidget = nullptr;
    LogAnalysis *logAnalysis = nullptr;
    QMenu *pluginMenu = nullptr;
    UpdateChecker *updateChecker = nullptr;

    qint64 canfdDropLastShowMs = 0;
    bool checkByUser = false;
};

MainWindow::Private::~Private()
{
    delete ui;
}

void MainWindow::Private::build()
{
    ui = new Ui::MainWindow;
    ui->setupUi(main);

    dataHub = dependencies.dataHub;
    chartWorkspace = dependencies.chartWorkspace;
    status = dependencies.statusBar;
    serialWidget = dependencies.serialWidget;
    consoleWidget = dependencies.consoleWidget;
    pidWidget = dependencies.pidWidget;
    canfdWidget = dependencies.canfdWidget;
    udsWidget = dependencies.udsWidget;
    logAnalysis = dependencies.logAnalysis;
    pluginMenu = dependencies.pluginMenu;

    if (status)
        ui->statusbar->addPermanentWidget(status, 1);

    if (chartWorkspace)
        ui->stackedWidget->addWidget(chartWorkspace->widget());

    buildSerial();
    buildCanfd();
    buildEthernet();

    if (pluginMenu)
        ui->menubar->insertMenu(ui->menuAbout->menuAction(), pluginMenu);

    buildOthers();
    connectDataHub();
    showChartPage(chartWorkspace ? chartWorkspace->currentView() : 0);
}

void MainWindow::Private::buildSerial()
{
    ui->deviceConfig->setCurrentIndex(0);

    if (consoleWidget && serialWidget) {
        serialWidget->setConsole(consoleWidget);
        serialWidget->setStatusBar(status);
        consoleWidget->setStatusBar(status);
        connect(consoleWidget, &ConsoleWidget::sendRequested,
                serialWidget, &SerialWidget::sendText);
        connect(serialWidget, &SerialWidget::iapUpgradeRequested,
                main, [this]() { doIapUpgrade(); });

        ui->toolBox->insertItem(1, serialWidget, "串口调试");
        ui->splitter->insertWidget(1, consoleWidget);
    }
}

void MainWindow::Private::buildCanfd()
{
    if (canfdWidget)
        ui->stackedWidget->addWidget(canfdWidget);
    if (udsWidget)
        ui->stackedWidget->addWidget(udsWidget);

    ui->actShowCanfd->setCheckable(true);
    ui->actUDS->setCheckable(true);
    setLabelColor(ui->labOperCanfd, "gray");
}

void MainWindow::Private::buildEthernet()
{
    ui->comboNetLocalIp->clear();
    ui->comboNetLocalIp->addItem("自动");
    ui->comboNetLocalIp->addItems(localIPv4Addresses());
    setLabelColor(ui->labOperNet, "gray");
}

void MainWindow::Private::buildOthers()
{
    setLabelColor(ui->labOperate, "gray");

    if (pidWidget) {
        pidWidget->setStatusBar(status);
        ui->toolBox->insertItem(0, pidWidget, "PID调试");
        ui->toolBox->setCurrentIndex(0);
    }

    ui->actTerminalUtf8->setCheckable(true);
    ui->actTerminalGbk->setCheckable(true);
    QActionGroup *codecGroup = new QActionGroup(main);
    codecGroup->addAction(ui->actTerminalUtf8);
    codecGroup->addAction(ui->actTerminalGbk);
    ui->actTerminalUtf8->setChecked(true);

    updateChecker = new UpdateChecker(main);
    connect(updateChecker, &UpdateChecker::finished, main,
            [this](bool ok, bool hasUpdate, const QString &latest,
                   const QString &message) {
                handleUpdateResult(ok, hasUpdate, latest, message);
            });
    QTimer::singleShot(3000, main, [this]() {
        if (updateChecker) updateChecker->check();
    });
}

void MainWindow::Private::connectDataHub()
{
    if (!dataHub) return;

    connect(dataHub, &IDataHubService::serialOpened, main,
            [this](bool ok, const QString &message) { doSerialOpened(ok, message); });
    connect(dataHub, &IDataHubService::serialClosed, main,
            [this]() { doSerialClosed(); });
    connect(dataHub, &IDataHubService::serialPortsChanged, main,
            [this](const QStringList &ports) { doSerialPortsChanged(ports); });

    connect(dataHub, &IDataHubService::canfdOpened, main,
            [this](bool ok, const QString &message) { doCanfdOpened(ok, message); });
    connect(dataHub, &IDataHubService::canfdClosed, main,
            [this]() { doCanfdClosed(); });
    connect(dataHub, &IDataHubService::canfdError, main,
            [this](const QString &message) { doCanfdError(message); });
    connect(dataHub, &IDataHubService::canfdOnlineChanged, main,
            [this](bool online) { doCanfdOnlineChanged(online); });
    connect(dataHub, &IDataHubService::canfdBusError, main,
            [this](quint32 code, int channel) { doCanfdBusError(code, channel); });
    connect(dataHub, &IDataHubService::canfdDropped, main,
            [this](int dropped, quint64 total) { doCanfdDropped(dropped, total); });

    connect(dataHub, &IDataHubService::ethernetOpened, main,
            [this](bool ok, const QString &message) { doEthernetOpened(ok, message); });
    connect(dataHub, &IDataHubService::ethernetClosed, main,
            [this]() { doEthernetClosed(); });
    connect(dataHub, &IDataHubService::ethernetError, main,
            [this](const QString &message) { doEthernetError(message); });

    connect(dataHub, &IDataHubService::textOrCommandReceived, main,
            [this](DataHubMessageType type, const QString &text,
                   const QByteArray &data) {
                doTextOrCommandReceived(type, text, data);
            });

    if (pidWidget) {
        connect(dataHub, &IDataHubService::pidValuesChanged,
                pidWidget, [this](const QList<double> &values) {
                    for (int channel = 0;
                         channel < values.size() && channel < 5; ++channel) {
                        pidWidget->setValue(channel, float(values.at(channel)));
                    }
                });
        connect(dataHub, &IDataHubService::pidActualChanged,
                pidWidget, &PidWidget::refreshActual);
    }

    if (chartWorkspace) {
        connect(chartWorkspace, &IChartWorkspace::viewChanged,
                main, [this](int index) { showChartPage(index); });
        connect(chartWorkspace, &IChartWorkspace::exportFinished,
                main, [this](bool ok, const QString &message) {
                    doExportFinished(ok, message);
                });
    }

    if (udsWidget)
        connect(udsWidget, &UdsWidget::upgradeActiveChanged,
                dataHub, &IDataHubService::setUpgradeMode);
}

void MainWindow::Private::logMessage(int level, const QString &message)
{
    if (dependencies.logMessage)
        dependencies.logMessage(level, message);
}

void MainWindow::Private::showChartPage(int viewIndex)
{
    if (!chartWorkspace) return;
    chartWorkspace->setCurrentView(viewIndex);
    ui->stackedWidget->setCurrentWidget(chartWorkspace->widget());
}

void MainWindow::Private::doExportFinished(bool success, const QString &message)
{
    if (status) status->setInfo(message);
    if (success)
        QMessageBox::information(main, "信息", message);
    else
        QMessageBox::warning(main, "警告", message);
}

void MainWindow::Private::doSerialPortsChanged(const QStringList &ports)
{
    ui->comboPort->clear();
    ui->comboPort->addItems(ports);
}

void MainWindow::Private::doSerialOpened(bool success, const QString &message)
{
    if (status) status->setInfo(message);
    if (success) {
        setLabelColor(ui->labOperate, "green");
        ui->btnSerial->setText("关闭串口");
        QMessageBox::information(main, "信息", message);
        logMessage(1, "打开串口成功");
    } else {
        QMessageBox::critical(main, "错误", message);
        logMessage(3, "打开串口失败");
    }
}

void MainWindow::Private::doSerialClosed()
{
    const QString message = "关闭串口成功";
    if (status) status->setInfo(message);
    ui->btnSerial->setText("打开串口");
    setLabelColor(ui->labOperate, "gray");
    QMessageBox::information(main, "信息", message);
}

void MainWindow::Private::doCanfdOpened(bool success, const QString &message)
{
    if (status) status->setInfo(message);
    if (success) {
        setLabelColor(ui->labOperCanfd, "green");
        ui->btnCanfd->setText("关闭CAN-FD");
        QMessageBox::information(main, "信息", message);
        logMessage(1, "CAN-FD 打开成功");
    } else {
        setLabelColor(ui->labOperCanfd, "red");
        ui->btnCanfd->setText("打开CAN-FD");
        QMessageBox::critical(main, "错误", message);
        logMessage(3, "CAN-FD 打开失败");
    }
}

void MainWindow::Private::doCanfdClosed()
{
    const QString message = "关闭 CAN-FD 成功";
    if (status) status->setInfo(message);
    setLabelColor(ui->labOperCanfd, "gray");
    ui->btnCanfd->setText("打开CAN-FD");
    QMessageBox::information(main, "信息", message);
}

void MainWindow::Private::doCanfdError(const QString &message)
{
    logMessage(3, QString("CANFD ") + message);
    if (status) status->setInfo(message);
}

void MainWindow::Private::doCanfdOnlineChanged(bool online)
{
    const QString message = online ? "[CANFD] 设备恢复在线" : "[CANFD] 设备掉线";
    if (consoleWidget) consoleWidget->appendText(message + "\n");
    logMessage(online ? 1 : 3, message);
    if (!online)
        QMessageBox::warning(main, "CAN-FD", message);
    if (status) status->setInfo(message);
}

void MainWindow::Private::doCanfdBusError(quint32 errorCode, int channel)
{
    const QString message = QString("[CANFD] 通道%1 总线错误 0x%2\n")
                                .arg(channel + 1).arg(errorCode, 0, 16);
    if (consoleWidget) consoleWidget->appendText(message);
    logMessage(2, message);
}

void MainWindow::Private::doCanfdDropped(int dropped, quint64 total)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - canfdDropLastShowMs < 3000) return;
    canfdDropLastShowMs = now;
    const QString message = QString("[CANFD] 接收缓冲不足，已丢弃 %1 帧（累计 %2）")
                                .arg(dropped).arg(total);
    if (status) status->setInfo(message);
    if (consoleWidget) consoleWidget->appendText(message + "\n");
}

void MainWindow::Private::doEthernetOpened(bool success, const QString &message)
{
    if (status) status->setInfo(message);
    if (success) {
        setLabelColor(ui->labOperNet, "green");
        ui->btnNet->setText("关闭网口");
        QMessageBox::information(main, "信息", message);
        logMessage(1, "网口打开成功");
    } else {
        setLabelColor(ui->labOperNet, "red");
        ui->btnNet->setText("打开网口");
        QMessageBox::critical(main, "错误", message);
        logMessage(3, "网口打开失败");
    }
}

void MainWindow::Private::doEthernetClosed()
{
    const QString message = "网口连接已断开";
    setLabelColor(ui->labOperNet, "gray");
    ui->btnNet->setText("打开网口");
    if (status) status->setInfo(message);
}

void MainWindow::Private::doEthernetError(const QString &message)
{
    logMessage(3, QString("Ethernet ") + message);
    if (status) status->setInfo(message);
}

void MainWindow::Private::doTextOrCommandReceived(DataHubMessageType type,
                                                   const QString &text,
                                                   const QByteArray &data)
{
    switch (type) {
    case DataHubMessage_Text:
        if (consoleWidget) consoleWidget->appendReceived(data);
        break;
    case DataHubMessage_Start:
        ui->btnStart->setText("暂停");
        if (status) status->setInfo(text);
        break;
    case DataHubMessage_Stop:
        ui->btnStart->setText("启动");
        if (status) status->setInfo(text);
        break;
    }
}

void MainWindow::Private::onBtnStart()
{
    if (!dataHub) return;
    if (ui->btnStart->text() == "启动")
        dataHub->sendStart();
    else
        dataHub->sendStop();
}

void MainWindow::Private::onBtnSerial()
{
    if (!dataHub) return;
    if (ui->btnSerial->text() == "打开串口") {
        const int checkIndex = ui->comboCheck->currentIndex();
        const int check = checkIndex == 0 ? 0 : (checkIndex == 1 ? 3 : 2);
        dataHub->openSerial(ui->comboPort->currentIndex(), check,
                            ui->comboStop->currentText().toInt(),
                            ui->comboData->currentText().toInt(),
                            ui->comboBaud->currentText().toUInt());
    } else {
        dataHub->closeSerial();
    }
}

void MainWindow::Private::onBtnCanfd()
{
    if (!dataHub) return;
    if (ui->btnCanfd->text() == "打开CAN-FD") {
        DataHubCanfdConfig config;
        config.vendor = ui->comboVendor->currentIndex();
        static const int deviceTypes[] = {41, 42, 4, 3};
        static const int channelCounts[] = {2, 1, 2, 1};
        const int selection = ui->comboIndex->currentIndex();
        if (selection >= 0 && selection < 4) {
            config.deviceType = deviceTypes[selection];
            config.channels = channelCounts[selection];
        }
        config.abitBaud = parseCanfdBaud(ui->comboCanBaud->currentText());
        config.dbitBaud = parseCanfdBaud(ui->comboCanfdBaud->currentText());
        config.canfdStandard = ui->comboStandard->currentIndex();
        dataHub->openCanfd(config);
    } else {
        dataHub->closeCanfd();
    }
}

void MainWindow::Private::onBtnNet()
{
    if (!dataHub) return;
    if (ui->btnNet->text() == "打开网口") {
        DataHubEthernetConfig config;
        config.host = ui->editNetIp->text().trimmed();
        config.port = quint16(ui->spinNetPort->value());
        const QString local = ui->comboNetLocalIp->currentText();
        if (local != "自动") config.localAddress = local;
        dataHub->openEthernet(config);
    } else {
        dataHub->closeEthernet();
    }
}

void MainWindow::Private::onBtnDataExport()
{
    const QString fileName =
        QFileDialog::getSaveFileName(main, "导出CSV数据", "", "CSV文件(*.csv)");
    if (fileName.isEmpty() || !chartWorkspace) return;

    const QStringList items = {
        "1分钟", "2分钟", "5分钟", "10分钟",
        "20分钟", "30分钟", "全部数据"
    };
    const double seconds[] = {60.0, 120.0, 300.0, 600.0, 1200.0, 1800.0, -1.0};
    bool ok = false;
    const QString selected =
        QInputDialog::getItem(main, "导出数据", "请选择导出数据时长",
                              items, items.size() - 1, false, &ok);
    if (!ok) return;
    chartWorkspace->exportData(fileName, seconds[items.indexOf(selected)]);
}

void MainWindow::Private::onBtnChartShow()
{
    showChartPage(chartWorkspace ? chartWorkspace->currentView() : 0);
    if (chartWorkspace) chartWorkspace->showController();
    if (status) status->setInfo("打开图表控制器");
}

void MainWindow::Private::onBtnMode()
{
    if (status)
        status->setInfo("新版图表支持内置拖拽/缩放，无需切换模式");
}

void MainWindow::Private::onBtnReset()
{
    if (dataHub) dataHub->sendReset();
    if (chartWorkspace) chartWorkspace->clearShow();
    if (status) status->setInfo("发送复位命令");
}

void MainWindow::Private::onBtnClearShow()
{
    if (chartWorkspace) chartWorkspace->clearShow();
    if (status) status->setInfo("清空显示");
}

void MainWindow::Private::onBtnStopShow()
{
    if (chartWorkspace) chartWorkspace->stopShow();
    if (status) status->setInfo("停止显示曲线");
}

void MainWindow::Private::onActImportDB()
{
}

void MainWindow::Private::onActOpenLog()
{
    if (logAnalysis) logAnalysis->show();
    if (status) status->setInfo("打开日志分析器");
}

void MainWindow::Private::onActUseIntro()
{
    if (consoleWidget) consoleWidget->showHelp();
}

void MainWindow::Private::onActShowCanfd(bool checked)
{
    if (checked && canfdWidget)
        ui->stackedWidget->setCurrentWidget(canfdWidget);
    else
        showChartPage(chartWorkspace ? chartWorkspace->currentView() : 0);
}

void MainWindow::Private::onActUds(bool checked)
{
    if (checked && udsWidget) {
        udsWidget->setProtocol(0);
        ui->stackedWidget->setCurrentWidget(udsWidget);
    } else {
        showChartPage(chartWorkspace ? chartWorkspace->currentView() : 0);
    }
}

void MainWindow::Private::onActTerminalUtf8()
{
    if (consoleWidget) consoleWidget->setCodec(0);
    if (status) status->setInfo("控制台编码：UTF-8");
}

void MainWindow::Private::onActTerminalGbk()
{
    if (consoleWidget) consoleWidget->setCodec(1);
    if (status) status->setInfo("控制台编码：GBK");
}

void MainWindow::Private::doIapUpgrade()
{
    if (!udsWidget) return;
    udsWidget->setProtocol(1);
    ui->stackedWidget->setCurrentWidget(udsWidget);
    const QSignalBlocker blocker(ui->actUDS);
    ui->actUDS->setChecked(true);
    if (status) {
        status->setInfo(ui->btnSerial->text() == "关闭串口"
                            ? "IAP 升级：请选择固件并开始升级（LTM 协议）"
                            : "IAP 升级：串口未打开，请先打开串口再升级");
    }
}

void MainWindow::Private::onActCheckUpdate()
{
    if (!updateChecker) return;
    checkByUser = true;
    if (status) status->setInfo("正在检查更新...");
    updateChecker->check();
}

void MainWindow::Private::handleUpdateResult(bool ok, bool hasUpdate,
                                              const QString &latest,
                                              const QString &message)
{
    const bool byUser = checkByUser;
    checkByUser = false;

    if (!ok) {
        if (byUser)
            QMessageBox::warning(main, "检查更新",
                                 QString("检查更新失败：%1").arg(message));
        else if (status)
            status->setInfo("检查更新失败");
        return;
    }

    const QString current = UpdateChecker::currentVersion();
    if (!hasUpdate) {
        if (byUser)
            QMessageBox::information(main, "检查更新",
                                     QString("当前已是最新版本 v%1。").arg(current));
        else if (status)
            status->setInfo(QString("当前已是最新版本 v%1").arg(current));
        return;
    }

    if (status) status->setInfo(QString("发现新版本 v%1").arg(latest));
    const QString text =
        QString("发现新版本 v%1（当前 v%2）。\n\n是否立即更新？\n"
                "程序会关闭并启动更新程序。").arg(latest, current);
    QMessageBox box(QMessageBox::Question, "发现新版本", text,
                    QMessageBox::NoButton, main);
    QPushButton *updateButton = box.addButton("立即更新", QMessageBox::AcceptRole);
    box.addButton("稍后", QMessageBox::RejectRole);
    box.setDefaultButton(updateButton);
    box.exec();
    if (box.clickedButton() == updateButton)
        startOnlineUpdate();
}

void MainWindow::Private::startOnlineUpdate()
{
    const QString tool = UpdateChecker::maintenanceToolPath();
    if (tool.isEmpty()) {
        QMessageBox::warning(main, "在线更新",
                             "没有找到更新程序（maintenancetool.exe）。\n"
                             "当前不是通过安装包安装的版本，无法在线更新。");
        return;
    }
    if (!QProcess::startDetached(tool, QStringList() << "--start-updater")) {
        QMessageBox::warning(main, "在线更新",
                             "启动更新程序失败，请手动运行安装目录下的 maintenancetool.exe。");
        return;
    }
    QApplication::quit();
}

MainWindow::MainWindow(const MainWindowDependencies &dependencies, QWidget *parent)
    : QMainWindow(parent), pimpl(new Private(this, dependencies))
{
    pimpl->build();
}

MainWindow::~MainWindow()
{
    delete pimpl;
}

void MainWindow::on_btnSerial_clicked()     { pimpl->onBtnSerial(); }
void MainWindow::on_btnCanfd_clicked()      { pimpl->onBtnCanfd(); }
void MainWindow::on_btnNet_clicked()        { pimpl->onBtnNet(); }
void MainWindow::on_btnDataExport_clicked() { pimpl->onBtnDataExport(); }
void MainWindow::on_btnChartShow_clicked()  { pimpl->onBtnChartShow(); }
void MainWindow::on_btnStart_clicked()      { pimpl->onBtnStart(); }
void MainWindow::on_btnMode_clicked()       { pimpl->onBtnMode(); }
void MainWindow::on_btnReset_clicked()      { pimpl->onBtnReset(); }
void MainWindow::on_btnStopShow_clicked()   { pimpl->onBtnStopShow(); }
void MainWindow::on_btnClearShow_clicked()  { pimpl->onBtnClearShow(); }

void MainWindow::on_actImportDB_triggered() { pimpl->onActImportDB(); }
void MainWindow::on_actOpenLog_triggered()  { pimpl->onActOpenLog(); }
void MainWindow::on_actUseIntro_triggered() { pimpl->onActUseIntro(); }
void MainWindow::on_actShowCanfd_triggered(bool checked) { pimpl->onActShowCanfd(checked); }
void MainWindow::on_actUDS_triggered(bool checked)       { pimpl->onActUds(checked); }
void MainWindow::on_actTerminalUtf8_triggered()          { pimpl->onActTerminalUtf8(); }
void MainWindow::on_actTerminalGbk_triggered()           { pimpl->onActTerminalGbk(); }
void MainWindow::on_actCheckUpdate_triggered()           { pimpl->onActCheckUpdate(); }

static void setLabelColor(QLabel *label, const QString &color)
{
    label->setText(QString("操作<span style='font-size:16px; color:%1;'>●</span>")
                       .arg(color));
}

static quint32 parseCanfdBaud(const QString &text)
{
    if (text.endsWith("Mbps"))
        return quint32(text.left(text.size() - 4).toUInt()) * 1000000U;
    if (text.endsWith("kbps"))
        return quint32(text.left(text.size() - 4).toUInt()) * 1000U;
    return text.toUInt();
}

static QStringList localIPv4Addresses()
{
    QStringList result;
    for (const QHostAddress &address : QNetworkInterface::allAddresses()) {
        if (address.protocol() != QAbstractSocket::IPv4Protocol
            || address.isLoopback()
            || address.toString() == "0.0.0.0")
            continue;
        result.append(address.toString());
    }
    result.removeDuplicates();
    return result;
}
