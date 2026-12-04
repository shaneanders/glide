#pragma once

#include <QHash>
#include <QList>
#include <QString>

#include "profile.h"

// What Glide last wrote into an Input Entry, so Reset can bring back the
// exact Points rather than the 64 samples the config holds.
struct AppliedRecord {
    QString accelProfile;
    CurvePoints points;
    QString profileName;
    bool isNull() const { return accelProfile.isEmpty(); }
};

// Glide's own files under ~/.config/glide: one JSON file per Profile in
// profiles/, and entries.json for each Input Entry's DPI, what was applied
// to it, and the entry last worked on. Every write is atomic.
class Store {
public:
    explicit Store(const QString &directory);

    static QString defaultDirectory();
    QString directory() const { return m_directory; }

    // The built-in Profile first, then saved ones by name.
    QList<Profile> profiles() const;
    // A null name when there's no such Profile.
    Profile profile(const QString &name) const;
    bool contains(const QString &name) const;
    // "Name (2)", "Name (3)", … until one is free.
    QString uniqueName(const QString &name) const;

    bool save(const Profile &profile, QString *error);
    bool remove(const QString &name, QString *error);
    bool rename(const QString &from, const QString &to, QString *error);
    // Writes a Profile to any path, the same format as the store keeps.
    static bool write(const Profile &profile, const QString &path, QString *error);
    // Reads a Profile file, or a null name and an error.
    static Profile read(const QString &path, QString *error);

    static constexpr double DefaultDpi = 800;
    bool hasDpi(const QString &entryKey) const { return m_dpi.contains(entryKey); }
    double dpi(const QString &entryKey) const { return m_dpi.value(entryKey, DefaultDpi); }
    bool setDpi(const QString &entryKey, double dpi, QString *error);

    AppliedRecord applied(const QString &entryKey) const { return m_applied.value(entryKey); }
    bool setApplied(const QString &entryKey, const AppliedRecord &record, QString *error);

    QString lastEntry() const { return m_lastEntry; }
    bool setLastEntry(const QString &entryKey, QString *error);

private:
    void load();
    bool saveEntries(QString *error) const;
    QString fileFor(const QString &name) const;

    QString m_directory;
    // Saved Profiles by name, with the file each came from.
    QHash<QString, QString> m_files;
    QHash<QString, Profile> m_profiles;
    QHash<QString, double> m_dpi;
    QHash<QString, AppliedRecord> m_applied;
    QString m_lastEntry;
};
