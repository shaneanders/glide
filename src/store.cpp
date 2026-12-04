#include "store.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

namespace {
QString tr(const char *text) { return QCoreApplication::translate("Store", text); }

bool writeAtomically(const QString &path, const QByteArray &bytes, QString *error) {
    QSaveFile file(path);
    if (!QDir().mkpath(QFileInfo(path).absolutePath()) || !file.open(QIODevice::WriteOnly) ||
        file.write(bytes) != bytes.size() || !file.commit()) {
        if (error)
            *error = tr("Couldn't write %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

QJsonArray pointsToJson(const CurvePoints &points) {
    QJsonArray array;
    for (const auto &point : points)
        array.append(QJsonObject{{"input_speed", point.inputSpeed}, {"gain", point.gain}});
    return array;
}

CurvePoints pointsFromJson(const QJsonArray &array) {
    CurvePoints points;
    for (const auto &value : array)
        points.append({value.toObject().value("input_speed").toDouble(), value.toObject().value("gain").toDouble()});
    return points;
}
}

Store::Store(const QString &directory) : m_directory(directory) { load(); }

QString Store::defaultDirectory() {
    const QString overridden = qEnvironmentVariable("GLIDE_CONFIG_DIR");
    if (!overridden.isEmpty())
        return overridden;
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/glide";
}

void Store::load() {
    const QDir profiles(m_directory + "/profiles");
    for (const auto &info : profiles.entryInfoList({"*.json"}, QDir::Files, QDir::Name)) {
        // A file that doesn't read is left where it is rather than deleted;
        // it may be from a newer Glide.
        const Profile profile = read(info.filePath(), nullptr);
        if (profile.name.isNull() || m_profiles.contains(profile.name) || profile.name == Profile::linear().name)
            continue;
        m_profiles.insert(profile.name, profile);
        m_files.insert(profile.name, info.filePath());
    }

    QFile file(m_directory + "/entries.json");
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    m_lastEntry = object.value("last_entry").toString();
    const QJsonObject entries = object.value("entries").toObject();
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        const QJsonObject entry = it.value().toObject();
        if (entry.value("dpi").toDouble() > 0)
            m_dpi.insert(it.key(), entry.value("dpi").toDouble());
        const QJsonObject applied = entry.value("applied").toObject();
        if (!applied.value("accel_profile").toString().isEmpty())
            m_applied.insert(it.key(), {applied.value("accel_profile").toString(),
                                        pointsFromJson(applied.value("points").toArray()),
                                        applied.value("profile").toString()});
    }
}

bool Store::saveEntries(QString *error) const {
    QJsonObject entries;
    QStringList keys = m_dpi.keys() + m_applied.keys();
    keys.removeDuplicates();
    for (const auto &key : keys) {
        QJsonObject entry;
        if (m_dpi.contains(key))
            entry.insert("dpi", m_dpi.value(key));
        const AppliedRecord record = m_applied.value(key);
        if (!record.isNull())
            entry.insert("applied", QJsonObject{{"accel_profile", record.accelProfile},
                                                {"points", pointsToJson(record.points)},
                                                {"profile", record.profileName}});
        entries.insert(key, entry);
    }
    QJsonObject object{{"entries", entries}};
    if (!m_lastEntry.isEmpty())
        object.insert("last_entry", m_lastEntry);
    return writeAtomically(m_directory + "/entries.json", QJsonDocument(object).toJson(), error);
}

QList<Profile> Store::profiles() const {
    QList<Profile> saved = m_profiles.values();
    std::sort(saved.begin(), saved.end(), [](const Profile &a, const Profile &b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    return QList<Profile>{Profile::linear()} + saved;
}

Profile Store::profile(const QString &name) const {
    if (name == Profile::linear().name)
        return Profile::linear();
    return m_profiles.value(name);
}

bool Store::contains(const QString &name) const {
    return name == Profile::linear().name || m_profiles.contains(name);
}

QString Store::uniqueName(const QString &name) const {
    if (!contains(name))
        return name;
    for (int n = 2;; ++n) {
        const QString candidate = QStringLiteral("%1 (%2)").arg(name).arg(n);
        if (!contains(candidate))
            return candidate;
    }
}

QString Store::fileFor(const QString &name) const {
    if (m_files.contains(name))
        return m_files.value(name);
    // A readable file name from the Profile's name; the name itself lives in
    // the file, so two names that clean up alike just get numbered.
    static const QRegularExpression unsafe(QStringLiteral("[^\\w.-]+"));
    QString base = name.toLower().replace(unsafe, "-");
    base.remove(QRegularExpression("^[-.]+|-+$"));
    if (base.isEmpty())
        base = QStringLiteral("profile");
    const QString directory = m_directory + "/profiles/";
    const QStringList taken = m_files.values();
    QString path = directory + base + ".json";
    for (int n = 2; taken.contains(path) || QFile::exists(path); ++n)
        path = directory + QStringLiteral("%1-%2.json").arg(base).arg(n);
    return path;
}

bool Store::save(const Profile &profile, QString *error) {
    if (profile.name.trimmed().isEmpty()) {
        *error = tr("A profile needs a name.");
        return false;
    }
    if (profile.name == Profile::linear().name) {
        *error = tr("%1 is built in and can't be changed. Save it under another name.").arg(profile.name);
        return false;
    }
    Profile saved = profile;
    saved.builtIn = false;
    sortPoints(saved.points);
    const QString path = fileFor(saved.name);
    if (!write(saved, path, error))
        return false;
    m_profiles.insert(saved.name, saved);
    m_files.insert(saved.name, path);
    return true;
}

bool Store::remove(const QString &name, QString *error) {
    if (!m_profiles.contains(name)) {
        *error = name == Profile::linear().name ? tr("%1 is built in and can't be deleted.").arg(name)
                                                : tr("There's no profile called %1.").arg(name);
        return false;
    }
    const QString path = m_files.value(name);
    if (QFile::exists(path) && !QFile::remove(path)) {
        *error = tr("Couldn't delete %1.").arg(path);
        return false;
    }
    m_profiles.remove(name);
    m_files.remove(name);
    return true;
}

bool Store::rename(const QString &from, const QString &to, QString *error) {
    const QString name = to.trimmed();
    if (from == name)
        return true;
    if (!m_profiles.contains(from)) {
        *error = tr("%1 is built in and can't be renamed.").arg(from);
        return false;
    }
    if (name.isEmpty() || contains(name)) {
        *error = name.isEmpty() ? tr("A profile needs a name.") : tr("There's already a profile called %1.").arg(name);
        return false;
    }
    const Profile original = m_profiles.value(from);
    Profile profile = original;
    profile.name = name;
    const QString oldPath = m_files.value(from);
    m_files.remove(from);
    m_profiles.remove(from);
    if (!save(profile, error)) {
        m_files.insert(from, oldPath);
        m_profiles.insert(from, original);
        return false;
    }
    QFile::remove(oldPath);
    return true;
}

bool Store::write(const Profile &profile, const QString &path, QString *error) {
    return writeAtomically(path, profile.toJson(), error);
}

Profile Store::read(const QString &path, QString *error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = tr("Couldn't open %1: %2").arg(path, file.errorString());
        return {};
    }
    return Profile::fromJson(file.readAll(), error);
}

bool Store::setDpi(const QString &entryKey, double dpi, QString *error) {
    if (!(dpi > 0)) {
        *error = tr("DPI must be more than zero.");
        return false;
    }
    m_dpi.insert(entryKey, dpi);
    return saveEntries(error);
}

bool Store::setApplied(const QString &entryKey, const AppliedRecord &record, QString *error) {
    if (record.isNull())
        m_applied.remove(entryKey);
    else
        m_applied.insert(entryKey, record);
    return saveEntries(error);
}

bool Store::setLastEntry(const QString &entryKey, QString *error) {
    if (m_lastEntry == entryKey)
        return true;
    m_lastEntry = entryKey;
    return saveEntries(error);
}
