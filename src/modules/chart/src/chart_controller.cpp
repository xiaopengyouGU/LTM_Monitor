#include "chart_controller.h"
#include "qcustomplot.h"
#include "spectrum_metrics.h"
#include <QMenu>
#include <QMouseEvent>
#include <QFontDatabase>
#include <QStringList>
#include <cmath>
#include <limits>

// rangeChanged 有重载（单参/双参），统一强转单参版
using RangeChangedSig = void (QCPAxis::*)(const QCPRange&);
namespace
{
    // 主刻度保持 QCustomPlot 自动策略；只限制次刻度数量，避免小刻度过密。
    // 上限 1：两格次刻度在小屏上很难分辨，一格（主刻度中点）观感最好。
    class SparseSubTickTicker : public QCPAxisTicker
    {
    protected:
        int getSubTickCount(double tickStep) override
        {
            return qMin(1, QCPAxisTicker::getSubTickCount(tickStep));
        }
    };

    void applySparseSubTicks(QCPAxis *axis)
    {
        if (axis)
            axis->setTicker(QSharedPointer<QCPAxisTicker>(new SparseSubTickTicker));
    }
}

// ChartController：渲染层适配器。
// QCustomPlot 仅在本文件中可见，头文件对外只暴露 QWidget*，换渲染引擎只动本文件。
// 与 ChartManager 同款结构：Public 接口只做薄委托，真实逻辑全部在 Private 中。
class ChartController::Private {
public:
    explicit Private(ChartController *owner, QWidget *parent);
    ~Private();

    QWidget* getWidget() const;
    void setViewType(ViewType type);
    void clear();
    void clearData();
    void updateData(int channel, const QList<double>& x, const QList<double>& y);
    void updateSpectrum(const QList<double>& freq, const QList<double>& mag);
    void setXYData(const QList<double>& xValues, const QList<double>& yValues);
    void beginDataBatch();
    void endDataBatch();
    void addChannel(int channel, const QString& name = QString(), const QColor& color = Qt::red);
    void removeChannel(int channel);
    void setChannelVisible(int channel, bool visible);
    void setViewVisible(bool visible);
    void rescaleYToWindow();
    void rescaleGraphY(QCPGraph *graph);
    void setChannelName(int channel, const QString& name);
    void setChannelColor(int channel, const QColor& color);
    void setChannels(const QList<int>& channels);
    void setXYChannels(const QList<int>& channels);
    void setXRange(double min, double max);
    void setYRange(double min, double max);
    void setXAxisTitle(const QString& title);
    void setYAxisTitle(const QString& title);
    void setBackColor(const QColor& color);
    void setViewRange(double min, double max);
    void setAbsTime(bool enabled);
    void setAutoFollow(bool enabled);
    void setAutoScaleY(bool enabled);
    void resetAutoMode();
    void setMeasurementEnabled(bool enabled);
    ViewType viewType() const;
    QList<int> channels() const;
    bool absTime() const;
    bool autoFollow() const;
    bool autoScaleY() const;
    bool measurementEnabled() const;
    bool updatesPaused() const;
    QPair<double,double> viewRange() const;
    QPair<double,double> viewYRange() const;
    void setInteraction(bool drag, bool zoom);
    void setRangeDragAxes(bool x, bool y);
    void setRangeZoomFactor(double xFactor, double yFactor);
    void replot();
    void replotQueued();

private:
    struct MeasurementGraph {
        QCPGraph *graph = nullptr;
        QCPItemTracer *first = nullptr;
        QCPItemTracer *second = nullptr;
    };

    struct MeasurementState {
        bool enabled = false;
        QCPAxisRect *rect = nullptr;
        QCPItemStraightLine *lines[2] = {nullptr, nullptr};
        QCPItemText *text = nullptr;
        int draggingLine = -1;
        QList<MeasurementGraph> graphs;
        QCP::Interactions interactionsBefore;
    };

    // 内部工具：图例同步 / 窗口极值扫描 / 自适应范围（10% 余量 + 5% 迟滞）
    void applyVisible(QCPAbstractPlottable *item, bool visible, QCPLegend *legend = nullptr);
    bool scanWindow(const QCPGraph *graph, double xLow, double xHigh, double &yMin, double &yMax) const;
    bool rangeDiffers(const QCPAxis *axis, double newMin, double newMax) const;
    bool applyAutoRange(QCPAxis *axis, double vMin, double vMax);
    void wireXAxis(QCPAxis *axis);
    void wireYAxis(QCPAxis *axis);
    void rescaleAllY();
    void rescaleSpectrumY();
    void createSpectrumBars(QCPAxisRect *rect);
    void createSpectrumGuides(QCPAxisRect *rect);
    double updateSpectrumOverlay(const QList<double>& freq, const QList<double>& mag);
    void syncSpectrumOverlayVisibility();
    QCPAxisRect *measurementRectAt(const QPoint &position) const;
    void startMeasurement(QCPAxisRect *rect);
    void stopMeasurement();
    void clearMeasurementItems();
    void refreshMeasurement();

    ChartController *m_owner = nullptr;
    QCustomPlot* plot = nullptr;
    ViewType     type = View_Waveform;
    QHash<int, QCPGraph*> graphs;          // 通道号 -> 波形曲线
    QCPGraph*    spectrumGraph = nullptr;  // 频谱曲线（WaveformSpectrum 下半区）
    QCPBars*     spectrumHarmonics = nullptr;   // 基频与高次谐波柱
    QCPItemText* spectrumMetrics = nullptr;     // 基频/THD（图例下方）
    QCPCurve*    xyCurve  = nullptr;       // XY 参数曲线（李萨如）
    QList<QCPAxisRect*> quadRects;         // 四宫格：2x2 轴矩形
    QList<QCPGraph*>    quadGraphs;        // 四宫格：每个面板一条曲线
    QList<QCPLegend*>   quadLegends;       // 四宫格：每个面板独立图例
    QCPAxisRect* specRect = nullptr;       // 频谱轴矩形
    QList<int>   xyChannels;               // XY：前两个 = A(X)、B(Y)
    QList<int>   m_channels;               // 视图绑定的通道列表（单一数据源，含 XY/频谱）
    QHash<int,bool> m_visible;             // 通道可见性缓存（波形/频谱/XY 共用）
    bool         m_absTime = false;        // true=绝对时间，false=相对时间
    bool         m_autoFollow = true;      // 自动跟随最新（用户拖拽/设范围后置 false）
    bool         m_spectrumAutoFollow = true;
    bool         m_autoScaleY = true;      // Y 轴自动缩放（独立于 X 跟随）
    bool         m_dataBatching = false;   // true=多通道数据正在批量写入
    bool         m_updatingAxes = false;   // 程序化改轴范围时屏蔽用户交互判定
    QPair<double,double> m_viewRange = {0.0, 0.0};   // 视图显示范围（手动模式时有效）
    bool         m_fullReplotPending = true;         // true=需要整图重绘（首帧/轴范围/外观/布局变化）
    bool         m_spectrumMetricsValid = false;
    MeasurementState m_measurement;
};

// ============================================================
// Private：真实逻辑
// ============================================================
ChartController::Private::Private(ChartController *owner, QWidget *parent) : m_owner(owner)
{
    plot = new QCustomPlot(parent);
    // 实时曲线关抗锯齿：折线光栅化开销大降；文字/网格仍走各自的 AA 提示
    plot->setNotAntialiasedElements(QCP::aePlottables);
    // 图例一律显式挂载：关闭 QCustomPlot 默认的“新建 plottable 自动进图例”，
    // 否则四宫格每个面板的曲线都会被自动塞进默认图例（它挂在左上轴矩形上）。
    plot->setAutoAddPlottableToLegend(false);
    // =====================================================================
    // ★★★ 关键性能修复：实时刷新卡顿的根因就在这行，动它之前务必先读下面说明 ★★★
    // ---------------------------------------------------------------------
    // QCustomPlot 默认用 QPainter::drawPolyline 画曲线。Qt6 在 Windows 上对
    // "非抗锯齿 + 线宽>1" 的折线光栅化存在病态慢路径：本项目实测仅 3816 点、
    // 882x520 视口，单帧重绘就要 ~870ms（表现为"曲线波动越大越卡"）。
    //
    // phFastPolylines 让 QCustomPlot 改用逐段 QPainter::drawLine 绘制折线，
    // 单帧重绘从 ~870ms 降到 ~10ms（约 87 倍）。代价只是折线端点/线帽的
    // 抗锯齿细节略降，实时滚动场景完全无感。
    //
    // 警告：这行不要删、不要挪、不要"顺手优化"成其它写法（如改回 drawPolyline
    // 或移除曲线线宽），否则实时刷新卡顿会立刻复现。
    // =====================================================================
    plot->setPlottingHint(QCP::phFastPolylines);
    applySparseSubTicks(plot->xAxis);
    applySparseSubTicks(plot->yAxis);

    // 鼠标移动：上报坐标（高频，调用方自行节流）
    connect(plot, &QCustomPlot::mouseMove, owner, [this](QMouseEvent *e) {
        if (m_measurement.enabled && m_measurement.draggingLine >= 0
            && m_measurement.rect) {
            QCPAxis *axis = m_measurement.rect->axis(QCPAxis::atBottom);
            const double x = axis->pixelToCoord(e->pos().x());
            QCPItemStraightLine *line =
                m_measurement.lines[m_measurement.draggingLine];
            line->point1->setCoords(x, line->point1->coords().y());
            line->point2->setCoords(x, line->point2->coords().y());
            refreshMeasurement();
        }
        QCPAxis *x = plot->xAxis;
        QCPAxis *y = plot->yAxis;
        emit m_owner->mouseMove(x->pixelToCoord(e->pos().x()), y->pixelToCoord(e->pos().y()));
    });
    connect(plot, &QCustomPlot::mousePress, owner, [this](QMouseEvent *event) {
        if (!m_measurement.enabled || !m_measurement.rect
            || event->button() != Qt::LeftButton) {
            return;
        }
        QCPAxis *axis = m_measurement.rect->axis(QCPAxis::atBottom);
        m_measurement.draggingLine = -1;
        int nearestDistance = 9;
        for (int i = 0; i < 2; ++i) {
            QCPItemStraightLine *line = m_measurement.lines[i];
            if (!line)  continue;
            const int distance = qAbs(
                axis->coordToPixel(line->point1->coords().x())
                - event->pos().x());
            if (distance < nearestDistance) {
                nearestDistance = distance;
                m_measurement.draggingLine = i;
            }
        }
        if (m_measurement.draggingLine >= 0)
            plot->setCursor(Qt::SizeHorCursor);
    });
    connect(plot, &QCustomPlot::mouseRelease, owner,
            [this](QMouseEvent *) {
        m_measurement.draggingLine = -1;
        if (m_measurement.enabled)
            plot->unsetCursor();
    });
    wireXAxis(plot->xAxis);
    wireYAxis(plot->yAxis);

    connect(plot, &QCustomPlot::mouseDoubleClick, owner,
            [this](QMouseEvent *) { resetAutoMode(); });
    plot->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(plot, &QWidget::customContextMenuRequested, owner,
            [this](const QPoint &position) {
        QMenu menu(plot);
        QAction *autoScaleY = menu.addAction(QStringLiteral("Y轴自动缩放"));
        autoScaleY->setCheckable(true);
        autoScaleY->setChecked(m_autoScaleY);
        menu.addSeparator();
        QAction *measure = menu.addAction(QStringLiteral("测量"));
        measure->setCheckable(true);
        measure->setChecked(m_measurement.enabled);
        QAction *selected = menu.exec(plot->mapToGlobal(position));
        if (selected == autoScaleY) {
            setAutoScaleY(!m_autoScaleY);
        } else if (selected == measure) {
            if (m_measurement.enabled)
                stopMeasurement();
            else
                startMeasurement(measurementRectAt(position));
        }
    });
}

ChartController::Private::~Private() = default;

void ChartController::Private::wireXAxis(QCPAxis *axis)
{
    if (!axis)
        return;
    connect(axis, static_cast<RangeChangedSig>(&QCPAxis::rangeChanged),
            m_owner, [this, axis](const QCPRange &range) {
        if (m_updatingAxes)
            return;
        const bool spectrumAxis =
            (type == View_Spectrum && axis == plot->xAxis)
            || (specRect && axis == specRect->axis(QCPAxis::atBottom));
        if (spectrumAxis) {
            const bool wasAuto = m_spectrumAutoFollow;
            m_spectrumAutoFollow = false;
            emit m_owner->rangeChanged(range.lower, range.upper);
            if (wasAuto)
                emit m_owner->autoFollowChanged(false);
            return;
        }
        m_viewRange = QPair<double, double>(range.lower, range.upper);
        const bool wasAuto = m_autoFollow;
        m_autoFollow = false;
        emit m_owner->rangeChanged(range.lower, range.upper);
        if (wasAuto)
            emit m_owner->autoFollowChanged(false);
    });
}

void ChartController::Private::wireYAxis(QCPAxis *axis)
{
    if (!axis)
        return;
    connect(axis, static_cast<RangeChangedSig>(&QCPAxis::rangeChanged),
            m_owner, [this](const QCPRange &) {
        if (m_updatingAxes || !m_autoScaleY)
            return;
        m_autoScaleY = false;
        emit m_owner->autoScaleYChanged(false);
    });
}

void ChartController::Private::createSpectrumBars(QCPAxisRect *rect)
{
    QCPAxis *keyAxis = rect->axis(QCPAxis::atBottom);
    QCPAxis *valueAxis = rect->axis(QCPAxis::atLeft);

    spectrumHarmonics = new QCPBars(keyAxis, valueAxis);
    spectrumHarmonics->setName(QStringLiteral("谐波"));
    spectrumHarmonics->setPen(QPen(QColor(41, 128, 185), 1));
    spectrumHarmonics->setBrush(QColor(52, 152, 219, 120));
    spectrumHarmonics->setAntialiased(false);
    spectrumHarmonics->setVisible(false);
}

void ChartController::Private::createSpectrumGuides(QCPAxisRect *rect)
{
    QCPAxis *keyAxis = rect->axis(QCPAxis::atBottom);
    QCPAxis *valueAxis = rect->axis(QCPAxis::atLeft);
    spectrumMetrics = new QCPItemText(plot);
    spectrumMetrics->setClipToAxisRect(true);
    spectrumMetrics->setClipAxisRect(rect);
    spectrumMetrics->position->setType(QCPItemPosition::ptAxisRectRatio);
    spectrumMetrics->position->setAxisRect(rect);
    spectrumMetrics->position->setCoords(0.98, 0.16);
    spectrumMetrics->setPositionAlignment(Qt::AlignTop | Qt::AlignRight);
    spectrumMetrics->setPadding(QMargins(6, 4, 6, 4));
    spectrumMetrics->setBrush(QColor(255, 255, 255, 220));
    spectrumMetrics->setPen(QPen(QColor(180, 180, 180)));
    QFont metricsFont =
        QFontDatabase::systemFont(QFontDatabase::FixedFont);
    metricsFont.setPointSizeF(
        qMax(7.5, plot->font().pointSizeF() - 1.0));
    spectrumMetrics->setFont(metricsFont);
    spectrumMetrics->setSelectable(false);
    spectrumMetrics->setVisible(false);

}

QWidget* ChartController::Private::getWidget() const
{
    return plot;
}

// 切换视图类型：曲线全部重建，通道绑定清空（调用方需重新 setChannels）
void ChartController::Private::setViewType(ViewType type)
{
    clear();
    this->type = type;
    m_spectrumAutoFollow = true;
    // 图例可见性：四宫格用每面板独立图例，XY 用轴标题标注，两者都不显示默认图例
    if (plot->legend)
        plot->legend->setVisible(type == View_Waveform || type == View_WaveformSpectrum || type == View_Spectrum);
    m_fullReplotPending = true;            // 结构重建：下一帧整图重绘

    // 频谱下半区：需要时在默认轴矩形（波形区）下方插入一行
    if (type == View_WaveformSpectrum) {
        specRect = new QCPAxisRect(plot);
        plot->plotLayout()->insertRow(1);
        plot->plotLayout()->addElement(1, 0, specRect);
        plot->xAxis->setLabel(QString("时间 [s]"));
        plot->yAxis->setLabel(QString("数值"));
        specRect->axis(QCPAxis::atBottom)->setLabel(QString("频率 [Hz]"));
        specRect->axis(QCPAxis::atLeft)->setLabel(QString("幅值"));
        applySparseSubTicks(specRect->axis(QCPAxis::atBottom));
        applySparseSubTicks(specRect->axis(QCPAxis::atLeft));
        createSpectrumBars(specRect);

        spectrumGraph = plot->addGraph(
            specRect->axis(QCPAxis::atBottom),
            specRect->axis(QCPAxis::atLeft));
        spectrumGraph->setAdaptiveSampling(true);    // 实时重绘按像素抽点，进一步降低绘制量
        spectrumGraph->setPen(QPen(Qt::green, 2));
        spectrumGraph->setName(QString("频谱"));
        if (plot->legend) {
            spectrumGraph->addToLegend();
            spectrumHarmonics->addToLegend();
        }
        createSpectrumGuides(specRect);

        wireXAxis(specRect->axis(QCPAxis::atBottom));
        wireYAxis(specRect->axis(QCPAxis::atLeft));
    } else if (type == View_Spectrum) {
        // 纯频谱：直接在默认轴矩形上画频谱曲线
        createSpectrumBars(plot->axisRect());
        spectrumGraph = plot->addGraph();
        spectrumGraph->setAdaptiveSampling(true);    // 实时重绘按像素抽点，进一步降低绘制量
        spectrumGraph->setPen(QPen(Qt::green, 2));
        spectrumGraph->setName(QString("频谱"));
        plot->xAxis->setLabel(QString("频率 [Hz]"));
        plot->yAxis->setLabel(QString("幅值"));
        if (plot->legend) {
            spectrumGraph->addToLegend();
            spectrumHarmonics->addToLegend();
        }
        createSpectrumGuides(plot->axisRect());
    } else if (type == View_XY) {
        xyCurve = new QCPCurve(plot->xAxis, plot->yAxis); // 参数曲线：X/Y 原始数据
        xyCurve->setPen(QPen(Qt::blue, 2));
        plot->xAxis->setLabel(QString("X轴数值"));
        plot->yAxis->setLabel(QString("Y轴数值"));
    } else if (type == View_QuadGrid) {
        QCPLayoutGrid *layout = plot->plotLayout();
        layout->insertColumn(1);
        layout->insertRow(1);
        layout->setColumnStretchFactor(0, 1.0);
        layout->setColumnStretchFactor(1, 1.0);
        layout->setRowStretchFactor(0, 1.0);
        layout->setRowStretchFactor(1, 1.0);
        layout->setColumnSpacing(4);
        layout->setRowSpacing(4);

        quadRects.clear();
        quadGraphs.clear();
        if (plot->legend)
            plot->legend->setVisible(false);   // 四宫格改用每面板独立图例，默认图例不显示
        for (int row = 0; row < 2; ++row) {
            for (int col = 0; col < 2; ++col) {
                QCPAxisRect *rect = (row == 0 && col == 0) ? plot->axisRect()
                                                            : new QCPAxisRect(plot);
                if (row != 0 || col != 0)
                    layout->addElement(row, col, rect);

                QCPAxis *bx = rect->axis(QCPAxis::atBottom);
                QCPAxis *ly = rect->axis(QCPAxis::atLeft);
                QCPAxis *ty = rect->axis(QCPAxis::atTop);
                if (bx != plot->xAxis)
                    wireXAxis(bx);
                if (ly != plot->yAxis)
                    wireYAxis(ly);
                bx->setLabel(row == 1 ? QString("时间 [s]") : QString());
                ly->setLabel(col == 0 ? QString("数值") : QString());
                applySparseSubTicks(bx);
                applySparseSubTicks(ly);
                ty->setVisible(false);

                QCPLegend *legend = new QCPLegend;
                rect->insetLayout()->addElement(legend, Qt::AlignTop | Qt::AlignRight);
                legend->setLayer(QString("legend"));   // 图例图层：保证画在曲线/坐标轴之上
                legend->setVisible(true);

                QCPGraph *graph = plot->addGraph(bx, ly);
                graph->setAdaptiveSampling(true);
                graph->setPen(QPen(Qt::blue, 2));
                graph->setVisible(false);
                graph->addToLegend(legend);

                quadRects.append(rect);
                quadGraphs.append(graph);
                quadLegends.append(legend);
            }
        }
    } else {
        plot->xAxis->setLabel(QString("时间 [s]"));
        plot->yAxis->setLabel(QString("数值"));
    }
}

void ChartController::Private::clear()
{
    if (m_measurement.enabled) {
        const QSignalBlocker blocker(m_owner);
        setMeasurementEnabled(false);
    }
    // 先删除所有 plottable，再删除 specRect，避免 graph 继续持有已释放的坐标轴。
    // 图例项持有 plottable 指针：先逐个摘掉四宫格图例项，再删曲线，避免悬挂指针
    for (int i = 0; i < quadGraphs.size() && i < quadLegends.size(); ++i)
        quadGraphs.at(i)->removeFromLegend(quadLegends.at(i));
    plot->clearGraphs();
    graphs.clear();
    spectrumGraph = nullptr;
    if (spectrumHarmonics) {
        plot->removePlottable(spectrumHarmonics);
        spectrumHarmonics = nullptr;
    }
    if (spectrumMetrics) {
        plot->removeItem(spectrumMetrics);
        spectrumMetrics = nullptr;
    }
    m_spectrumMetricsValid = false;
    if (xyCurve) {
        plot->removePlottable(xyCurve);
        xyCurve = nullptr;
    }
    if (specRect) {
        plot->plotLayout()->take(specRect);
        delete specRect;
        specRect = nullptr;
    }
    for (QCPAxisRect *rect : quadRects) {
        if (rect && rect != plot->axisRect()) {
            plot->plotLayout()->take(rect);
            delete rect;
        }
    }
    quadRects.clear();
    quadGraphs.clear();
    plot->plotLayout()->simplify();         // 清掉动态插入后留下的空行/空列
    m_channels.clear();
    m_visible.clear();
    xyChannels.clear();
    m_fullReplotPending = true;            // 结构变化：下一帧整图重绘
}

void ChartController::Private::clearData()
{
    // 只清数据不清图形：clearShow 后曲线在下轮刷新自动恢复
    for (QCPGraph *g : qAsConst(graphs))
        g->data()->clear();
    if (spectrumGraph)  spectrumGraph->data()->clear();
    if (spectrumHarmonics) spectrumHarmonics->data()->clear();
    if (spectrumMetrics) spectrumMetrics->setVisible(false);
    if (xyCurve)        xyCurve->data()->clear();
    m_spectrumMetricsValid = false;
}

void ChartController::Private::updateData(int channel, const QList<double>& x, const QList<double>& y)
{
    if (m_measurement.enabled)
        return;
    if (type == View_XY) {
        // XY 由 ChartManager 在整批结果齐备后统一调用 setXYData()。
        return;
    }
    QCPGraph *graph = graphs.value(channel, nullptr);
    if (!graph) return;
    graph->setData(x, y, true);                 // Qt6 中 QList/QVector 同型，直接传入
    if (m_autoScaleY && !m_dataBatching) {
        if (type == View_QuadGrid)
            rescaleGraphY(graph);               // 四宫格：每个面板独立自适应 Y 轴
        else
            rescaleYToWindow();                 // 单波形视图：共享 Y 轴自适应
    }
}

void ChartController::Private::beginDataBatch()
{
    if (!m_measurement.enabled)
        m_dataBatching = true;
}

void ChartController::Private::endDataBatch()
{
    if (!m_dataBatching)
        return;
    m_dataBatching = false;
    if (!m_autoScaleY || m_measurement.enabled)
        return;

    if (type == View_QuadGrid) {
        for (QCPGraph *graph : qAsConst(quadGraphs))
            rescaleGraphY(graph);
    } else if (type == View_Waveform || type == View_WaveformSpectrum) {
        rescaleYToWindow();
    }
}

void ChartController::Private::updateSpectrum(const QList<double>& freq, const QList<double>& mag)
{
    if (!spectrumGraph || m_measurement.enabled) return;
    spectrumGraph->setData(freq, mag, true);
    const double spectrumMaxHz = updateSpectrumOverlay(freq, mag);

    // 频率轴按当前数据自适应；Y 轴采用与波形视图相同的“余量 + 迟滞”策略。
    double maxMag = 0.0;
    for (double value : mag)
        maxMag = qMax(maxMag, value);
    const double yMin = 0.0;
    const double yMax = (maxMag > 0.0) ? (maxMag * 1.1) : 1.0;

    QCPAxis *kx = spectrumGraph->keyAxis();
    QCPAxis *vx = spectrumGraph->valueAxis();
    bool rangeChanged = false;

    kx->blockSignals(true);
    vx->blockSignals(true);

    if (m_spectrumAutoFollow && spectrumMaxHz > 0.0) {
        const QCPRange oldKey = kx->range();
        kx->setRange(0.0, spectrumMaxHz);
        const QCPRange newKey = kx->range();
        rangeChanged = (oldKey.lower != newKey.lower || oldKey.upper != newKey.upper);
    }

    // 迟滞：新的 Y 范围与当前范围差异小于 5% 时不重设，避免频谱上下抖动。
    if (m_autoScaleY && rangeDiffers(vx, yMin, yMax)) {
        vx->setRange(yMin, yMax);
        rangeChanged = true;
    }

    kx->blockSignals(false);
    vx->blockSignals(false);

    if (rangeChanged)
        m_fullReplotPending = true;          // 轴范围变化：整图重绘
}

double ChartController::Private::updateSpectrumOverlay(
    const QList<double>& freq, const QList<double>& mag)
{
    m_spectrumMetricsValid = false;
    if (!spectrumHarmonics || !spectrumMetrics)
        return 0.0;

    const SpectrumHarmonicMetrics metrics =
        analyzeSpectrumHarmonics(freq, mag, 13);
    if (!metrics.valid) {
        spectrumHarmonics->data()->clear();
        spectrumMetrics->setVisible(false);
        return 0.0;
    }

    QVector<double> barFrequencies;
    QVector<double> barAmplitudes;
    barFrequencies.reserve(metrics.frequencies.size());
    barAmplitudes.reserve(metrics.frequencies.size());
    for (int i = 0; i < metrics.frequencies.size(); ++i) {
        const double frequency = metrics.frequencies.at(i);
        const double amplitude = metrics.magnitudes.at(i);
        if (frequency == frequency && amplitude == amplitude) {
            barFrequencies.append(frequency);
            barAmplitudes.append(amplitude);
        }
    }

    const double binWidth = freq.size() > 1
        ? qMax(0.0, freq.at(1) - freq.at(0)) : 0.0;
    spectrumHarmonics->setWidth(
        qMax(metrics.fundamentalHz * 0.12, binWidth * 1.5));
    spectrumHarmonics->setData(barFrequencies, barAmplitudes);
    QStringList metricLines;
    metricLines.append(
        QStringLiteral("基频 %1 Hz    THD %2%")
            .arg(metrics.fundamentalHz, 0, 'f',
                 metrics.fundamentalHz < 100.0 ? 2 : 1)
            .arg(metrics.thdPercent, 0, 'f',
                 metrics.thdPercent < 10.0 ? 2 : 1));
    QString harmonicLine;
    for (int harmonic = 2; harmonic <= 13; ++harmonic) {
        const double percentage = metrics.percentages.value(harmonic - 1, qQNaN());
        const QString label =
            QStringLiteral("H%1").arg(harmonic).leftJustified(3, QLatin1Char(' '));
        const QString value =
            QString::number(percentage == percentage ? percentage : 0.0,
                            'f', 1).rightJustified(5, QLatin1Char(' '));
        harmonicLine += QStringLiteral("%1%2 %3%")
            .arg(harmonicLine.isEmpty() ? QString() : QStringLiteral("  "))
            .arg(label, value);
        if ((harmonic - 2) % 4 == 3) {
            metricLines.append(harmonicLine);
            harmonicLine.clear();
        }
    }
    if (!harmonicLine.isEmpty())
        metricLines.append(harmonicLine);
    spectrumMetrics->setText(
        metricLines.join(QLatin1Char('\n')));
    m_spectrumMetricsValid = true;
    syncSpectrumOverlayVisibility();
    double lastHarmonicHz = metrics.fundamentalHz * 1.5;
    for (int i = 1; i < metrics.frequencies.size(); ++i) {
        const double frequency = metrics.frequencies.at(i);
        if (std::isfinite(frequency))
            lastHarmonicHz = qMax(lastHarmonicHz, frequency);
    }
    return lastHarmonicHz * 1.05;
}

void ChartController::Private::syncSpectrumOverlayVisibility()
{
    const bool channelVisible = m_channels.isEmpty()
        || m_visible.value(m_channels.first(), true);
    const bool visible = m_spectrumMetricsValid && spectrumGraph
        && spectrumGraph->visible() && channelVisible;
    if (spectrumHarmonics)
        spectrumHarmonics->setVisible(visible);
    if (spectrumMetrics)
        spectrumMetrics->setVisible(visible);
}

void ChartController::Private::setXYData(const QList<double>& xValues, const QList<double>& yValues)
{
    if (type != View_XY || !xyCurve || m_measurement.enabled) return;

    // X/Y 就是同一批结果里两个通道的原始数值，直接按下标配对写入。
    // 数据不足时保留上一帧，避免某一批不完整把李萨如曲线清空。
    if (xValues.size() < 2 || yValues.size() < 2) return;
    const int n = qMin(xValues.size(), yValues.size());
    QVector<double> k(n), v(n);
    for (int i = 0; i < n; ++i) {
        k[i] = xValues.at(i);
        v[i] = yValues.at(i);
    }
    QVector<double> t(n);
    for (int i = 0; i < n; ++i) t[i] = i;
    xyCurve->setData(t, k, v);

    double xMin = std::numeric_limits<double>::max();
    double xMax = std::numeric_limits<double>::lowest();
    double yMin = std::numeric_limits<double>::max();
    double yMax = std::numeric_limits<double>::lowest();
    for (int i = 0; i < n; ++i) {
        xMin = qMin(xMin, k.at(i));
        xMax = qMax(xMax, k.at(i));
        yMin = qMin(yMin, v.at(i));
        yMax = qMax(yMax, v.at(i));
    }

    // X/Y 都按当前窗口数据自适应（与波形 Y 轴同一套余量 + 迟滞）；
    // 程序化改范围不触发 rangeChanged（那是用户拖拽入口）
    plot->xAxis->blockSignals(true);
    plot->yAxis->blockSignals(true);
    if (m_autoFollow)
        applyAutoRange(plot->xAxis, xMin, xMax);
    if (m_autoScaleY)
        applyAutoRange(plot->yAxis, yMin, yMax);
    plot->xAxis->blockSignals(false);
    plot->yAxis->blockSignals(false);
}

// 曲线可见性与图例项同步：legend 为空表示挂到默认图例（四宫格用每面板独立图例）
void ChartController::Private::applyVisible(QCPAbstractPlottable *item, bool visible, QCPLegend *legend)
{
    if (!item) return;
    item->setVisible(visible);
    if (!legend) legend = plot->legend;
    if (!legend) return;
    if (visible) item->addToLegend(legend);
    else         item->removeFromLegend(legend);
}

void ChartController::Private::addChannel(int channel, const QString& name, const QColor& color)
{
    if (m_channels.contains(channel))    return;
    m_channels.append(channel);
    const bool visible = m_visible.value(channel, true);
    m_visible.insert(channel, visible);

    // 频谱/XY 视图不建波形曲线（频谱走 spectrumGraph，XY 走 xyCurve）
    if (type != View_Waveform && type != View_WaveformSpectrum) {
        if (type == View_XY) setXYChannels(m_channels);   // XY：A/B 映射跟随通道顺序
        m_fullReplotPending = true;        // 通道绑定变化：下一帧整图重绘
        return;
    }
    QCPGraph *graph = plot->addGraph();  // 默认轴（波形区）
    graph->setAdaptiveSampling(true);                     // 实时重绘按像素抽点，进一步降低绘制量
    graph->setName(name.isEmpty() ? QString("CH%1").arg(channel) : name);
    graph->setPen(QPen(color, 2));                        // 曲线加粗
    applyVisible(graph, visible);
    graphs.insert(channel, graph);
    m_fullReplotPending = true;            // 新增曲线：下一帧整图重绘
}

void ChartController::Private::removeChannel(int channel)
{
    m_channels.removeAll(channel);
    QCPGraph *graph = graphs.take(channel);
    if (graph) plot->removeGraph(graph);
    if (type == View_XY) setXYChannels(m_channels);
    if (m_autoScaleY && !m_measurement.enabled)
        rescaleAllY();
    m_fullReplotPending = true;            // 移除曲线：下一帧整图重绘
}

void ChartController::Private::setChannelVisible(int channel, bool visible)
{
    m_visible.insert(channel, visible);

    // 波形曲线：四宫格用本面板的独立图例，其余视图用默认图例
    QCPGraph *graph = graphs.value(channel, nullptr);
    if (graph) {
        const int idx = (type == View_QuadGrid) ? m_channels.indexOf(channel) : -1;
        applyVisible(graph, visible, quadLegends.value(idx, nullptr));
    }

    // 频谱曲线只对应当前绑定的频谱通道
    if (spectrumGraph && m_channels.contains(channel))
        applyVisible(spectrumGraph, visible);
    if (spectrumGraph && !m_channels.isEmpty()
        && channel == m_channels.first()) {
        if (spectrumHarmonics)
            applyVisible(spectrumHarmonics, visible);
        syncSpectrumOverlayVisibility();
    }

    // XY 曲线只有在 X/Y 两个通道都可见时才显示
    if (xyCurve && xyChannels.contains(channel)) {
        bool allVisible = true;
        for (int ch : xyChannels)
            allVisible = allVisible && m_visible.value(ch, true);
        applyVisible(xyCurve, allVisible);
    }
    if (m_autoScaleY && !m_measurement.enabled)
        rescaleAllY();
    m_fullReplotPending = true;            // 图例/可见性变化：下一帧整图重绘
}

// 扫描曲线在 [xLow, xHigh] 窗口内的 Y 极值；窗口内有点返回 true
bool ChartController::Private::scanWindow(const QCPGraph *graph, double xLow, double xHigh,
                                         double &yMin, double &yMax) const
{
    if (!graph) return false;
    bool have = false;
    const QSharedPointer<QCPGraphDataContainer> data = graph->data();
    for (auto it = data->findBegin(xLow); it != data->constEnd(); ++it) {
        if (it->key > xHigh) break;
        yMin = qMin(yMin, it->value);
        yMax = qMax(yMax, it->value);
        have = true;
    }
    return have;
}

// 迟滞判定：新范围与当前范围差异超过 5% 才认为“范围变了”
bool ChartController::Private::rangeDiffers(const QCPAxis *axis, double newMin, double newMax) const
{
    if (!axis) return false;
    const QCPRange cur = axis->range();
    const double spanRef = qMax(qMax(cur.size(), newMax - newMin), 1e-9);
    const double diff = qAbs(newMin - cur.lower) + qAbs(newMax - cur.upper);
    return diff > spanRef * 0.05;
}

// 自适应轴范围：10% 余量 + 5% 迟滞（差异不足阈值时沿用当前范围，避免抖动）
bool ChartController::Private::applyAutoRange(QCPAxis *axis, double vMin, double vMax)
{
    if (!axis) return false;
    if (vMin == vMax) { vMin -= 1.0; vMax += 1.0; }   // 平线也保留一点高度
    const double pad = (vMax - vMin) * 0.1;
    const double newMin = vMin - pad;
    const double newMax = vMax + pad;
    if (!rangeDiffers(axis, newMin, newMax)) return false;
    const bool wasUpdating = m_updatingAxes;
    m_updatingAxes = true;
    axis->setRange(newMin, newMax);
    m_updatingAxes = wasUpdating;
    m_fullReplotPending = true;          // 轴范围变化：整图重绘（网格/刻度需重算）
    return true;
}

// Y 轴只对当前 X 窗口内的可见曲线取极值（避免历史极值把当前曲线压扁）
void ChartController::Private::rescaleYToWindow()
{
    const QCPRange xr = plot->xAxis->range();
    double yMin = std::numeric_limits<double>::max();
    double yMax = std::numeric_limits<double>::lowest();
    bool have = false;
    for (QCPGraph *g : qAsConst(graphs)) {
        if (!g->visible())   continue;
        if (scanWindow(g, xr.lower, xr.upper, yMin, yMax))
            have = true;
    }
    if (!have)   return;
    applyAutoRange(plot->yAxis, yMin, yMax);
}

void ChartController::Private::rescaleGraphY(QCPGraph *graph)
{
    if (!graph || !graph->visible()) return;
    const QCPRange xr = graph->keyAxis()->range();
    double yMin = std::numeric_limits<double>::max();
    double yMax = std::numeric_limits<double>::lowest();
    if (!scanWindow(graph, xr.lower, xr.upper, yMin, yMax))
        return;
    applyAutoRange(graph->valueAxis(), yMin, yMax);   // 四宫格：每个面板独立自适应
}

void ChartController::Private::rescaleSpectrumY()
{
    if (!spectrumGraph || spectrumGraph->data()->isEmpty())
        return;
    double maxValue = 0.0;
    for (auto it = spectrumGraph->data()->constBegin();
         it != spectrumGraph->data()->constEnd(); ++it) {
        maxValue = qMax(maxValue, it->value);
    }
    applyAutoRange(spectrumGraph->valueAxis(), 0.0,
                   maxValue > 0.0 ? maxValue : 1.0);
}

void ChartController::Private::rescaleAllY()
{
    if (!m_autoScaleY)
        return;
    if (type == View_QuadGrid) {
        for (QCPGraph *graph : qAsConst(quadGraphs))
            rescaleGraphY(graph);
    } else if (type == View_Spectrum) {
        rescaleSpectrumY();
    } else if (type == View_WaveformSpectrum) {
        rescaleYToWindow();
        rescaleSpectrumY();
    } else if (type == View_XY && xyCurve && !xyCurve->data()->isEmpty()) {
        double minValue = std::numeric_limits<double>::max();
        double maxValue = std::numeric_limits<double>::lowest();
        for (auto it = xyCurve->data()->constBegin();
             it != xyCurve->data()->constEnd(); ++it) {
            minValue = qMin(minValue, it->value);
            maxValue = qMax(maxValue, it->value);
        }
        applyAutoRange(plot->yAxis, minValue, maxValue);
    } else {
        rescaleYToWindow();
    }
}

QCPAxisRect *ChartController::Private::measurementRectAt(
    const QPoint &position) const
{
    for (int i = 0; i < plot->axisRectCount(); ++i) {
        QCPAxisRect *rect = plot->axisRect(i);
        if (rect && rect->rect().contains(position))
            return rect;
    }
    return plot->axisRect();
}

void ChartController::Private::startMeasurement(QCPAxisRect *rect)
{
    if (!rect || m_measurement.enabled)
        return;

    QCPAxis *xAxis = rect->axis(QCPAxis::atBottom);
    QCPAxis *yAxis = rect->axis(QCPAxis::atLeft);
    if (!xAxis || !yAxis)
        return;
    const QCPRange xRange = xAxis->range();
    const QCPRange yRange = yAxis->range();
    const double lineX[2] = {
        xRange.lower + xRange.size() / 3.0,
        xRange.lower + xRange.size() * 2.0 / 3.0
    };
    const QColor lineColors[2] = {
        QColor(230, 126, 34),
        QColor(41, 128, 185)
    };

    m_measurement = MeasurementState();
    m_measurement.rect = rect;
    m_measurement.interactionsBefore = plot->interactions();

    for (int i = 0; i < 2; ++i) {
        auto *line = new QCPItemStraightLine(plot);
        line->setClipToAxisRect(true);
        line->setClipAxisRect(rect);
        line->point1->setType(QCPItemPosition::ptPlotCoords);
        line->point2->setType(QCPItemPosition::ptPlotCoords);
        line->point1->setAxes(xAxis, yAxis);
        line->point2->setAxes(xAxis, yAxis);
        line->point1->setCoords(lineX[i], yRange.lower);
        line->point2->setCoords(lineX[i], yRange.upper);
        line->setPen(QPen(lineColors[i], 2));
        line->setSelectedPen(QPen(lineColors[i], 3));
        m_measurement.lines[i] = line;
    }

    m_measurement.text = new QCPItemText(plot);
    m_measurement.text->setClipToAxisRect(true);
    m_measurement.text->setClipAxisRect(rect);
    m_measurement.text->position->setType(QCPItemPosition::ptAxisRectRatio);
    m_measurement.text->position->setAxisRect(rect);
    m_measurement.text->position->setCoords(0.02, 0.04);
    m_measurement.text->setPositionAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_measurement.text->setPadding(QMargins(6, 4, 6, 4));
    m_measurement.text->setBrush(QColor(255, 255, 255, 220));
    m_measurement.text->setPen(QPen(QColor(180, 180, 180)));
    m_measurement.text->setSelectable(false);

    const auto createTracer = [this, rect](QCPGraph *graph) {
        auto *tracer = new QCPItemTracer(plot);
        tracer->setClipToAxisRect(true);
        tracer->setClipAxisRect(rect);
        tracer->setGraph(graph);
        tracer->setInterpolating(true);
        tracer->setStyle(QCPItemTracer::tsCircle);
        tracer->setSize(7);
        tracer->setPen(QPen(graph->pen().color(), 2));
        tracer->setBrush(QBrush(graph->pen().color()));
        tracer->setSelectable(false);
        return tracer;
    };
    const auto appendGraph = [this, rect, &createTracer](QCPGraph *graph) {
        if (!graph || !graph->visible()
            || graph->keyAxis()->axisRect() != rect
            || graph->data()->isEmpty()) {
            return;
        }
        MeasurementGraph item;
        item.graph = graph;
        item.first = createTracer(graph);
        item.second = createTracer(graph);
        m_measurement.graphs.append(item);
    };

    m_measurement.graphs.reserve(graphs.size() + 1);
    for (QCPGraph *graph : qAsConst(graphs))
        appendGraph(graph);
    if (spectrumGraph)
        appendGraph(spectrumGraph);

    plot->setInteractions(QCP::Interaction(0));
    m_measurement.enabled = true;
    refreshMeasurement();
    emit m_owner->measurementChanged(true);
}

void ChartController::Private::clearMeasurementItems()
{
    for (const MeasurementGraph &item : qAsConst(m_measurement.graphs)) {
        if (item.first)
            plot->removeItem(item.first);
        if (item.second)
            plot->removeItem(item.second);
    }
    m_measurement.graphs.clear();

    for (QCPItemStraightLine *&line : m_measurement.lines) {
        if (line)
            plot->removeItem(line);
        line = nullptr;
    }
    if (m_measurement.text)
        plot->removeItem(m_measurement.text);
    m_measurement.text = nullptr;
    m_measurement.rect = nullptr;
    m_measurement.draggingLine = -1;
}

void ChartController::Private::stopMeasurement()
{
    if (!m_measurement.enabled)
        return;
    m_measurement.enabled = false;
    clearMeasurementItems();
    plot->setInteractions(m_measurement.interactionsBefore);
    m_measurement.interactionsBefore = QCP::Interaction(0);
    plot->unsetCursor();
    m_fullReplotPending = true;
    plot->replot(QCustomPlot::rpQueuedReplot);
    emit m_owner->measurementChanged(false);
}

void ChartController::Private::refreshMeasurement()
{
    if (!m_measurement.enabled || !m_measurement.text
        || !m_measurement.lines[0] || !m_measurement.lines[1]) {
        return;
    }
    const double x1 = m_measurement.lines[0]->point1->coords().x();
    const double x2 = m_measurement.lines[1]->point1->coords().x();
    const bool timeAxis =
        type == View_Waveform || type == View_WaveformSpectrum
        || type == View_QuadGrid;
    const QString unit = timeAxis ? QStringLiteral("s")
                                  : (type == View_Spectrum
                                         ? QStringLiteral("Hz")
                                         : QString());
    const QString symbol = timeAxis ? QStringLiteral("t") : QStringLiteral("x");
    QString text =
        QStringLiteral("%1₁=%2 %3    %1₂=%4 %3    Δ%1=%5 %3")
            .arg(symbol)
            .arg(x1, 0, 'f', 4)
            .arg(unit)
            .arg(x2, 0, 'f', 4)
            .arg(qAbs(x2 - x1), 0, 'f', 4);

    for (const MeasurementGraph &item : qAsConst(m_measurement.graphs)) {
        if (!item.first || !item.second)
            continue;
        item.first->setGraphKey(x1);
        item.second->setGraphKey(x2);
        item.first->updatePosition();
        item.second->updatePosition();
        const double y1 = item.first->position->coords().y();
        const double y2 = item.second->position->coords().y();
        text += QStringLiteral("\n%1  y₁=%2  y₂=%3  Δy=%4")
                    .arg(item.graph->name().isEmpty()
                             ? QStringLiteral("CH")
                             : item.graph->name())
                    .arg(y1, 0, 'f', 4)
                    .arg(y2, 0, 'f', 4)
                    .arg(qAbs(y2 - y1), 0, 'f', 4);
    }
    m_measurement.text->setText(text);
    plot->replot(QCustomPlot::rpQueuedReplot);
}

void ChartController::Private::setViewVisible(bool visible)
{
    if (type == View_QuadGrid) {
        const int n = qMin(quadGraphs.size(), m_channels.size());
        for (int i = 0; i < quadGraphs.size(); ++i) {
            const bool on = visible && i < n && m_visible.value(m_channels.at(i), true);
            applyVisible(quadGraphs.at(i), on, quadLegends.value(i, nullptr));
        }
        m_fullReplotPending = true;
        return;
    }

    for (QCPGraph *graph : qAsConst(graphs))
        applyVisible(graph, visible);
    if (spectrumGraph) applyVisible(spectrumGraph, visible);
    if (spectrumHarmonics) applyVisible(spectrumHarmonics, visible);
    if (xyCurve)       applyVisible(xyCurve, visible);
    syncSpectrumOverlayVisibility();
    m_fullReplotPending = true;            // 视图可见性变化：下一帧整图重绘
}

void ChartController::Private::setChannelName(int channel, const QString& name)
{
    const QString label = name.isEmpty() ? QString("CH%1").arg(channel) : name;   // 空名回退 CHn：图例始终有可读文字
    QCPGraph *graph = graphs.value(channel, nullptr);
    if (graph)
        graph->setName(label);
    if (spectrumGraph && m_channels.contains(channel))
        spectrumGraph->setName(label);       // 频谱图例跟随通道名
    m_fullReplotPending = true;            // 图例文字变化：下一帧整图重绘
}

void ChartController::Private::setChannelColor(int channel, const QColor& color)
{
    // 频谱固定绿色、XY 固定蓝色；通道颜色只作用于波形曲线。
    QCPGraph *graph = graphs.value(channel, nullptr);
    if (graph) graph->setPen(QPen(color, 2));
    m_fullReplotPending = true;            // 曲线颜色变化：下一帧整图重绘
}

void ChartController::Private::setChannels(const QList<int>& chs)
{
    if (type == View_QuadGrid) {
        m_channels.clear();
        graphs.clear();
        for (int i = 0; i < quadGraphs.size(); ++i) {
            QCPGraph *graph = quadGraphs.at(i);
            QCPLegend *legend = quadLegends.value(i, nullptr);
            graph->data()->clear();
            if (i < chs.size()) {
                const int ch = chs.at(i);
                m_channels.append(ch);
                graphs.insert(ch, graph);
                graph->setName(QString("CH%1").arg(ch));
                graph->setPen(QPen(Qt::blue, 2));
                applyVisible(graph, m_visible.value(ch, true), legend);
            } else {
                applyVisible(graph, false, legend);        // 没有通道的面板不画
            }
        }
        m_fullReplotPending = true;
        return;
    }

    m_channels.clear();

    // 通道映射变化：先清掉旧波形、频谱、XY 曲线数据，避免残留旧曲线。
    for (int ch : graphs.keys())
        plot->removeGraph(graphs.take(ch));
    if (spectrumGraph) spectrumGraph->data()->clear();
    if (spectrumHarmonics) spectrumHarmonics->data()->clear();
    if (spectrumMetrics) spectrumMetrics->setVisible(false);
    if (xyCurve)       xyCurve->data()->clear();
    m_spectrumMetricsValid = false;

    for (int ch : chs)
        addChannel(ch);
    setXYChannels(chs);              // XY：按顺序取前两个为 A/B（唯一赋值点）
    if ((type == View_Spectrum || type == View_WaveformSpectrum) && spectrumGraph && !chs.isEmpty())
        spectrumGraph->setName(QString("CH%1").arg(chs.first()));
    m_fullReplotPending = true;      // 通道集合变化：下一帧整图重绘
}

void ChartController::Private::setXYChannels(const QList<int>& channels)
{
    xyChannels = channels;           // 仅更新 A/B 映射，不重建曲线
}

void ChartController::Private::setXRange(double min, double max)
{
    m_viewRange = QPair<double,double>(min, max);
    if (type == View_QuadGrid) {
        for (QCPAxisRect *rect : qAsConst(quadRects)) {
            QCPAxis *axis = rect->axis(QCPAxis::atBottom);
            axis->blockSignals(true);
            axis->setRange(min, max);
            axis->blockSignals(false);
        }
        m_fullReplotPending = true;
        return;
    }

    const QCPRange cur = plot->xAxis->range();
    if (qAbs(min - cur.lower) < 1e-9 && qAbs(max - cur.upper) < 1e-9)
        return;                          // 值未变（含 FP 微抖）：不触发重绘，网格/坐标轴缓冲可复用
    m_fullReplotPending = true;          // X 轴变化：整图重绘（网格/刻度需重算）
    // 程序化设范围不触发 rangeChanged（那是用户拖拽入口），否则会误关自动跟随
    // 只设置波形区（上）X 轴；频谱区（下）X 轴由频谱数据自行适配
    plot->xAxis->blockSignals(true);
    plot->xAxis->setRange(min, max);
    plot->xAxis->blockSignals(false);
}

void ChartController::Private::setYRange(double min, double max)
{
    plot->yAxis->setRange(min, max);
}

void ChartController::Private::setXAxisTitle(const QString& title)
{
    if (type == View_QuadGrid) {
        for (QCPAxisRect *rect : qAsConst(quadRects))
            rect->axis(QCPAxis::atBottom)->setLabel(title);
    } else {
        plot->xAxis->setLabel(title);
    }
}

void ChartController::Private::setYAxisTitle(const QString& title)
{
    if (type == View_QuadGrid) {
        for (QCPAxisRect *rect : qAsConst(quadRects))
            rect->axis(QCPAxis::atLeft)->setLabel(title);
    } else {
        plot->yAxis->setLabel(title);
    }
}

void ChartController::Private::setBackColor(const QColor& color)
{
    // Foreground follows background luminance: dark bg -> light ticks/labels; light bg -> dark.
    const bool   dark      = color.lightness() < 128;
    const QColor textColor = dark ? QColor(235, 235, 235) : QColor(40, 40, 40);
    const QColor axisColor = dark ? QColor(160, 160, 160) : QColor(40, 40, 40);

    const auto applyAxisStyle = [&](QCPAxis *axis) {
        if (!axis) return;
        axis->setBasePen(QPen(axisColor));
        axis->setTickPen(QPen(axisColor));
        axis->setSubTickPen(QPen(axisColor));
        axis->setTickLabelColor(textColor);
        axis->setLabelColor(textColor);
    };

    plot->setBackground(color);
    // 图例底板/文字随背景明暗：深色背景用浅色文字，避免图例文字看不见
    const auto applyLegendStyle = [&](QCPLegend *lg) {
        if (!lg) return;
        lg->setTextColor(textColor);
        lg->setBrush(QBrush(dark ? QColor(45, 45, 45, 210) : QColor(255, 255, 255, 210)));
        lg->setBorderPen(QPen(axisColor));
    };
    applyLegendStyle(plot->legend);
    for (QCPLegend *lg : qAsConst(quadLegends))
        applyLegendStyle(lg);
    if (type == View_QuadGrid) {
        for (QCPAxisRect *rect : qAsConst(quadRects)) {
            rect->setBackground(color);
            applyAxisStyle(rect->axis(QCPAxis::atBottom));
            applyAxisStyle(rect->axis(QCPAxis::atLeft));
            applyAxisStyle(rect->axis(QCPAxis::atTop));
        }
    } else {
        plot->axisRect()->setBackground(color);
        if (specRect)
            specRect->setBackground(color);
        applyAxisStyle(plot->xAxis);
        applyAxisStyle(plot->yAxis);
        if (specRect) {
            applyAxisStyle(specRect->axis(QCPAxis::atBottom));
            applyAxisStyle(specRect->axis(QCPAxis::atLeft));
        }
    }

    m_fullReplotPending = true;              // 背景变化：下一帧整图重绘
}

void ChartController::Private::setViewRange(double min, double max)
{
    m_viewRange = QPair<double,double>(min, max);
    m_autoFollow = false;                    // 程序化设范围：切手动模式
    setXRange(min, max);                     // setXRange 内部 blockSignals，不触发 rangeChanged
}

void ChartController::Private::setAbsTime(bool enabled)
{
    m_absTime = enabled;
}

void ChartController::Private::setAutoFollow(bool enabled)
{
    if (!enabled) {
        const QCPRange r = plot->xAxis->range();
        m_viewRange = QPair<double,double>(r.lower, r.upper);   // 进手动前记住当前显示范围
    }
    const bool changed =
        m_autoFollow != enabled || m_spectrumAutoFollow != enabled;
    m_autoFollow = enabled;
    m_spectrumAutoFollow = enabled;
    if (changed)
        emit m_owner->autoFollowChanged(enabled);
}

void ChartController::Private::setAutoScaleY(bool enabled)
{
    if (m_autoScaleY == enabled)
        return;
    m_autoScaleY = enabled;
    if (enabled)
        rescaleAllY();
    emit m_owner->autoScaleYChanged(enabled);
}

void ChartController::Private::resetAutoMode()
{
    if (m_measurement.enabled)
        stopMeasurement();
    setAutoFollow(true);
    setAutoScaleY(true);
    rescaleAllY();
    m_fullReplotPending = true;
    plot->replot(QCustomPlot::rpQueuedReplot);
}

void ChartController::Private::setMeasurementEnabled(bool enabled)
{
    if (enabled) {
        if (!m_measurement.enabled)
            startMeasurement(plot->axisRect());
    } else {
        stopMeasurement();
    }
}

ViewType ChartController::Private::viewType() const                { return type; }
QList<int> ChartController::Private::channels() const              { return m_channels; }
bool ChartController::Private::absTime() const                     { return m_absTime; }
bool ChartController::Private::autoFollow() const
{
    return m_autoFollow && m_spectrumAutoFollow;
}
bool ChartController::Private::autoScaleY() const                  { return m_autoScaleY; }
bool ChartController::Private::measurementEnabled() const          { return m_measurement.enabled; }
bool ChartController::Private::updatesPaused() const               { return m_measurement.enabled; }
QPair<double,double> ChartController::Private::viewRange() const   { return m_viewRange; }
QPair<double,double> ChartController::Private::viewYRange() const
{
    QCPAxis *axis = (type == View_QuadGrid && !quadRects.isEmpty())
                        ? quadRects.first()->axis(QCPAxis::atLeft)
                        : plot->yAxis;
    return axis ? QPair<double,double>(axis->range().lower, axis->range().upper)
                : QPair<double,double>(0.0, 0.0);
}

void ChartController::Private::setInteraction(bool drag, bool zoom)
{
    QCP::Interactions it = QCP::Interaction(0);
    if (drag) it |= QCP::iRangeDrag;
    if (zoom) it |= QCP::iRangeZoom;
    plot->setInteractions(it);
}

void ChartController::Private::setRangeDragAxes(bool x, bool y)
{
    if (type == View_QuadGrid) {
        for (QCPAxisRect *rect : qAsConst(quadRects))
            rect->setRangeDragAxes(
                x ? rect->axis(QCPAxis::atBottom) : nullptr,
                y ? rect->axis(QCPAxis::atLeft) : nullptr);
        return;
    }
    plot->axisRect()->setRangeDragAxes(
        x ? plot->xAxis : nullptr,
        y ? plot->yAxis : nullptr);
}

void ChartController::Private::setRangeZoomFactor(double xFactor, double yFactor)
{
    if (type == View_QuadGrid) {
        for (QCPAxisRect *rect : qAsConst(quadRects))
            rect->setRangeZoomFactor(xFactor, yFactor);
        return;
    }
    plot->axisRect()->setRangeZoomFactor(xFactor, yFactor);
}

void ChartController::Private::replot()
{
    plot->replot();
}

void ChartController::Private::replotQueued()
{
    QCPLayer *mainLayer = plot->layer("main");
    if (m_fullReplotPending || !mainLayer || mainLayer->mode() != QCPLayer::lmBuffered) {
        // 首帧 / 轴范围 / 外观 / 布局变化：整图排队重绘（所有缓冲层重画）
        m_fullReplotPending = false;
        plot->replot(QCustomPlot::rpQueuedReplot);
    } else {
        // 稳态：只重绘主层（曲线）缓冲，网格/坐标轴/背景缓冲复用。
        // 全量 replot 每帧重画所有层，本路径只画曲线层，可进一步降低开销
        mainLayer->replot();
    }
}

// ============================================================
// ChartController 公共接口：薄委托
// ============================================================
ChartController::ChartController(QWidget *parent) : QObject(parent), pimpl(new Private(this, parent)) {}
ChartController::~ChartController()                                  { delete pimpl; }
QWidget* ChartController::getWidget() const                          { return pimpl->getWidget(); }
void ChartController::setViewType(ViewType type)                     { pimpl->setViewType(type); }
void ChartController::clear()                                        { pimpl->clear(); }
void ChartController::clearData()                                    { pimpl->clearData(); }
void ChartController::updateData(int channel, const QList<double>& x, const QList<double>& y) { pimpl->updateData(channel, x, y); }
void ChartController::updateSpectrum(const QList<double>& freq, const QList<double>& mag)      { pimpl->updateSpectrum(freq, mag); }
void ChartController::setXYData(const QList<double>& xValues, const QList<double>& yValues) { pimpl->setXYData(xValues, yValues); }
void ChartController::beginDataBatch()                                { pimpl->beginDataBatch(); }
void ChartController::endDataBatch()                                  { pimpl->endDataBatch(); }
void ChartController::addChannel(int channel, const QString& name, const QColor& color)        { pimpl->addChannel(channel, name, color); }
void ChartController::removeChannel(int channel)                     { pimpl->removeChannel(channel); }
void ChartController::setChannelVisible(int channel, bool visible)   { pimpl->setChannelVisible(channel, visible); }
void ChartController::setViewVisible(bool visible)                   { pimpl->setViewVisible(visible); }
void ChartController::setChannelName(int channel, const QString& name) { pimpl->setChannelName(channel, name); }
void ChartController::setChannelColor(int channel, const QColor& color) { pimpl->setChannelColor(channel, color); }
void ChartController::setChannels(const QList<int>& channels)        { pimpl->setChannels(channels); }
void ChartController::setXYChannels(const QList<int>& channels)      { pimpl->setXYChannels(channels); }
void ChartController::setXRange(double min, double max)              { pimpl->setXRange(min, max); }
void ChartController::setYRange(double min, double max)              { pimpl->setYRange(min, max); }
void ChartController::setXAxisTitle(const QString& title)            { pimpl->setXAxisTitle(title); }
void ChartController::setYAxisTitle(const QString& title)            { pimpl->setYAxisTitle(title); }
void ChartController::setBackColor(const QColor& color)              { pimpl->setBackColor(color); }
ViewType ChartController::viewType() const                           { return pimpl->viewType(); }
QList<int> ChartController::channels() const                         { return pimpl->channels(); }
bool ChartController::absTime() const                                { return pimpl->absTime(); }
bool ChartController::autoFollow() const                             { return pimpl->autoFollow(); }
bool ChartController::autoScaleY() const                             { return pimpl->autoScaleY(); }
bool ChartController::measurementEnabled() const                     { return pimpl->measurementEnabled(); }
bool ChartController::updatesPaused() const                          { return pimpl->updatesPaused(); }
QPair<double,double> ChartController::viewRange() const              { return pimpl->viewRange(); }
QPair<double,double> ChartController::viewYRange() const             { return pimpl->viewYRange(); }
void ChartController::setViewRange(double min, double max)           { pimpl->setViewRange(min, max); }
void ChartController::setAbsTime(bool enabled)                       { pimpl->setAbsTime(enabled); }
void ChartController::setAutoFollow(bool enabled)                    { pimpl->setAutoFollow(enabled); }
void ChartController::setAutoScaleY(bool enabled)                    { pimpl->setAutoScaleY(enabled); }
void ChartController::resetAutoMode()                                { pimpl->resetAutoMode(); }
void ChartController::setMeasurementEnabled(bool enabled)            { pimpl->setMeasurementEnabled(enabled); }
void ChartController::setInteraction(bool drag, bool zoom)           { pimpl->setInteraction(drag, zoom); }
void ChartController::setRangeDragAxes(bool x, bool y)               { pimpl->setRangeDragAxes(x, y); }
void ChartController::setRangeZoomFactor(double xFactor, double yFactor) { pimpl->setRangeZoomFactor(xFactor, yFactor); }
void ChartController::replot()                                       { pimpl->replot(); }
void ChartController::replotQueued()                                 { pimpl->replotQueued(); }
