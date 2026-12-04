#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>

// One placed Point: how fast the mouse moves (inches per second) and how much
// that movement is amplified.
struct CurvePoint {
    double inputSpeed = 0;
    double gain = 1;
    bool operator==(const CurvePoint &other) const;
};

using CurvePoints = QList<CurvePoint>;

// A named acceleration curve that belongs to no device. Between Points the
// Gain is a straight line; below the first Point and above the last it stays
// at that Point's Gain.
struct Profile {
    QString name;
    CurvePoints points;
    QJsonObject source;
    bool builtIn = false;

    static constexpr const char *Format = "glide-profile";
    static constexpr int Version = 1;
    // libinput takes at most 64 points, so a Profile holds no more than that,
    // and placing a Point always means one libinput can use.
    static constexpr int MaxPoints = 64;

    double gainAt(double inputSpeed) const { return gainAt(points, inputSpeed); }
    static double gainAt(const CurvePoints &points, double inputSpeed);

    QByteArray toJson() const;
    // Null name and an error message when the bytes are not a Profile this
    // version can read.
    static Profile fromJson(const QByteArray &bytes, QString *error);

    // The built-in Profile that makes the mouse move one to one.
    static Profile linear();
};

// Sorted by Input Speed, which is the order Points are always kept in.
void sortPoints(CurvePoints &points);
// Two curves are the same when every Point matches to well within what a
// person could place on the grid.
bool sameCurve(const CurvePoints &a, const CurvePoints &b);
