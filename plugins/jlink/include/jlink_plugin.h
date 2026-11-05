#ifndef JLINK_PLUGIN_H
#define JLINK_PLUGIN_H

#include <QObject>
#include <QPointer>

#include "ltm_plugin_interface.h"

class JLinkManager;
class JLinkWidget;

class JLinkPlugin final : public QObject, public LtmPluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LtmPluginInterface_iid
                      FILE "jlink_plugin.json")
    Q_INTERFACES(LtmPluginInterface)

public:
    quint32 apiVersion() const override;
    QString pluginId() const override;
    QString displayName() const override;
    QIcon pluginIcon() const override;
    QWidget *createWidget() override;
    void releasePlugin() override;

private:
    QPointer<JLinkWidget> m_widget;
    JLinkManager *m_manager = nullptr;
};

#endif // JLINK_PLUGIN_H
