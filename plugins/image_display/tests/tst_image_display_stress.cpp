#include "plugin_host.h"

#include <QApplication>
#include <QFileInfo>
#include <QWidget>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    if (argc != 2)
        return 2;

    const QString pluginDir =
        QFileInfo(QString::fromLocal8Bit(argv[1])).absolutePath();

    constexpr int kReloadCount = 50;
    constexpr int kOpenCount = 100;
    for (int cycle = 0; cycle < kReloadCount; ++cycle) {
        PluginHost host;
        QString error;
        if (!host.scanDirectory(pluginDir, &error))
            return 3;

        const QList<LtmPluginInfo> plugins = host.plugins();
        if (plugins.size() != 1)
            return 4;

        QWidget *first = host.createWidget(plugins.first().id, &error);
        if (!first)
            return 5;
        for (int i = 0; i < kOpenCount; ++i) {
            if (host.createWidget(plugins.first().id, &error) != first)
                return 6;
        }
        host.releaseAll();
    }

    return 0;
}
