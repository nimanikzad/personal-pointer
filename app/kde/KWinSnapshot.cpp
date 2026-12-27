#include "kde/KWinSnapshot.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {
const auto service = QStringLiteral("org.kde.KWin");
const auto scripting = QStringLiteral("org.kde.kwin.Scripting");
const auto scriptingPath = QStringLiteral("/Scripting");
const auto snapshotPath = QStringLiteral("/PersonalPointer/HintSnapshot");

QRectF rectangle(const QJsonValue &value)
{
    const auto a = value.toArray();
    if (a.size() != 4 || !std::all_of(a.cbegin(), a.cend(), [](const auto &v) {
            return v.isDouble() && std::abs(v.toDouble()) <= 1000000;
        })) return {};
    return {a[0].toDouble(), a[1].toDouble(), a[2].toDouble(), a[3].toDouble()};
}

std::optional<pp::ScreenGeometry> decode(const QString &snapshot)
{
    if (snapshot.size() > 64000) return {};
    const auto root = QJsonDocument::fromJson(snapshot.toUtf8()).object();
    auto bounds = rectangle(root.value(QStringLiteral("bounds"))).toRect();
    const auto output = root.value(QStringLiteral("output")).toString();
    const double scale = root.value(QStringLiteral("scale")).toDouble();
    if (output.isEmpty() || bounds.isEmpty() || !(scale >= 1 && scale <= 8)) return {};
    pp::ScreenGeometry screen{output, root.value(QStringLiteral("desktop")).toString(),
        root.value(QStringLiteral("activity")).toString(), bounds, scale, {}};
    const auto windows = root.value(QStringLiteral("windows")).toArray();
    if (windows.size() > 256) return {};
    const auto ownPid = QCoreApplication::applicationPid();
    QSet<QString> ids;
    for (const auto &entry : windows) {
        const auto w = entry.toObject();
        const auto pid = w.value(QStringLiteral("pid")).toInt();
        if (pid > 0 && pid == ownPid) continue;
        const auto id = w.value(QStringLiteral("id")).toString();
        if (id.isEmpty() || id.size() > 100 || ids.contains(id)) return {};
        ids.insert(id);
        auto frame = rectangle(w.value(QStringLiteral("frame")));
        auto client = rectangle(w.value(QStringLiteral("client")));
        if (!frame.isValid()) continue;
        screen.windows.push_back({id, uint(std::max(pid, 0)), frame, client,
            w.value(QStringLiteral("active")).toBool(), w.value(QStringLiteral("eligible")).toBool() && client.isValid()});
    }
    return screen;
}

QString scriptPath()
{
    const auto dir = QCoreApplication::applicationDirPath();
    const QFileInfo installed(dir + QStringLiteral("/../share/personal-pointer/window-snapshot.js"));
    const QFileInfo build(dir + QStringLiteral("/window-snapshot.js"));
    // Only ask the compositor to load the exact helper shipped with this build.
    // Treat a modified helper as an unavailable hint provider.
    const auto file = installed.exists() ? installed : build;
    if (!file.isFile() || file.isSymbolicLink() || file.size() > 65536) return {};
    QFile script(file.absoluteFilePath());
    if (!script.open(QIODevice::ReadOnly)) return {};
    const auto digest = QCryptographicHash::hash(script.read(65537), QCryptographicHash::Sha256);
    return digest.toHex() == PP_SNAPSHOT_HASH ? file.absoluteFilePath() : QString{};
}
} // namespace

namespace pp {

KWinSnapshot::KWinSnapshot() : bus_(QDBusConnection::sessionBus())
{
    timeout_.setSingleShot(true);
    connect(&timeout_, &QTimer::timeout, this, [this] { finish(std::nullopt); });
}

KWinSnapshot::~KWinSnapshot()
{
    cancel();
    if (registered_) bus_.unregisterObject(snapshotPath);
}

void KWinSnapshot::request(Callback callback)
{
    cancel();
    const auto path = scriptPath();
    if (!registered_ && bus_.isConnected())
        registered_ = bus_.registerObject(snapshotPath, this, QDBusConnection::ExportScriptableSlots);
    if (!registered_ || path.isEmpty() || !bus_.interface()) {
        callback(std::nullopt);
        return;
    }
    owner_ = bus_.interface()->serviceOwner(service).value();
    if (owner_.isEmpty()) {
        callback(std::nullopt);
        return;
    }

    callback_ = std::move(callback);
    ticket_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto ticket = ticket_;
    script_ = QStringLiteral("local.nima.PersonalPointer.hints-") + ticket;
    auto message = QDBusMessage::createMethodCall(owner_, scriptingPath, scripting, QStringLiteral("loadScript"));
    message << path << script_;
    auto *watch = new QDBusPendingCallWatcher(bus_.asyncCall(message, 350), this);
    connect(watch, &QDBusPendingCallWatcher::finished, this, [this, ticket](auto *done) {
        const QDBusPendingReply<int> reply = *done;
        done->deleteLater();
        if (ticket != ticket_) return;
        if (reply.isError() || reply.value() < 0) { finish(std::nullopt); return; }
        const auto path = QStringLiteral("/Scripting/Script") + QString::number(reply.value());
        bus_.asyncCall(QDBusMessage::createMethodCall(owner_, path, QStringLiteral("org.kde.kwin.Script"),
                                                      QStringLiteral("run")), 350);
    });
    timeout_.start(450);
}

void KWinSnapshot::cancel()
{
    callback_ = {};
    timeout_.stop();
    if (!script_.isEmpty() && !owner_.isEmpty()) {
        auto unload = QDBusMessage::createMethodCall(owner_, scriptingPath, scripting, QStringLiteral("unloadScript"));
        unload << script_;
        bus_.asyncCall(unload, 350);
    }
    owner_.clear();
    script_.clear();
    ticket_.clear();
}

bool KWinSnapshot::fromKWin() const
{
    return calledFromDBus() && !owner_.isEmpty() && message().service() == owner_;
}

QString KWinSnapshot::Ticket() const
{
    return fromKWin() ? ticket_ : QString{};
}

void KWinSnapshot::Publish(const QString &ticket, const QString &snapshot)
{
    if (fromKWin() && !ticket_.isEmpty() && ticket == ticket_) finish(decode(snapshot));
}

void KWinSnapshot::finish(std::optional<ScreenGeometry> result)
{
    auto callback = std::move(callback_);
    cancel();
    if (callback) callback(std::move(result));
}

} // namespace pp
