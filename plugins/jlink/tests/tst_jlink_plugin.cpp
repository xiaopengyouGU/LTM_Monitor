#include "plugin_host.h"

#include <QApplication>
#include <QFileInfo>
#include <QWidget>
#include <QtTest>

#include <algorithm>

class JLinkPluginTest : public QObject
{
    Q_OBJECT

private slots:
    void reusesSingleWidget();
};

void JLinkPluginTest::reusesSingleWidget()
{
    const QFileInfo pluginFile(
        qEnvironmentVariable("JLINK_TEST_PLUGIN"));
    QVERIFY2(pluginFile.isFile(), "Missing plugin path");
    PluginHost host;
    QString error;
    QVERIFY2(host.scanDirectory(pluginFile.absolutePath(), &error),
             qPrintable(error));

    const QList<LtmPluginInfo> plugins = host.plugins();
    const auto plugin = std::find_if(
        plugins.cbegin(), plugins.cend(),
        [](const LtmPluginInfo &info) {
            return info.id == QStringLiteral("ltm.jlink");
        });
    QVERIFY(plugin != plugins.cend());
    QCOMPARE(plugin->displayName, QStringLiteral("J-Link 烧录"));

    QWidget *first = host.createWidget(plugin->id, &error);
    QVERIFY2(first, qPrintable(error));
    QWidget *second = host.createWidget(plugin->id, &error);
    QVERIFY2(second, qPrintable(error));
    QCOMPARE(first, second);
    QCOMPARE(first->font().pointSize(), 11);
    QVERIFY(!first->windowIcon().isNull());
    QVERIFY(first->findChild<QWidget *>(QStringLiteral("editDllPath")) == nullptr);
    QVERIFY(first->findChild<QWidget *>(QStringLiteral("btnBrowseDll")) == nullptr);

    host.releaseAll();
}

QTEST_MAIN(JLinkPluginTest)

#include "tst_jlink_plugin.moc"
