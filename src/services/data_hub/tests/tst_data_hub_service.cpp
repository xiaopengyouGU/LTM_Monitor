#include "data_hub.h"
#include "i_data_hub_service.h"
#include "ltm_protocol.h"

#include <QSignalSpy>
#include <QtTest>

#include <cstring>

class DataHubServiceTest : public QObject
{
    Q_OBJECT

private slots:
    void emitsOneCompleteChannelBatch();
    void forwardsCommandMessages();
};

void DataHubServiceTest::emitsOneCompleteChannelBatch()
{
    DataHub hub;
    QSignalSpy spy(&hub, &IDataHubService::channelDataReady);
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

void DataHubServiceTest::forwardsCommandMessages()
{
    DataHub hub;
    QSignalSpy spy(&hub, &IDataHubService::textOrCommandReceived);
    QVERIFY(spy.isValid());

    LtmProtocol encoder;
    hub.do_serialDataUpdated(
        encoder.package(Data_CMD_Start, QByteArray("ok")));

    QCOMPARE(spy.count(), 1);
    const QList<QVariant> args = spy.takeFirst();
    QCOMPARE(args.at(0).value<DataHubMessageType>(), DataHubMessage_Start);
    QCOMPARE(args.at(2).toByteArray(), QByteArray("ok"));
}

QTEST_GUILESS_MAIN(DataHubServiceTest)

#include "tst_data_hub_service.moc"
