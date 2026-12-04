#pragma once

#include <QAbstractListModel>
#include <QObject>
#include <QVariantList>

#include "hyprconfig.h"
#include "libinputcurve.h"
#include "profile.h"
#include "store.h"

class FilePicker;

// The Points under the grid, one row each. Rows update in place while a Point
// is dragged or typed into, so a field being edited is never rebuilt.
class PointModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Role { InputSpeedRole = Qt::UserRole + 1, GainRole, OutputSpeedRole };

    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_points.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    const CurvePoints &points() const { return m_points; }
    void replace(const CurvePoints &points);
    void update(int row, const CurvePoint &point);
    void insert(int row, const CurvePoint &point);
    void remove(int row);

private:
    CurvePoints m_points;
};

// The window's state: which Input Entry Apply writes to, the curve being
// edited and the Profile it came from, and the undo history of those edits.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)
    Q_PROPERTY(QString currentEntry READ currentEntry WRITE setCurrentEntry NOTIFY entriesChanged)
    Q_PROPERTY(int currentEntryIndex READ currentEntryIndex NOTIFY entriesChanged)
    Q_PROPERTY(bool entryEditable READ entryEditable NOTIFY entriesChanged)
    Q_PROPERTY(QString entryProblem READ entryProblem NOTIFY entriesChanged)
    Q_PROPERTY(double dpi READ dpi WRITE setDpi NOTIFY entriesChanged)
    Q_PROPERTY(bool dpiAssumed READ dpiAssumed NOTIFY entriesChanged)
    Q_PROPERTY(QString appliedLabel READ appliedLabel NOTIFY entriesChanged)
    Q_PROPERTY(bool hasAppliedCurve READ hasAppliedCurve NOTIFY entriesChanged)
    Q_PROPERTY(QString inputFile READ inputFile CONSTANT)

    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
    Q_PROPERTY(QString profileName READ profileName NOTIFY curveChanged)
    Q_PROPERTY(QString curveLabel READ curveLabel NOTIFY curveChanged)
    Q_PROPERTY(bool profileBuiltIn READ profileBuiltIn NOTIFY curveChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY curveChanged)
    Q_PROPERTY(bool hasUnsavedChanges READ hasUnsavedChanges NOTIFY curveChanged)
    Q_PROPERTY(PointModel *points READ pointModel CONSTANT)
    Q_PROPERTY(int pointCount READ pointCount NOTIFY curveChanged)
    Q_PROPERTY(int selectedPoint READ selectedPoint WRITE setSelectedPoint NOTIFY curveChanged)
    Q_PROPERTY(QVariantList curve READ curve NOTIFY curveChanged)
    Q_PROPERTY(QVariantList samples READ samples NOTIFY curveChanged)
    Q_PROPERTY(QString conversionError READ conversionError NOTIFY curveChanged)
    Q_PROPERTY(QString conversionWarning READ conversionWarning NOTIFY curveChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY curveChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY curveChanged)

    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(bool messageIsError READ messageIsError NOTIFY messageChanged)

public:
    Backend(Store *store, HyprConfig *hypr, FilePicker *picker, QObject *parent = nullptr);

    // What an entry's Applied Curve is: the Points to show for it, the saved
    // Profile it matches, and how to name it.
    struct AppliedView {
        CurvePoints points;
        QString profileName;
        QString label;
        bool custom = false;
    };
    static AppliedView describeApplied(const Store &store, const InputEntry &entry);

    QVariantList entries() const;
    QString currentEntry() const { return m_entryKey; }
    void setCurrentEntry(const QString &key);
    int currentEntryIndex() const;
    bool entryEditable() const { return entry().editable; }
    QString entryProblem() const { return entry().problem; }
    double dpi() const { return m_store->dpi(m_entryKey); }
    void setDpi(double dpi);
    bool dpiAssumed() const { return !m_store->hasDpi(m_entryKey); }
    QString appliedLabel() const;
    bool hasAppliedCurve() const { return entry().hasAccelProfile; }
    QString inputFile() const { return m_hypr->inputFile(); }

    QVariantList profiles() const;
    QString profileName() const { return m_profileName; }
    QString curveLabel() const;
    bool profileBuiltIn() const { return m_store->profile(m_profileName).builtIn; }
    bool modified() const;
    bool hasUnsavedChanges() const;
    PointModel *pointModel() { return &m_points; }
    const CurvePoints &points() const { return m_points.points(); }
    int pointCount() const { return int(points().size()); }
    int selectedPoint() const { return m_selected; }
    void setSelectedPoint(int index);
    QVariantList curve() const;
    QVariantList samples() const;
    QString conversionError() const { return m_conversion.error; }
    QString conversionWarning() const { return m_conversion.warning; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }

    QString message() const { return m_message; }
    bool messageIsError() const { return m_messageIsError; }

    // Editing the curve. Dragging is one gesture: everything between
    // beginGesture and endGesture undoes in one step.
    Q_INVOKABLE int addPoint(double inputSpeed, double gain);
    Q_INVOKABLE void movePoint(int index, double inputSpeed, double gain);
    Q_INVOKABLE void setPointInputSpeed(int index, double inputSpeed);
    Q_INVOKABLE void setPointGain(int index, double gain);
    Q_INVOKABLE void removePoint(int index);
    Q_INVOKABLE void beginGesture();
    Q_INVOKABLE void endGesture();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    Q_INVOKABLE void loadProfile(const QString &name);
    // False when the curve has no saved Profile to save into; ask for a name.
    Q_INVOKABLE bool save();
    Q_INVOKABLE bool saveAs(const QString &name);
    Q_INVOKABLE bool renameProfile(const QString &from, const QString &to);
    Q_INVOKABLE bool deleteProfile(const QString &name);
    Q_INVOKABLE void importProfile();
    Q_INVOKABLE void importFile(const QString &path);
    // "replace", "keep" (both), or anything else to cancel.
    Q_INVOKABLE void resolveImport(const QString &choice);
    Q_INVOKABLE void exportProfile();
    Q_INVOKABLE bool exportFile(const QString &path);

    Q_INVOKABLE bool apply();
    Q_INVOKABLE void reset();
    Q_INVOKABLE bool removeCurve();
    Q_INVOKABLE void refreshEntries();
    Q_INVOKABLE void clearMessage();

    // The Input Speed behind a pointer speed (pixels per millisecond), from
    // the entry's Applied Curve. Approximate: the app only sees the pointer
    // after acceleration, in layout pixels rather than libinput's units.
    Q_INVOKABLE double inputSpeedForPointerSpeed(double pixelsPerMillisecond) const;

signals:
    void entriesChanged();
    void profilesChanged();
    void curveChanged();
    void messageChanged();
    void importConflict(const QString &name);

private:
    struct EditorState {
        CurvePoints points;
        QString profileName;
        int selected = -1;
    };
    InputEntry entry() const;
    AppliedView appliedView() const;
    EditorState current() const { return {points(), m_profileName, m_selected}; }
    void restore(const EditorState &state);
    void pushUndo();
    void curveEdited();
    void markClean();
    void say(const QString &message, bool error = false);
    bool finishImport(Profile profile);

    Store *m_store;
    HyprConfig *m_hypr;
    FilePicker *m_picker;

    QList<InputEntry> m_entries;
    QString m_entryKey;

    PointModel m_points;
    QString m_profileName;
    int m_selected = -1;
    Conversion m_conversion;
    // The curve as last loaded, saved, or applied; an unsaved curve that
    // differs from it is work Q asks about.
    CurvePoints m_clean;

    QList<EditorState> m_undo, m_redo;
    bool m_inGesture = false;
    bool m_gestureChanged = false;

    Profile m_pendingImport;
    QString m_message;
    bool m_messageIsError = false;
};
