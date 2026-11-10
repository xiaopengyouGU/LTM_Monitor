#include "ltm_demo_plugin.h"

#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>

quint32 LtmDemoPlugin::apiVersion() const
{
    return LTM_PLUGIN_API_VERSION;
}

QString LtmDemoPlugin::pluginId() const
{
    return QStringLiteral("ltm.demo");
}

QString LtmDemoPlugin::displayName() const
{
    return QStringLiteral("示例插件");
}

QIcon LtmDemoPlugin::pluginIcon() const
{
    return QIcon();
}

QWidget *LtmDemoPlugin::createWidget()
{
    if (m_widget)
        return m_widget;

    auto *widget = new QWidget;
    widget->setWindowTitle(QStringLiteral("插件 - 示例插件"));
    widget->setProperty(LTM_PLUGIN_MINIMIZABLE_PROPERTY, true);

    auto *layout = new QVBoxLayout(widget);
    auto *title = new QLabel(QStringLiteral("LTM-Monitor 插件模板"), widget);
    title->setStyleSheet(QStringLiteral("font-size: 16pt; font-weight: 600;"));
    layout->addWidget(title);
    layout->addWidget(new QLabel(
        QStringLiteral("在这里添加设备界面、Worker 和业务逻辑。"), widget));
    layout->addStretch();

    m_widget = widget;
    return widget;
}

void LtmDemoPlugin::releasePlugin()
{
    delete m_widget;
    m_widget = nullptr;
}
