#include "libinputcurve.h"

#include <QCoreApplication>
#include <QLocale>
#include <QRegularExpression>
#include <cmath>

namespace {
QString tr(const char *text) { return QCoreApplication::translate("LibinputCurve", text); }

// The config string carries seven significant digits; compare at a bit less.
bool close(double a, double b) { return std::abs(a - b) <= 1e-5 * std::max(1.0, std::max(std::abs(a), std::abs(b))); }

// Gains this close are the same to anyone moving a mouse.
constexpr double GainTolerance = 1e-4;

bool onLine(const CurvePoint &a, const CurvePoint &b, const CurvePoint &c) {
    const double t = (b.inputSpeed - a.inputSpeed) / (c.inputSpeed - a.inputSpeed);
    return std::abs(a.gain + t * (c.gain - a.gain) - b.gain) <= GainTolerance;
}
}

QString LibinputCurve::toAccelProfile() const {
    QStringList parts{QStringLiteral("custom"), QString::number(step, 'g', 7)};
    for (double value : values)
        parts << QString::number(value, 'g', 7);
    return parts.join(' ');
}

LibinputCurve LibinputCurve::fromAccelProfile(const QString &accelProfile) {
    static const QRegularExpression whitespace(QStringLiteral("\\s+"));
    const QStringList parts = accelProfile.trimmed().split(whitespace, Qt::SkipEmptyParts);
    if (parts.size() < 4 || parts.first() != QLatin1String("custom"))
        return {};
    LibinputCurve curve;
    bool ok = false;
    curve.step = parts[1].toDouble(&ok);
    if (!ok || !(curve.step > 0))
        return {};
    for (qsizetype i = 2; i < parts.size(); ++i) {
        const double value = parts[i].toDouble(&ok);
        if (!ok || !std::isfinite(value))
            return {};
        curve.values << value;
    }
    return curve;
}

double LibinputCurve::outputAt(double deviceSpeed) const {
    if (!isValid())
        return deviceSpeed;
    if (deviceSpeed <= 0)
        return values.first();
    const qsizetype last = values.size() - 1;
    const qsizetype index = std::min<qsizetype>(qsizetype(deviceSpeed / step), last - 1);
    const double t = (deviceSpeed - index * step) / step;
    return values[index] + t * (values[index + 1] - values[index]);
}

double LibinputCurve::deviceSpeedFor(double outputSpeed) const {
    if (!isValid())
        return outputSpeed;
    if (outputSpeed <= values.first())
        return 0;
    for (qsizetype i = 1; i < values.size(); ++i) {
        const double a = values[i - 1], b = values[i];
        if (outputSpeed <= b && b > a)
            return (i - 1 + (outputSpeed - a) / (b - a)) * step;
    }
    // Past the last sample libinput keeps going along the last segment.
    const double a = values[values.size() - 2], b = values.last();
    if (b <= a)
        return (values.size() - 1) * step;
    return (values.size() - 2 + (outputSpeed - a) / (b - a)) * step;
}

bool LibinputCurve::sameAs(const LibinputCurve &other) const {
    if (values.size() != other.values.size() || !close(step, other.step))
        return false;
    for (qsizetype i = 0; i < values.size(); ++i)
        if (!close(values[i], other.values[i]))
            return false;
    return true;
}

Conversion toLibinput(const CurvePoints &points, double dpi) {
    Conversion conversion;
    if (points.isEmpty()) {
        conversion.error = tr("The curve has no points.");
        return conversion;
    }
    if (!(dpi > 0)) {
        conversion.error = tr("The mouse's DPI must be more than zero.");
        return conversion;
    }

    LibinputCurve &curve = conversion.curve;
    const double reach = deviceSpeed(points.last().inputSpeed, dpi);
    // A curve with one Point, or all of them at rest, is a constant Gain: two
    // samples and libinput's straight continuation say it exactly.
    const int count = reach > 0 ? LibinputCurve::MaxPoints : 2;
    curve.step = reach > 0 ? reach / (count - 2) : 1.0;
    for (int i = 0; i < count; ++i) {
        const double device = i * curve.step;
        curve.values << Profile::gainAt(points, inputSpeed(device, dpi)) * device;
    }

    if (curve.step > LibinputCurve::MaxStep) {
        conversion.error = tr("The last point is too fast for libinput at this DPI.");
        return conversion;
    }
    for (double value : curve.values)
        if (value > LibinputCurve::MaxValue) {
            conversion.error = tr("The curve is too steep for libinput at this DPI.");
            return conversion;
        }

    const double stepSpeed = inputSpeed(curve.step, dpi);
    for (qsizetype i = 1; i < points.size(); ++i)
        if (points[i].inputSpeed - points[i - 1].inputSpeed < stepSpeed) {
            conversion.warning = tr("Points closer together than %1 in/s are smoothed into each other.")
                                     .arg(QLocale().toString(stepSpeed, 'f', 2));
            break;
        }
    return conversion;
}

CurvePoints pointsFromLibinput(const LibinputCurve &curve, double dpi) {
    if (!curve.isValid() || !(dpi > 0))
        return {};
    CurvePoints samples;
    for (qsizetype i = 1; i < curve.values.size(); ++i) {
        const double device = i * curve.step;
        samples.append({inputSpeed(device, dpi), curve.values[i] / device});
    }

    // Keep only the samples where the line bends: a sample is dropped when it,
    // and every sample skipped before it, lies on the line from the last kept
    // one to the next.
    CurvePoints points{samples.first()};
    qsizetype anchor = 0;
    for (qsizetype i = 1; i + 1 < samples.size(); ++i) {
        bool straight = true;
        for (qsizetype j = anchor + 1; j <= i && straight; ++j)
            straight = onLine(samples[anchor], samples[j], samples[i + 1]);
        if (!straight) {
            points.append(samples[i]);
            anchor = i;
        }
    }
    if (samples.size() > 1)
        points.append(samples.last());

    // The Gain is held flat past both ends anyway, so flat ends are redundant.
    while (points.size() > 1 && std::abs(points.last().gain - points[points.size() - 2].gain) <= GainTolerance)
        points.removeLast();
    while (points.size() > 1 && std::abs(points[0].gain - points[1].gain) <= GainTolerance)
        points.removeFirst();
    return points;
}
