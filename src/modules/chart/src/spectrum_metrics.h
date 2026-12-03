#ifndef SPECTRUM_METRICS_H
#define SPECTRUM_METRICS_H

#include <QList>
#include <QtGlobal>

#include <cmath>

struct SpectrumHarmonicMetrics
{
    bool valid = false;
    double fundamentalHz = 0.0;
    double thdPercent = 0.0;
    QList<double> frequencies;
    QList<double> magnitudes;
    QList<double> percentages;
};

inline SpectrumHarmonicMetrics analyzeSpectrumHarmonics(
    const QList<double> &freq, const QList<double> &mag, int maxHarmonic = 10)
{
    SpectrumHarmonicMetrics result;
    const int count = qMin(freq.size(), mag.size());
    if (count < 3 || maxHarmonic < 2)
        return result;

    int fundamentalIndex = -1;
    double fundamentalMag = 0.0;
    for (int i = 1; i < count; ++i) {
        if (!std::isfinite(freq.at(i)) || !std::isfinite(mag.at(i))
            || freq.at(i) <= 0.0) {
            continue;
        }
        if (mag.at(i) > fundamentalMag) {
            fundamentalMag = mag.at(i);
            fundamentalIndex = i;
        }
    }
    if (fundamentalIndex < 0 || fundamentalMag <= 0.0)
        return result;

    result.valid = true;
    result.fundamentalHz = freq.at(fundamentalIndex);
    const double binWidth = qMax(0.0, freq.at(1) - freq.at(0));
    double harmonicPower = 0.0;

    for (int harmonic = 1; harmonic <= maxHarmonic; ++harmonic) {
        const double targetHz = result.fundamentalHz * harmonic;
        double harmonicMag = qQNaN();
        if (harmonic == 1) {
            harmonicMag = fundamentalMag;
        } else if (targetHz <= freq.at(count - 1)) {
            harmonicMag = 0.0;
            const double tolerance = qMax(binWidth, targetHz * 0.01);
            for (int i = 1; i < count; ++i) {
                const double f = freq.at(i);
                if (f < targetHz - tolerance)
                    continue;
                if (f > targetHz + tolerance)
                    break;
                if (std::isfinite(mag.at(i)))
                    harmonicMag = qMax(harmonicMag, mag.at(i));
            }
        }

        result.frequencies.append(
            harmonicMag == harmonicMag ? targetHz : qQNaN());
        result.magnitudes.append(
            harmonicMag == harmonicMag ? harmonicMag : qQNaN());

        double percentage = qQNaN();
        if (harmonicMag == harmonicMag) {
            const double ratio = harmonicMag / fundamentalMag;
            percentage = ratio * 100.0;
            if (harmonic > 1)
                harmonicPower += ratio * ratio;
        }
        result.percentages.append(percentage);
    }

    result.thdPercent = std::sqrt(harmonicPower) * 100.0;
    return result;
}

#endif // SPECTRUM_METRICS_H
