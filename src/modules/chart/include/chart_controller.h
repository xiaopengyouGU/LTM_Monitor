#ifndef CHART_CONTROLLER_H__
#define CHART_CONTROLLER_H__

#include <QColor>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QWidget>
#include "chart_manager.h"      // ViewType（定义在 ChartManager 头中）

#if defined(CHART_LIBRARY)
#  define CHART_EXPORT Q_DECL_EXPORT
#else
#  define CHART_EXPORT Q_DECL_IMPORT
#endif

// ChartController：单视图的渲染层适配器 + 视图状态持有者。
// 封装 QCustomPlot 的所有操作，并维护本视图的类型/通道/范围/绝对相对时间/自动跟随等状态；
// ChartManager 通过 setXXX 修改、刷新时读取快照，不直接接触 QCustomPlot API。
class CHART_EXPORT ChartController : public QObject
{
    Q_OBJECT
public:
    explicit ChartController(QWidget *parent = nullptr);
    ~ChartController();

    // ====== 视图管理 ======
    QWidget* getWidget() const;                         // 获取 QCustomPlot 控件，供用户放置
    void setViewType(ViewType type);                    // 设置视图类型（切换即重建，通道清空）
    void clear();                                       // 清空所有曲线
    void clearData();                                   // 清空曲线数据，保留图形结构（clearShow 用）

    // ====== 数据更新 ======
    void updateData(int channel, const QList<double>& x, const QList<double>& y);
    void updateSpectrum(const QList<double>& freq, const QList<double>& mag);
    void setXYData(const QList<double>& xValues, const QList<double>& yValues);
    void beginDataBatch();                                  // 暂停逐通道 Y 自适应
    void endDataBatch();                                    // 整批写完后统一自适应一次

    // ====== 通道管理 ======
    void addChannel(int channel, const QString& name = QString(), const QColor& color = Qt::red);
    void removeChannel(int channel);
    void setChannelVisible(int channel, bool visible);
    void setViewVisible(bool visible);                      // 隐藏/显示视图内所有曲线（含频谱/XY，stopShow 用）
    void setChannelName(int channel, const QString& name);
    void setChannelColor(int channel, const QColor& color);
    void setChannels(const QList<int>& channels);           // 批量设置；XY 视图按顺序取前两个为 A(X)/B(Y)
    void setXYChannels(const QList<int>& channels);         // XY：仅更新 A/B 映射，不重建曲线

    // ====== 坐标轴 ======
    void setXRange(double min, double max);
    void setYRange(double min, double max);
    void setXAxisTitle(const QString& title);
    void setYAxisTitle(const QString& title);

    // ====== 外观 ======
    void setBackColor(const QColor& color);

    // ====== 视图状态（由 controller 维护，ChartManager 刷新时读取批次快照） ======
    ViewType viewType() const;                              // 视图类型
    QList<int> channels() const;                            // 视图绑定的通道列表
    bool absTime() const;                                   // true=绝对时间，false=相对时间
    bool autoFollow() const;                                // true=自动跟随最新数据
    bool autoScaleY() const;                                // true=Y轴按当前窗口自动缩放
    bool measurementEnabled() const;                        // true=测量游标已启用
    bool updatesPaused() const;                             // true=视图暂停刷新（数据采集不停）
    QPair<double,double> viewRange() const;                 // 视图显示范围（手动模式时有效）
    QPair<double,double> viewYRange() const;                // 当前 Y 轴显示范围
    void setViewRange(double min, double max);              // 程序化设范围（内部切手动模式）
    void setAbsTime(bool enabled);                          // true=绝对时间，false=相对时间
    void setAutoFollow(bool enabled);                       // true=自动跟随，false=手动（记住当前范围）
    void setAutoScaleY(bool enabled);                       // 独立控制 Y 轴自动缩放
    void resetAutoMode();                                   // 双击恢复 X/Y 自动模式
    void setMeasurementEnabled(bool enabled);               // 开关双游标测量与视图暂停

    // ====== 交互 ======
    void setInteraction(bool drag, bool zoom);
    void setRangeDragAxes(bool x, bool y);
    void setRangeZoomFactor(double xFactor, double yFactor);

    // ====== 刷新 ======
    void replot();                                      // 立即刷新
    void replotQueued();                                // 排队刷新（自动合并）

signals:
    void rangeChanged(double min, double max);          // X 轴范围变化（通知 ChartManager）
    void mouseMove(double x, double y);                 // 鼠标移动坐标（高频，调用方自行节流）
    void autoFollowChanged(bool enabled);               // 用户拖拽/双击改变 X 跟随模式
    void autoScaleYChanged(bool enabled);               // Y 自动缩放开关变化
    void measurementChanged(bool enabled);              // 测量暂停状态变化

private:
    class Private;
    Private *pimpl;                                     // 私有实现，QCustomPlot 不泄漏到头文件
};

#endif // CHART_CONTROLLER_H__
