#include "plugin_host.h"

#include <QApplication>
#include <QFileInfo>
#include <QWidget>

#include <algorithm>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    if (argc != 2)
        return 2;

    const QString pluginDir =
        QFileInfo(QString::fromLocal8Bit(argv[1])).absolutePath();

    constexpr int kReloadCount = 20;
    constexpr int kOpenCount = 100;
    for (int cycle = 0; cycle < kReloadCount; ++cycle) {
        PluginHost host;
        QString error;
        if (!host.scanDirectory(pluginDir, &error))
            return 3;

        const QList<LtmPluginInfo> plugins = host.plugins();
        const auto plugin = std::find_if(
            plugins.cbegin(), plugins.cend(),
            [](const LtmPluginInfo &info) {
                return info.id == QStringLiteral("ltm.image-display");
            });
        if (plugin == plugins.cend())
            return 40 + cycle;

        QWidget *first = host.createWidget(plugin->id, &error);
        if (!first)
            return 5;
        for (int i = 0; i < kOpenCount; ++i) {
            if (host.createWidget(plugin->id, &error) != first)
                return 6;
        }
        host.releaseAll();
    }

    return 0;
}
