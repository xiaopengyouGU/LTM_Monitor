#include "data_hub.h"
#include "data_hub_worker.h"
#include "canfd.h"
#include "justfloat_protocol.h"
#include "ltm_protocol.h"

#include <QSignalSpy>
#include <QtTest>

#include <cstring>

class DHubServiceTest : public QObject
{
    Q_OBJECT

private slots:
    void startsAndStopsOwnedTransports();
    void emitsOneCompleteChannelBatch();
    void usesTransportSpecificTimeSteps();
    void keepsSourceSwitchTimestampsMonotonic();
    void batchesChannelSamplesWithinWindow();
    void decodesFragmentedVofaJustFloat();
    void decodesStickyJustFloatFrames();
    void formatsCanfdRowsOnlyWhenVisible();
    void dropsOldestCanfdFramesWhenBufferIsFull();
    void leavesOrdinaryCanfdFramesOutOfChannelData();
    void throttlesChannelActualUpdates();
    void forwardsCommandMessages();
    void forwardsIapResponsePayload();
};

void DHubServiceTest::startsAndStopsOwnedTransports()
{
    DataHub runtime;
    QSignalSpy portsSpy(&runtime, &DataHub::serialPortsChanged);
    QVERIFY(portsSpy.isValid());
    QString error;
    QVERIFY2(runtime.start(&error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(portsSpy.count() > 0, 2000);
    runtime.stop();
}

void DHubServiceTest::emitsOneCompleteChannelBatch()
{
    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::channelDataReady);
    QVERIFY(spy.isValid());

    const float values[] = {1.25f, -2.5f, 42.0f};
    QByteArray payload(int(sizeof(values)), Qt::Uninitialized);
    std::memcpy(payload.data(), values, sizeof(values));

    LtmProtocol encoder;
    hub.do_serialDataUpdated(encoder.package(Data_Channel_ALL, payload));

    QCOMPARE(spy.count(), 1);
    const QList<ChannelData> batch =
        qvariant_cast<QList<ChannelData>>(spy.takeFirst().at(0));
    QCOMPARE(batch.size(), 3);
    for (int i = 0; i < batch.size(); ++i) {
        QCOMPARE(batch.at(i).channel, i);
        QCOMPARE(batch.at(i).times.size(), 1);
        QCOMPARE(batch.at(i).values.size(), 1);
        QCOMPARE(batch.at(i).values.first(), double(values[i]));
    }
}

void DHubServiceTest::usesTransportSpecificTimeSteps()
{
    const float values[] = {1.0f};
    QByteArray payload(int(sizeof(values)), Qt::Uninitialized);
    std::memcpy(payload.data(), values, sizeof(values));
    LtmProtocol encoder;
    const QByteArray frame = encoder.package(Data_Channel_ALL, payload);

    DHubWorker network;
    QSignalSpy networkSpy(&network, &DHubWorker::channelDataReady);
    QList<double> networkTimes;
    connect(&network, &DHubWorker::channelDataReady, &network,
            [&networkTimes](const QList<ChannelData> &batch) {
                networkTimes.append(batch.first().times.first());
            });
    network.do_ethernetDataUpdated(frame);
    QTest::qWait(17);
    network.do_ethernetDataUpdated(frame);
    QCOMPARE(networkSpy.count(), 2);
    QCOMPARE(networkTimes.size(), 2);
    QVERIFY(networkTimes.at(1) - networkTimes.at(0) >= 0.001);

    DHubWorker serial;
    QSignalSpy serialSpy(&serial, &DHubWorker::channelDataReady);
    QList<double> serialTimes;
    connect(&serial, &DHubWorker::channelDataReady, &serial,
            [&serialTimes](const QList<ChannelData> &batch) {
                serialTimes.append(batch.first().times.first());
            });
    serial.do_serialDataUpdated(frame);
    QTest::qWait(17);
    serial.do_serialDataUpdated(frame);
    QCOMPARE(serialSpy.count(), 2);
    QCOMPARE(serialTimes.size(), 2);
    QVERIFY(serialTimes.at(1) - serialTimes.at(0) >= 0.0025);
}

void DHubServiceTest::keepsSourceSwitchTimestampsMonotonic()
{
    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::channelDataReady);
    hub.publishChannelBatch(0, {1.0});
    QCOMPARE(spy.count(), 1);
    const double externalTime =
        qvariant_cast<QList<ChannelData>>(spy.takeFirst().at(0))
            .first().times.first();

    QTest::qWait(20);
    hub.setSerialProtocol(Prot_VOFA);
    hub.do_serialDataUpdated(
        QByteArray::fromHex("000000400000807F"));
    QCOMPARE(spy.count(), 1);
    const double serialTime =
        qvariant_cast<QList<ChannelData>>(spy.takeFirst().at(0))
            .first().times.first();
    QVERIFY(serialTime >= externalTime + 0.015);
}

void DHubServiceTest::batchesChannelSamplesWithinWindow()
{
    const float values[] = {1.0f};
    QByteArray payload(int(sizeof(values)), Qt::Uninitialized);
    std::memcpy(payload.data(), values, sizeof(values));
    LtmProtocol encoder;
    const QByteArray frame = encoder.package(Data_Channel_ALL, payload);

    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::channelDataReady);
    hub.do_serialDataUpdated(frame + frame + frame + frame);
    QCOMPARE(spy.count(), 1);
    QTest::qWait(17);
    hub.do_serialDataUpdated(frame);
    QCOMPARE(spy.count(), 2);

    const QList<ChannelData> batch =
        qvariant_cast<QList<ChannelData>>(spy.at(1).at(0));
    QCOMPARE(batch.size(), 1);
    QCOMPARE(batch.first().times.size(), 4);
    QCOMPARE(batch.first().values.size(), 4);
}

void DHubServiceTest::decodesFragmentedVofaJustFloat()
{
    DHubWorker hub;
    hub.setSerialProtocol(Prot_VOFA);
    QSignalSpy spy(&hub, &DHubWorker::channelDataReady);
    const QByteArray frame = QByteArray::fromHex(
        "0000803F000020400000807F");

    hub.do_serialDataUpdated(frame.left(frame.size() - 2));
    QCOMPARE(spy.count(), 0);
    hub.do_serialDataUpdated(frame.right(2));
    QCOMPARE(spy.count(), 1);

    const QList<ChannelData> batch =
        qvariant_cast<QList<ChannelData>>(spy.takeFirst().at(0));
    QCOMPARE(batch.size(), 2);
    QCOMPARE(batch.at(0).channel, 0);
    QCOMPARE(batch.at(0).values.first(), 1.0);
    QCOMPARE(batch.at(1).channel, 1);
    QCOMPARE(batch.at(1).values.first(), 2.5);
    QCOMPARE(batch.at(0).times.first(), batch.at(1).times.first());
}

void DHubServiceTest::decodesStickyJustFloatFrames()
{
    JustFloatProtocol protocol;
    const QByteArray frame = QByteArray::fromHex(
        "0000803F000020400000807F");
    protocol.receive(frame + frame);

    QList<double> values;
    QVERIFY(protocol.process(values));
    QCOMPARE(values, QList<double>({1.0, 2.5}));
    QVERIFY(protocol.process(values));
    QCOMPARE(values, QList<double>({1.0, 2.5}));
    QVERIFY(!protocol.process(values));
}

void DHubServiceTest::formatsCanfdRowsOnlyWhenVisible()
{
    DHubWorker hub;
    QSignalSpy receivedSpy(&hub, &DHubWorker::canfdRowsReceived);
    QSignalSpy sentSpy(&hub, &DHubWorker::canfdRowsSent);

    CanfdFrame frame;
    frame.id = 0x123;
    frame.len = 2;
    frame.data = QByteArray::fromHex("AABB");
    hub.do_canfdDataUpdated({frame});
    hub.do_canfdFramesSent({frame});
    QCOMPARE(receivedSpy.count(), 0);
    QCOMPARE(sentSpy.count(), 0);

    hub.setCanfdTableVisible(true);
    hub.do_canfdDataUpdated({frame});
    hub.do_canfdFramesSent({frame});
    QCOMPARE(receivedSpy.count(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(receivedSpy.count(), 1, 500);
    QTRY_COMPARE_WITH_TIMEOUT(sentSpy.count(), 1, 500);
    const QList<DHubCanfdFrameRow> rows =
        qvariant_cast<QList<DHubCanfdFrameRow>>(receivedSpy.first().at(0));
    QCOMPARE(rows.size(), 2);
    QCOMPARE(rows.first().sysTime, QStringLiteral("-"));
    QCOMPARE(rows.first().devTime, QStringLiteral("-"));
    QCOMPARE(rows.first().id, QStringLiteral("0x123"));
    QCOMPARE(rows.first().data, QStringLiteral("02| AA BB"));

    sentSpy.clear();
    hub.do_canfdFramesSent({frame, frame, frame});
    QCOMPARE(sentSpy.count(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(sentSpy.count(), 1, 500);
    const QList<DHubCanfdFrameRow> sentRows =
        qvariant_cast<QList<DHubCanfdFrameRow>>(sentSpy.first().at(0));
    QCOMPARE(sentRows.size(), 3);
}

void DHubServiceTest::dropsOldestCanfdFramesWhenBufferIsFull()
{
    DHubWorker hub;
    QSignalSpy rowsSpy(&hub, &DHubWorker::canfdRowsReceived);
    QSignalSpy droppedSpy(&hub, &DHubWorker::canfdDropped);
    hub.setCanfdTableVisible(true);

    QList<CanfdFrame> frames;
    frames.reserve(300);
    for (quint32 i = 0; i < 300; ++i) {
        CanfdFrame frame;
        frame.id = i;
        frame.timestampUs = i + 1;
        frames.append(frame);
    }
    hub.do_canfdDataUpdated(frames);

    QCOMPARE(droppedSpy.count(), 1);
    QCOMPARE(droppedSpy.first().at(0).toInt(), 44);
    QTRY_COMPARE_WITH_TIMEOUT(rowsSpy.count(), 1, 500);
    const QList<DHubCanfdFrameRow> rows =
        qvariant_cast<QList<DHubCanfdFrameRow>>(rowsSpy.first().at(0));
    QCOMPARE(rows.size(), 256);
    QCOMPARE(rows.first().id, QStringLiteral("0x2C"));
    QCOMPARE(rows.last().id, QStringLiteral("0x12B"));
}

void DHubServiceTest::leavesOrdinaryCanfdFramesOutOfChannelData()
{
    DHubWorker hub;
    QSignalSpy channelSpy(&hub, &DHubWorker::channelDataReady);
    CanfdFrame frame;
    frame.id = 0x123;
    frame.len = 2;
    frame.data = QByteArray::fromHex("AABB");

    hub.do_canfdDataUpdated({frame});
    QTest::qWait(60);
    QCOMPARE(channelSpy.count(), 0);
}

void DHubServiceTest::throttlesChannelActualUpdates()
{
    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::channelActualChanged);
    QTest::qWait(55);

    hub.publishChannelBatch(0, {1.0});
    QCOMPARE(spy.count(), 1);
    hub.publishChannelBatch(0, {2.0});
    QCOMPARE(spy.count(), 1);

    QTest::qWait(55);
    hub.publishChannelBatch(0, {3.0});
    QCOMPARE(spy.count(), 2);
}

void DHubServiceTest::forwardsCommandMessages()
{
    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::textOrCommandReceived);
    QVERIFY(spy.isValid());

    LtmProtocol encoder;
    hub.do_serialDataUpdated(
        encoder.package(Data_CMD_Start, QByteArray("ok")));

    QCOMPARE(spy.count(), 1);
    const QList<QVariant> args = spy.takeFirst();
    QCOMPARE(args.at(0).value<DHubMessageType>(), DHubMessage_Start);
    QCOMPARE(args.at(2).toByteArray(), QByteArray("ok"));
}

void DHubServiceTest::forwardsIapResponsePayload()
{
    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::serialUserDataReceived);
    QVERIFY(spy.isValid());

    const QByteArray payload("uds-response");
    LtmProtocol encoder;
    hub.do_serialDataUpdated(
        encoder.package(Data_User_Defined, payload));

    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toByteArray(), payload);
}

QTEST_GUILESS_MAIN(DHubServiceTest)

#include "tst_data_hub_service.moc"
