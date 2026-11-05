#ifndef JLINK_TYPES_H
#define JLINK_TYPES_H

#include <QMetaType>
#include <QString>

#if defined(JLINK_CORE_STATIC)
#  define JLINK_CORE_EXPORT
#elif defined(JLINK_CORE_LIBRARY)
#  define JLINK_CORE_EXPORT Q_DECL_EXPORT
#else
#  define JLINK_CORE_EXPORT Q_DECL_IMPORT
#endif

struct JLinkConfig
{
    QString dllPath;
    QString device;
    QString interfaceName = QStringLiteral("SWD");
    int speedKhz = 4000;
};

struct JLinkProbeInfo
{
    QString serialNumber;
    QString hardwareVersion;
    QString targetDevice;
    QString coreName;
    quint32 idcode = 0;
};

inline QString formatJLinkIdCode(quint32 idcode)
{
    return QString::number(idcode, 16)
        .toUpper()
        .rightJustified(8, QLatin1Char('0'));
}

Q_DECLARE_METATYPE(JLinkConfig)
Q_DECLARE_METATYPE(JLinkProbeInfo)

#endif // JLINK_TYPES_H
