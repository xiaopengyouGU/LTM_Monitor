#include "plugin_host.h"

#include <QApplication>
#include <QDir>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QtTest>

class DynamoPluginTest : public QObject
{
    Q_OBJECT

private slots:
    void loadsAndCreatesOneWidget();
};

void DynamoPluginTest::loadsAndCreatesOneWidget()
{
    const QString pluginDirectory =
        QDir(QCoreApplication::applicationDirPath())
            .filePath(QStringLiteral("plugins"));
    QTemporaryDir settingsDirectory;
    QVERIFY(settingsDirectory.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                       settingsDirectory.path());

    PluginHost host;
    QString error;
    QVERIFY2(host.scanDirectory(pluginDirectory, &error),
             qPrintable(error));

    LtmPluginHostContext context;
    context.publishChannelBatch =
        [](int, const QList<double> &) {};
    host.setHostContext(context);

    QWidget *first =
        host.createWidget(QStringLiteral("ltm.dynamo"), &error);
    QWidget *second =
        host.createWidget(QStringLiteral("ltm.dynamo"), &error);
    QVERIFY2(first, qPrintable(error));
    QCOMPARE(first, second);
    QVERIFY(first->windowTitle().startsWith(
        QStringLiteral("插件 - LC-6001 测功机")));

    auto *channel =
        first->findChild<QSpinBox *>(QStringLiteral("spinStartCH"));
    QVERIFY(channel);
    QCOMPARE(channel->value(), 10);

    host.releaseAll();
}

QTEST_MAIN(DynamoPluginTest)

#include "tst_dynamo_plugin.moc"
