#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// The Input Entries in Hyprland's Lua input config (~/.config/hypr/input.lua):
// the global `input` table of an hl.config call, and each hl.device block.
// The file is the user's own code, so it is read as Lua text and edited
// surgically: only the accel_profile field ever changes, and anything the
// reader can't be sure of is reported instead of guessed at.
struct InputEntry {
    enum Kind { Global, Device, NewDevice };

    Kind kind = Global;
    // The device name; empty for the global entry.
    QString name;
    // False with a reason when the app can't safely edit this entry.
    bool editable = true;
    QString problem;
    // The accel_profile string the entry holds, if it has one.
    bool hasAccelProfile = false;
    QString accelProfile;

    // "input" or "device:<name>", stable across runs.
    QString key() const;
    static QString globalKey() { return QStringLiteral("input"); }
    static QString deviceKey(const QString &name) { return QStringLiteral("device:") + name; }
};

namespace HyprInput {
// The global entry first, then device blocks in file order. The global entry
// is always there, even when no hl.config sets an input table.
QList<InputEntry> parse(const QString &text);

// The file text with the entry's accel_profile set to value, or a null string
// and an error. A device without a block gets one appended.
QString setAccelProfile(const QString &text, const QString &key, const QString &value, QString *error);
// The file text without the entry's accel_profile field.
QString removeAccelProfile(const QString &text, const QString &key, QString *error);

// Pointer names from `hyprctl devices -j`, without virtual devices.
QStringList pointerNames(const QByteArray &devicesJson);

// Device blocks plus connected pointers that have none, as NewDevice entries.
QList<InputEntry> withConnected(QList<InputEntry> entries, const QStringList &pointers);
}
