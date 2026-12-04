#pragma once

#include <QList>
#include <QString>

#include "profile.h"

// What libinput's custom acceleration profile accepts: output speeds at evenly
// spaced device speeds (0, step, 2·step, …), both in device units per
// millisecond, joined by straight lines and continued past the last one along
// the line through the last two.
struct LibinputCurve {
    double step = 0;
    QList<double> values;

    // libinput's own limits (filter-custom.c); Hyprland passes them through.
    static constexpr int MaxPoints = 64;
    static constexpr double MaxStep = 10000;
    static constexpr double MaxValue = 10000;

    bool isValid() const { return step > 0 && values.size() >= 2; }
    // The value of Hyprland's accel_profile, "custom <step> <v0> <v1> …".
    QString toAccelProfile() const;
    // A null curve when the text is not a custom profile.
    static LibinputCurve fromAccelProfile(const QString &accelProfile);

    // Output speed for a device speed, the way libinput computes it.
    double outputAt(double deviceSpeed) const;
    // The device speed that produces an output speed, for the live marker.
    double deviceSpeedFor(double outputSpeed) const;

    // Same step and values, to the precision the config string carries.
    bool sameAs(const LibinputCurve &other) const;
};

struct Conversion {
    LibinputCurve curve;
    // Set when the curve can't be applied at all.
    QString error;
    // Set when it can, but not quite as drawn.
    QString warning;
};

// A Profile's Points for a mouse at this DPI. Uses every sample libinput
// allows with the smallest step that reaches the last Point, then one more so
// the Gain stays constant past it.
Conversion toLibinput(const CurvePoints &points, double dpi);

// Points that reproduce a Libinput Curve at this DPI, dropping samples that
// sit on a straight line between their neighbours.
CurvePoints pointsFromLibinput(const LibinputCurve &curve, double dpi);

// Inches per second of mouse travel to device units per millisecond.
inline double deviceSpeed(double inputSpeed, double dpi) { return inputSpeed * dpi / 1000.0; }
inline double inputSpeed(double deviceSpeed, double dpi) { return deviceSpeed * 1000.0 / dpi; }
