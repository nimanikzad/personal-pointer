#include "config/Preferences.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#ifndef PP_NATIVE_DESKTOP
#include <unistd.h>
#endif

namespace pp {

Preferences Preferences::load()
{
    const QSettings settings;
    Preferences p;
    p.enabled = settings.value("enabled", true).toBool();
    p.controlTap = settings.value("controlTap", true).toBool();
    p.shiftTap = settings.value("shiftTap", true).toBool();
    p.rememberAccess = settings.value("rememberAccess", true).toBool();
    const auto number = [&settings](const char *key, int &value, int minimum, int maximum) {
        bool ok = false;
        const auto n = settings.value(key, value).toInt(&ok);
        if (ok && n >= minimum && n <= maximum) value = n;
    };
    number("speed", p.speed, 160, 900);
    number("precisionSpeed", p.precisionSpeed, 30, 150);
    number("theme", p.theme, 0, 2);
    number("accent", p.accent, 0, 4);
    number("labelOpacity", p.labelOpacity, 50, 100);
    number("labelScale", p.labelScale, 80, 130);
    p.doubleTap = settings.value("doubleTap", true).toBool();
    p.clickOnPoint = settings.value("clickOnPoint", true).toBool();
    return p;
}

bool Preferences::save() const
{
    if (speed < 160 || speed > 900 || precisionSpeed < 30 || precisionSpeed > 150
        || labelOpacity < 50 || labelOpacity > 100 || labelScale < 80 || labelScale > 130
        || theme < 0 || theme > 2 || accent < 0 || accent > 4) return false;
    QSettings settings;
    settings.setValue("enabled", enabled);
    settings.setValue("controlTap", controlTap);
    settings.setValue("shiftTap", shiftTap);
    settings.setValue("rememberAccess", rememberAccess);
    settings.setValue("speed", speed);
    settings.setValue("precisionSpeed", precisionSpeed);
    settings.setValue("doubleTap", doubleTap);
    settings.setValue("clickOnPoint", clickOnPoint);
    settings.setValue("theme", theme);
    settings.setValue("accent", accent);
    settings.setValue("labelOpacity", labelOpacity);
    settings.setValue("labelScale", labelScale);
    settings.sync();
    return settings.status() == QSettings::NoError;
}

#ifndef PP_NATIVE_DESKTOP
namespace {
QString autostartPath()
{
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    if (dir.isEmpty()) return {};
    return dir + QStringLiteral("/autostart/local.nima.PersonalPointer.desktop");
}

QByteArray desktopFile(bool quote)
{
    auto path = QCoreApplication::applicationFilePath().toUtf8();
    if (!path.startsWith('/') || path.contains('\n') || path.contains('\r') || path.contains('%')
        || path.contains('"') || path.contains('`') || path.contains('$') || path.contains('\\')) return {};
    const auto command = quote ? '"' + path + '"' : path;
    return QByteArray("[Desktop Entry]\nName=Personal Pointer\nName[fa]=نشانگر شخصی\nExec=")
        + command + " --background\nTryExec=" + path
        + "\nIcon=local.nima.PersonalPointer\nType=Application\nOnlyShowIn=KDE;\nStartupNotify=false\n";
}
}

Autostart::State Autostart::state()
{
    const auto path = autostartPath();
    const QFileInfo info(path);
    if (path.isEmpty() || info.isSymbolicLink()) return State::Custom;
    if (!info.exists()) return State::Off;
    if (!info.isFile() || info.size() > 4096 || info.ownerId() != geteuid()) return State::Custom;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return State::Custom;
    const auto bytes = file.read(4097);
    return !bytes.isEmpty() && (bytes == desktopFile(true) || bytes == desktopFile(false))
        ? State::On : State::Custom;
}

bool Autostart::setEnabled(bool enable)
{
    const auto current = state();
    if (current == State::Custom) return false;
    if ((current == State::On) == enable) return true;
    const auto path = autostartPath();
    if (!enable) return QFile::remove(path);
    const auto contents = desktopFile(true);
    if (contents.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly)
        && file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
        && file.write(contents) == contents.size() && file.commit();
}

#endif

} // namespace pp
