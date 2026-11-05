#ifndef FAT_FISH_PLUGIN_H
#define FAT_FISH_PLUGIN_H

#include <QObject>
#include <QPointer>

#include "ltm_plugin_interface.h"

class QWidget;

class FatFishPlugin final : public QObject, public LtmPluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LtmPluginInterface_iid
                      FILE "fat_fish_plugin.json")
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

#endif // FAT_FISH_PLUGIN_H
