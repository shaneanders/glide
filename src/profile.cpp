#include "profile.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>
#include <cmath>

namespace {
// Finer than anyone can place a Point, coarser than float noise.
constexpr double Tolerance = 1e-6;

QString tr(const char *text) { return QCoreApplication::translate("Profile", text); }
}

bool CurvePoint::operator==(const CurvePoint &other) const {
    return inputSpeed == other.inputSpeed && gain == other.gain;
}

void sortPoints(CurvePoints &points) {
    std::stable_sort(points.begin(), points.end(),
                     [](const CurvePoint &a, const CurvePoint &b) { return a.inputSpeed < b.inputSpeed; });
}

bool sameCurve(const CurvePoints &a, const CurvePoints &b) {
    if (a.size() != b.size())
        return false;
    for (qsizetype i = 0; i < a.size(); ++i)
        if (std::abs(a[i].inputSpeed - b[i].inputSpeed) > Tolerance || std::abs(a[i].gain - b[i].gain) > Tolerance)
            return false;
    return true;
}

double Profile::gainAt(const CurvePoints &points, double inputSpeed) {
    if (points.isEmpty())
        return 1;
    if (inputSpeed <= points.first().inputSpeed)
        return points.first().gain;
    for (qsizetype i = 1; i < points.size(); ++i) {
        const CurvePoint &a = points[i - 1], &b = points[i];
        if (inputSpeed <= b.inputSpeed) {
            const double t = (inputSpeed - a.inputSpeed) / (b.inputSpeed - a.inputSpeed);
            return a.gain + t * (b.gain - a.gain);
        }
    }
    return points.last().gain;
}

QByteArray Profile::toJson() const {
    QJsonArray array;
    for (const auto &point : points)
        array.append(QJsonObject{{"input_speed", point.inputSpeed}, {"gain", point.gain}});
    QJsonObject object{{"format", Format}, {"version", Version}, {"name", name}, {"points", array}};
    if (!source.isEmpty())
        object.insert("source", source);
    return QJsonDocument(object).toJson(QJsonDocument::Indented);
}

Profile Profile::fromJson(const QByteArray &bytes, QString *error) {
    auto fail = [&](const QString &message) {
        if (error)
            *error = message;
        return Profile{};
    };
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(bytes, &parseError);
    if (!document.isObject())
        return fail(tr("This isn't a Glide profile: it isn't JSON."));
    const QJsonObject object = document.object();
    if (object.value("format").toString() != Format)
        return fail(tr("This isn't a Glide profile."));
    const int version = object.value("version").toInt(0);
    if (version < 1)
        return fail(tr("This profile has no version."));
    if (version > Version)
        return fail(tr("This profile was made by a newer version of Glide (format %1).").arg(version));

    Profile profile;
    profile.name = object.value("name").toString().trimmed();
    if (profile.name.isEmpty())
        return fail(tr("This profile has no name."));
    profile.source = object.value("source").toObject();

    const QJsonArray array = object.value("points").toArray();
    if (array.isEmpty())
        return fail(tr("This profile has no points."));
    if (array.size() > MaxPoints)
        return fail(tr("This profile has %1 points; at most %2 fit.").arg(array.size()).arg(MaxPoints));
    for (const auto &value : array) {
        const QJsonObject point = value.toObject();
        const QJsonValue speed = point.value("input_speed"), gain = point.value("gain");
        if (!speed.isDouble() || !gain.isDouble() || !std::isfinite(speed.toDouble()) || !std::isfinite(gain.toDouble()))
            return fail(tr("A point in this profile isn't a pair of numbers."));
        if (speed.toDouble() < 0 || gain.toDouble() < 0)
            return fail(tr("A point in this profile is negative."));
        profile.points.append({speed.toDouble(), gain.toDouble()});
    }
    sortPoints(profile.points);
    for (qsizetype i = 1; i < profile.points.size(); ++i)
        if (profile.points[i].inputSpeed - profile.points[i - 1].inputSpeed < Tolerance)
            return fail(tr("Two points in this profile have the same input speed."));
    if (error)
        error->clear();
    return profile;
}

Profile Profile::linear() {
    Profile profile;
    profile.name = QStringLiteral("Linear 1×");
    profile.points = {{0, 1.0}};
    profile.builtIn = true;
    return profile;
}
