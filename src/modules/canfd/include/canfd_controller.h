#ifndef CANFD_CONTROLLER_H
#define CANFD_CONTROLLER_H

#include <QList>
#include <QObject>
#include "canfd_def.h"

// CAN-FD 控制器：厂商 SDK 的唯一封装层（领域级接口）。
// 后续移植其他厂商驱动时，只需修改本类，Worker / Manager 无需任何改动。
class CANFD_EXPORT CanfdController : public QObject
{
    Q_OBJECT
public:
    explicit CanfdController(QObject *parent = nullptr);
    ~CanfdController();

    bool open(const CanfdConfig &config);               // 打开设备、属性配置、初始化并启动通道
    void close();                                       // 关闭设备
    bool isOpen() const;
    int  channelCount() const;
    bool isActive() const;                              // 设备是否在线（USB 链路）
    bool isDeviceOnline() const;                        // 仅查询 ZCAN_IsDeviceOnLine，不做其它判断
    int  deviceOnlineCode() const;                      // ZCAN_IsDeviceOnLine 原始返回值（诊断用）
    QString driverPath() const;                         // 实际加载的驱动 DLL 路径（诊断用）
    bool restart();                                     // 按上次配置关闭并重新打开（掉线重连，静默不打扰 UI）
    bool resetChannel(int channel);                     // 复位并重启通道（总线关闭后唯一恢复手段）
    int  recoverBusOff();                               // 通道处于 bus-off(0x20) 时自动 ResetCAN+StartCAN，返回恢复个数
    uint32_t rxFrameCount() const;                      // 自打开累计接收帧数
    uint32_t txFrameCount() const;                      // 自打开累计发送帧数
    uint32_t channelErrorCode(int channel) const;       // 读取通道错误码（读后清零），0 = 无错误
    bool channelStatus(int channel, uint8_t &tec, uint8_t &rec, uint8_t &regStatus) const; // 错误计数器
    QString  deviceInfo() const;                        // 设备信息：硬件型号 + 序列号
    QString  configSummary() const;                     // 实际生效的波特率等配置摘要（诊断用）

    bool transmit(uint8_t channel, const CanfdFrame &frame, bool quiet = false);   // 发送一帧，自动区分 CAN/CAN-FD
    int  receive(int channel, QList<CanfdFrame> &frames);      // 读取该通道的所有帧
    QString linkDiagnostic();                           // 链路自检摘要（在线码/累计收发/各通道待收/错误计数）

signals:
    void opened(bool success, const QString &msg);
    void closed();
    void errorOccurred(const QString &msg);

private:
    class Private;
    Private *pimpl;
};

#endif // CANFD_CONTROLLER_H
