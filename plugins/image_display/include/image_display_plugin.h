#ifndef IMAGE_DISPLAY_PLUGIN_H
#define IMAGE_DISPLAY_PLUGIN_H

#include <QObject>
#include <QPointer>

#include "ltm_plugin_interface.h"

class CameraManager;
class CameraWidget;

class ImageDisplayPlugin final : public QObject, public LtmPluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LtmPluginInterface_iid
                      FILE "image_display_plugin.json")
    Q_INTERFACES(LtmPluginInterface)

public:
    quint32 apiVersion() const override;
    QString pluginId() const override;
    QString displayName() const override;
    QIcon pluginIcon() const override;
    QWidget *createWidget() override;
    void releasePlugin() override;

private:
    QPointer<CameraWidget> m_widget;
    CameraManager *m_manager = nullptr;
};

#endif // IMAGE_DISPLAY_PLUGIN_H
