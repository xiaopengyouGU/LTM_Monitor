#ifndef LTM_DEMO_PLUGIN_H
#define LTM_DEMO_PLUGIN_H

#include <QObject>
#include <QPointer>

#include "ltm_plugin_interface.h"

class QWidget;

class LtmDemoPlugin final : public QObject, public LtmPluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LtmPluginInterface_iid FILE "plugin.json")
    Q_INTERFACES(LtmPluginInterface)

public:
    quint32 apiVersion() const override;
    QString pluginId() const override;
    QString displayName() const override;
    QIcon pluginIcon() const override;
    QWidget *createWidget() override;
    void releasePlugin() override;

private:
    QPointer<QWidget> m_widget;
};

#endif // LTM_DEMO_PLUGIN_H
