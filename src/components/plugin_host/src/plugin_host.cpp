#include "plugin_host.h"

#include "ltm_plugin_interface.h"

#include <QDir>
#include <QLibrary>
#include <QPluginLoader>
#include <QPointer>
#include <QSet>
#include <QWidget>

class PluginHost::Private
{
public:
    struct Entry
    {
        LtmPluginInfo info;
        QPluginLoader *loader = nullptr;
        LtmPluginInterface *plugin = nullptr;
        QPointer<QWidget> widget;
    };

    ~Private() { releaseAll(); }

    void releaseAll()
    {
        for (Entry &entry : entries) {
            if (entry.plugin)
                entry.plugin->releasePlugin();
            if (entry.loader) {
                entry.loader->unload();
                delete entry.loader;
            }
        }
        entries.clear();
    }

    QList<Entry> entries;
};

PluginHost::PluginHost(QObject *parent)
    : QObject(parent), pimpl(new Private)
{
}

PluginHost::~PluginHost()
{
    delete pimpl;
}

bool PluginHost::scanDirectory(const QString &directory, QString *error)
{
    pimpl->releaseAll();

    QDir pluginDir(directory);
    if (!pluginDir.exists() && !QDir().mkpath(directory)) {
        if (error)
            *error = QStringLiteral("无法创建插件目录：%1").arg(directory);
        return false;
    }

    QStringList failures;
    QSet<QString> ids;
    const QFileInfoList files = pluginDir.entryInfoList(
        QDir::Files, QDir::Name);

    for (const QFileInfo &file : files) {
        if (!QLibrary::isLibrary(file.absoluteFilePath()))
            continue;
        auto *loader = new QPluginLoader(file.absoluteFilePath());
        QObject *instance = loader->instance();
        if (!instance) {
            failures.append(QStringLiteral("%1：%2")
                                .arg(file.fileName(), loader->errorString()));
            delete loader;
            continue;
        }

        auto *plugin = qobject_cast<LtmPluginInterface *>(instance);
        const QString id = plugin ? plugin->pluginId() : QString();
        const QString name = plugin ? plugin->displayName() : QString();
        if (!plugin || plugin->apiVersion() != LTM_PLUGIN_API_VERSION
            || id.isEmpty() || name.isEmpty() || ids.contains(id)) {
            failures.append(QStringLiteral("%1：插件接口或元数据无效")
                                .arg(file.fileName()));
            loader->unload();
            delete loader;
            continue;
        }

        ids.insert(id);
        Private::Entry entry;
        entry.info.id = id;
        entry.info.displayName = name;
        entry.info.filePath = file.absoluteFilePath();
        entry.info.icon = plugin->pluginIcon();
        entry.loader = loader;
        entry.plugin = plugin;
        pimpl->entries.append(entry);
    }

    if (error)
        *error = failures.join(QLatin1Char('\n'));
    return true;
}

QList<LtmPluginInfo> PluginHost::plugins() const
{
    QList<LtmPluginInfo> result;
    result.reserve(pimpl->entries.size());
    for (const Private::Entry &entry : pimpl->entries)
        result.append(entry.info);
    return result;
}

QWidget *PluginHost::createWidget(const QString &pluginId, QString *error)
{
    for (Private::Entry &entry : pimpl->entries) {
        if (entry.info.id != pluginId)
            continue;
        if (entry.widget)
            return entry.widget;

        entry.widget = entry.plugin->createWidget();
        if (!entry.widget && error)
            *error = QStringLiteral("插件未返回窗口：%1").arg(pluginId);
        return entry.widget;
    }

    if (error)
        *error = QStringLiteral("插件未加载：%1").arg(pluginId);
    return nullptr;
}

void PluginHost::releaseAll()
{
    pimpl->releaseAll();
}
