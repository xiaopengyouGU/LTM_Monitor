#ifndef CANFD_CONTROLLER_H
#define CANFD_CONTROLLER_H

#include <QList>
#include <QObject>
#include <QString>

#include "canfd_def.h"

#define CANFD_CONTROLLER_API_VERSION 1
#define CanfdController_iid "com.ltm.monitor.canfd.controller/1.0"

struct CanfdDeviceInfo
{
    int     deviceType = 0;
    int     channels = 1;
    QString name;
};

struct CanfdControllerInfo
{
    int                     vendor = -1;
    QString                 displayName;
    QString                 version;
    QString                 filePath;
    QList<CanfdDeviceInfo>  devices;
};

Q_DECLARE_METATYPE(CanfdDeviceInfo)
Q_DECLARE_METATYPE(QList<CanfdDeviceInfo>)
Q_DECLARE_METATYPE(CanfdControllerInfo)
Q_DECLARE_METATYPE(QList<CanfdControllerInfo>)

// Controller 抽象基类：统一插件加载、版本和包目录；厂商实现只负责硬件操作。
class CanfdController : public QObject
{
public:
    virtual ~CanfdController() = default;

    // 加载并校验 Controller 插件；返回对象同时负责插件 DLL 生命周期。
    static CanfdController *create(const QString &filePath, int expectedVendor, QString &error);

    quint32 apiVersion() const;
    int vendor() const;

    // QPluginLoader 的路径由 Worker 注入，Controller 用它定位随包厂商运行时 DLL。
    void setPackageDirectory(const QString &directory);

    virtual QString open(const CanfdConfig &config) = 0;
    virtual QString close() = 0;
    virtual bool isOpen() const = 0;
    virtual bool isActive() = 0;
    virtual int channelCount() const = 0;

    virtual QString transmit(const CanfdFrame &frame) = 0;
    virtual QString receive(int channel, QList<CanfdFrame> &frames) = 0;

    virtual uint32_t channelErrorCode(int channel) = 0;
    virtual QString deviceInfo() const = 0;

protected:
    // 校验长度，并原地补齐 CAN-FD 数据到合法 DLC。
    static QString preparePayload(CanfdFrame &frame);

    // 设备相对微秒只在首次调用时校准到主机 epoch 毫秒。
    qint64 deviceUsToEpochMs(qint64 timestampUs);
    void resetEpochCalibration();

    explicit CanfdController(int vendor, QObject *parent = nullptr);
    QString packageDirectory() const;

private:
    int m_vendor = -1;
    QString m_packageDirectory;
    qint64 m_epochOffsetMs = 0;
    bool m_deviceOffsetReady = false;
};

#endif // CANFD_CONTROLLER_H
