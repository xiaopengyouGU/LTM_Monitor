#ifndef CANFD_WIDGET_H
#define CANFD_WIDGET_H

#include <QWidget>
#include "canfd_frame_model.h"

#if defined(CANFD_WIDGET_LIBRARY)
#  define CANFD_WIDGET_EXPORT Q_DECL_EXPORT
#else
#  define CANFD_WIDGET_EXPORT Q_DECL_IMPORT
#endif

class DataHub;
class QHideEvent;
class QShowEvent;

// CAN-FD 调试界面：帧发送配置 + 帧接收表格。
class CANFD_WIDGET_EXPORT CanfdWidget : public QWidget
{
    Q_OBJECT
public:
    explicit CanfdWidget(QWidget *parent = nullptr);
    ~CanfdWidget();

    void connectHub(DataHub *hub);                   // 绑定 DataHub 服务

public slots:
    void onFrameReceived(const QList<DHubCanfdFrameRow> &rows);
    void onFramesSent(const QList<DHubCanfdFrameRow> &rows);

private slots:
    void on_btnSend_clicked();
    void on_btnClear_clicked();
    void on_chkStopShow_toggled(bool checked);
    void on_chkStopSend_toggled(bool checked);

protected:
    void hideEvent(QHideEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    Q_DISABLE_COPY(CanfdWidget)
    class Private;
    Private *pimpl = nullptr;
};

#endif // CANFD_WIDGET_H
