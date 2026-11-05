#include "plugin_host.h"

#include <QFileInfo>
#include <QWidget>
#include <QtTest>

#include <algorithm>

class FatFishImportPluginTest : public QObject
{
    Q_OBJECT

private slots:
    void loadsLargeVariant();
};

void FatFishImportPluginTest::loadsLargeVariant()
{
    const QFileInfo pluginFile(
        qEnvironmentVariable("FAT_FISH_TEST_PLUGIN"));
    QVERIFY2(pluginFile.isFile(), "Missing large fat fish plugin");

    PluginHost host;
    QString error;
    QVERIFY2(host.scanDirectory(pluginFile.absolutePath(), &error),
             qPrintable(error));

    const QList<LtmPluginInfo> plugins = host.plugins();
    const auto plugin = std::find_if(
        plugins.cbegin(), plugins.cend(),
        [](const LtmPluginInfo &info) {
            return info.id == QStringLiteral("ltm.fat-fish-large");
        });
    QVERIFY(plugin != plugins.cend());
    QCOMPARE(plugin->displayName, QStringLiteral("大肥鱼（大号）"));

    QWidget *widget = host.createWidget(plugin->id, &error);
    QVERIFY2(widget, qPrintable(error));
    QCOMPARE(qMax(widget->width(), widget->height()), 416);
    QCOMPARE(widget, host.createWidget(plugin->id, &error));

    host.releaseAll();
}

QTEST_MAIN(FatFishImportPluginTest)

#include "tst_fat_fish_import_plugin.moc"
