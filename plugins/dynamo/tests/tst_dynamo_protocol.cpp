#include "dynamo_protocol.h"

#include <QtTest>

#include <cmath>

class DynamoProtocolTest : public QObject
{
    Q_OBJECT

private slots:
    void decodesDocumentedAngle();
    void rejectsEncoderFault();
    void decodesSignedMeasurementValues();
    void validatesContinuousChannelRange();
};

void DynamoProtocolTest::decodesDocumentedAngle()
{
    double angle = 0.0;
    DynamoProtocol protocol;
    const QString error = protocol.decodeAngle(
        QByteArray::fromHex("FF81009C8901006A"), angle);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(std::fabs(angle - 17.297286987304688) < 0.000001);
}

void DynamoProtocolTest::rejectsEncoderFault()
{
    DynamoProtocol protocol;
    double angle = 0.0;
    const QString error = protocol.decodeAngle(
        QByteArray::fromHex("FF81030000000000"), angle);
    QVERIFY(!error.isEmpty());
}

void DynamoProtocolTest::decodesSignedMeasurementValues()
{
    DynamoMeasurement meas;
    DynamoProtocol protocol;
    const QString error = protocol.decodeMeasure(
        QByteArray::fromHex("000004D2FFFFFDC9000022C4"), meas);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(meas.torque, 1234.0);
    QCOMPARE(meas.speed, -567.0);
    QCOMPARE(meas.power, 8900.0);
}

void DynamoProtocolTest::validatesContinuousChannelRange()
{
    DynamoProtocol protocol;
    QVERIFY(protocol.validChannelRange(16, 4));
    QVERIFY(protocol.validChannelRange(0, 32));
    QVERIFY(!protocol.validChannelRange(29, 4));
    QVERIFY(!protocol.validChannelRange(-1, 4));
}

QTEST_GUILESS_MAIN(DynamoProtocolTest)

#include "tst_dynamo_protocol.moc"
