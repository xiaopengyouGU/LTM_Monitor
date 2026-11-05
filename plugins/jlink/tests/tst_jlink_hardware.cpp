#include "jlink_api.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QtTest>

class JLinkHardwareTest : public QObject
{
    Q_OBJECT

private slots:
    void formatsIdCodeInUppercase();
    void detectsConnectedProbe();
};

void JLinkHardwareTest::formatsIdCodeInUppercase()
{
    QCOMPARE(formatJLinkIdCode(0x6ba02477), QStringLiteral("6BA02477"));
}

void JLinkHardwareTest::detectsConnectedProbe()
{
    JLinkConfig config;
    config.dllPath = QStringLiteral("%1/plugins/JLink_x64.dll")
                         .arg(QCoreApplication::applicationDirPath());
    QVERIFY2(QFileInfo(config.dllPath).isFile(), "Missing J-Link DLL");

    JLinkApi api;
    JLinkProbeInfo info;
    QString error;
    QVERIFY2(api.probe(config, &info, &error), qPrintable(error));
    QVERIFY(!info.serialNumber.isEmpty());
    QVERIFY(!info.hardwareVersion.isEmpty());
}

QTEST_GUILESS_MAIN(JLinkHardwareTest)

#include "tst_jlink_hardware.moc"
