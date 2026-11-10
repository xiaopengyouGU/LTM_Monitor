#include "plugin_host.h"

#include <QApplication>
#include <QCheckBox>
#include <QFileInfo>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QPushButton>
#include <QPixmap>
#include <QSpinBox>
#include <QTabWidget>
#include <QToolButton>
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
    QCOMPARE(plugin->displayName, QStringLiteral("J-Link 调试"));

    QWidget *first = host.createWidget(plugin->id, &error);
    QVERIFY2(first, qPrintable(error));
    QWidget *second = host.createWidget(plugin->id, &error);
    QVERIFY2(second, qPrintable(error));
    QCOMPARE(first, second);
    QCOMPARE(first->size(), QSize(408, 300));
    QCOMPARE(first->font().pointSize(), 11);
    QVERIFY(!first->windowIcon().isNull());
    QVERIFY(first->property(LTM_PLUGIN_MINIMIZABLE_PROPERTY).toBool());
    QVERIFY(first->findChild<QWidget *>(QStringLiteral("editDllPath")) == nullptr);
    QVERIFY(first->findChild<QWidget *>(QStringLiteral("btnBrowseDll")) == nullptr);
    QVERIFY(first->findChild<QWidget *>(QStringLiteral("plainTextLog")) == nullptr);
    QVERIFY(first->findChild<QWidget *>(QStringLiteral("labConnectState")) == nullptr);
    auto *connectButton = first->findChild<QPushButton *>(
        QStringLiteral("btnConnect"));
    auto *connectionGrid = first->findChild<QGridLayout *>(
        QStringLiteral("connectionGrid"));
    QVERIFY(connectButton);
    QVERIFY(connectionGrid);
    QCOMPARE(connectButton->text(), QStringLiteral("识别并连接"));
    int row = -1;
    int column = -1;
    int rowSpan = 0;
    int columnSpan = 0;
    connectionGrid->getItemPosition(connectionGrid->indexOf(connectButton),
                                    &row, &column,
                                    &rowSpan, &columnSpan);
    QCOMPARE(row, 2);
    QCOMPARE(columnSpan, 4);
    auto *tabs = first->findChild<QTabWidget *>(QStringLiteral("tabWidget"));
    auto *consoleIo = first->findChild<QCheckBox *>(
        QStringLiteral("chkConsoleIo"));
    auto *period = first->findChild<QDoubleSpinBox *>(
        QStringLiteral("spinSamplePeriod"));
    auto *channelCount = first->findChild<QSpinBox *>(
        QStringLiteral("spinChannelCount"));
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 2);
    QVERIFY(consoleIo);
    QVERIFY(!consoleIo->isChecked());
    QVERIFY(!consoleIo->isEnabled());
    auto *rttGrid = first->findChild<QGridLayout *>(
        QStringLiteral("rttConfigLayout"));
    QVERIFY(rttGrid);
    rttGrid->getItemPosition(rttGrid->indexOf(consoleIo),
                             &row, &column, &rowSpan, &columnSpan);
    QCOMPARE(row, 2);
    QCOMPARE(column, 2);
    QVERIFY(period);
    QCOMPARE(period->minimum(), 0.1);
    QVERIFY(channelCount);
    QCOMPARE(channelCount->minimum(), 1);
    QCOMPARE(channelCount->maximum(), 32);
    auto *browse = first->findChild<QToolButton *>(
        QStringLiteral("btnBrowseHex"));
    QVERIFY(browse);
    QVERIFY(browse->minimumWidth() >= 96);

    const QString screenshotPath =
        qEnvironmentVariable("JLINK_TEST_SCREENSHOT");
    if (!screenshotPath.isEmpty()) {
        first->show();
        QTest::qWait(30);
        QVERIFY(first->grab().save(screenshotPath));
    }

    host.releaseAll();
}

QTEST_MAIN(JLinkPluginTest)

#include "tst_jlink_plugin.moc"
