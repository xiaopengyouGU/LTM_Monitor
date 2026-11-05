#ifndef JLINK_WIDGET_H
#define JLINK_WIDGET_H

#include <QWidget>

#include "jlink_types.h"

class JLinkManager;

class JLinkWidget : public QWidget
{
    Q_OBJECT
public:
    explicit JLinkWidget(QWidget *parent = nullptr);
    ~JLinkWidget() override;

    void connectManager(JLinkManager *manager);

private slots:
    void browseHex();
    void connectTarget();
    void flashHex();
    void onProbeFinished(bool success, const JLinkProbeInfo &info,
                         const QString &message, const QString &log);
    void onFlashFinished(bool success, const QString &message,
                         const QString &log);

private:
    Q_DISABLE_COPY(JLinkWidget)
    class Private;
    Private *pimpl = nullptr;
};

#endif // JLINK_WIDGET_H
