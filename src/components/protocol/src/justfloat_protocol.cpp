#include "justfloat_protocol.h"
#include "ring_buffer.h"

#include <QVarLengthArray>
#include <QtEndian>

#include <cstring>

namespace {

const QByteArray kTail = QByteArray::fromHex("0000807F");

float decodeFloat(const char *data)
{
    quint32 bits = 0;
    std::memcpy(&bits, data, sizeof(bits));
    bits = qFromLittleEndian(bits);

    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

} // namespace

class JustFloatProtocol::Private
{
public:
    RingBuffer ring;
};

JustFloatProtocol::JustFloatProtocol() : pimpl(new Private) {}

JustFloatProtocol::~JustFloatProtocol()
{
    delete pimpl;
}

void JustFloatProtocol::init()
{
    pimpl->ring.reset();
}

void JustFloatProtocol::receive(const QByteArray &bytes)
{
    if (bytes.isEmpty())
        return;
    if (!pimpl->ring.write(
            reinterpret_cast<const uint8_t *>(bytes.constData()),
            uint16_t(bytes.size()))) {
        pimpl->ring.reset();
        pimpl->ring.write(
            reinterpret_cast<const uint8_t *>(bytes.constData()),
            uint16_t(bytes.size()));
    }
}

bool JustFloatProtocol::process(QList<double> &values)
{
    values.clear();
    while (pimpl->ring.available() >= uint16_t(kTail.size())) {
        const int available = pimpl->ring.available();
        QVarLengthArray<uint8_t, 512> bytes(available);
        if (!pimpl->ring.peek(0, bytes.data(), uint16_t(available)))
            return false;

        int tail = -1;
        for (int i = 0; i <= available - kTail.size(); ++i) {
            if (std::memcmp(bytes.constData() + i, kTail.constData(),
                            size_t(kTail.size())) == 0) {
                tail = i;
                break;
            }
        }
        if (tail < 0)
            return false;

        if (tail == 0 || (tail % int(sizeof(float))) != 0) {
            pimpl->ring.consume(uint16_t(tail + kTail.size()));
            continue;
        }

        values.reserve(tail / int(sizeof(float)));
        for (int offset = 0; offset < tail; offset += int(sizeof(float)))
            values.append(decodeFloat(
                reinterpret_cast<const char *>(bytes.constData()) + offset));
        pimpl->ring.consume(uint16_t(tail + kTail.size()));
        return true;
    }
    return false;
}
