#ifndef DYNAMO_PROTOCOL_H
#define DYNAMO_PROTOCOL_H

#include <QByteArray>
#include <QString>

struct DynamoMeasurement
{
    double torque = 0.0;
    double speed = 0.0;
    double power = 0.0;
};

class DynamoProtocol
{
public:
    DynamoProtocol();
    ~DynamoProtocol();

    // LC-6001 03H 响应：扭矩、转速、功率各占一个有符号 32 位值。
    QString decodeMeasure(const QByteArray &payload,
                          DynamoMeasurement &meas);
    // 光栅反馈：u32 小端数据 / 2^21 * 360。
    QString decodeAngle(const QByteArray &frame, double &angle);
    bool validChannelRange(int firstChannel, int count) const;

private:
    Q_DISABLE_COPY(DynamoProtocol)
    class Private;
    Private *pimpl = nullptr;
};

#endif // DYNAMO_PROTOCOL_H
