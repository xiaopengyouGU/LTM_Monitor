#ifndef DYNAMO_WIDGET_H
#define DYNAMO_WIDGET_H

#include <QWidget>

#include "dynamo.h"

class QHideEvent;
class QShowEvent;

class DynamoWidget : public QWidget
{
    Q_OBJECT
public:
    explicit DynamoWidget(QWidget *parent = nullptr);
    ~DynamoWidget() override;

    void connectManager(DynamoManager *manager);
    int firstChannel() const;

private slots:
    void refreshPorts();
    void connectDevice();
    void disconnectDevice();
    void applyTarget();
    void showActual();
    void importConfig();
    void exportConfig();
    void onOpenFinished(bool success, const QString &message);
    void onClosed();
    void onError(const QString &message);
    void onValuesChanged(const QList<double> &values);
    void onControlFinished(bool success, const QString &message);

protected:
    void hideEvent(QHideEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    Q_DISABLE_COPY(DynamoWidget)
    class Private;
    Private *pimpl = nullptr;
};

#endif // DYNAMO_WIDGET_H
