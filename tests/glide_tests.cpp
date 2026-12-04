#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "filepicker.h"
#include "hyprconfig.h"
#include "hyprinput.h"
#include "libinputcurve.h"
#include "profile.h"
#include "store.h"

namespace {
const char *UserInput = R"lua(-- Keep only your personal input overrides here.
-- hl.config({
--   input = {
--     accel_profile = "flat",
--   },
-- })

hl.config({
  input = {
    kb_layout = "us",
    natural_scroll = true,
    sensitivity = -0.8,
    touchpad = {
      natural_scroll = true,
    },
  },
  cursor = {
        no_warps = true,
  },
  hl.device({
    name = "apple-spi-trackpad",
    sensitivity = -0.2,
  }),
  hl.device({
    name = "razer-mouse",
    accel_profile = "custom 1 0 1 2",
  }),
})
)lua";

InputEntry entry(const QList<InputEntry> &entries, const QString &key) {
    for (const auto &e : entries)
        if (e.key() == key)
            return e;
    return {};
}

void writeFile(const QString &path, const QByteArray &contents) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(contents);
}

QByteArray readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// A hyprctl that knows one connected mouse, reloads, and logs its calls.
QString fakeHyprctl(const QTemporaryDir &dir, const QByteArray &configErrors = "[\"\"]") {
    const QString path = dir.filePath("hyprctl");
    writeFile(path, "#!/bin/sh\necho \"$@\" >> '" + dir.filePath("hyprctl.log").toUtf8() + "'\n"
                    "case \"$*\" in\n"
                    "  '-j devices') echo '{\"mice\":[{\"name\":\"razer-mouse\"},{\"name\":\"logitech-mx\"}]}' ;;\n"
                    "  '-j configerrors') echo '" + configErrors + "' ;;\n"
                    "  *) echo ok ;;\n"
                    "esac\n");
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

class FakePicker : public FilePicker {
public:
    QUrl suggested;
    int opened = 0;
    void openProfile() override { ++opened; }
    void saveProfile(const QUrl &url) override { suggested = url; }
};

// A Backend over a temp config directory and a temp input.lua.
struct Fixture {
    QTemporaryDir dir;
    QString input = dir.filePath("hypr/input.lua");
    Store store{dir.filePath("glide")};
    HyprConfig hypr;
    FakePicker picker;
    Fixture(const QByteArray &inputText = UserInput)
        : hypr((QDir().mkpath(QFileInfo(dir.filePath("hypr/input.lua")).absolutePath()),
                writeFile(dir.filePath("hypr/input.lua"), inputText), dir.filePath("hypr/input.lua")),
               fakeHyprctl(dir)) {}
};
}

class GlideTests : public QObject {
    Q_OBJECT

private slots:
    // Profile


    void gainIsFlatOutsideThePoints()
    {
        const CurvePoints points{{2, 1.0}, {10, 3.0}};
        QCOMPARE(Profile::gainAt(points, 0), 1.0);
        QCOMPARE(Profile::gainAt(points, 6), 2.0);
        QCOMPARE(Profile::gainAt(points, 50), 3.0);
    }

    void profileRoundTripsThroughJson()
    {
        Profile profile;
        profile.name = "macOS 0.6875";
        profile.points = {{0, 1.0}, {8, 2.1}};
        profile.source = {{"os", "macOS 15"}, {"tracking_speed", 0.6875}};

        QString error;
        const Profile back = Profile::fromJson(profile.toJson(), &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(back.name, profile.name);
        QCOMPARE(back.points, profile.points);
        QCOMPARE(back.source, profile.source);
    }

    void profileJsonSortsPoints()
    {
        QString error;
        const Profile profile = Profile::fromJson(R"({"format":"glide-profile","version":1,"name":"x",
            "points":[{"input_speed":8,"gain":2},{"input_speed":1,"gain":1}]})", &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(profile.points.first().inputSpeed, 1.0);
    }

    void profileJsonRejectsWhatItCantRead_data()
    {
        QTest::addColumn<QByteArray>("json");
        QTest::newRow("not json") << QByteArray("nope");
        QTest::newRow("other format") << QByteArray(R"({"format":"other","version":1,"name":"x","points":[{"input_speed":0,"gain":1}]})");
        QTest::newRow("newer version") << QByteArray(R"({"format":"glide-profile","version":2,"name":"x","points":[{"input_speed":0,"gain":1}]})");
        QTest::newRow("no name") << QByteArray(R"({"format":"glide-profile","version":1,"points":[{"input_speed":0,"gain":1}]})");
        QTest::newRow("no points") << QByteArray(R"({"format":"glide-profile","version":1,"name":"x","points":[]})");
        QTest::newRow("negative gain") << QByteArray(R"({"format":"glide-profile","version":1,"name":"x","points":[{"input_speed":0,"gain":-1}]})");
        QTest::newRow("duplicate speed") << QByteArray(R"({"format":"glide-profile","version":1,"name":"x","points":[{"input_speed":1,"gain":1},{"input_speed":1,"gain":2}]})");
    }

    void profileJsonRejectsWhatItCantRead()
    {
        QFETCH(QByteArray, json);
        QString error;
        const Profile profile = Profile::fromJson(json, &error);
        QVERIFY(profile.name.isNull());
        QVERIFY(!error.isEmpty());
    }

    // Libinput Curve


    void profileJsonRejectsMorePointsThanLibinputTakes()
    {
        Profile profile;
        profile.name = "Many";
        for (int i = 0; i <= Profile::MaxPoints; ++i)
            profile.points.append({double(i), 1.0});
        QString error;
        Profile::fromJson(profile.toJson(), &error);
        QVERIFY(error.contains("65"));
        profile.points.removeLast();
        Profile::fromJson(profile.toJson(), &error);
        QVERIFY(error.isEmpty());
    }

    void linearProfileIsOneToOne()
    {
        const Conversion conversion = toLibinput(Profile::linear().points, 800);
        QVERIFY(conversion.error.isEmpty());
        for (double speed : {0.0, 0.5, 3.0, 40.0, 500.0})
            QVERIFY(qAbs(conversion.curve.outputAt(speed) - speed) < 1e-6);
    }

    void conversionUsesAllSamplesAndReachesTheLastPoint()
    {
        const CurvePoints points{{0, 1.0}, {10, 2.0}, {31, 3.0}};
        const Conversion conversion = toLibinput(points, 1600);
        QVERIFY(conversion.error.isEmpty());
        QCOMPARE(conversion.curve.values.size(), LibinputCurve::MaxPoints);
        // 31 in/s at 1600 DPI is 49.6 units/ms; the second-to-last sample sits on it.
        QVERIFY(qAbs(conversion.curve.step * (LibinputCurve::MaxPoints - 2) - 49.6) < 1e-9);
    }

    void conversionMatchesTheProfileAtEverySample()
    {
        const CurvePoints points{{0, 0.5}, {4, 1.0}, {20, 2.5}};
        const double dpi = 1200;
        const LibinputCurve curve = toLibinput(points, dpi).curve;
        for (int i = 1; i < curve.values.size(); ++i) {
            const double device = i * curve.step;
            QVERIFY(qAbs(curve.values[i] - Profile::gainAt(points, inputSpeed(device, dpi)) * device) < 1e-9);
        }
    }

    void gainStaysConstantPastTheLastPoint()
    {
        const LibinputCurve curve = toLibinput({{0, 1.0}, {10, 3.0}}, 800).curve;
        // Far past the last sample libinput extends the last segment.
        const double far = deviceSpeed(200, 800);
        QVERIFY(qAbs(curve.outputAt(far) / far - 3.0) < 1e-9);
    }

    void conversionReportsValuesPastLibinputsLimits()
    {
        const Conversion conversion = toLibinput({{0, 1.0}, {1000, 500.0}}, 26000);
        QVERIFY(!conversion.error.isEmpty());
    }

    void conversionWarnsWhenPointsAreCloserThanTheStep()
    {
        const Conversion conversion = toLibinput({{0, 1.0}, {0.1, 2.0}, {100, 3.0}}, 1600);
        QVERIFY(conversion.error.isEmpty());
        QVERIFY(!conversion.warning.isEmpty());
    }

    void accelProfileRoundTrips()
    {
        const LibinputCurve curve = toLibinput({{0, 1.0}, {10, 2.0}}, 800).curve;
        const QString text = curve.toAccelProfile();
        QVERIFY(text.startsWith("custom "));
        QVERIFY(LibinputCurve::fromAccelProfile(text).sameAs(curve));
    }

    void accelProfileParsesOnlyCustom()
    {
        QVERIFY(!LibinputCurve::fromAccelProfile("flat").isValid());
        QVERIFY(!LibinputCurve::fromAccelProfile("adaptive").isValid());
        QVERIFY(!LibinputCurve::fromAccelProfile("custom 1").isValid());
        QVERIFY(!LibinputCurve::fromAccelProfile("custom x 1 2").isValid());
        const LibinputCurve curve = LibinputCurve::fromAccelProfile("custom 0.5 0 0.5 1.5");
        QCOMPARE(curve.step, 0.5);
        QCOMPARE(curve.values, (QList<double>{0, 0.5, 1.5}));
    }

    void pointsComeBackFromAnAppliedCurve()
    {
        const CurvePoints points{{0, 1.0}, {10, 2.0}, {30, 2.0}};
        const LibinputCurve curve = toLibinput(points, 800).curve;
        const CurvePoints back = pointsFromLibinput(curve, 800);
        // Collinear samples collapse back to a handful of Points.
        QVERIFY2(back.size() <= 4, qPrintable(QString::number(back.size())));
        for (double speed : {0.5, 5.0, 10.0, 20.0, 45.0})
            QVERIFY(qAbs(Profile::gainAt(back, speed) - Profile::gainAt(points, speed)) < 0.02);
    }

    void deviceSpeedInvertsOutput()
    {
        const LibinputCurve curve = toLibinput({{0, 1.0}, {10, 3.0}}, 800).curve;
        for (double device : {0.0, 1.0, 7.5, 30.0})
            QVERIFY(qAbs(curve.deviceSpeedFor(curve.outputAt(device)) - device) < 1e-6);
    }

    // Store


    void storeSavesRenamesAndDeletes()
    {
        QTemporaryDir dir;
        QString error;
        {
            Store store(dir.path());
            Profile profile;
            profile.name = "macOS / 0.6875";
            profile.points = {{0, 1}, {8, 2}};
            QVERIFY(store.save(profile, &error));
            QVERIFY(store.rename("macOS / 0.6875", "Mac", &error));
            QCOMPARE(store.profiles().size(), 2);
            QCOMPARE(store.profiles().first().name, Profile::linear().name);
        }
        Store again(dir.path());
        QCOMPARE(again.profile("Mac").points, (CurvePoints{{0, 1}, {8, 2}}));
        QVERIFY(again.profile("macOS / 0.6875").name.isNull());
        QCOMPARE(QDir(dir.path() + "/profiles").entryList(QDir::Files).size(), 1);
        QVERIFY(again.remove("Mac", &error));
        QVERIFY(QDir(dir.path() + "/profiles").entryList(QDir::Files).isEmpty());
        QVERIFY(!again.remove(Profile::linear().name, &error));
        QVERIFY(!again.save(Profile::linear(), &error));
    }

    void storeRemembersDpiAppliedAndLastEntry()
    {
        QTemporaryDir dir;
        QString error;
        {
            Store store(dir.path());
            QVERIFY(!store.hasDpi("device:x"));
            QCOMPARE(store.dpi("device:x"), Store::DefaultDpi);
            QVERIFY(store.setDpi("device:x", 1600, &error));
            QVERIFY(store.setApplied("device:x", {"custom 1 0 1", {{0, 1}}, "Linear 1×"}, &error));
            QVERIFY(store.setLastEntry("device:x", &error));
        }
        Store again(dir.path());
        QCOMPARE(again.dpi("device:x"), 1600.0);
        QCOMPARE(again.applied("device:x").profileName, QString("Linear 1×"));
        QCOMPARE(again.applied("device:x").points, (CurvePoints{{0, 1}}));
        QCOMPARE(again.lastEntry(), QString("device:x"));
    }

    void uniqueNamesCount()
    {
        QTemporaryDir dir;
        Store store(dir.path());
        QCOMPARE(store.uniqueName(Profile::linear().name), Profile::linear().name + " (2)");
        QCOMPARE(store.uniqueName("Fresh"), QString("Fresh"));
    }

    // input.lua


    void parsesTheGlobalEntryAndDeviceBlocks()
    {
        const auto entries = HyprInput::parse(UserInput);
        QCOMPARE(entries.size(), 3);
        QCOMPARE(entries[0].kind, InputEntry::Global);
        QVERIFY(entries[0].editable);
        QVERIFY(!entries[0].hasAccelProfile);
        QCOMPARE(entries[1].name, QString("apple-spi-trackpad"));
        QCOMPARE(entries[2].name, QString("razer-mouse"));
        QVERIFY(entries[2].hasAccelProfile);
        QCOMPARE(entries[2].accelProfile, QString("custom 1 0 1 2"));
    }

    void ignoresCommentsAndStrings()
    {
        const auto entries = HyprInput::parse("-- hl.device({ name = \"ghost\" })\n"
                                              "--[[ hl.device({ name = \"ghost2\" }) ]]\n"
                                              "local s = 'hl.device({ name = \"ghost3\" })'\n");
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries[0].kind, InputEntry::Global);
    }

    void reportsEntriesItCantEdit()
    {
        const auto entries = HyprInput::parse("local n = 'x'\n"
                                              "hl.device({ name = n })\n"
                                              "hl.device({ name = \"y\", accel_profile = profile_for('y') })\n");
        QCOMPARE(entries.size(), 3);
        QVERIFY(!entries[1].editable);
        QVERIFY(!entries[1].problem.isEmpty());
        QCOMPARE(entries[2].name, QString("y"));
        QVERIFY(!entries[2].editable);
    }

    void reportsAFileItCantRead()
    {
        const auto entries = HyprInput::parse("hl.config({ input = { kb_layout = \"us\" }\n");
        QVERIFY(!entries[0].editable);
        QVERIFY(!entries[0].problem.isEmpty());
    }

    void replacesAnExistingAccelProfileOnly()
    {
        QString error;
        const QString edited = HyprInput::setAccelProfile(UserInput, InputEntry::deviceKey("razer-mouse"),
                                                          "custom 2 0 2", &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QString expected = UserInput;
        expected.replace("\"custom 1 0 1 2\"", "\"custom 2 0 2\"");
        QCOMPARE(edited, expected);
    }

    void addsAnAccelProfileToABlockWithout()
    {
        QString error;
        const QString edited = HyprInput::setAccelProfile(UserInput, InputEntry::deviceKey("apple-spi-trackpad"),
                                                          "custom 1 0 1", &error);
        QVERIFY(error.isEmpty());
        QVERIFY(edited.contains("  hl.device({\n    accel_profile = \"custom 1 0 1\",\n    name = \"apple-spi-trackpad\","));
        QCOMPARE(entry(HyprInput::parse(edited), InputEntry::deviceKey("apple-spi-trackpad")).accelProfile,
                 QString("custom 1 0 1"));
    }

    void addsAnAccelProfileToTheGlobalInputTable()
    {
        QString error;
        const QString edited = HyprInput::setAccelProfile(UserInput, InputEntry::globalKey(), "custom 1 0 1", &error);
        QVERIFY(error.isEmpty());
        QVERIFY(edited.contains("  input = {\n    accel_profile = \"custom 1 0 1\",\n    kb_layout = \"us\","));
        // The commented-out example is untouched.
        QVERIFY(edited.contains("--     accel_profile = \"flat\","));
        QCOMPARE(HyprInput::parse(edited)[0].accelProfile, QString("custom 1 0 1"));
    }

    void addsAGlobalInputTableWhenThereIsNone()
    {
        QString error;
        const QString edited = HyprInput::setAccelProfile("-- empty\n", InputEntry::globalKey(), "custom 1 0 1", &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(HyprInput::parse(edited)[0].accelProfile, QString("custom 1 0 1"));
    }

    void appendsABlockForANewDevice()
    {
        QString error;
        const QString edited = HyprInput::setAccelProfile(UserInput, InputEntry::deviceKey("new-mouse"),
                                                          "custom 1 0 1", &error);
        QVERIFY(error.isEmpty());
        QVERIFY(edited.startsWith(UserInput));
        const InputEntry added = entry(HyprInput::parse(edited), InputEntry::deviceKey("new-mouse"));
        QCOMPARE(added.kind, InputEntry::Device);
        QCOMPARE(added.accelProfile, QString("custom 1 0 1"));
    }

    void refusesToEditWhatItCantRead()
    {
        QString error;
        const QString edited = HyprInput::setAccelProfile("hl.device({ name = \"y\", accel_profile = f() })\n",
                                                          InputEntry::deviceKey("y"), "custom 1 0 1", &error);
        QVERIFY(edited.isNull());
        QVERIFY(!error.isEmpty());
    }

    void removesTheAccelProfileLine()
    {
        QString error;
        const QString edited = HyprInput::removeAccelProfile(UserInput, InputEntry::deviceKey("razer-mouse"), &error);
        QVERIFY(error.isEmpty());
        QString expected = UserInput;
        expected.remove("    accel_profile = \"custom 1 0 1 2\",\n");
        QCOMPARE(edited, expected);
    }

    void removesAnAccelProfileInsideOneLine()
    {
        QString error;
        const QString edited = HyprInput::removeAccelProfile(
            "hl.device({ name = \"y\", accel_profile = \"flat\" })\n", InputEntry::deviceKey("y"), &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(edited, QString("hl.device({ name = \"y\",  })\n"));
    }

    void readsPointerNamesWithoutVirtualDevices()
    {
        const QByteArray json = R"({"mice":[{"name":"razer-mouse"},{"name":"makima-virtual-pointer-1"},
                                            {"name":"hl-virtual-pointer"},{"name":"logitech-mx"}]})";
        QCOMPARE(HyprInput::pointerNames(json), (QStringList{"razer-mouse", "logitech-mx"}));
    }

    void connectedPointersWithoutBlocksAreNewEntries()
    {
        const auto entries = HyprInput::withConnected(HyprInput::parse(UserInput), {"razer-mouse", "logitech-mx"});
        QCOMPARE(entries.size(), 4);
        QCOMPARE(entries.last().kind, InputEntry::NewDevice);
        QCOMPARE(entries.last().name, QString("logitech-mx"));
    }

    // Writing input.lua


    void writingKeepsABackupAndReloads()
    {
        Fixture f;
        const auto result = f.hypr.setAccelProfile(InputEntry::deviceKey("razer-mouse"), "custom 2 0 2");
        QVERIFY2(result.ok, qPrintable(result.error));
        QVERIFY(result.warning.isEmpty());
        QCOMPARE(readFile(f.input + ".bak"), QByteArray(UserInput));
        QVERIFY(readFile(f.input).contains("\"custom 2 0 2\""));
        QVERIFY(readFile(f.dir.filePath("hyprctl.log")).contains("reload config-only"));
    }

    void writingGoesThroughALinkedInputFile()
    {
        QTemporaryDir dir;
        writeFile(dir.filePath("dotfiles-input.lua"), UserInput);
        QVERIFY(QFile::link(dir.filePath("dotfiles-input.lua"), dir.filePath("input.lua")));
        HyprConfig hypr(dir.filePath("input.lua"), fakeHyprctl(dir));
        QVERIFY(hypr.setAccelProfile(InputEntry::globalKey(), "custom 1 0 1").ok);
        QVERIFY(QFileInfo(dir.filePath("input.lua")).isSymLink());
        QVERIFY(readFile(dir.filePath("dotfiles-input.lua")).contains("custom 1 0 1"));
    }

    void hyprlandsComplaintsComeBackAsWarnings()
    {
        QTemporaryDir dir;
        writeFile(dir.filePath("input.lua"), UserInput);
        HyprConfig hypr(dir.filePath("input.lua"), fakeHyprctl(dir, "[\"Invalid values in custom accel profile\"]"));
        const auto result = hypr.setAccelProfile(InputEntry::globalKey(), "custom 1 0 1");
        QVERIFY(result.ok);
        QVERIFY(result.warning.contains("Invalid values"));
    }

    void entriesIncludeConnectedMice()
    {
        Fixture f;
        const auto entries = f.hypr.entries();
        QCOMPARE(entries.last().key(), InputEntry::deviceKey("logitech-mx"));
        QCOMPARE(entries.last().kind, InputEntry::NewDevice);
    }

    // Backend


    void startsOnTheAppliedCurveWithNothingToUndo()
    {
        Fixture f;
        f.store.setLastEntry(InputEntry::deviceKey("razer-mouse"), nullptr);
        Backend backend(&f.store, &f.hypr, &f.picker);
        QCOMPARE(backend.currentEntry(), InputEntry::deviceKey("razer-mouse"));
        QVERIFY(backend.pointCount() > 0);
        QCOMPARE(backend.appliedLabel(), QString("Unsaved curve (from config)"));
        QVERIFY(!backend.canUndo());
        QVERIFY(!backend.hasUnsavedChanges());
    }

    void applyThenResetBringsBackTheExactPoints()
    {
        Fixture f;
        Backend backend(&f.store, &f.hypr, &f.picker);
        backend.setCurrentEntry(InputEntry::deviceKey("logitech-mx"));
        backend.setDpi(1600);
        backend.addPoint(0, 1.0);
        backend.addPoint(7.3, 2.2);
        QVERIFY(backend.saveAs("Mine"));
        QVERIFY(backend.apply());
        QCOMPARE(backend.appliedLabel(), QString("Mine"));
        // The new device now has its own block.
        QCOMPARE(entry(HyprInput::parse(readFile(f.input)), InputEntry::deviceKey("logitech-mx")).kind, InputEntry::Device);

        backend.movePoint(1, 9, 3);
        QVERIFY(backend.modified());
        backend.reset();
        QCOMPARE(backend.points(), (CurvePoints{{0, 1.0}, {7.3, 2.2}}));
        QCOMPARE(backend.profileName(), QString("Mine"));
        // Reset is undoable.
        backend.undo();
        QCOMPARE(backend.points()[1], (CurvePoint{9, 3}));
    }

    void choosingAnEntryKeepsTheCurve()
    {
        Fixture f;
        Backend backend(&f.store, &f.hypr, &f.picker);
        backend.loadProfile(Profile::linear().name);
        backend.setCurrentEntry(InputEntry::deviceKey("razer-mouse"));
        QCOMPARE(backend.points(), Profile::linear().points);
        QCOMPARE(backend.profileName(), Profile::linear().name);
    }

    void aDragUndoesInOneStep()
    {
        Fixture f;
        Backend backend(&f.store, &f.hypr, &f.picker);
        backend.addPoint(0, 1);
        backend.addPoint(10, 2);
        backend.beginGesture();
        backend.movePoint(1, 11, 2.5);
        backend.movePoint(1, 12, 3);
        backend.endGesture();
        QCOMPARE(backend.points()[1], (CurvePoint{12, 3}));
        backend.undo();
        QCOMPARE(backend.points()[1], (CurvePoint{10, 2}));
        backend.redo();
        QCOMPARE(backend.points()[1], (CurvePoint{12, 3}));
    }

    void draggedPointsStopAtTheirNeighbours()
    {
        Fixture f;
        Backend backend(&f.store, &f.hypr, &f.picker);
        backend.addPoint(0, 1);
        backend.addPoint(10, 2);
        backend.addPoint(20, 3);
        backend.movePoint(1, 25, -1);
        QVERIFY(backend.points()[1].inputSpeed < 20);
        QCOMPARE(backend.points()[1].gain, 0.0);
    }

    void typedSpeedsKeepRowsSorted()
    {
        Fixture f;
        Backend backend(&f.store, &f.hypr, &f.picker);
        backend.addPoint(0, 1);
        backend.addPoint(10, 2);
        backend.addPoint(20, 3);
        backend.setPointInputSpeed(0, 15);
        QCOMPARE(backend.points(), (CurvePoints{{10, 2}, {15, 1}, {20, 3}}));
        QCOMPARE(backend.selectedPoint(), 1);
    }

    void importingANameThatExistsAsks()
    {
        Fixture f;
        Backend backend(&f.store, &f.hypr, &f.picker);
        QSignalSpy conflict(&backend, &Backend::importConflict);
        Profile profile;
        profile.name = Profile::linear().name;
        profile.points = {{0, 2}};
        QVERIFY(Store::write(profile, f.dir.filePath("in.json"), nullptr));
        backend.importFile(f.dir.filePath("in.json"));
        QCOMPARE(conflict.size(), 1);
        backend.resolveImport("replace");
        // The built-in can't be replaced, so both are kept.
        QCOMPARE(backend.profileName(), Profile::linear().name + " (2)");
        QCOMPARE(backend.points(), (CurvePoints{{0, 2}}));
    }

    void exportWritesTheGridUnderTheProfilesName()
    {
        Fixture f;
        Backend backend(&f.store, &f.hypr, &f.picker);
        backend.addPoint(0, 1);
        QVERIFY(backend.saveAs("Fast"));
        backend.addPoint(5, 2);
        QVERIFY(backend.exportFile(f.dir.filePath("out.json")));
        const Profile out = Store::read(f.dir.filePath("out.json"), nullptr);
        QCOMPARE(out.name, QString("Fast"));
        QCOMPARE(out.points.size(), 2);
    }

    void removeTakesTheCurveOff()
    {
        Fixture f;
        Backend backend(&f.store, &f.hypr, &f.picker);
        backend.setCurrentEntry(InputEntry::deviceKey("razer-mouse"));
        QVERIFY(backend.hasAppliedCurve());
        QVERIFY(backend.removeCurve());
        QVERIFY(!backend.hasAppliedCurve());
        QVERIFY(!readFile(f.input).contains("accel_profile = \"custom"));
    }

    void anUneditableEntryRefusesApply()
    {
        Fixture f("hl.device({ name = \"y\", accel_profile = f() })\n");
        Backend backend(&f.store, &f.hypr, &f.picker);
        backend.setCurrentEntry(InputEntry::deviceKey("y"));
        backend.addPoint(0, 1);
        QVERIFY(!backend.apply());
        QVERIFY(backend.messageIsError());
    }

    void stopsPlacingPointsAtLibinputsLimit()
    {
        Fixture f(UserInput);
        Backend backend(&f.store, &f.hypr, &f.picker);
        for (int i = 0; i < Profile::MaxPoints; ++i)
            QCOMPARE_NE(backend.addPoint(i, 1), -1);
        QCOMPARE(backend.addPoint(100, 1), -1);
        QCOMPARE(backend.pointCount(), Profile::MaxPoints);
        QVERIFY(backend.messageIsError());
    }
};

QTEST_MAIN(GlideTests)
#include "glide_tests.moc"
