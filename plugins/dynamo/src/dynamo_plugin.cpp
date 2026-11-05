#include "dynamo_plugin.h"

#include "dynamo_widget.h"

#include <QWidget>

quint32 DynamoPlugin::apiVersion() const
{
    return LTM_PLUGIN_API_VERSION;
}

QString DynamoPlugin::pluginId() const
{
    return QStringLiteral("ltm.dynamo");
}

QString DynamoPlugin::displayName() const
{
    return QStringLiteral("LC-6001 测功机");
}

QIcon DynamoPlugin::pluginIcon() const
{
    return QIcon(QStringLiteral(":/dynamo/icons/dynamo.svg"));
}

QWidget *DynamoPlugin::createWidget()
{
    if (m_widget)
        return m_widget;

    m_widget = new DynamoWidget;
    m_widget->setWindowIcon(pluginIcon());
    m_widget->setWindowFlags(Qt::Tool | Qt::Window);
    m_widget->setWindowModality(Qt::NonModal);

    m_manager = new DynamoManager(m_widget);
    m_widget->connectManager(m_manager);
    connect(m_manager, &DynamoManager::valuesChanged,
            this, [this](const QList<double> &values) {
                if (m_context.publishChannelBatch && m_widget) {
                    m_context.publishChannelBatch(
                        m_widget->firstChannel(), values);
                }
            });
    m_manager->start();
    return m_widget;
}

void DynamoPlugin::releasePlugin()
{
    if (!m_widget)
        return;
    delete m_widget;
    m_widget = nullptr;
    m_manager = nullptr;
}

void DynamoPlugin::setHostContext(const LtmPluginHostContext &context)
{
    m_context = context;
}
