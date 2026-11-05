#ifndef JUSTFLOAT_PROTOCOL_H
#define JUSTFLOAT_PROTOCOL_H

#include <QByteArray>
#include <QList>

#if defined(PROTOCOL_LIBRARY)
#  define JUSTFLOAT_PROTOCOL_EXPORT Q_DECL_EXPORT
#else
#  define JUSTFLOAT_PROTOCOL_EXPORT Q_DECL_IMPORT
#endif

// VOFA+ JustFloat：连续小端 float + 固定 +Inf 帧尾。
class JUSTFLOAT_PROTOCOL_EXPORT JustFloatProtocol
{
public:
    JustFloatProtocol();
    ~JustFloatProtocol();

    void init();
    void receive(const QByteArray &bytes);
    bool process(QList<double> &values);

private:
    Q_DISABLE_COPY(JustFloatProtocol)
    class Private;
    Private *pimpl = nullptr;
};

#endif // JUSTFLOAT_PROTOCOL_H
