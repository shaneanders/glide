// glide — mouse acceleration curves for Hyprland on Omarchy.

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "cli.h"
#include "hyprconfig.h"
#include "portalfilepicker.h"
#include "store.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    // Commands draw no window, so they must not need a display, even where
    // the desktop exports QT_QPA_PLATFORM=wayland.
    const bool command = argc > 1 && isCliCommand(argv[1]);
    bool windowless = command;
    for (int i = 1; i < argc; ++i) {
        const QByteArray argument(argv[i]);
        windowless = windowless || argument == "-h" || argument == "--help" || argument == "-v" || argument == "--version";
    }
    if (windowless)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("glide");
    app.setApplicationVersion("0.1.0");
    if (command)
        return runCli(app.arguments());

    QCommandLineParser args;
    args.setApplicationDescription("Mouse acceleration curves for Hyprland.\n\n" + cliSummary());
    args.addHelpOption();
    args.addVersionOption();
    // For the README and for checking the window without touching the desktop.
    QCommandLineOption screenshot("screenshot", "Save a picture of the window and exit", "file");
    screenshot.setFlags(QCommandLineOption::HiddenFromHelp);
    args.addOption(screenshot);
    QStringList arguments = app.arguments();
    if (arguments.value(1) == "open")
        arguments.removeAt(1);
    args.process(arguments);

    // Matches the window to glide.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("glide");
    app.setWindowIcon(QIcon::fromTheme("glide"));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Store store(Store::defaultDirectory());
    HyprConfig hypr;
    PortalFilePicker picker;
    Backend backend(&store, &hypr, &picker);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    if (args.isSet(screenshot)) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QTimer::singleShot(800, &app, [&] {
            const bool saved = window->grabWindow().save(args.value(screenshot));
            QCoreApplication::exit(saved ? 0 : 1);
        });
    }

    return app.exec();
}
