#ifndef JLINK_PLUGIN_H
#define JLINK_PLUGIN_H

#include <QObject>
#include <QPointer>
#include <QStringConverter>
#include <memory>

#include "ltm_plugin_interface.h"

class JLinkManager;
class JLinkWidget;

class JLinkPlugin final : public QObject,
                          public LtmPluginInterface,
                          public LtmPluginContextAware
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LtmPluginInterface_iid
                      FILE "jlink_plugin.json")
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
    QPointer<JLinkWidget> m_widget;
    JLinkManager *m_manager = nullptr;
    LtmPluginHostContext m_context;
    std::unique_ptr<QStringDecoder> m_textDecoder;
};

#endif // JLINK_PLUGIN_H
