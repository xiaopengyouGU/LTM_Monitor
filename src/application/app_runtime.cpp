#include "app_runtime.h"

#include "api_manager.h"
#include "data_hub.h"
#include "mainwindow.h"
#include "record_log.h"
#include "record_service.h"

#include <utility>

class AppRuntime::Private
{
public:
    explicit Private(AppRuntime *owner) : owner(owner) {}
    ~Private();

    void shutdown();
    void createServices();
    void startServices();

    AppRuntime *owner      = nullptr;
    DataHub *dataHub       = nullptr;
    ApiManager *apiManager = nullptr;
    RecordService *recordService = nullptr;
    MainWindow *mainWindow = nullptr;
    bool started = false;
    bool stopped = false;
};

AppRuntime::Private::~Private() { shutdown(); }

void AppRuntime::Private::shutdown()
{
    if (stopped)        return;
    stopped = true;

    delete mainWindow;
    mainWindow = nullptr;

    if (apiManager)     apiManager->stop();
    if (dataHub)        dataHub->stop();
    if (recordService)  recordService->stop();

    delete apiManager;
    apiManager = nullptr;
    delete dataHub;
    dataHub = nullptr;
    delete recordService;
    recordService = nullptr;
}

void AppRuntime::Private::createServices()
{
    recordService = new RecordService(owner);
    dataHub    = new DataHub(owner);
    apiManager = new ApiManager({}, owner);

    // DataHub 与 API 是数据管道的两个并列消费者，直接交接给 API Worker。
    connect(dataHub, &DataHub::channelDataReady, apiManager, &ApiManager::appendChannelData, Qt::DirectConnection);
    connect(apiManager, &ApiManager::channelBatchReceived, dataHub, &DataHub::publishChannelBatch);
    connect(apiManager, &ApiManager::channelSamplesReceived,
            dataHub, &DataHub::publishChannelSamples);
    connect(apiManager, &ApiManager::serialOpenRequested, dataHub,  &DataHub::openSerial);
    connect(apiManager, &ApiManager::serialCloseRequested, dataHub, &DataHub::closeSerial);
    connect(apiManager, &ApiManager::serialSendRequested, dataHub,  &DataHub::sendRawSerial);
    connect(apiManager, &ApiManager::serialProtocolRequested, dataHub,      &DataHub::setSerialProtocol);
    connect(apiManager, &ApiManager::serialPeriodSendRequested, dataHub,    &DataHub::startPeriodSendText);
    connect(apiManager, &ApiManager::serialStopPeriodSendRequested, dataHub, &DataHub::stopPeriodSend);
    connect(apiManager, &ApiManager::canfdOpenRequested, dataHub,       &DataHub::openCanfd);
    connect(apiManager, &ApiManager::canfdCloseRequested, dataHub,      &DataHub::closeCanfd);
    connect(apiManager, &ApiManager::canfdSendRequested, dataHub,       &DataHub::sendCanfdBatch);
    connect(apiManager, &ApiManager::canfdStopSendRequested, dataHub,   &DataHub::stopCanfdSend);
    connect(apiManager, &ApiManager::ethernetOpenRequested, dataHub,    &DataHub::openEthernet);
    connect(apiManager, &ApiManager::ethernetCloseRequested, dataHub,   &DataHub::closeEthernet);
    connect(apiManager, &ApiManager::ltmStartRequested, dataHub,    &DataHub::sendStart);
    connect(apiManager, &ApiManager::ltmStopRequested, dataHub,     &DataHub::sendStop);
    connect(apiManager, &ApiManager::ltmResetRequested, dataHub,    &DataHub::sendReset);
    connect(apiManager, &ApiManager::ltmTextRequested, dataHub,     &DataHub::sendText);
    connect(apiManager, &ApiManager::ltmTargetRequested, dataHub,   &DataHub::sendTarget);
    connect(apiManager, &ApiManager::ltmPidParametersRequested, dataHub, &DataHub::sendPidParameters);
    connect(apiManager, &ApiManager::ltmPidPeriodRequested, dataHub, &DataHub::sendPidPeriod);

    connect(dataHub, &DataHub::serialOpened, apiManager, [this](bool success, const QString &message) {
        apiManager->setTransportState(QStringLiteral("serial"), success, message);
    });
    connect(dataHub, &DataHub::serialClosed, apiManager, [this]() {
        apiManager->setTransportState(QStringLiteral("serial"), false, QStringLiteral("已关闭"));
    });
    connect(dataHub, &DataHub::serialPortsChanged, apiManager, &ApiManager::setSerialPorts);
    connect(dataHub, &DataHub::canfdOpened, apiManager, [this](bool success, const QString &message) {
        apiManager->setTransportState(QStringLiteral("canfd"), success, message);
    });
    connect(dataHub, &DataHub::canfdClosed, apiManager, [this]() {
        apiManager->setTransportState(QStringLiteral("canfd"), false, QStringLiteral("已关闭"));
    });
    connect(dataHub, &DataHub::canfdError, apiManager, [this](const QString &message) {
        apiManager->setTransportState(QStringLiteral("canfd"), false, message);
    });
    connect(dataHub, &DataHub::ethernetOpened, apiManager, [this](bool success, const QString &message) {
        apiManager->setTransportState(QStringLiteral("ethernet"), success, message);
    });
    connect(dataHub, &DataHub::ethernetClosed, apiManager, [this]() {
        apiManager->setTransportState(QStringLiteral("ethernet"), false, QStringLiteral("已关闭"));
    });
    connect(dataHub, &DataHub::ethernetError, apiManager, [this](const QString &message) {
        apiManager->setTransportState(QStringLiteral("ethernet"), false, message);
    });
    connect(dataHub, &DataHub::serialUserDataReceived, apiManager, [this](const QByteArray &data) {
        ApiTransportEvent event;
        event.type = QStringLiteral("serial.data");
        event.data = data;
        apiManager->appendTransportEvent(std::move(event));
    });
    connect(dataHub, &DataHub::textOrCommandReceived, apiManager, [this](DHubMessageType, const QString &message, const QByteArray &data) {
        ApiTransportEvent event;
        event.type = QStringLiteral("serial.message");
        event.message = message;
        event.data = data;
        apiManager->appendTransportEvent(std::move(event));
    });
    connect(dataHub, &DataHub::canfdRawFramesReceived, apiManager, [this](const QList<DHubCanfdFrame> &frames) {
        ApiTransportEvent event;
        event.type = QStringLiteral("canfd.raw");
        event.frames = frames;
        apiManager->appendTransportEvent(std::move(event));
    });
    connect(dataHub, &DataHub::canfdRowsReceived, apiManager, [this](const QList<DHubCanfdFrameRow> &rows) {
        ApiTransportEvent event;
        event.type = QStringLiteral("canfd.rx");
        event.rows = rows;
        apiManager->appendTransportEvent(std::move(event));
    });
    connect(dataHub, &DataHub::canfdRowsSent, apiManager, [this](const QList<DHubCanfdFrameRow> &rows) {
        ApiTransportEvent event;
        event.type = QStringLiteral("canfd.tx");
        event.rows = rows;
        apiManager->appendTransportEvent(std::move(event));
    });
    connect(dataHub, &DataHub::canfdBusError, apiManager, [this](quint32 errorCode, int channel) {
        ApiTransportEvent event;
        event.type = QStringLiteral("canfd.bus_error");
        event.message = QStringLiteral("CAN-FD %1 总线错误 0x%2").arg(channel + 1).arg(errorCode, 0, 16);
        apiManager->appendTransportEvent(std::move(event));
    });
    connect(dataHub, &DataHub::canfdDropped, apiManager, [this](int dropped, quint64 total) {
        ApiTransportEvent event;
        event.type = QStringLiteral("canfd.dropped");
        event.message = QStringLiteral("drop=%1 total=%2").arg(dropped).arg(total);
        apiManager->appendTransportEvent(std::move(event));
    });
    connect(dataHub, &DataHub::consoleTextReady, apiManager, [this](const QString &text) {
        ApiTransportEvent event;
        event.type = QStringLiteral("console.text");
        event.message = text;
        apiManager->appendTransportEvent(std::move(event));
    });
    connect(apiManager, &ApiManager::serverStarted, owner, [](bool success, const QString &message, quint16 port) {
        if (success) {
            LOG_INFO(QStringLiteral("API listening on 127.0.0.1:%1").arg(port));
        } else {
            LOG_WARN(QStringLiteral("API start failed: %1").arg(message));
        }
    });
    connect(apiManager, &ApiManager::dataDropped, owner, [](quint64 total) {
        LOG_WARN(QStringLiteral("API ring buffer dropped %1 batches").arg(total));
    });
}

void AppRuntime::Private::startServices()
{
    mainWindow = new MainWindow({dataHub, recordService});
    recordService->start();
    dataHub->start();
    apiManager->start();
}

AppRuntime::AppRuntime(QObject *parent) : QObject(parent), pimpl(new Private(this)) {}

AppRuntime::~AppRuntime()
{
    stop();
    delete pimpl;
}

bool AppRuntime::start()
{
    if (pimpl->started)
        return true;
    pimpl->started = true;

    pimpl->createServices();
    pimpl->startServices();
    return true;
}

MainWindow *AppRuntime::mainWindow() const { return pimpl->mainWindow; }
void AppRuntime::stop() { pimpl->shutdown(); }
