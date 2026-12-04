// The command pattern follows Hype's (MIT, David Heinemeier Hansson).
#include "cli.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <cstdio>

#include "backend.h"
#include "hyprconfig.h"
#include "libinputcurve.h"
#include "store.h"

namespace {
void print(FILE *stream, const QString &text) { fprintf(stream, "%s\n", qPrintable(text)); }
void print(const QJsonValue &value) {
    const QJsonDocument document = value.isArray() ? QJsonDocument(value.toArray()) : QJsonDocument(value.toObject());
    fprintf(stdout, "%s", document.toJson().constData());
}
int fail(const QString &message) {
    print(stderr, message);
    return 1;
}

struct Command {
    QCommandLineParser parser;
    QCommandLineOption json{"json", "Print JSON for scripts and agents."};
    Command(const QString &name, const QString &description) {
        parser.setApplicationDescription(description);
        parser.addHelpOption();
        parser.addOption(json);
        parser.addPositionalArgument(name, description, name);
    }
    // Arguments after the command name.
    QString argument(int index) const { return parser.positionalArguments().value(index + 1); }
    bool wantsJson() const { return parser.isSet(json); }
};

QJsonArray pointsJson(const CurvePoints &points) {
    QJsonArray array;
    for (const auto &point : points)
        array.append(QJsonObject{{"input_speed", point.inputSpeed}, {"gain", point.gain}});
    return array;
}

// An entry by key ("input", "device:<name>") or by device name.
InputEntry findEntry(const QList<InputEntry> &entries, const QString &wanted, bool *found) {
    for (const auto &entry : entries)
        if (entry.key() == wanted || (entry.kind != InputEntry::Global && entry.name == wanted)) {
            *found = true;
            return entry;
        }
    *found = false;
    return {};
}

int entries(const QStringList &arguments) {
    Command command("entries", "List the Input Entries in Hyprland's input.lua and the mice connected now.");
    command.parser.process(arguments);
    Store store(Store::defaultDirectory());
    HyprConfig hypr;
    QJsonArray list;
    for (const auto &entry : hypr.entries()) {
        const auto view = Backend::describeApplied(store, entry);
        const QString kind = entry.kind == InputEntry::Global ? "global" : entry.kind == InputEntry::Device ? "device" : "new";
        QJsonObject object{{"key", entry.key()}, {"kind", kind}, {"editable", entry.editable},
                           {"dpi", store.dpi(entry.key())}, {"dpi_assumed", !store.hasDpi(entry.key())},
                           {"applied", view.label}};
        if (entry.kind != InputEntry::Global)
            object.insert("name", entry.name);
        if (!entry.problem.isEmpty())
            object.insert("problem", entry.problem);
        if (entry.hasAccelProfile)
            object.insert("accel_profile", entry.accelProfile);
        if (!view.profileName.isEmpty())
            object.insert("profile", view.profileName);
        list.append(object);
    }
    if (command.wantsJson()) {
        print(list);
        return 0;
    }
    for (const auto &value : list) {
        const QJsonObject o = value.toObject();
        print(stdout, QString("%1\t%2 DPI%3\t%4%5")
                          .arg(o.value("key").toString())
                          .arg(o.value("dpi").toDouble())
                          .arg(o.value("dpi_assumed").toBool() ? " (assumed)" : "")
                          .arg(o.value("applied").toString())
                          .arg(o.contains("problem") ? "\t! " + o.value("problem").toString() : QString()));
    }
    return 0;
}

int profiles(const QStringList &arguments) {
    Command command("profiles", "List the saved Profiles.");
    command.parser.process(arguments);
    Store store(Store::defaultDirectory());
    QJsonArray list;
    for (const auto &profile : store.profiles()) {
        QJsonObject object{{"name", profile.name}, {"built_in", profile.builtIn}, {"points", pointsJson(profile.points)}};
        if (!profile.source.isEmpty())
            object.insert("source", profile.source);
        list.append(object);
    }
    if (command.wantsJson()) {
        print(list);
        return 0;
    }
    for (const auto &value : list)
        print(stdout, value.toObject().value("name").toString());
    return 0;
}

int apply(const QStringList &arguments) {
    Command command("apply", "Apply a Profile to an Input Entry and reload Hyprland.");
    command.parser.addPositionalArgument("profile", "Profile name", "<profile>");
    const QCommandLineOption entryOption("entry", "Input Entry: input, device:<name>, or a device name.", "entry", "input");
    const QCommandLineOption dpiOption("dpi", "Set and remember the mouse's DPI for this entry first.", "dpi");
    command.parser.addOption(entryOption);
    command.parser.addOption(dpiOption);
    command.parser.process(arguments);

    Store store(Store::defaultDirectory());
    HyprConfig hypr;
    const Profile profile = store.profile(command.argument(0));
    if (profile.name.isNull())
        return fail("There's no profile called " + command.argument(0) + ". glide profiles lists them.");
    bool found = false;
    InputEntry entry = findEntry(hypr.entries(), command.parser.value(entryOption), &found);
    if (!found) {
        // A mouse that isn't connected can still get a block of its own.
        const QString name = command.parser.value(entryOption).remove(QRegularExpression("^device:"));
        entry.kind = InputEntry::NewDevice;
        entry.name = name;
    }
    if (!entry.editable)
        return fail(entry.problem);

    QString error;
    if (command.parser.isSet(dpiOption) && !store.setDpi(entry.key(), command.parser.value(dpiOption).toDouble(), &error))
        return fail(error);
    const double dpi = store.dpi(entry.key());
    const Conversion conversion = toLibinput(profile.points, dpi);
    if (!conversion.error.isEmpty())
        return fail(conversion.error);
    const QString accelProfile = conversion.curve.toAccelProfile();
    const HyprConfig::Result result = hypr.setAccelProfile(entry.key(), accelProfile);
    if (!result.ok)
        return fail(result.error);
    store.setApplied(entry.key(), {accelProfile, profile.points, profile.name}, &error);

    QJsonObject object{{"entry", entry.key()}, {"profile", profile.name}, {"dpi", dpi},
                       {"dpi_assumed", !store.hasDpi(entry.key())}, {"accel_profile", accelProfile}};
    for (const auto &[key, text] : {std::pair{"warning", conversion.warning}, std::pair{"hyprland", result.warning}})
        if (!text.isEmpty())
            object.insert(key, text);
    if (command.wantsJson()) {
        print(object);
    } else {
        print(stdout, "Applied " + profile.name + " to " + entry.key() + " at " + QString::number(dpi) + " DPI" +
                          (store.hasDpi(entry.key()) ? "" : " (assumed; pass --dpi)") + ".");
        for (const auto &text : {conversion.warning, result.warning})
            if (!text.isEmpty())
                print(stderr, text);
    }
    return 0;
}

int importProfile(const QStringList &arguments) {
    Command command("import", "Add a Profile file to the saved Profiles.");
    command.parser.addPositionalArgument("file", "Profile JSON", "<file>");
    const QCommandLineOption replace("replace", "Replace a saved Profile with the same name.");
    const QCommandLineOption keepBoth("keep-both", "Keep both, numbering the imported name.");
    command.parser.addOption(replace);
    command.parser.addOption(keepBoth);
    command.parser.process(arguments);

    Store store(Store::defaultDirectory());
    QString error;
    Profile profile = Store::read(command.argument(0), &error);
    if (profile.name.isNull())
        return fail(error);
    if (store.contains(profile.name)) {
        if (command.parser.isSet(keepBoth) || (command.parser.isSet(replace) && store.profile(profile.name).builtIn))
            profile.name = store.uniqueName(profile.name);
        else if (!command.parser.isSet(replace))
            return fail("There's already a profile called " + profile.name + ". Pass --replace or --keep-both.");
    }
    if (!store.save(profile, &error))
        return fail(error);
    if (command.wantsJson())
        print(QJsonObject{{"name", profile.name}});
    else
        print(stdout, "Imported " + profile.name + ".");
    return 0;
}

int exportProfile(const QStringList &arguments) {
    Command command("export", "Write a saved Profile to a file.");
    command.parser.addPositionalArgument("profile", "Profile name", "<profile>");
    command.parser.addPositionalArgument("file", "Where to write it", "<file>");
    command.parser.process(arguments);
    Store store(Store::defaultDirectory());
    const Profile profile = store.profile(command.argument(0));
    if (profile.name.isNull())
        return fail("There's no profile called " + command.argument(0) + ".");
    if (command.argument(1).isEmpty())
        return fail("Say where to write it: glide export <profile> <file>.");
    QString error;
    if (!Store::write(profile, command.argument(1), &error))
        return fail(error);
    if (command.wantsJson())
        print(QJsonObject{{"name", profile.name}, {"file", QFileInfo(command.argument(1)).absoluteFilePath()}});
    else
        print(stdout, "Exported " + profile.name + " to " + command.argument(1) + ".");
    return 0;
}

int skill(const QStringList &arguments) {
    Command command("skill", "Print the agent skill, or install it for your coding agents with: skill install.");
    command.parser.addPositionalArgument("install", "Copy to ~/.agents/skills/glide and link into ~/.claude/skills", "[install]");
    command.parser.process(arguments);
    QFile bundled(":/skill.md");
    if (!bundled.open(QIODevice::ReadOnly))
        return 1;
    const QByteArray text = bundled.readAll();
    if (command.argument(0).isEmpty()) {
        fputs(text.constData(), stdout);
        return 0;
    }
    if (command.argument(0) != "install")
        return fail("Use glide skill to print the skill, or glide skill install.");
    const QDir home = QDir::home();
    const QString directory = home.filePath(".agents/skills/glide");
    QSaveFile file(directory + "/SKILL.md");
    if (!QDir().mkpath(directory) || !file.open(QIODevice::WriteOnly) || file.write(text) < 0 || !file.commit())
        return fail("Could not write " + file.fileName());
    print(stdout, "Installed " + file.fileName());
    if (!home.exists(".claude"))
        return 0;
    const QString link = home.filePath(".claude/skills/glide");
    const QFileInfo existing(link);
    if (existing.isSymLink())
        QFile::remove(link);
    else if (existing.exists())
        return fail(link + " exists and is not a link; leaving it alone.");
    if (!home.mkpath(".claude/skills") || !QFile::link("../../.agents/skills/glide", link))
        return fail("Could not link " + link);
    print(stdout, "Linked " + link);
    return 0;
}

int help(const QStringList &arguments) {
    const QString topic = arguments.value(2);
    if (isCliCommand(topic) && topic != "help")
        return runCli({arguments[0], topic, "--help"});
    print(stdout, "Usage: glide <command> [options]\n\n" + cliSummary());
    return 0;
}
}

QString cliSummary() {
    return "Commands:\n"
           "  open                            Open the window (the default)\n"
           "  entries [--json]                List Input Entries, their DPI and Applied Curve\n"
           "  profiles [--json]               List saved Profiles\n"
           "  apply <profile> [--entry e] [--dpi n] [--json]\n"
           "                                  Apply a Profile and reload Hyprland\n"
           "  import <file> [--replace|--keep-both] [--json]\n"
           "                                  Add a Profile file\n"
           "  export <profile> <file> [--json]\n"
           "                                  Write a Profile to a file\n"
           "  skill [install]                 Print the skill for coding agents, or install it\n"
           "  help [command]                  Show help";
}

bool isCliCommand(const QString &word) {
    return QStringList{"entries", "profiles", "apply", "import", "export", "skill", "help"}.contains(word);
}

int runCli(const QStringList &arguments) {
    const QString command = arguments.value(1);
    return command == "entries"  ? entries(arguments)
         : command == "profiles" ? profiles(arguments)
         : command == "apply"    ? apply(arguments)
         : command == "import"   ? importProfile(arguments)
         : command == "export"   ? exportProfile(arguments)
         : command == "skill"    ? skill(arguments)
                                 : help(arguments);
}
