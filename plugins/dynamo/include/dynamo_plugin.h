#ifndef DYNAMO_PLUGIN_H
#define DYNAMO_PLUGIN_H

#include <QObject>
#include <QPointer>

#include "ltm_plugin_interface.h"

class DynamoManager;
class DynamoWidget;

class DynamoPlugin final : public QObject,
                           public LtmPluginInterface,
                           public LtmPluginContextAware
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LtmPluginInterface_iid
                      FILE "dynamo_plugin.json")
    Q_INTERFACES(LtmPluginInterface LtmPluginContextAware)

public:
    quint32 apiVersion() const override;
    QString pluginId() const override;
    QString displayName() const override;
    QIcon pluginIcon() const override;
    QWidget *createWidget() override;
    void releasePlugin() override;
    void setHostContext(const LtmPluginHostContext &context) override;

private:
    QPointer<DynamoWidget> m_widget;
    DynamoManager *m_manager = nullptr;
    LtmPluginHostContext m_context;
};

#endif // DYNAMO_PLUGIN_H
