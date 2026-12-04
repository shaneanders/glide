#include <QDir>
#include <QTemporaryDir>
#include <QtTest>

#include "libinputcurve.h"
#include "profile.h"
#include "store.h"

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
};

QTEST_MAIN(GlideTests)
#include "glide_tests.moc"
