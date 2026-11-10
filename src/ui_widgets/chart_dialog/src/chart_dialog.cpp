#include "chart_dialog.h"
#include "channel_list_widget.h"
#include "chart_manager.h"
#include "ui_chart_dialog.h"

#include <cmath>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSignalBlocker>

// 默认曲线配色：与模块 chart_def.h 目标/实际色一致，循环分配
static const QList<QColor> kDefaultColors = {
    Qt::red, QColor(255, 128, 0), Qt::magenta, Qt::blue, Qt::darkBlue,
    Qt::green, Qt::yellow, Qt::darkGreen, Qt::cyan, Qt::darkYellow,
    QColor(128, 0, 128), QColor(255, 192, 203), QColor(139, 69, 19),
    QColor(128, 128, 0), QColor(75, 0, 130), QColor(144, 238, 144),
    QColor(255, 165, 0), QColor(138, 43, 226), QColor(135, 206, 235),
    QColor(255, 127, 80)
};

static const double kRangeSeconds[] = {
    5.0, 10.0, 30.0, 60.0, 120.0, 300.0, 900.0, 1800.0
};

// ============================================================
// 私有实现（Pimpl）：UI 与通道状态收敛于此
// ============================================================
class ChartDialog::Private
{
public:
    explicit Private(ChartDialog *dialog) : dialog(dialog) {}

    void setup();                       // UI 创建 + 通道列表信号接线
    void connectManager(ChartManager *manager, int channelCount);
    void applyChannelMapping();         // 按当前可见通道重映射四类特殊视图
    // UI控件操作
    void onChannelValues(const QList<double> &values);
    void onChannelName(int channel, const QString &name);
    void onChannelColor(int channel, const QColor &color);
    void onChannelVisible(int channel, bool visible);
    void onViewChanged(int index);
    void onTimeChanged(int index);
    void onColorChanged(int index);
    void onRangeChanged(int index);
    void onClearShow();
    void onStopShow();
    bool saveConfig(const QString &filePath, QString *error) const;
    bool loadConfig(const QString &filePath, QString *error);

    ChartDialog     *dialog = nullptr;
    Ui::ChartDialog *ui = nullptr;
    ChartManager    *m_manager = nullptr;
    int             m_channelCount = 0;
};

void ChartDialog::Private::setup()
{
    ui = new Ui::ChartDialog;
    ui->setupUi(dialog);
    connect(ui->comboView, QOverload<int>::of(&QComboBox::currentIndexChanged),
            dialog, [this](int index) { onViewChanged(index); });

    // 通道列表 -> 图表管理器（lambda 以 dialog 为接收上下文，随控件销毁自动断开）
    connect(ui->channelList, &ChannelListWidget::nameEdited,     dialog,
            [this](int channel, const QString &name) { onChannelName(channel, name); });
    connect(ui->channelList, &ChannelListWidget::colorPicked,    dialog,
            [this](int channel, const QColor &color) { onChannelColor(channel, color); });
    connect(ui->channelList, &ChannelListWidget::visibleToggled, dialog,
            [this](int channel, bool visible)        { onChannelVisible(channel, visible); });
}

void ChartDialog::Private::connectManager(ChartManager *manager, int channelCount)
{
    if (!manager) return;
    m_manager = manager;
    m_channelCount = channelCount;

    // 动态生成通道行：颜色 + 通道名 + 实际值（"-"占位）+ 可见性
    ui->channelList->clearChannels();
    for (int ch = 0; ch < m_channelCount; ++ch) {
        const QColor color = kDefaultColors[ch % kDefaultColors.size()];
        const bool visible = (ch < 2);                      // 默认只显示 CH0-CH1
        m_manager->setChannelColor(ch, color);              // 曲线颜色与列表一致
        m_manager->setChannelVisible(ch, visible);          // 默认可见性与曲线同步
        ui->channelList->addChannel(ch, QString("CH%1").arg(ch), color, visible);
    }

    applyChannelMapping();                                  // 首轮映射：四类特殊视图与初始勾选状态对齐
}

void ChartDialog::Private::onChannelValues(const QList<double> &values)
{   // 中转站节流广播：刷新各通道实际值（NaN = 无数据）
    const int n = qMin(m_channelCount, values.size());
    for (int ch = 0; ch < n; ++ch)
        ui->channelList->setChannelValue(ch, values[ch], !std::isnan(values[ch]));
}

void ChartDialog::Private::onChannelName(int channel, const QString &name)
{
    if (!m_manager) return;
    m_manager->setChannelName(channel, name);
}

void ChartDialog::Private::onChannelColor(int channel, const QColor &color)
{
    if (!m_manager) return;
    m_manager->setChannelColor(channel, color);
}

void ChartDialog::Private::onChannelVisible(int channel, bool visible)
{
    if (!m_manager) return;
    m_manager->setChannelVisible(channel, visible);
    applyChannelMapping();                                  // 可见性变化：重映射特殊视图，不切页
}

void ChartDialog::Private::applyChannelMapping()
{
    if (!m_manager) return;

    // 可见通道按通道号升序，特殊视图各取前 N 个：频谱/波形+频谱 取 1，XY 取 2，四宫格取 4
    QList<int> visible;
    for (int ch = 0; ch < m_channelCount; ++ch) {
        if (ui->channelList->isChannelVisible(ch))
            visible.append(ch);
    }

    QList<int> one, two, four;
    if (!visible.isEmpty())
        one.append(visible.at(0));
    for (int i = 0; i < visible.size() && i < 2; ++i)
        two.append(visible.at(i));
    for (int i = 0; i < visible.size() && i < 4; ++i)
        four.append(visible.at(i));

    m_manager->setViewChannels(View_Spectrum,         one);
    m_manager->setViewChannels(View_WaveformSpectrum, one);
    m_manager->setViewChannels(View_XY,               two);
    m_manager->setViewChannels(View_QuadGrid,         four);
}

void ChartDialog::Private::onViewChanged(int index)
{
    if (index < 0)  return;

    if (m_manager) {                                       // 时间/背景设置作用于当前视图
        m_manager->setAbsTime(index,   ui->comboTime->currentIndex() != 0);
        m_manager->setBackColor(index, ui->comboColor->currentIndex());
    }
    applyChannelMapping();                                 // 重映射由本对话框直接完成
    emit dialog->viewChanged(index);                       // MainWindow 只负责切页
}

void ChartDialog::Private::onTimeChanged(int index)
{
    if (!m_manager) return;
    m_manager->setAbsTime(ui->comboView->currentIndex(), index != 0);
}

void ChartDialog::Private::onColorChanged(int index)
{
    if (!m_manager) return;
    m_manager->setBackColor(ui->comboView->currentIndex(), index);
}

void ChartDialog::Private::onRangeChanged(int index)
{
    if (!m_manager) return;
    if (index < 0 || index >= int(sizeof(kRangeSeconds) / sizeof(kRangeSeconds[0]))) return;
    m_manager->setWindowLen(kRangeSeconds[index]);
}

void ChartDialog::Private::onClearShow()
{
    if (!m_manager) return;
    m_manager->clearShow();
}

void ChartDialog::Private::onStopShow()
{
    if (!m_manager) return;
    m_manager->stopShow();
    for (int ch = 0; ch < m_channelCount; ++ch)
        ui->channelList->setChannelVisible(ch, false);
}

bool ChartDialog::Private::saveConfig(const QString &filePath, QString *error) const
{
    if (!ui || !m_manager) {
        if (error)
            *error = QStringLiteral("图表控制器尚未初始化");
        return false;
    }

    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 2);
    root.insert(QStringLiteral("viewType"), ui->comboView->currentIndex());
    root.insert(QStringLiteral("timeMode"), ui->comboTime->currentIndex());
    root.insert(QStringLiteral("background"), ui->comboColor->currentIndex());
    root.insert(QStringLiteral("rangeIndex"), ui->comboRange->currentIndex());

    QJsonArray channels;
    for (int ch = 0; ch < m_channelCount; ++ch) {
        QJsonObject item;
        item.insert(QStringLiteral("index"), ch);
        item.insert(QStringLiteral("name"), ui->channelList->channelName(ch));
        item.insert(QStringLiteral("color"),
                    ui->channelList->channelColor(ch).name(QColor::HexArgb));
        item.insert(QStringLiteral("visible"),
                    ui->channelList->isChannelVisible(ch));
        channels.append(item);
    }
    root.insert(QStringLiteral("channels"), channels);
    QJsonArray viewSettings;
    for (int view = 0; view < ui->comboView->count(); ++view) {
        QJsonObject item;
        item.insert(QStringLiteral("index"), view);
        item.insert(QStringLiteral("autoScaleY"),
                    m_manager->autoScaleY(view));
        viewSettings.append(item);
    }
    root.insert(QStringLiteral("viewSettings"), viewSettings);

    const QFileInfo info(filePath);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error)
            *error = QStringLiteral("无法创建配置目录：%1").arg(info.absolutePath());
        return false;
    }

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

bool ChartDialog::Private::loadConfig(const QString &filePath, QString *error)
{
    if (!ui || !m_manager) {
        if (error)
            *error = QStringLiteral("图表控制器尚未初始化");
        return false;
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        if (error)
            *error = QStringLiteral("图表配置 JSON 无效：%1")
                         .arg(parseError.errorString());
        return false;
    }

    const QJsonObject root = document.object();
    auto boundedIndex = [](const QJsonValue &value, int count) {
        const int index = value.toInt(-1);
        return index >= 0 && index < count ? index : -1;
    };

    int viewIndex = boundedIndex(root.value(QStringLiteral("viewType")),
                                 ui->comboView->count());
    int timeIndex = boundedIndex(root.value(QStringLiteral("timeMode")),
                                 ui->comboTime->count());
    int colorIndex = boundedIndex(root.value(QStringLiteral("background")),
                                  ui->comboColor->count());
    int rangeIndex = boundedIndex(root.value(QStringLiteral("rangeIndex")),
                                  ui->comboRange->count());
    if (viewIndex < 0)  viewIndex = ui->comboView->currentIndex();
    if (timeIndex < 0)  timeIndex = ui->comboTime->currentIndex();
    if (colorIndex < 0) colorIndex = ui->comboColor->currentIndex();
    if (rangeIndex < 0) rangeIndex = ui->comboRange->currentIndex();

    for (const QJsonValue &value :
         root.value(QStringLiteral("channels")).toArray()) {
        const QJsonObject channelObject = value.toObject();
        const int channel = channelObject.value(QStringLiteral("index")).toInt(-1);
        if (channel < 0 || channel >= m_channelCount)
            continue;

        if (channelObject.contains(QStringLiteral("name"))) {
            ui->channelList->setChannelName(
                channel, channelObject.value(QStringLiteral("name")).toString());
        }
        const QColor color(
            channelObject.value(QStringLiteral("color")).toString());
        if (color.isValid())
            ui->channelList->setChannelColor(channel, color);
        if (channelObject.contains(QStringLiteral("visible"))) {
            ui->channelList->setChannelVisible(
                channel, channelObject.value(QStringLiteral("visible")).toBool());
        }
    }

    for (const QJsonValue &value :
         root.value(QStringLiteral("viewSettings")).toArray()) {
        const QJsonObject item = value.toObject();
        const int view = item.value(QStringLiteral("index")).toInt(-1);
        if (view >= 0 && view < ui->comboView->count()) {
            m_manager->setAutoScaleY(
                view, item.value(QStringLiteral("autoScaleY")).toBool(true));
        }
    }

    {
        const QSignalBlocker blockView(ui->comboView);
        const QSignalBlocker blockTime(ui->comboTime);
        const QSignalBlocker blockColor(ui->comboColor);
        const QSignalBlocker blockRange(ui->comboRange);
        ui->comboView->setCurrentIndex(viewIndex);
        ui->comboTime->setCurrentIndex(timeIndex);
        ui->comboColor->setCurrentIndex(colorIndex);
        ui->comboRange->setCurrentIndex(rangeIndex);
    }

    for (int ch = 0; ch < m_channelCount; ++ch) {
        m_manager->setChannelName(ch, ui->channelList->channelName(ch));
        m_manager->setChannelColor(ch, ui->channelList->channelColor(ch));
        m_manager->setChannelVisible(ch, ui->channelList->isChannelVisible(ch));
    }
    applyChannelMapping();
    m_manager->setAbsTime(viewIndex, timeIndex != 0);
    m_manager->setBackColor(viewIndex, colorIndex);
    m_manager->setWindowLen(kRangeSeconds[rangeIndex]);
    emit dialog->viewChanged(viewIndex);
    return true;
}

// ============================================================
// 公共接口：委托给私有实现
// ============================================================
ChartDialog::ChartDialog(QWidget *parent) : QDialog(parent), pimpl(new Private(this)) { pimpl->setup(); }
ChartDialog::~ChartDialog()                                      { delete pimpl; }
void ChartDialog::connectManager(ChartManager *manager, int channelCount) { pimpl->connectManager(manager, channelCount); }
QString ChartDialog::defaultConfigPath()
{
    return QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("config/chart_dialog.json"));
}
bool ChartDialog::saveConfig(const QString &filePath, QString *error) const
{
    return pimpl->saveConfig(filePath, error);
}
bool ChartDialog::loadConfig(const QString &filePath, QString *error)
{
    return pimpl->loadConfig(filePath, error);
}
void ChartDialog::do_channelValues(const QList<double> &values)  { pimpl->onChannelValues(values); }
void ChartDialog::on_comboTime_currentIndexChanged(int index)    { pimpl->onTimeChanged(index); }
void ChartDialog::on_comboColor_currentIndexChanged(int index)   { pimpl->onColorChanged(index); }
void ChartDialog::on_comboRange_currentIndexChanged(int index)   { pimpl->onRangeChanged(index); }
void ChartDialog::on_btnClearShow_clicked()                      { pimpl->onClearShow(); }
void ChartDialog::on_btnStopShow_clicked()                       { pimpl->onStopShow(); }
