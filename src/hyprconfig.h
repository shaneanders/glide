#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include "hyprinput.h"

// Hyprland as Glide sees it: the input.lua file the Input Entries live in,
// and hyprctl for the connected mice, reloading, and config errors.
class HyprConfig {
public:
    // Empty arguments mean the real ~/.config/hypr/input.lua and hyprctl.
    explicit HyprConfig(const QString &inputFile = {}, const QString &hyprctl = {});

    QString inputFile() const { return m_inputFile; }

    // Every Input Entry, including connected mice without a block. When the
    // file can't be read, the global entry carries the reason.
    QList<InputEntry> entries() const;

    struct Result {
        bool ok = false;
        QString error;
        // Set when the file was written but Hyprland had something to say.
        QString warning;
    };
    Result setAccelProfile(const QString &entryKey, const QString &accelProfile) const;
    Result removeAccelProfile(const QString &entryKey) const;

private:
    Result write(const QString &text) const;
    QString run(const QStringList &arguments, bool *ok) const;
    bool readText(QString *text, QString *error) const;

    QString m_inputFile;
    QString m_hyprctl;
};
