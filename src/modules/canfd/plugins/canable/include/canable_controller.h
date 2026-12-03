#ifndef CANABLE_CONTROLLER_H
#define CANABLE_CONTROLLER_H

#include <QObject>

#include "canfd_controller.h"

class CanableController final : public CanfdController
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID CanfdController_iid FILE "canable_controller.json")

public:
    explicit CanableController(QObject *parent = nullptr);
    ~CanableController() override;

    QString open(const CanfdConfig &config) override;
    QString close() override;
    bool isOpen() const override;
    bool isActive() override;
    int channelCount() const override;

    QString transmit(const CanfdFrame &frame) override;
    QString receive(int channel, QList<CanfdFrame> &frames) override;

    uint32_t channelErrorCode(int channel) override;
    QString deviceInfo() const override;

private:
    class Private;
    Private *pimpl = nullptr;
};

#endif // CANABLE_CONTROLLER_H
