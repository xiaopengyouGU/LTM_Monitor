#ifndef I_CHART_WORKSPACE_H
#define I_CHART_WORKSPACE_H

#include <QList>
#include <QObject>
#include <QString>

class QWidget;

#if defined(CHART_WORKSPACE_LIBRARY)
#  define CHART_WORKSPACE_EXPORT Q_DECL_EXPORT
#else
#  define CHART_WORKSPACE_EXPORT Q_DECL_IMPORT
#endif

// MainWindow 只依赖该接口；QCustomPlot 和 ChartManager 均留在表现层实现内。
class CHART_WORKSPACE_EXPORT IChartWorkspace : public QObject
{
    Q_OBJECT
public:
    explicit IChartWorkspace(QObject *parent = nullptr) : QObject(parent) {}
    ~IChartWorkspace() override = default;

    virtual QWidget *widget() const = 0;
    virtual int currentView() const = 0;
    virtual void setCurrentView(int viewIndex) = 0;
    virtual bool currentViewAutoFollow() const = 0;
    virtual void setCurrentViewAutoFollow(bool enabled) = 0;
    virtual void showController() = 0;
    virtual void exportData(const QString &fileName, double durationSeconds) = 0;
    virtual void clearShow() = 0;
    virtual void stopShow() = 0;

signals:
    void viewChanged(int viewIndex);
    void viewModeChanged(int viewIndex, bool autoFollow);
    void exportFinished(bool success, const QString &message);
};

#endif // I_CHART_WORKSPACE_H
