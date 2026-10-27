#include "image_display_plugin.h"

#include "camera.h"
#include "camera_widget.h"

#include <QWidget>

quint32 ImageDisplayPlugin::apiVersion() const
{
    return LTM_PLUGIN_API_VERSION;
}

QString ImageDisplayPlugin::pluginId() const
{
    return QStringLiteral("ltm.image-display");
}

QString ImageDisplayPlugin::displayName() const
{
    return QStringLiteral("图片显示");
}

QIcon ImageDisplayPlugin::pluginIcon() const
{
    return QIcon(QStringLiteral(":/image_display/icons/image_display.svg"));
}

QWidget *ImageDisplayPlugin::createWidget()
{
    if (m_widget)
        return m_widget;

    m_widget = new CameraWidget;
    m_widget->setWindowIcon(pluginIcon());
    m_widget->setWindowFlags(Qt::Tool | Qt::Window);
    m_widget->setWindowModality(Qt::NonModal);

    m_manager = new CameraManager(m_widget);
    m_widget->connectManager(m_manager);
    m_manager->start();
    return m_widget;
}

void ImageDisplayPlugin::releasePlugin()
{
    if (!m_widget)
        return;

    delete m_widget;
    m_widget = nullptr;
    m_manager = nullptr;
}
