#ifndef DATA_HUB_TYPES_H
#define DATA_HUB_TYPES_H

#include <QByteArray>
#include <QList>
#include <QMetaType>
#include <QString>

#include "chart_manager.h"

#if defined(DATA_HUB_LIBRARY)
#  define DATA_HUB_EXPORT Q_DECL_EXPORT
#else
#  define DATA_HUB_EXPORT Q_DECL_IMPORT
#endif

#define MAX_CHANNEL_SIZE 32
#define PID_CHANNEL_SIZE 5

struct DHubSerialConfig
{
    int port = 0;
    int check = 0;
    int stopBits = 1;
    int dataBits = 8;
    quint32 baud = 115200;
};

struct DHubCanfdConfig
{
    int vendor = -1;
    int deviceType = 0;
    int channels = 1;
    quint32 abitBaud = 500000;
    quint32 dbitBaud = 2000000;
    int canfdStandard = 0;
};

struct DHubCanfdDeviceInfo
{
    int deviceType = 0;
    int channels = 1;
    QString name;
};

struct DHubCanfdControllerInfo
{
    int vendor = -1;
    QString displayName;
    QString version;
    QList<DHubCanfdDeviceInfo> devices;
};

struct DHubEthernetConfig
{
    QString host;
    quint16 port = 0;
    QString localAddress;
};

struct DHubCanfdFrame
{
    quint32 id = 0;
    quint8 len = 0;
    quint8 flags = 0;
    quint8 channel = 0;
    bool isFd = false;
    quint8 transmitType = 0;
    QByteArray data;

    bool isEff() const { return (id & 0x80000000U) != 0; }
    bool isRtr() const { return (id & 0x40000000U) != 0; }
    bool brs() const   { return (flags & 0x01U) != 0; }
    quint32 rawId() const { return id & 0x1FFFFFFFU; }
};

struct DHubCanfdFrameRow
{
    QString sysTime;
    QString devTime;
    QString channel;
    QString direction;
    QString id;
    QString frameFormat;
    QString frameType;
    QString canfdType;
    QString dlc;
    QString data;
};

enum DHubMessageType
{
    DHubMessage_Text = 0,
    DHubMessage_Start,
    DHubMessage_Stop
};

Q_DECLARE_METATYPE(ChannelData)
Q_DECLARE_METATYPE(QList<ChannelData>)
Q_DECLARE_METATYPE(DHubSerialConfig)
Q_DECLARE_METATYPE(DHubCanfdConfig)
Q_DECLARE_METATYPE(DHubCanfdDeviceInfo)
Q_DECLARE_METATYPE(QList<DHubCanfdDeviceInfo>)
Q_DECLARE_METATYPE(DHubCanfdControllerInfo)
Q_DECLARE_METATYPE(QList<DHubCanfdControllerInfo>)
Q_DECLARE_METATYPE(DHubEthernetConfig)
Q_DECLARE_METATYPE(DHubCanfdFrame)
Q_DECLARE_METATYPE(QList<DHubCanfdFrame>)
Q_DECLARE_METATYPE(DHubCanfdFrameRow)
Q_DECLARE_METATYPE(QList<DHubCanfdFrameRow>)
Q_DECLARE_METATYPE(DHubMessageType)

#endif // DATA_HUB_TYPES_H
