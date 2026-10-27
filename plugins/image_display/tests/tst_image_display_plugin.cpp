#include "plugin_host.h"

#include <QApplication>
#include <QFileInfo>
#include <QWidget>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    if (argc != 2)
        return 2;

    const QFileInfo pluginFile(QString::fromLocal8Bit(argv[1]));
    PluginHost host;
    QString error;
    if (!host.scanDirectory(pluginFile.absolutePath(), &error))
        return 3;

    const QList<LtmPluginInfo> plugins = host.plugins();
    if (plugins.size() != 1 || plugins.first().displayName != QStringLiteral("图片显示"))
        return 4;

    QWidget *first = host.createWidget(plugins.first().id, &error);
    QWidget *second = host.createWidget(plugins.first().id, &error);
    if (!first || first != second)
        return 5;
    if (first->font().pointSize() != 11 || first->windowIcon().isNull())
        return 6;

    host.releaseAll();
    return 0;
}
