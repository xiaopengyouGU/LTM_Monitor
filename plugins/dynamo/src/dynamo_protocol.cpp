#include "dynamo_protocol.h"

#include <QtEndian>

#include <cmath>

namespace {

constexpr int kEncoderFrameSize = 8;
constexpr double kAngleScale = 360.0 / 2097152.0;

qint32 signedBigEndian32(const QByteArray &data, int offset) {
    return qFromBigEndian<qint32>(reinterpret_cast<const uchar *>(data.constData() + offset));
}
}

class DynamoProtocol::Private {};

DynamoProtocol::DynamoProtocol():pimpl(new Private) {}
DynamoProtocol::~DynamoProtocol()   { delete pimpl; }

QString DynamoProtocol::decodeMeasure(const QByteArray &payload, DynamoMeasurement &meas) {
    if (payload.size() != 12)
        return QStringLiteral("测功机测量数据长度错误");

    meas.torque = signedBigEndian32(payload, 0);
    meas.speed  = signedBigEndian32(payload, 4);
    meas.power  = signedBigEndian32(payload, 8);
    return {};
}

QString DynamoProtocol::decodeAngle(const QByteArray &frame, double &angle) {
    if (frame.size() != kEncoderFrameSize
        || quint8(frame.at(0)) != 0xFF
        || quint8(frame.at(1)) != 0x81
        || quint8(frame.at(2)) != 0x00) {
        return QStringLiteral("光栅角度帧无效");
    }

    const quint32 raw =
        quint8(frame.at(3))
        | (quint32(quint8(frame.at(4))) << 8)
        | (quint32(quint8(frame.at(5))) << 16)
        | (quint32(quint8(frame.at(6))) << 24);
    angle = double(raw) * kAngleScale;
    return std::isfinite(angle) ? QString() : QStringLiteral("角度数值无效");
}

bool DynamoProtocol::validChannelRange(int firstChannel, int count) const {
    return firstChannel >= 0 && count > 0 && firstChannel + count <= 32;
}
