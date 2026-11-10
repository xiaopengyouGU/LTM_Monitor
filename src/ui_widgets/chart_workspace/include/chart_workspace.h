#ifndef CHART_WORKSPACE_H
#define CHART_WORKSPACE_H

#include <QList>

#include "i_chart_workspace.h"

class DataHub;
class ChartManager;
class ChartDialog;
class QWidget;

// 图表表现层适配器：拥有全部图表控件，并消费 DataHub 的最终 ChannelData。
class CHART_WORKSPACE_EXPORT ChartWorkspace : public IChartWorkspace
{
    Q_OBJECT
public:
    explicit ChartWorkspace(DataHub *dataHub, QObject *parent = nullptr);
    ~ChartWorkspace() override;

    QWidget *widget() const override;
    int currentView() const override;
    void setCurrentView(int viewIndex) override;
    bool currentViewAutoFollow() const override;
    void setCurrentViewAutoFollow(bool enabled) override;
    void showController() override;
    void exportData(const QString &fileName, double durationSeconds) override;
    void clearShow() override;
    void stopShow() override;

private:
    Q_DISABLE_COPY(ChartWorkspace)
    class Private;
    Private *pimpl = nullptr;
};

#endif // CHART_WORKSPACE_H
