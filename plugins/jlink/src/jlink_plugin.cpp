#include "jlink_plugin.h"

#include "jlink_manager.h"
#include "jlink_widget.h"

#include <QWidget>

quint32 JLinkPlugin::apiVersion() const
{
    return LTM_PLUGIN_API_VERSION;
}

QString JLinkPlugin::pluginId() const
{
    return QStringLiteral("ltm.jlink");
}

QString JLinkPlugin::displayName() const
{
    return QStringLiteral("J-Link 烧录");
}

QIcon JLinkPlugin::pluginIcon() const
{
    return QIcon(QStringLiteral(":/jlink/icons/jlink.svg"));
}

QWidget *JLinkPlugin::createWidget()
{
    if (m_widget)
        return m_widget;

    m_widget = new JLinkWidget;
    m_widget->setWindowIcon(pluginIcon());
    m_widget->setWindowFlags(Qt::Tool | Qt::Window);
    m_widget->setWindowModality(Qt::NonModal);

    m_manager = new JLinkManager(m_widget);
    m_widget->connectManager(m_manager);
    m_manager->start();
    return m_widget;
}

void JLinkPlugin::releasePlugin()
{
    if (!m_widget)
        return;
    delete m_widget;
    m_widget = nullptr;
    m_manager = nullptr;
}
