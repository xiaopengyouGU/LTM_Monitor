#ifndef LTM_PLUGIN_INTERFACE_H
#define LTM_PLUGIN_INTERFACE_H

#include <QIcon>
#include <QByteArray>
#include <QList>
#include <QString>
#include <QtPlugin>

#include <functional>

class QWidget;

#define LTM_PLUGIN_API_VERSION 2
#define LtmPluginInterface_iid "com.ltm.monitor.plugin.Interface/2.0"
#define LTM_PLUGIN_MINIMIZABLE_PROPERTY "ltmPluginMinimizable"

class LtmPluginInterface
{
public:
    virtual ~LtmPluginInterface() = default;

    virtual quint32 apiVersion() const = 0;
    virtual QString pluginId() const = 0;
    virtual QString displayName() const = 0;
    virtual QIcon pluginIcon() const = 0;

    // 同一次进程生命周期内重复调用必须返回同一个 QWidget。
    virtual QWidget *createWidget() = 0;
    virtual void releasePlugin() = 0;
};

// 宿主提供给需要发布最终通道数据的插件；插件不直接依赖 DataHub。
struct LtmPluginHostContext
{
    std::function<void(int, const QList<double> &)> publishChannelBatch;
    // sourceId 隔离时间轴；values 按 sample * channelCount + channel 行优先排列。
    std::function<void(const QString &, int, int,
                       const QList<double> &, const QList<double> &)>
        publishChannelSamples;
    std::function<void(const QString &)> publishConsoleText;
    std::function<void(const QString &,
                       std::function<bool(const QByteArray &)>)>
        setConsoleInputHandler;
    std::function<void(const QString &)> clearConsoleInputHandler;
};

class LtmPluginContextAware
{
public:
    virtual ~LtmPluginContextAware() = default;
    virtual void setHostContext(const LtmPluginHostContext &context) = 0;
};

Q_DECLARE_INTERFACE(LtmPluginInterface, LtmPluginInterface_iid)
Q_DECLARE_INTERFACE(LtmPluginContextAware,
                    "com.ltm.monitor.plugin.ContextAware/1.0")

#endif // LTM_PLUGIN_INTERFACE_H
