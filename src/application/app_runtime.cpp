#include "app_runtime.h"

#include "api_manager.h"
#include "canfd_widget.h"
#include "chart_workspace.h"
#include "console_widget.h"
#include "data_hub.h"
#include "i_data_hub_service.h"
#include "log_analysis.h"
#include "mainwindow.h"
#include "pid_widget.h"
#include "plugin_host.h"
#include "serial_widget.h"
#include "status_bar.h"
#include "uds_widget.h"

#include "canfd.h"
#include "ethernet.h"
#include "modbus_master.h"
#include "record.h"
#include "serial.h"

#include <QCoreApplication>
#include <QDir>
#include <QMenu>
#include <QThread>

class AppRuntime::Private
{
public:
    explicit Private(AppRuntime *owner) : owner(owner) {}
    ~Private();

    void shutdown();
    void createDataCore();
    void createViews();
    void connectCore();
    void startWorkers();

    AppRuntime *owner = nullptr;

    QThread *dataThread = nullptr;
    DataHub *dataHub = nullptr;
    ApiManager *apiManager = nullptr;
    ModbusMaster *modbusMaster = nullptr;

    SerialManager *serialManager = nullptr;
    CanfdManager *canfdManager = nullptr;
    EthernetManager *ethernetManager = nullptr;
    RecordManager *recordManager = nullptr;

    ChartWorkspace *chartWorkspace = nullptr;
    PluginHost *pluginHost = nullptr;
    QMenu *pluginMenu = nullptr;

    StatusBar *statusBar = nullptr;
    SerialWidget *serialWidget = nullptr;
    ConsoleWidget *consoleWidget = nullptr;
    PidWidget *pidWidget = nullptr;
    CanfdWidget *canfdWidget = nullptr;
    UdsWidget *udsWidget = nullptr;
    LogAnalysis *logAnalysis = nullptr;
    MainWindow *mainWindow = nullptr;

    bool started = false;
    bool stopped = false;
};

AppRuntime::Private::~Private()
{
    shutdown();
}

void AppRuntime::Private::shutdown()
{
    if (stopped) return;
    stopped = true;

    if (apiManager) apiManager->stop();
    if (serialManager) serialManager->stop();
    if (canfdManager) canfdManager->stop();
    if (ethernetManager) ethernetManager->stop();
    if (recordManager) recordManager->stop();

    if (dataThread && dataThread->isRunning()) {
        dataThread->quit();
        dataThread->wait();
    }

    delete mainWindow;
    mainWindow = nullptr;
    delete pluginMenu;
    pluginMenu = nullptr;
    delete logAnalysis;
    logAnalysis = nullptr;

    if (pluginHost) pluginHost->releaseAll();
    delete chartWorkspace;
    chartWorkspace = nullptr;
    delete apiManager;
    apiManager = nullptr;
    delete dataHub;
    dataHub = nullptr;
    delete modbusMaster;
    modbusMaster = nullptr;
}

void AppRuntime::Private::createDataCore()
{
    serialManager = new SerialManager(owner);
    canfdManager = new CanfdManager(owner);
    ethernetManager = new EthernetManager(owner);
    recordManager = new RecordManager(owner);

    dataHub = new DataHub;
    dataThread = new QThread(owner);
    dataHub->moveToThread(dataThread);
    dataHub->setSendChannels(serialManager, canfdManager, ethernetManager);
    apiManager = new ApiManager({}, owner);
    // 数据线程直接投递到 API Worker 队列，避免占用 UI 事件队列。
    connect(dataHub, &IDataHubService::channelDataReady,
            apiManager, &ApiManager::appendChannelData, Qt::DirectConnection);
    connect(apiManager, &ApiManager::serverStarted, owner,
            [this](bool success, const QString &message, quint16 port) {
                if (!recordManager) return;
                if (success)
                    recordManager->logInfo(
                        QStringLiteral("API listening on 127.0.0.1:%1").arg(port));
                else
                    recordManager->logWarn(
                        QStringLiteral("API start failed: %1").arg(message));
            });
    connect(apiManager, &ApiManager::dataDropped, owner,
            [this](quint64 total) {
                if (recordManager)
                    recordManager->logWarn(
                        QStringLiteral("API ring buffer dropped %1 batches")
                            .arg(total));
            });

    modbusMaster = new ModbusMaster;
    modbusMaster->moveToThread(dataThread);
    modbusMaster->setSendCallback([this](const QByteArray &bytes) {
        serialManager->send(bytes);
    });
    dataHub->setModbusMaster(modbusMaster);
}

void AppRuntime::Private::connectCore()
{
    connect(serialManager, &SerialManager::serialDataUpdated,
            dataHub, &DataHub::do_serialDataUpdated);
    connect(serialManager, &SerialManager::serialOpened,
            dataHub, &DataHub::notifySerialOpened);
    connect(serialManager, &SerialManager::serialClose,
            dataHub, &DataHub::notifySerialClosed);
    connect(serialManager, &SerialManager::serialPortNumChanged,
            dataHub, &DataHub::notifySerialPortsChanged);

    connect(canfdManager, &CanfdManager::canfdDataUpdated,
            dataHub, &DataHub::do_canfdDataUpdated);
    connect(canfdManager, &CanfdManager::framesSent,
            dataHub, &DataHub::do_canfdFramesSent);
    connect(canfdManager, &CanfdManager::canfdOpened,
            dataHub, &DataHub::notifyCanfdOpened);
    connect(canfdManager, &CanfdManager::canfdClosed,
            dataHub, &DataHub::notifyCanfdClosed);
    connect(canfdManager, &CanfdManager::canfdError,
            dataHub, &DataHub::notifyCanfdError);
    connect(canfdManager, &CanfdManager::canfdOnlineChanged,
            dataHub, &DataHub::notifyCanfdOnlineChanged);
    connect(canfdManager, &CanfdManager::canfdBusError,
            dataHub, &DataHub::notifyCanfdBusError);

    connect(ethernetManager, &EthernetManager::ethernetDataUpdated,
            dataHub, &DataHub::do_ethernetDataUpdated);
    connect(ethernetManager, &EthernetManager::ethernetOnlineChanged,
            dataHub, &DataHub::setEthernetOnline);
    connect(ethernetManager, &EthernetManager::ethernetOpened,
            dataHub, &DataHub::notifyEthernetOpened);
    connect(ethernetManager, &EthernetManager::ethernetClosed,
            dataHub, &DataHub::notifyEthernetClosed);
    connect(ethernetManager, &EthernetManager::ethernetError,
            dataHub, &DataHub::notifyEthernetError);

    connect(dataHub, &DataHub::canfdRawReceived,
            udsWidget, &UdsWidget::onFrameReceived);
    connect(dataHub, &DataHub::canfdRowsReceived,
            canfdWidget, &CanfdWidget::onFrameReceived);
    connect(dataHub, &DataHub::canfdRowsSent,
            canfdWidget, &CanfdWidget::onFramesSent);
}

void AppRuntime::Private::createViews()
{
    statusBar = new StatusBar;
    serialWidget = new SerialWidget;
    consoleWidget = new ConsoleWidget;
    pidWidget = new PidWidget;
    canfdWidget = new CanfdWidget;
    udsWidget = new UdsWidget;
    logAnalysis = new LogAnalysis;
    logAnalysis->close();

    serialWidget->connectManager(serialManager);
    serialWidget->connectHub(dataHub);
    consoleWidget->connectManager(serialManager);

    pidWidget->connectManager(serialManager);
    pidWidget->connectHub(dataHub);
    canfdWidget->connectManager(canfdManager);
    udsWidget->connectManager(canfdManager);
    udsWidget->connectSerialManager(serialManager);
    udsWidget->setRecordManager(recordManager);
    logAnalysis->connectManager(recordManager);

    chartWorkspace = new ChartWorkspace(dataHub, owner);

    pluginHost = new PluginHost(owner);
    pluginMenu = new QMenu("插件");
    const QString pluginDir =
        QDir(QCoreApplication::applicationDirPath()).filePath("plugins");
    QString error;
    pluginHost->scanDirectory(pluginDir, &error);

    const QList<LtmPluginInfo> plugins = pluginHost->plugins();
    if (plugins.isEmpty()) {
        QAction *empty = pluginMenu->addAction("未发现插件");
        empty->setEnabled(false);
    } else {
        for (const LtmPluginInfo &info : plugins) {
            QAction *action = pluginMenu->addAction(info.displayName);
            action->setIcon(info.icon);
            const QString id = info.id;
            connect(action, &QAction::triggered, owner, [this, id]() {
                QString message;
                QWidget *widget = pluginHost->createWidget(id, &message);
                if (!widget) return;
                widget->show();
                widget->raise();
                widget->activateWindow();
            });
        }
    }
}

void AppRuntime::Private::startWorkers()
{
    recordManager->start();
    serialManager->start();
    canfdManager->start();
    ethernetManager->start();
    apiManager->start();
    dataThread->start();
}

AppRuntime::AppRuntime(QObject *parent)
    : QObject(parent), pimpl(new Private(this))
{
}

AppRuntime::~AppRuntime()
{
    stop();
    delete pimpl;
}

bool AppRuntime::start()
{
    if (pimpl->started) return true;
    pimpl->started = true;

    pimpl->createDataCore();
    pimpl->createViews();
    pimpl->connectCore();

    MainWindowDependencies dependencies;
    dependencies.dataHub = pimpl->dataHub;
    dependencies.chartWorkspace = pimpl->chartWorkspace;
    dependencies.statusBar = pimpl->statusBar;
    dependencies.serialWidget = pimpl->serialWidget;
    dependencies.consoleWidget = pimpl->consoleWidget;
    dependencies.pidWidget = pimpl->pidWidget;
    dependencies.canfdWidget = pimpl->canfdWidget;
    dependencies.udsWidget = pimpl->udsWidget;
    dependencies.logAnalysis = pimpl->logAnalysis;
    dependencies.pluginMenu = pimpl->pluginMenu;
    dependencies.logMessage = [this](int level, const QString &message) {
        if (!pimpl->recordManager) return;
        if (level <= 0) pimpl->recordManager->logDebug(message);
        else if (level == 1) pimpl->recordManager->logInfo(message);
        else if (level == 2) pimpl->recordManager->logWarn(message);
        else pimpl->recordManager->logError(message);
    };

    pimpl->mainWindow = new MainWindow(dependencies);

    pimpl->startWorkers();
    return true;
}

MainWindow *AppRuntime::mainWindow() const
{
    return pimpl->mainWindow;
}

void AppRuntime::stop()
{
    pimpl->shutdown();
}
