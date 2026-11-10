#include "chart_workspace.h"

#include "chart_dialog.h"
#include "chart_manager.h"
#include "data_hub.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QStackedWidget>

class ChartWorkspace::Private
{
public:
    explicit Private(ChartWorkspace *owner) : owner(owner) {}

    void build();

    ChartWorkspace *owner = nullptr;
    ChartManager *manager = nullptr;
    ChartDialog *dialog = nullptr;
    QStackedWidget *pages = nullptr;
    int currentView = 0;
};

void ChartWorkspace::Private::build()
{
    manager = new ChartManager(MAX_CHANNEL_SIZE, owner);
    pages = new QStackedWidget;

    const ViewType types[5] = {
        View_Waveform,
        View_Spectrum,
        View_WaveformSpectrum,
        View_XY,
        View_QuadGrid
    };
    for (int i = 0; i < 5; ++i) {
        const int view = manager->createView(types[i]);
        pages->addWidget(manager->getViewWidget(view));
    }

    for (int channel = 0; channel < MAX_CHANNEL_SIZE; ++channel)
        manager->attachChannel(View_Waveform, channel);

    dialog = new ChartDialog;
    dialog->connectManager(manager, MAX_CHANNEL_SIZE);

    QObject::connect(dialog, &ChartDialog::viewChanged, owner,
                     [this](int index) {
                         currentView = index;
                         emit owner->viewChanged(index);
                     });
    QObject::connect(manager, &ChartManager::viewModeChanged, owner,
                     [this](int index, bool autoFollow) {
                         if (index == currentView)
                             emit owner->viewModeChanged(index, autoFollow);
                     });
    QObject::connect(manager, &ChartManager::exportFinished, owner,
                     &IChartWorkspace::exportFinished);

    const QString path = ChartDialog::defaultConfigPath();
    if (QFileInfo::exists(path)) {
        QString error;
        if (!dialog->loadConfig(path, &error))
            qWarning("Chart config load failed: %s", qPrintable(error));
    }
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, owner, [this]() {
        QString error;
        if (!dialog->saveConfig(ChartDialog::defaultConfigPath(), &error))
            qWarning("Chart config save failed: %s", qPrintable(error));
    });

    manager->setPeriod(100);
    manager->start();
}

ChartWorkspace::ChartWorkspace(DataHub *dataHub, QObject *parent)
    : IChartWorkspace(parent), pimpl(new Private(this))
{
    pimpl->build();

    if (dataHub) {
        connect(dataHub, &DataHub::channelDataReady, this,
                [this](const QList<ChannelData> &data) {
                    pimpl->manager->addData(data);
                });
        connect(dataHub, &DataHub::channelActualChanged,
                pimpl->dialog, &ChartDialog::do_channelValues);
    }
}

ChartWorkspace::~ChartWorkspace()
{
    pimpl->manager->stop();
    delete pimpl->dialog;
    delete pimpl;
}

QWidget *ChartWorkspace::widget() const              { return pimpl->pages; }
int ChartWorkspace::currentView() const              { return pimpl->currentView; }
void ChartWorkspace::setCurrentView(int viewIndex)
{
    if (viewIndex < 0 || viewIndex >= pimpl->pages->count())
        return;
    pimpl->pages->setCurrentIndex(viewIndex);
    if (pimpl->currentView != viewIndex) {
        pimpl->currentView = viewIndex;
        emit viewChanged(viewIndex);
        emit viewModeChanged(
            viewIndex, pimpl->manager->autoFollow(viewIndex));
    }
}
bool ChartWorkspace::currentViewAutoFollow() const
{
    return pimpl->manager->autoFollow(pimpl->currentView);
}
void ChartWorkspace::setCurrentViewAutoFollow(bool enabled)
{
    pimpl->manager->setAutoFollow(pimpl->currentView, enabled);
    pimpl->manager->setAutoScaleY(pimpl->currentView, enabled);
}
void ChartWorkspace::showController()                { pimpl->dialog->show(); }
void ChartWorkspace::exportData(const QString &fileName, double durationSeconds)
{ pimpl->manager->exportData(fileName, durationSeconds); }
void ChartWorkspace::clearShow()                     { pimpl->manager->clearShow(); }
void ChartWorkspace::stopShow()                      { pimpl->manager->stopShow(); }
