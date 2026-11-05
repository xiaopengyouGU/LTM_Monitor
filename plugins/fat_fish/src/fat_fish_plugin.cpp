#include "fat_fish_plugin.h"

#include "fat_fish_widget.h"

#ifndef FAT_FISH_PLUGIN_ID
#  define FAT_FISH_PLUGIN_ID "ltm.fat-fish"
#endif

quint32 FatFishPlugin::apiVersion() const
{
    return LTM_PLUGIN_API_VERSION;
}

QString FatFishPlugin::pluginId() const
{
    return QStringLiteral(FAT_FISH_PLUGIN_ID);
}

QString FatFishPlugin::displayName() const
{
#ifdef FAT_FISH_LARGE_VARIANT
    return QStringLiteral("大肥鱼（大号）");
#else
    return QStringLiteral("大肥鱼");
#endif
}

QIcon FatFishPlugin::pluginIcon() const
{
    return QIcon(QStringLiteral(":/fat_fish/icons/fat_fish.png"));
}

QWidget *FatFishPlugin::createWidget()
{
    if (m_widget)
        return m_widget;

    m_widget = new FatFishWidget;
    m_widget->setWindowIcon(pluginIcon());
    m_widget->setWindowFlags(
        Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    m_widget->setWindowModality(Qt::NonModal);
    return m_widget;
}

void FatFishPlugin::releasePlugin()
{
    delete m_widget;
    m_widget = nullptr;
}
