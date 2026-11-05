#include "app_runtime.h"

#include "api_manager.h"
#include "data_hub.h"
#include "mainwindow.h"
#include "record_log.h"
#include "record_service.h"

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
    connect(apiManager, &ApiManager::channelBatchReceived,
            dataHub, &DataHub::publishChannelBatch);
    connect(apiManager, &ApiManager::serverStarted, owner,
            [](bool success, const QString &message, quint16 port) {
                if (success) {
                    LOG_INFO(QStringLiteral("API listening on 127.0.0.1:%1").arg(port));
                } else {
                    LOG_WARN(QStringLiteral("API start failed: %1").arg(message));
                }
            });
    connect(apiManager, &ApiManager::dataDropped, owner,
            [](quint64 total) {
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
