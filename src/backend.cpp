#include "backend.h"

#include <QDir>
#include <QLocale>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>
#include <cmath>

#include "filepicker.h"

namespace {
// Points closer than this along the Input Speed axis would be on top of each
// other in libinput's curve, and on the grid.
constexpr double MinimumGap = 0.01;

QVariantMap toMap(const CurvePoint &point) {
    return {{"inputSpeed", point.inputSpeed}, {"gain", point.gain}};
}
}

// PointModel

QVariant PointModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_points.size())
        return {};
    const CurvePoint &point = m_points[index.row()];
    switch (role) {
    case InputSpeedRole: return point.inputSpeed;
    case GainRole: return point.gain;
    case OutputSpeedRole: return point.inputSpeed * point.gain;
    }
    return {};
}

QHash<int, QByteArray> PointModel::roleNames() const {
    return {{InputSpeedRole, "inputSpeed"}, {GainRole, "gain"}, {OutputSpeedRole, "outputSpeed"}};
}

void PointModel::replace(const CurvePoints &points) {
    if (points == m_points)
        return;
    if (points.size() == m_points.size()) {
        m_points = points;
        emit dataChanged(index(0), index(int(m_points.size()) - 1));
        return;
    }
    beginResetModel();
    m_points = points;
    endResetModel();
}

void PointModel::update(int row, const CurvePoint &point) {
    m_points[row] = point;
    emit dataChanged(index(row), index(row));
}

void PointModel::insert(int row, const CurvePoint &point) {
    beginInsertRows({}, row, row);
    m_points.insert(row, point);
    endInsertRows();
}

void PointModel::remove(int row) {
    beginRemoveRows({}, row, row);
    m_points.removeAt(row);
    endRemoveRows();
}

// Backend

Backend::Backend(Store *store, HyprConfig *hypr, FilePicker *picker, QObject *parent)
    : QObject(parent), m_store(store), m_hypr(hypr), m_picker(picker) {
    if (m_picker) {
        connect(m_picker, &FilePicker::openSelected, this, [this](const QUrl &url) { importFile(url.toLocalFile()); });
        connect(m_picker, &FilePicker::saveSelected, this, [this](const QUrl &url) { exportFile(url.toLocalFile()); });
        connect(m_picker, &FilePicker::failed, this, [this](const QString &message) { say(message, true); });
    }

    m_entries = m_hypr->entries();
    const QString last = m_store->lastEntry();
    m_entryKey = InputEntry::globalKey();
    for (const auto &e : m_entries)
        if (e.key() == last)
            m_entryKey = last;

    // The window opens on what's applied, and that isn't an edit to undo.
    const AppliedView view = appliedView();
    m_points.replace(view.points);
    m_profileName = view.profileName;
    m_conversion = toLibinput(points(), dpi());
    markClean();
}

InputEntry Backend::entry() const {
    for (const auto &e : m_entries)
        if (e.key() == m_entryKey)
            return e;
    InputEntry missing;
    missing.kind = InputEntry::NewDevice;
    missing.name = m_entryKey.mid(InputEntry::deviceKey({}).size());
    return missing;
}

QVariantList Backend::entries() const {
    QVariantList list;
    for (const auto &e : m_entries) {
        const QString kind = e.kind == InputEntry::Global ? "global" : e.kind == InputEntry::Device ? "device" : "new";
        const QString label = e.kind == InputEntry::Global ? tr("All mice (input)")
                            : e.kind == InputEntry::NewDevice ? tr("%1 (new)").arg(e.name)
                            : e.name;
        list.append(QVariantMap{{"key", e.key()}, {"label", label}, {"kind", kind},
                                {"editable", e.editable}, {"problem", e.problem}});
    }
    return list;
}

int Backend::currentEntryIndex() const {
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries[i].key() == m_entryKey)
            return i;
    return -1;
}

void Backend::setCurrentEntry(const QString &key) {
    if (key == m_entryKey)
        return;
    // Choosing an entry only chooses where Apply writes; the curve stays.
    m_entryKey = key;
    QString error;
    if (!m_store->setLastEntry(key, &error))
        say(error, true);
    m_conversion = toLibinput(points(), dpi());
    emit entriesChanged();
    emit curveChanged();
}

void Backend::setDpi(double value) {
    if (std::abs(value - dpi()) < 1e-9 && !dpiAssumed())
        return;
    QString error;
    if (!m_store->setDpi(m_entryKey, value, &error)) {
        say(error, true);
        return;
    }
    m_conversion = toLibinput(points(), dpi());
    emit entriesChanged();
    emit curveChanged();
}

Backend::AppliedView Backend::appliedView() const { return describeApplied(*m_store, entry()); }

Backend::AppliedView Backend::describeApplied(const Store &store, const InputEntry &e) {
    AppliedView view;
    const QString key = e.key();
    const double dpi = store.dpi(key);
    if (!e.hasAccelProfile) {
        view.label = tr("Nothing set (Hyprland's default)");
        return view;
    }
    const LibinputCurve applied = LibinputCurve::fromAccelProfile(e.accelProfile);
    if (!applied.isValid()) {
        view.label = e.accelProfile.trimmed();
        return view;
    }

    view.custom = true;
    const AppliedRecord record = store.applied(key);
    const bool ours = record.accelProfile == e.accelProfile;
    view.points = ours ? record.points : pointsFromLibinput(applied, dpi);

    auto matches = [&](const QString &name) {
        const Profile profile = store.profile(name);
        return !profile.name.isNull() && toLibinput(profile.points, dpi).curve.sameAs(applied);
    };
    if (ours && matches(record.profileName)) {
        view.profileName = record.profileName;
    } else {
        for (const auto &profile : store.profiles())
            if (matches(profile.name)) {
                view.profileName = profile.name;
                break;
            }
    }
    if (!view.profileName.isEmpty())
        view.points = store.profile(view.profileName).points;
    view.label = !view.profileName.isEmpty() ? view.profileName
               : ours ? tr("Unsaved curve")
               : tr("Unsaved curve (from config)");
    return view;
}

QString Backend::appliedLabel() const { return appliedView().label; }

QVariantList Backend::profiles() const {
    QVariantList list;
    for (const auto &profile : m_store->profiles())
        list.append(QVariantMap{{"name", profile.name}, {"builtIn", profile.builtIn}});
    return list;
}

QString Backend::curveLabel() const {
    return m_profileName.isEmpty() ? tr("Unsaved curve") : m_profileName;
}

bool Backend::modified() const {
    const Profile profile = m_store->profile(m_profileName);
    return !profile.name.isNull() && !sameCurve(points(), profile.points);
}

bool Backend::hasUnsavedChanges() const {
    if (!m_profileName.isEmpty() && m_store->contains(m_profileName))
        return modified();
    return !points().isEmpty() && !sameCurve(points(), m_clean);
}

void Backend::setSelectedPoint(int index) {
    if (index < -1 || index >= pointCount() || index == m_selected)
        return;
    m_selected = index;
    emit curveChanged();
}

QVariantList Backend::curve() const {
    QVariantList list;
    for (const auto &point : points())
        list.append(toMap(point));
    return list;
}

QVariantList Backend::samples() const {
    QVariantList list;
    const LibinputCurve &c = m_conversion.curve;
    if (!m_conversion.error.isEmpty() || !c.isValid())
        return list;
    for (qsizetype i = 1; i < c.values.size(); ++i) {
        const double device = i * c.step;
        list.append(QVariantMap{{"inputSpeed", inputSpeed(device, dpi())}, {"gain", c.values[i] / device}});
    }
    return list;
}

// Editing

void Backend::pushUndo() {
    if (m_inGesture) {
        m_gestureChanged = true;
        return;
    }
    m_undo.append(current());
    m_redo.clear();
}

void Backend::curveEdited() {
    m_conversion = toLibinput(points(), dpi());
    emit curveChanged();
}

void Backend::markClean() { m_clean = points(); }

void Backend::restore(const EditorState &state) {
    m_points.replace(state.points);
    m_profileName = state.profileName;
    m_selected = state.selected < pointCount() ? state.selected : -1;
    curveEdited();
}

void Backend::beginGesture() {
    if (m_inGesture)
        return;
    m_undo.append(current());
    m_redo.clear();
    m_inGesture = true;
    m_gestureChanged = false;
}

void Backend::endGesture() {
    if (!m_inGesture)
        return;
    m_inGesture = false;
    // A click that moved nothing leaves nothing to undo.
    if (!m_gestureChanged && !m_undo.isEmpty() && sameCurve(m_undo.last().points, points()))
        m_undo.removeLast();
    emit curveChanged();
}

int Backend::addPoint(double speed, double gain) {
    speed = std::max(0.0, speed);
    gain = std::max(0.0, gain);
    if (pointCount() >= Profile::MaxPoints) {
        say(tr("A curve holds at most %1 points.").arg(Profile::MaxPoints), true);
        return -1;
    }
    int row = 0;
    while (row < pointCount() && points()[row].inputSpeed < speed)
        ++row;
    if ((row < pointCount() && points()[row].inputSpeed - speed < MinimumGap) ||
        (row > 0 && speed - points()[row - 1].inputSpeed < MinimumGap))
        return -1;
    pushUndo();
    m_points.insert(row, {speed, gain});
    m_selected = row;
    curveEdited();
    return row;
}

void Backend::movePoint(int index, double speed, double gain) {
    if (index < 0 || index >= pointCount())
        return;
    // Neighbours stop a dragged Point, so the order never changes under the pointer.
    const double low = index > 0 ? points()[index - 1].inputSpeed + MinimumGap : 0.0;
    const double high = index + 1 < pointCount() ? points()[index + 1].inputSpeed - MinimumGap : 1e9;
    const CurvePoint moved{std::clamp(speed, low, std::max(low, high)), std::max(0.0, gain)};
    if (moved == points()[index])
        return;
    pushUndo();
    m_points.update(index, moved);
    curveEdited();
}

void Backend::setPointInputSpeed(int index, double speed) {
    if (index < 0 || index >= pointCount() || !std::isfinite(speed))
        return;
    speed = std::max(0.0, speed);
    for (int i = 0; i < pointCount(); ++i)
        if (i != index && std::abs(points()[i].inputSpeed - speed) < MinimumGap) {
            say(tr("There's already a point at %1 in/s.").arg(QLocale().toString(points()[i].inputSpeed, 'f', 2)), true);
            emit curveChanged();
            return;
        }
    if (points()[index].inputSpeed == speed)
        return;
    // A typed speed can pass its neighbours; the rows stay sorted and the
    // selection follows the Point.
    pushUndo();
    CurvePoints edited = points();
    const double gain = edited[index].gain;
    edited.removeAt(index);
    int row = 0;
    while (row < edited.size() && edited[row].inputSpeed < speed)
        ++row;
    edited.insert(row, {speed, gain});
    m_points.replace(edited);
    m_selected = row;
    curveEdited();
}

void Backend::setPointGain(int index, double gain) {
    if (index < 0 || index >= pointCount() || !std::isfinite(gain))
        return;
    movePoint(index, points()[index].inputSpeed, gain);
}

void Backend::removePoint(int index) {
    if (index < 0 || index >= pointCount())
        return;
    pushUndo();
    m_points.remove(index);
    m_selected = std::min(index, pointCount() - 1);
    curveEdited();
}

void Backend::undo() {
    if (m_undo.isEmpty())
        return;
    m_redo.append(current());
    restore(m_undo.takeLast());
}

void Backend::redo() {
    if (m_redo.isEmpty())
        return;
    m_undo.append(current());
    restore(m_redo.takeLast());
}

// Profiles

void Backend::loadProfile(const QString &name) {
    const Profile profile = m_store->profile(name);
    if (profile.name.isNull())
        return;
    pushUndo();
    m_points.replace(profile.points);
    m_profileName = profile.name;
    m_selected = -1;
    markClean();
    curveEdited();
}

bool Backend::save() {
    const Profile existing = m_store->profile(m_profileName);
    if (existing.name.isNull() || existing.builtIn)
        return false;
    Profile profile = existing;
    profile.points = points();
    QString error;
    if (!m_store->save(profile, &error)) {
        say(error, true);
        return true;
    }
    markClean();
    say(tr("Saved %1.").arg(profile.name));
    emit profilesChanged();
    emit curveChanged();
    emit entriesChanged();
    return true;
}

bool Backend::saveAs(const QString &rawName) {
    const QString name = rawName.trimmed();
    if (name.isEmpty()) {
        say(tr("A profile needs a name."), true);
        return false;
    }
    if (m_store->contains(name)) {
        say(tr("There's already a profile called %1.").arg(name), true);
        return false;
    }
    if (points().isEmpty()) {
        say(tr("Place at least one point before saving."), true);
        return false;
    }
    Profile profile;
    profile.name = name;
    profile.points = points();
    profile.source = m_store->profile(m_profileName).source;
    QString error;
    if (!m_store->save(profile, &error)) {
        say(error, true);
        return false;
    }
    m_profileName = name;
    markClean();
    say(tr("Saved %1.").arg(name));
    emit profilesChanged();
    emit curveChanged();
    emit entriesChanged();
    return true;
}

bool Backend::renameProfile(const QString &from, const QString &to) {
    QString error;
    if (!m_store->rename(from, to, &error)) {
        say(error, true);
        return false;
    }
    if (m_profileName == from)
        m_profileName = to.trimmed();
    for (auto &state : m_undo)
        if (state.profileName == from)
            state.profileName = to.trimmed();
    emit profilesChanged();
    emit curveChanged();
    emit entriesChanged();
    return true;
}

bool Backend::deleteProfile(const QString &name) {
    QString error;
    if (!m_store->remove(name, &error)) {
        say(error, true);
        return false;
    }
    // The curve stays in the grid, now as an unsaved one.
    if (m_profileName == name) {
        m_profileName.clear();
        m_clean.clear();
    }
    say(tr("Deleted %1.").arg(name));
    emit profilesChanged();
    emit curveChanged();
    emit entriesChanged();
    return true;
}

void Backend::importProfile() {
    if (m_picker)
        m_picker->openProfile();
}

void Backend::importFile(const QString &path) {
    QString error;
    const Profile profile = Store::read(path, &error);
    if (profile.name.isNull()) {
        say(error, true);
        return;
    }
    if (m_store->contains(profile.name)) {
        m_pendingImport = profile;
        emit importConflict(profile.name);
        return;
    }
    finishImport(profile);
}

void Backend::resolveImport(const QString &choice) {
    Profile profile = m_pendingImport;
    m_pendingImport = {};
    if (profile.name.isNull())
        return;
    // The built-in Profile can't be replaced, so a clash with it keeps both.
    if (choice == QLatin1String("keep") || (choice == QLatin1String("replace") && m_store->profile(profile.name).builtIn))
        profile.name = m_store->uniqueName(profile.name);
    else if (choice != QLatin1String("replace"))
        return;
    finishImport(profile);
}

bool Backend::finishImport(Profile profile) {
    QString error;
    if (!m_store->save(profile, &error)) {
        say(error, true);
        return false;
    }
    emit profilesChanged();
    loadProfile(profile.name);
    say(tr("Imported %1.").arg(profile.name));
    return true;
}

void Backend::exportProfile() {
    if (!m_picker)
        return;
    if (points().isEmpty()) {
        say(tr("Place at least one point before exporting."), true);
        return;
    }
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QString base = (m_profileName.isEmpty() ? QStringLiteral("curve") : m_profileName).toLower();
    base.replace(QRegularExpression(QStringLiteral("[^\\w.-]+")), "-");
    m_picker->saveProfile(QUrl::fromLocalFile((QDir(documents).exists() ? documents : QDir::homePath()) + "/" + base + ".json"));
}

bool Backend::exportFile(const QString &path) {
    // What's exported is what's on the grid, under the Profile's name.
    Profile profile = m_store->profile(m_profileName);
    if (profile.name.isNull())
        profile.name = tr("Unsaved curve");
    profile.points = points();
    QString error;
    if (!Store::write(profile, path, &error)) {
        say(error, true);
        return false;
    }
    say(tr("Exported %1 to %2.").arg(profile.name, path));
    return true;
}

// Hyprland

bool Backend::apply() {
    const InputEntry e = entry();
    if (!e.editable) {
        say(e.problem, true);
        return false;
    }
    if (points().isEmpty()) {
        say(tr("Place at least one point before applying."), true);
        return false;
    }
    if (!m_conversion.error.isEmpty()) {
        say(m_conversion.error, true);
        return false;
    }
    const QString accelProfile = m_conversion.curve.toAccelProfile();
    const HyprConfig::Result result = m_hypr->setAccelProfile(m_entryKey, accelProfile);
    if (!result.ok) {
        say(result.error, true);
        return false;
    }
    QString error;
    const QString name = modified() ? QString() : m_profileName;
    if (!m_store->setApplied(m_entryKey, {accelProfile, points(), name}, &error))
        say(error, true);
    markClean();
    refreshEntries();
    const QString target = e.kind == InputEntry::Global ? tr("all mice") : e.name;
    if (!result.warning.isEmpty())
        say(result.warning, true);
    else if (error.isEmpty())
        say(tr("Applied to %1.").arg(target));
    emit curveChanged();
    return true;
}

void Backend::reset() {
    refreshEntries();
    const AppliedView view = appliedView();
    pushUndo();
    m_points.replace(view.points);
    m_profileName = view.profileName;
    m_selected = -1;
    markClean();
    curveEdited();
}

bool Backend::removeCurve() {
    const InputEntry e = entry();
    if (!e.editable) {
        say(e.problem, true);
        return false;
    }
    const HyprConfig::Result result = m_hypr->removeAccelProfile(m_entryKey);
    if (!result.ok) {
        say(result.error, true);
        return false;
    }
    QString error;
    if (!m_store->setApplied(m_entryKey, {}, &error))
        say(error, true);
    refreshEntries();
    if (!result.warning.isEmpty())
        say(result.warning, true);
    else
        say(tr("Removed the curve from %1.").arg(e.kind == InputEntry::Global ? tr("all mice") : e.name));
    return true;
}

void Backend::refreshEntries() {
    m_entries = m_hypr->entries();
    emit entriesChanged();
}

void Backend::say(const QString &message, bool error) {
    m_message = message;
    m_messageIsError = error;
    emit messageChanged();
}

void Backend::clearMessage() { say({}); }

double Backend::inputSpeedForPointerSpeed(double pixelsPerMillisecond) const {
    const LibinputCurve applied = LibinputCurve::fromAccelProfile(entry().accelProfile);
    const double device = applied.isValid() ? applied.deviceSpeedFor(pixelsPerMillisecond) : pixelsPerMillisecond;
    return inputSpeed(device, dpi());
}
