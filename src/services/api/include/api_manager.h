#ifndef API_MANAGER_H
#define API_MANAGER_H

#include <QMetaType>
#include <QObject>
#include <QString>

#include "i_data_hub_service.h"

#if defined(API_LIBRARY)
#  define API_EXPORT Q_DECL_EXPORT
#else
#  define API_EXPORT Q_DECL_IMPORT
#endif

struct API_EXPORT ApiConfig
{
    QString listenAddress = QStringLiteral("127.0.0.1");
    quint16 port = 8787;
    int maxBatches = 4096;
};

// 应用级只读 API 服务：拥有一个 Worker 线程，与图表并列消费 DataHub 数据。
class API_EXPORT ApiManager : public QObject
{
    Q_OBJECT
public:
    explicit ApiManager(const ApiConfig &config = ApiConfig(),
                        QObject *parent = nullptr);
    ~ApiManager() override;

    void start();
    void stop();
    bool isRunning() const;
    quint16 listenPort() const;

public slots:
    void appendChannelData(const QList<ChannelData> &data);

signals:
    void serverStarted(bool success, const QString &message, quint16 port);
    void dataDropped(quint64 total);

private:
    Q_DISABLE_COPY(ApiManager)
    class Private;
    Private *pimpl = nullptr;
};

Q_DECLARE_METATYPE(ApiConfig)

#endif // API_MANAGER_H
