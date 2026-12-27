#include "ProfileStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include <utility>

namespace pp {
namespace {

constexpr qint64 maxProfileSize = 4096;
constexpr int schemaVersion = 1;

ProfileReadResult loadError(QString reason)
{
    return {KeyProfile::defaults(), std::move(reason)};
}

} // namespace

QString ProfileStore::defaultPath()
{
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return directory.isEmpty() ? QString{} : QDir(directory).filePath(QStringLiteral("profile.json"));
}

ProfileStore::ProfileStore(QString path)
    : path_(std::move(path))
{
}

ProfileReadResult ProfileStore::load() const
{
    const QFileInfo info(path_);
    if (path_.isEmpty() || info.isSymbolicLink())
        return loadError(QStringLiteral("Invalid keyboard profile path."));
    if (!info.exists())
        return {};
    if (!info.isFile())
        return loadError(QStringLiteral("Keyboard profile must be a regular file."));

    QFile file(path_);
    if (!file.open(QIODevice::ReadOnly))
        return loadError(file.errorString());
    const QByteArray contents = file.read(maxProfileSize + 1);
    if (file.error() != QFileDevice::NoError)
        return loadError(file.errorString());
    if (contents.size() > maxProfileSize)
        return loadError(QStringLiteral("Keyboard profile is too large."));

    const auto document = QJsonDocument::fromJson(contents);
    const auto object = document.object();
    if (!document.isObject() || object.value(QStringLiteral("schemaVersion")).toInt(-1) != schemaVersion)
        return loadError(QStringLiteral("Invalid or unsupported keyboard profile format."));

    KeyProfile profile;
    const auto scans = object.value(QStringLiteral("physicalScancodes")).toArray();
    if (scans.size() != qsizetype(profile.scans.size()))
        return loadError(QStringLiteral("Keyboard profile must contain 35 key positions."));
    for (std::size_t i = 0; i < profile.scans.size(); ++i) {
        const int scan = scans.at(qsizetype(i)).toInt(-1);
        if (scan < 0)
            return loadError(QStringLiteral("Keyboard profile has an invalid scancode."));
        profile.scans[i] = quint32(scan);
    }
    if (!profile.isValid())
        return loadError(QStringLiteral("Keyboard scancodes must be unique and may not be reserved shortcuts."));
    return {profile, {}};
}

bool ProfileStore::save(const KeyProfile &profile, QString *error) const
{
    if (error)
        error->clear();
    const auto fail = [error](const QString &reason) {
        if (error)
            *error = reason;
        return false;
    };

    const QFileInfo info(path_);
    if (path_.isEmpty() || info.isSymbolicLink() || (info.exists() && !info.isFile()))
        return fail(QStringLiteral("Invalid keyboard profile path."));
    if (!profile.isValid())
        return fail(QStringLiteral("Keyboard scancodes must be unique and may not be reserved shortcuts."));
    if (!QDir().mkpath(info.absolutePath()))
        return fail(QStringLiteral("Could not create the keyboard profile directory."));

    QJsonArray scans;
    for (quint32 code : profile.scans)
        scans.append(int(code));
    const QByteArray contents = QJsonDocument(QJsonObject{
        {QStringLiteral("schemaVersion"), schemaVersion},
        {QStringLiteral("physicalScancodes"), scans},
    }).toJson();

    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly))
        return fail(file.errorString());
    // Windows inherits the private per-user configuration directory ACL.
#ifndef Q_OS_WIN
    if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        file.cancelWriting();
        return fail(file.errorString());
    }
#endif
    if (file.write(contents) != contents.size()) {
        file.cancelWriting();
        return fail(file.errorString());
    }
    if (!file.commit())
        return fail(file.errorString());
    return true;
}

} // namespace pp
