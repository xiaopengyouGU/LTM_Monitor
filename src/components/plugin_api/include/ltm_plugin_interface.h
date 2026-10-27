#ifndef LTM_PLUGIN_INTERFACE_H
#define LTM_PLUGIN_INTERFACE_H

#include <QIcon>
#include <QString>
#include <QtPlugin>

class QWidget;

#define LTM_PLUGIN_API_VERSION 2
#define LtmPluginInterface_iid "com.ltm.monitor.plugin.Interface/2.0"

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

Q_DECLARE_INTERFACE(LtmPluginInterface, LtmPluginInterface_iid)

#endif // LTM_PLUGIN_INTERFACE_H
