#ifndef PLUGIN_HOST_H
#define PLUGIN_HOST_H

#include <QList>
#include <QIcon>
#include <QObject>
#include <QString>

#include "ltm_plugin_interface.h"

#if defined(PLUGIN_HOST_LIBRARY)
#  define PLUGIN_HOST_EXPORT Q_DECL_EXPORT
#else
#  define PLUGIN_HOST_EXPORT Q_DECL_IMPORT
#endif

class QWidget;

struct LtmPluginInfo
{
    QString id;
    QString displayName;
    QString filePath;
    QIcon icon;
};

class PLUGIN_HOST_EXPORT PluginHost : public QObject
{
    Q_OBJECT
public:
    explicit PluginHost(QObject *parent = nullptr);
    ~PluginHost();

    bool scanDirectory(const QString &directory, QString *error = nullptr);
    QList<LtmPluginInfo> plugins() const;
    QWidget *createWidget(const QString &pluginId, QString *error = nullptr);
    void setHostContext(const LtmPluginHostContext &context);
    void releaseAll();

private:
    Q_DISABLE_COPY(PluginHost)
    class Private;
    Private *pimpl = nullptr;
};

#endif // PLUGIN_HOST_H
