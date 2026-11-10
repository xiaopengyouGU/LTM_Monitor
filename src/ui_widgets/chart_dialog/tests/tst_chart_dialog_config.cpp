#include "channel_list_widget.h"
#include "chart_dialog.h"
#include "chart_manager.h"

#include <QApplication>
#include <QComboBox>
#include <QFileInfo>
#include <QTemporaryDir>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QTemporaryDir tempDir;
    if (!tempDir.isValid())
        return 1;
    const QString configPath =
        tempDir.filePath(QStringLiteral("config/chart_dialog.json"));

    ChartManager manager(4);
    const ViewType viewTypes[] = {
        View_Waveform, View_Spectrum, View_WaveformSpectrum,
        View_XY, View_QuadGrid
    };
    for (ViewType type : viewTypes)
        manager.createView(type);
    ChartDialog dialog;
    dialog.connectManager(&manager, 4);

    auto *channels = dialog.findChild<ChannelListWidget *>(
        QStringLiteral("channelList"));
    auto *view = dialog.findChild<QComboBox *>(QStringLiteral("comboView"));
    auto *time = dialog.findChild<QComboBox *>(QStringLiteral("comboTime"));
    auto *color = dialog.findChild<QComboBox *>(QStringLiteral("comboColor"));
    auto *range = dialog.findChild<QComboBox *>(QStringLiteral("comboRange"));
    if (!channels || !view || !time || !color || !range)
        return 2;

    channels->setChannelName(0, QStringLiteral("速度"));
    channels->setChannelColor(0, QColor(QStringLiteral("#123456")));
    channels->setChannelVisible(0, false);
    channels->setChannelName(1, QStringLiteral("电流"));
    channels->setChannelVisible(1, true);
    view->setCurrentIndex(3);
    time->setCurrentIndex(1);
    color->setCurrentIndex(1);
    range->setCurrentIndex(4);
    manager.setAutoScaleY(3, false);

    if (!dialog.saveConfig(configPath) || !QFileInfo::exists(configPath))
        return 3;

    channels->setChannelName(0, QStringLiteral("changed"));
    channels->setChannelColor(0, Qt::red);
    channels->setChannelVisible(0, true);
    view->setCurrentIndex(0);
    time->setCurrentIndex(0);
    color->setCurrentIndex(0);
    range->setCurrentIndex(0);
    manager.setAutoScaleY(3, true);

    int restoredView = -1;
    QObject::connect(&dialog, &ChartDialog::viewChanged, &app,
                     [&](int index) { restoredView = index; });
    if (!dialog.loadConfig(configPath))
        return 4;

    if (channels->channelName(0) != QStringLiteral("速度")
        || channels->channelColor(0).name() != QStringLiteral("#123456")
        || channels->isChannelVisible(0)
        || !channels->isChannelVisible(1)
        || view->currentIndex() != 3
        || time->currentIndex() != 1
        || color->currentIndex() != 1
        || range->currentIndex() != 4
        || manager.autoScaleY(3)
        || !manager.autoScaleY(0)
        || restoredView != 3) {
        return 5;
    }
    return 0;
}
