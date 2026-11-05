#include "plugin_host.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPixmap>
#include <QTemporaryDir>
#include <QThread>
#include <QWidget>
#include <QtTest>

#include <algorithm>

class FatFishPluginTest : public QObject
{
    Q_OBJECT

private slots:
    void unloadsPluginFile();
    void createsIconOnlyWidget();
};

void FatFishPluginTest::unloadsPluginFile()
{
    const QFileInfo source(qEnvironmentVariable("FAT_FISH_TEST_PLUGIN"));
    QVERIFY2(source.isFile(), "Missing fat fish plugin");

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString pluginCopy =
        QDir(directory.path()).filePath(QStringLiteral("fat_fish.dll"));
    QVERIFY(QFile::copy(source.absoluteFilePath(), pluginCopy));

    PluginHost host;
    QString error;
    QVERIFY2(host.scanDirectory(directory.path(), &error), qPrintable(error));
    QCOMPARE(host.plugins().size(), 1);
    QVERIFY(host.createWidget(host.plugins().first().id, &error));

    host.releaseAll();
    QVERIFY2(QFile::remove(pluginCopy),
             "Plugin DLL remains locked after releaseAll()");
}

void FatFishPluginTest::createsIconOnlyWidget()
{
    const QFileInfo pluginFile(
        qEnvironmentVariable("FAT_FISH_TEST_PLUGIN"));
    QVERIFY2(pluginFile.isFile(), "Missing fat fish plugin");

    PluginHost host;
    QString error;
    QVERIFY2(host.scanDirectory(pluginFile.absolutePath(), &error),
             qPrintable(error));

    const QList<LtmPluginInfo> plugins = host.plugins();
    const auto plugin = std::find_if(
        plugins.cbegin(), plugins.cend(),
        [](const LtmPluginInfo &info) {
            return info.id == QStringLiteral("ltm.fat-fish");
        });
    QVERIFY(plugin != plugins.cend());
    QCOMPARE(plugin->displayName, QStringLiteral("大肥鱼"));

    QWidget *first = host.createWidget(plugin->id, &error);
    QWidget *second = host.createWidget(plugin->id, &error);
    QVERIFY2(first, qPrintable(error));
    QCOMPARE(first, second);
    QCOMPARE(first->font().pointSize(), 11);
    QCOMPARE(qMax(first->width(), first->height()), 312);
    QVERIFY(!first->windowIcon().isNull());
    QVERIFY(first->windowFlags().testFlag(Qt::FramelessWindowHint));
    QVERIFY(first->testAttribute(Qt::WA_TranslucentBackground));
    QVERIFY(!first->mask().isEmpty());
    QVERIFY(first->findChildren<QWidget *>().isEmpty());
    QVERIFY(first->findChildren<QThread *>().isEmpty());

    first->resize(first->sizeHint());
    const QPixmap snapshot = first->grab();
    QVERIFY(!snapshot.isNull());
    const QString snapshotPath =
        qEnvironmentVariable("FAT_FISH_SNAPSHOT");
    if (!snapshotPath.isEmpty())
        QVERIFY(snapshot.save(snapshotPath));

    host.releaseAll();
}

QTEST_MAIN(FatFishPluginTest)

#include "tst_fat_fish_plugin.moc"
