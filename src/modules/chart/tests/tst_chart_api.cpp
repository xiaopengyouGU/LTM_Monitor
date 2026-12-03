// 图表模块单元测试：覆盖 ChartManager 公共接口与存储层时间索引。
#include "chart_manager.h"
#include "data_storage.h"
#include "qcustomplot.h"
#include "spectrum_metrics.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QSet>
#include <QSignalSpy>
#include <QtTest>
#include <cmath>

namespace {

const double kPi = std::acos(-1.0);

QStringList readLines(const QString &path)
{
    QFile f(path);
    QStringList lines;
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return lines;
    while (!f.atEnd())
        lines.append(QString::fromUtf8(f.readLine()).trimmed());
    return lines;
}

} // namespace

class ChartApiTest : public QObject
{
    Q_OBJECT
private slots:
    void defaultColorCycles();
    void viewLifecycle();
    void modesAndChannels();
    void perViewModesAndMeasurement();
    void autoWindowIndependentFromManualView();
    void channelSwitchRescalesAutoY();
    void channelVisibilityRescalesAutoY();
    void highFrequencyVisibilityKeepsChannelData();
    void dataStorageLatestTime();
    void fftOfSineWave();
    void analyzesHundredHertzHarmonics();
    void exportImportRoundTrip();
    void exportFailurePath();
};

void ChartApiTest::defaultColorCycles()
{
    QSet<QRgb> first20;
    for (int ch = 0; ch < 20; ++ch) {
        const QColor c = getChannelColor(ch);
        QVERIFY(c.isValid());
        first20.insert(c.rgba());
    }
    QCOMPARE(first20.size(), 20);                        // 前 20 通道颜色互不相同
    QCOMPARE(getChannelColor(0),  getChannelColor(20));  // 超过 20 后按通道号循环
    QCOMPARE(getChannelColor(13), getChannelColor(33));
    QVERIFY(getChannelColor(-1).isValid());              // 非法通道回退黑色
}

void ChartApiTest::viewLifecycle()
{
    ChartManager m(8);

    const int vi = m.createView(View_Waveform);
    QCOMPARE(vi, 0);
    QVERIFY(m.getViewWidget(vi) != nullptr);
    QVERIFY(m.getViewChannels(vi).isEmpty());

    m.attachChannel(vi, 2);
    m.attachChannel(vi, 5);
    m.attachChannel(vi, 2);                              // 重复绑定应被忽略
    QCOMPARE(m.getViewChannels(vi).size(), 2);
    QCOMPARE(m.getViewChannels(vi).at(0), 2);
    QCOMPARE(m.getViewChannels(vi).at(1), 5);

    m.detachChannel(vi, 2);
    QCOMPARE(m.getViewChannels(vi).size(), 1);
    QCOMPARE(m.getViewChannels(vi).at(0), 5);

    m.setViewChannels(vi, {0, 1, 2, 3});
    QCOMPARE(m.getViewChannels(vi).size(), 4);
    QCOMPARE(m.getViewChannels(vi).at(3), 3);

    // 非法索引/通道号：安全返回，不崩溃
    QVERIFY(m.getViewWidget(99) == nullptr);
    QVERIFY(m.getViewChannels(99).isEmpty());
    m.attachChannel(99, 1);
    m.attachChannel(vi, 99);
    m.detachChannel(99, 1);
    m.removeView(99);

    // 其余视图类型都能创建
    const int vs  = m.createView(View_Spectrum);
    const int vxy = m.createView(View_XY);
    const int vws = m.createView(View_WaveformSpectrum);
    QVERIFY(m.getViewWidget(vs)  != nullptr);
    QVERIFY(m.getViewWidget(vxy) != nullptr);
    QVERIFY(m.getViewWidget(vws) != nullptr);

    m.removeView(-1);                                    // 清空所有视图
    QVERIFY(m.getViewWidget(0) == nullptr);
}

void ChartApiTest::modesAndChannels()
{
    ChartManager m(4);
    QCOMPARE(int(m.getMode()), int(Mode_Auto));

    const int vi = m.createView(View_Waveform);
    m.setViewChannels(vi, {0, 1});
    m.setChannelName(1, QStringLiteral("电压"));
    m.setChannelColor(1, QColor(12, 34, 56));
    m.setChannelVisible(1, false);

    m.setMode(Mode_Hand);
    QCOMPARE(int(m.getMode()), int(Mode_Hand));
    m.setViewRange(vi, 1.0, 5.0);                        // 手动设范围后内部切手动
    m.setAbsTime(vi, true);
    m.setBackColor(vi, 1);                               // 黑底

    m.setMode(Mode_Auto);
    QCOMPARE(int(m.getMode()), int(Mode_Auto));

    m.stopShow();                                        // 隐藏所有曲线，数据保留
    m.clearShow();                                       // 清空显示数据
}

void ChartApiTest::perViewModesAndMeasurement()
{
    ChartManager m(4);
    const int waveform = m.createView(View_Waveform);
    const int spectrum = m.createView(View_Spectrum);
    QSignalSpy modeSpy(&m, &ChartManager::viewModeChanged);
    QSignalSpy scaleSpy(&m, &ChartManager::viewAutoScaleYChanged);
    QSignalSpy measurementSpy(&m, &ChartManager::viewMeasurementChanged);

    QVERIFY(m.autoFollow(waveform));
    QVERIFY(m.autoScaleY(waveform));
    m.setAutoFollow(waveform, false);
    m.setAutoScaleY(waveform, false);
    QVERIFY(!m.autoFollow(waveform));
    QVERIFY(!m.autoScaleY(waveform));
    QVERIFY(m.autoFollow(spectrum));
    QVERIFY(m.autoScaleY(spectrum));
    QCOMPARE(modeSpy.count(), 1);
    QCOMPARE(scaleSpy.count(), 1);

    m.setMeasurementEnabled(waveform, true);
    QVERIFY(m.measurementEnabled(waveform));
    QVERIFY(!m.measurementEnabled(spectrum));
    QCOMPARE(measurementSpy.count(), 1);
    m.setMeasurementEnabled(waveform, true);
    QCOMPARE(measurementSpy.count(), 1);
    m.setMeasurementEnabled(waveform, false);
    QVERIFY(!m.measurementEnabled(waveform));
    QCOMPARE(measurementSpy.count(), 2);
    m.setMeasurementEnabled(waveform, false);
    QCOMPARE(measurementSpy.count(), 2);
    m.setMeasurementEnabled(waveform, true);
    m.resetViewAutoMode(waveform);
    QVERIFY(m.autoFollow(waveform));
    QVERIFY(m.autoScaleY(waveform));
    QVERIFY(!m.measurementEnabled(waveform));
}

void ChartApiTest::autoWindowIndependentFromManualView()
{
    ChartManager m(1);
    const int automatic = m.createView(View_Waveform);
    const int manual = m.createView(View_Waveform);
    m.setWindowLen(30.0);
    m.attachChannel(automatic, 0);
    m.attachChannel(manual, 0);
    for (int i = 0; i <= 100; ++i)
        m.addData(0, double(i), std::sin(double(i)));

    m.setAutoFollow(manual, false);
    m.setViewRange(manual, 0.0, 100.0);
    m.start();

    QTRY_VERIFY_WITH_TIMEOUT(
        qAbs(m.getViewRange(automatic).first + 30.0) < 0.01
            && qAbs(m.getViewRange(automatic).second) < 0.01,
        2000);
    QVERIFY(m.autoFollow(automatic));
    QVERIFY(m.autoScaleY(automatic));
    const QPair<double, double> expectedRange(0.0, 100.0);
    QCOMPARE(m.getViewRange(manual), expectedRange);
    m.stop();
}

void ChartApiTest::dataStorageLatestTime()
{
    DataStorage storage(60000, 1);
    QCOMPARE(storage.latestTime(0), -1.0);
    QCOMPARE(storage.latestTime(1), -1.0);

    storage.addData(0, 12.5, 1.0);
    storage.addData(0, 13.5, 2.0);
    QCOMPARE(storage.latestTime(0), 13.5);

    storage.resetData(0);
    QCOMPARE(storage.latestTime(0), -1.0);

    for (int i = 0; i <= 60000; ++i)
        storage.addData(0, double(i), double(i));
    const ChannelData tail = storage.getData(0, 1);
    QCOMPARE(storage.latestTime(0), 60000.0);
    QCOMPARE(storage.latestTime(0), tail.times.first());
}

void ChartApiTest::channelSwitchRescalesAutoY()
{
    ChartManager m(2);
    const int view = m.createView(View_Waveform);
    m.setWindowLen(30.0);
    m.attachChannel(view, 0);
    for (int i = 0; i <= 20; ++i) {
        m.addData(0, i * 0.1, 0.1);
        m.addData(1, i * 0.1, 1000.0);
    }
    m.start();
    QTRY_VERIFY(m.getViewYRange(view).second < 10.0);

    m.setViewChannels(view, {1});
    QTRY_VERIFY(m.getViewYRange(view).first > 500.0);
    m.stop();
}

void ChartApiTest::channelVisibilityRescalesAutoY()
{
    ChartManager m(2);
    const int view = m.createView(View_Waveform);
    m.setWindowLen(30.0);
    m.attachChannel(view, 0);
    m.attachChannel(view, 1);
    for (int i = 0; i <= 20; ++i) {
        m.addData(0, i * 0.1, 0.1);
        m.addData(1, i * 0.1, 1000.0);
    }
    m.start();
    QTRY_VERIFY(m.getViewYRange(view).second > 500.0);

    m.setChannelVisible(1, false);
    QVERIFY(m.getViewYRange(view).second < 10.0);
    m.setChannelVisible(0, false);
    m.setChannelVisible(1, true);
    QVERIFY(m.getViewYRange(view).first > 500.0);
    m.stop();
}

void ChartApiTest::highFrequencyVisibilityKeepsChannelData()
{
    ChartManager m(2);
    const int view = m.createView(View_Waveform);
    m.setWindowLen(30.0);
    m.attachChannel(view, 0);
    m.attachChannel(view, 1);
    for (int i = 0; i < 2000; ++i) {
        const double t = i / 1000.0;
        m.addData(0, t, double(i));
        m.addData(1, t, 10000.0 + double(i));
    }
    m.start();
    QTest::qWait(500);
    const QPair<double, double> initialY = m.getViewYRange(view);
    QVERIFY2(initialY.second > 12000.0,
             qPrintable(QStringLiteral("initial Y range: %1..%2")
                            .arg(initialY.first).arg(initialY.second)));

    for (int i = 0; i < 40; ++i) {
        m.setChannelVisible(0, (i % 2) != 0);
        m.setChannelVisible(1, (i % 2) == 0);
        QTest::qWait(2);
    }
    m.setChannelVisible(0, false);
    m.setChannelVisible(1, true);
    QTRY_VERIFY(m.getViewYRange(view).first > 9000.0);

    auto *plot = qobject_cast<QCustomPlot *>(m.getViewWidget(view));
    QVERIFY(plot);
    QCPGraph *ch0 = nullptr;
    QCPGraph *ch1 = nullptr;
    for (int i = 0; i < plot->graphCount(); ++i) {
        QCPGraph *graph = plot->graph(i);
        if (graph->name() == QStringLiteral("CH0"))
            ch0 = graph;
        else if (graph->name() == QStringLiteral("CH1"))
            ch1 = graph;
    }
    QVERIFY(ch0);
    QVERIFY(ch1);
    QVERIFY(!ch0->visible());
    QVERIFY(ch1->visible());
    QCOMPARE(ch1->data()->size(), 2000);
    QVERIFY(qAbs(ch1->data()->constBegin()->key + 1.999) < 1e-6);
    QCOMPARE(ch1->data()->constBegin()->value, 10000.0);
    auto last = ch1->data()->constEnd();
    --last;
    QCOMPARE(last->value, 11999.0);
    m.stop();
}

void ChartApiTest::fftOfSineWave()
{
    ChartManager m(4);
    const double fs = 1000.0;                            // 1kHz 采样
    const int n = 2048;
    for (int i = 0; i < n; ++i) {
        const double t = i / fs;
        m.addData(0, t, std::sin(2.0 * kPi * 50.0 * t)); // 50Hz 正弦
    }

    const ChannelData spec = m.computeFFT(0, 1024);
    QCOMPARE(spec.times.size(), 513);                    // 双边谱包含 0 Hz 与 Nyquist
    QCOMPARE(spec.times.size(), spec.values.size());
    for (int i = 1; i < spec.times.size(); ++i)
        QVERIFY2(spec.times[i] > spec.times[i - 1], "频率轴必须严格递增");
    for (double v : spec.values)
        QVERIFY(v >= 0.0);                               // 幅度非负

    int peak = 0;
    for (int i = 1; i < spec.values.size(); ++i)
        if (spec.values[i] > spec.values[peak]) peak = i;
    // fs/N = 0.9766Hz/bin，50Hz 应落在 bin≈51
    QVERIFY2(qAbs(peak - 51) <= 4,
             qPrintable(QStringLiteral("50Hz 峰值应落在 bin≈51，实际 %1").arg(peak)));
    QVERIFY(spec.values[peak] > 0.9);                    // 单边谱采用窗函数归一化，峰值应接近 1
    QVERIFY(spec.values[peak] < 1.1);
    QVERIFY(spec.values[0] < spec.values[peak] / 2.0);   // DC 被汉宁窗压住
}

void ChartApiTest::analyzesHundredHertzHarmonics()
{
    ChartManager m(1);
    const double fs = 5000.0;
    const int n = 4096;
    for (int i = 0; i < n; ++i) {
        const double t = i / fs;
        m.addData(0, t,
                  std::sin(2.0 * kPi * 100.0 * t)
                      + 0.20 * std::sin(2.0 * kPi * 200.0 * t)
                      + 0.10 * std::sin(2.0 * kPi * 300.0 * t)
                      + 0.05 * std::sin(2.0 * kPi * 500.0 * t)
                      + 0.02 * std::sin(2.0 * kPi * 1000.0 * t)
                      + 0.01 * std::sin(2.0 * kPi * 1300.0 * t));
    }

    const ChannelData spectrum = m.computeFFT(0, n);
    const SpectrumHarmonicMetrics metrics =
        analyzeSpectrumHarmonics(spectrum.times, spectrum.values, 13);
    QVERIFY(metrics.valid);
    QCOMPARE(metrics.frequencies.size(), 13);
    QVERIFY(qAbs(metrics.fundamentalHz - 100.0) < 2.5);
    QVERIFY(qAbs(metrics.percentages.at(1) - 20.0) < 2.0);
    QVERIFY(qAbs(metrics.percentages.at(2) - 10.0) < 1.5);
    QVERIFY(qAbs(metrics.percentages.at(4) - 5.0) < 1.0);
    QVERIFY(qAbs(metrics.percentages.at(9) - 2.0) < 0.8);
    QVERIFY(qAbs(metrics.percentages.at(12) - 1.0) < 0.6);

    const double expectedThd =
        std::sqrt(0.20 * 0.20 + 0.10 * 0.10
                  + 0.05 * 0.05 + 0.02 * 0.02
                  + 0.01 * 0.01) * 100.0;
    QVERIFY(qAbs(metrics.thdPercent - expectedThd) < 2.0);
}

void ChartApiTest::exportImportRoundTrip()
{
    const QString path1 = QDir::temp().filePath(QStringLiteral("chart_rt_a.csv"));
    const QString path2 = QDir::temp().filePath(QStringLiteral("chart_rt_b.csv"));

    ChartManager a(4);
    const int n = 3000;
    for (int i = 0; i < n; ++i) {
        const double t0 = i * 0.001;
        a.addData(0, t0, std::sin(t0 * 100.0) + i * 1e-6);
        const double t2 = i * 0.001 + 0.0003;            // 时间轴与 ch0 错开
        a.addData(2, t2, std::cos(t2 * 80.0));
        // ch1、ch3 保持无数据：导出必须跳过空通道
    }

    QSignalSpy spy(&a, &ChartManager::exportFinished);
    a.exportData(path1, -1.0);
    QVERIFY(spy.wait(15000));
    QVERIFY(spy.takeFirst().at(0).toBool());

    const QStringList lines1 = readLines(path1);
    QVERIFY(lines1.size() > 3);
    QVERIFY(lines1[2].startsWith(QStringLiteral("time_s")));
    QCOMPARE(lines1[2].count(','), 2);                   // 只有 Ch0、Ch2 两列
    QVERIFY(lines1[2].contains(QStringLiteral("Ch0")));
    QVERIFY(lines1[2].contains(QStringLiteral("Ch2")));
    QVERIFY(!lines1[2].contains(QStringLiteral("Ch1"))); // 空通道不导出

    // 导入新 manager，再导出：表头+数据应与第一次完全一致（第 2 行日期除外）
    ChartManager b(4);
    QSignalSpy spyImp(&b, &ChartManager::importFinished);
    b.importData(path1);
    QVERIFY(spyImp.wait(15000));
    QVERIFY(spyImp.takeFirst().at(0).toBool());

    QSignalSpy spy2(&b, &ChartManager::exportFinished);
    b.exportData(path2, -1.0);
    QVERIFY(spy2.wait(15000));
    QVERIFY(spy2.takeFirst().at(0).toBool());

    const QStringList lines2 = readLines(path2);
    QCOMPARE(lines1.size(), lines2.size());
    for (int i = 2; i < lines1.size(); ++i)
        QCOMPARE(lines1[i], lines2[i]);                  // 表头+数据逐行一致

    QFile::remove(path1);
    QFile::remove(path2);
}

void ChartApiTest::exportFailurePath()
{
    ChartManager m(2);
    m.addData(0, 0.0, 1.0);                              // 至少有数据可导
    QSignalSpy spy(&m, &ChartManager::exportFinished);
    m.exportData(QStringLiteral("C:/__chart_no_such_dir_xyz__/a.csv"), -1.0);
    QVERIFY(spy.wait(15000));
    QCOMPARE(spy.takeFirst().at(0).toBool(), false);     // 打不开文件 → 失败信号
}

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");             // 无窗口运行（CI/命令行友好）
    QApplication app(argc, argv);
    ChartApiTest tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_chart_api.moc"
