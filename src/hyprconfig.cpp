#include "hyprconfig.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
QString tr(const char *text) { return QCoreApplication::translate("HyprConfig", text); }
}

HyprConfig::HyprConfig(const QString &inputFile, const QString &hyprctl) {
    m_inputFile = !inputFile.isEmpty() ? inputFile
                : !qEnvironmentVariableIsEmpty("GLIDE_HYPR_INPUT") ? qEnvironmentVariable("GLIDE_HYPR_INPUT")
                : QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/hypr/input.lua";
    // Without a running Hyprland there is nothing to ask or reload.
    m_hyprctl = !hyprctl.isEmpty() ? hyprctl
              : !qEnvironmentVariableIsEmpty("GLIDE_HYPRCTL") ? qEnvironmentVariable("GLIDE_HYPRCTL")
              : !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE") ? QStandardPaths::findExecutable("hyprctl")
              : QString();
}

QString HyprConfig::run(const QStringList &arguments, bool *ok) const {
    *ok = false;
    if (m_hyprctl.isEmpty())
        return {};
    QProcess process;
    process.start(m_hyprctl, arguments);
    if (!process.waitForFinished(3000)) {
        process.kill();
        process.waitForFinished(500);
        return {};
    }
    *ok = process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    return QString::fromUtf8(process.readAllStandardOutput());
}

bool HyprConfig::readText(QString *text, QString *error) const {
    QFile file(m_inputFile);
    if (!file.exists()) {
        // Omarchy always has one; elsewhere Glide starts it.
        text->clear();
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        *error = tr("Couldn't read %1: %2").arg(m_inputFile, file.errorString());
        return false;
    }
    *text = QString::fromUtf8(file.readAll());
    return true;
}

QList<InputEntry> HyprConfig::entries() const {
    QString text, error;
    if (!readText(&text, &error)) {
        InputEntry global;
        global.editable = false;
        global.problem = error;
        return {global};
    }
    bool ok = false;
    const QString devices = run({"-j", "devices"}, &ok);
    return HyprInput::withConnected(HyprInput::parse(text), ok ? HyprInput::pointerNames(devices.toUtf8()) : QStringList{});
}

HyprConfig::Result HyprConfig::setAccelProfile(const QString &entryKey, const QString &accelProfile) const {
    Result result;
    QString text;
    if (!readText(&text, &result.error))
        return result;
    const QString edited = HyprInput::setAccelProfile(text, entryKey, accelProfile, &result.error);
    if (edited.isNull())
        return result;
    return write(edited);
}

HyprConfig::Result HyprConfig::removeAccelProfile(const QString &entryKey) const {
    Result result;
    QString text;
    if (!readText(&text, &result.error))
        return result;
    const QString edited = HyprInput::removeAccelProfile(text, entryKey, &result.error);
    if (edited.isNull())
        return result;
    if (edited == text) {
        result.ok = true;
        return result;
    }
    return write(edited);
}

HyprConfig::Result HyprConfig::write(const QString &text) const {
    Result result;
    // input.lua is often a link into a dotfiles repo; write through the link
    // so it stays one.
    const QFileInfo info(m_inputFile);
    const QString target = info.isSymLink() ? info.canonicalFilePath() : m_inputFile;

    if (QFile::exists(target)) {
        QFile current(target);
        QSaveFile backup(target + ".bak");
        if (!current.open(QIODevice::ReadOnly) || !backup.open(QIODevice::WriteOnly) ||
            backup.write(current.readAll()) < 0 || !backup.commit()) {
            result.error = tr("Couldn't keep a backup at %1, so input.lua was left alone.").arg(target + ".bak");
            return result;
        }
    }

    QSaveFile file(target);
    const QByteArray bytes = text.toUtf8();
    if (!QDir().mkpath(QFileInfo(target).absolutePath()) || !file.open(QIODevice::WriteOnly) ||
        file.write(bytes) != bytes.size() || !file.commit()) {
        result.error = tr("Couldn't write %1: %2").arg(target, file.errorString());
        return result;
    }
    result.ok = true;

    if (m_hyprctl.isEmpty()) {
        result.warning = tr("Saved, but Hyprland isn't running here, so it will pick this up next time it starts.");
        return result;
    }
    bool ok = false;
    run({"reload", "config-only"}, &ok);
    if (!ok) {
        result.warning = tr("Saved, but Hyprland didn't reload. Run hyprctl reload to use it now.");
        return result;
    }
    const QString errors = run({"-j", "configerrors"}, &ok);
    QStringList messages;
    for (const auto &value : QJsonDocument::fromJson(errors.toUtf8()).array())
        if (!value.toString().trimmed().isEmpty())
            messages << value.toString().trimmed();
    if (!messages.isEmpty())
        result.warning = tr("Hyprland reports a problem with its config: %1").arg(messages.join("; "));
    return result;
}
