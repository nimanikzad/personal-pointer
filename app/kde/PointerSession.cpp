#include "PointerSession.h"
#include "wayland/NiriPointer.h"
#include "ui/Language.h"

#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusUnixFileDescriptor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>

#include <bit>
#include <cmath>
#include <fcntl.h>
#include <limits>
#include <libei.h>
#include <linux/input-event-codes.h>
#include <unistd.h>
#include <utility>

namespace {
const auto portal = QStringLiteral("org.freedesktop.portal.Desktop");
const auto desktopPath = QStringLiteral("/org/freedesktop/portal/desktop");
const auto remoteDesktop = QStringLiteral("org.freedesktop.portal.RemoteDesktop");
const auto requestInterface = QStringLiteral("org.freedesktop.portal.Request");
const auto sessionInterface = QStringLiteral("org.freedesktop.portal.Session");
const auto registry = QStringLiteral("org.freedesktop.host.portal.Registry");
const auto permissionStore = QStringLiteral("org.freedesktop.impl.portal.PermissionStore");
const auto restoreTokenKey = QStringLiteral("restore_token");
const auto screenSaver = QStringLiteral("org.freedesktop.ScreenSaver");
const auto screenSaverPath = QStringLiteral("/ScreenSaver");
constexpr uint pointerType = 2;
constexpr uint persistentGrant = 2;
constexpr qsizetype maxTokenSize = 128;
constexpr auto privatePermissions = QFileDevice::ReadOwner | QFileDevice::WriteOwner;

QString token()
{
    return QStringLiteral("pointer_") + QUuid::createUuid().toString(QUuid::Id128);
}

QString grantPath()
{
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return dir.isEmpty() ? QString{} : QDir(dir).filePath(QStringLiteral("pointer-permission"));
}

bool validGrant(const QString &id)
{
    static const QRegularExpression format(QStringLiteral("\\A[A-Za-z0-9_-]{16,128}\\z"));
    return format.match(id).hasMatch();
}

QString storedGrant()
{
    const auto path = grantPath();
    const QFileInfo info(path);
    constexpr auto otherPermissions = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup
        | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
    if (path.isEmpty() || info.isSymbolicLink() || !info.isFile() || info.ownerId() != geteuid()
        || (info.permissions() & otherPermissions)) return {};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const auto id = QString::fromLatin1(file.read(maxTokenSize + 1));
    return validGrant(id) ? id : QString{};
}

bool saveGrant(const QString &id)
{
    const auto path = grantPath();
    const QFileInfo info(path);
    if (path.isEmpty() || info.isSymbolicLink() || (info.exists() && !info.isFile())
        || !QDir().mkpath(info.absolutePath())) return false;
    QSaveFile file(path);
    const auto bytes = id.toLatin1();
    return file.open(QIODevice::WriteOnly) && file.setPermissions(privatePermissions)
        && file.write(bytes) == bytes.size() && file.commit();
}

bool removeGrant()
{
    const auto path = grantPath();
    const QFileInfo info(path);
    return path.isEmpty() || (!info.exists() && !info.isSymbolicLink()) || QFile::remove(path);
}

QString objectPath(const QVariant &value)
{
    if (value.metaType() == QMetaType::fromType<QDBusObjectPath>())
        return value.value<QDBusObjectPath>().path();
    return value.metaType() == QMetaType::fromType<QString>() ? value.toString() : QString();
}

bool supports(ei_device *device, ei_device_capability position)
{
    return ei_device_has_capability(device, position)
        && ei_device_has_capability(device, EI_DEVICE_CAP_BUTTON)
        && ei_device_has_capability(device, EI_DEVICE_CAP_SCROLL);
}

bool matches(ei_device *device, const QRect &geometry)
{
    // KWin advertises each output's logical rect. An approximate match could
    // send an otherwise valid click to a different output after reconfiguration.
    for (size_t index = 0; auto *region = ei_device_get_region(device, index); ++index) {
        const auto x = std::bit_cast<int32_t>(ei_region_get_x(region));
        const auto y = std::bit_cast<int32_t>(ei_region_get_y(region));
        if (geometry.x() == x && geometry.y() == y
            && uint(geometry.width()) == ei_region_get_width(region)
            && uint(geometry.height()) == ei_region_get_height(region))
            return true;
    }
    return false;
}

bool isCurrentScreen(const QRect &geometry)
{
    if (!geometry.isValid())
        return false;
    for (const auto *screen : QGuiApplication::screens()) {
        if (screen->geometry() == geometry)
            return true;
    }
    return false;
}

uint32_t pointerButton(PointerSession::Action action)
{
    using Action = PointerSession::Action;
    switch (action) {
    case Action::Left: return BTN_LEFT;
    case Action::Right: return BTN_RIGHT;
    case Action::Middle: return BTN_MIDDLE;
    case Action::Back: return BTN_SIDE;
    case Action::Forward: return BTN_EXTRA;
    default: return 0;
    }
}
}

struct PointerSession::State {
    enum class Stage { Idle, CheckingLock, Registering, Creating, Selecting, Starting, Connecting, Active };

    PointerSession &owner;
    // Use a separate peer so Qt's own portal calls can't precede app registration.
    const QString busName = token();
    QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, busName);
    QDBusServiceWatcher portalWatcher{portal, bus, QDBusServiceWatcher::WatchForOwnerChange};
    QDBusServiceWatcher lockWatcher{screenSaver, bus, QDBusServiceWatcher::WatchForOwnerChange};
    QTimer setupTimer;
    Stage stage = Stage::Idle;
    Grant grant = Grant::Session;
    quint64 generation = 0;
    QString caller;
    QString restoreId;
    QString requestPath;
    QString sessionPath;
    bool lockClear = false;
    bool lockSubscribed = false;
    bool portalRegistered = false;
    bool restoreEnabled = false;
    bool restoreAfterUnlock = false;
    bool grantSaved = false;
    bool lastReady = false;
    uint32_t nextSequence = 0;
    ei *context = nullptr;
    QPointer<QSocketNotifier> notifier;
    QHash<ei_device *, bool> devices;
    ei_device *heldDevice = nullptr;
    uint32_t heldButton = 0;

    explicit State(PointerSession &owner) : owner(owner)
    {
        setupTimer.setSingleShot(true);
        connect(&setupTimer, &QTimer::timeout, &owner,
            [this] { finish(pp::text("Pointer setup timed out. Try again.", "مهلت گرفتن مجوز یا آماده‌سازی نشانگر تمام شد.")); });
        const auto ownerChanged = [this](const QString &name, const QString &previous, const QString &current) {
            if (name == portal) portalRegistered = false;
            if (stage != Stage::Idle && !previous.isEmpty())
                finish(pp::text("The desktop service restarted. Pointer control stopped.", "سرویس مجوز میزکار راه‌اندازی دوباره شد. کنترل نشانگر متوقف شد."));
            if (!current.isEmpty() && stage == Stage::Idle && restoreEnabled)
                this->owner.restore();
        };
        connect(&portalWatcher, &QDBusServiceWatcher::serviceOwnerChanged, &owner, ownerChanged);
        connect(&lockWatcher, &QDBusServiceWatcher::serviceOwnerChanged, &owner, ownerChanged);
    }

    ~State() { QDBusConnection::disconnectFromBus(busName); }

    [[nodiscard]] ei_device *deviceFor(ei_device_capability capability, const QRect *geometry = nullptr) const
    {
        for (auto it = devices.cbegin(); it != devices.cend(); ++it) {
            if (it.value() && supports(it.key(), capability) && (!geometry || matches(it.key(), *geometry)))
                return it.key();
        }
        return nullptr;
    }

    [[nodiscard]] bool ready() const
    {
        if (stage != Stage::Active || !context || !lockClear)
            return false;
        for (const auto *screen : QGuiApplication::screens()) {
            const auto geometry = screen->geometry();
            if (geometry.isValid() && deviceFor(EI_DEVICE_CAP_POINTER_ABSOLUTE, &geometry))
                return true;
        }
        return false;
    }

    void notifyReady()
    {
        const bool value = ready();
        if (value == lastReady)
            return;
        lastReady = value;
        if (value) {
            setupTimer.stop();
            emit owner.statusChanged(grantSaved ? pp::text("Pointer ready. KDE can restore access next time.", "مجوز کنترل ماوس فعاله و KDE میتونه دوباره بازیابیش کنه.")
                : grant == Grant::Remember ? pp::text("Pointer ready. KDE allowed access for this session only.", "کنترل ماوس فعاله. KDE مجوز رو فقط برای همین اجرا داده.")
                : pp::text("Pointer ready for this session.", "مجوز کنترل ماوس فعاله."));
        } else if (stage == Stage::Active) {
            emit owner.statusChanged(pp::text("The pointer is paused or the display geometry changed.", "دسترسی نشانگر موقتاً متوقف شده یا محدوده‌ی نمایشگر عوض شده."));
        }
        emit owner.readyChanged(ready());
    }

    template <typename Callback>
    void call(QDBusMessage message, int timeout, Callback callback)
    {
        const auto expectedGeneration = generation;
        auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message, timeout), &owner);
        connect(watcher, &QDBusPendingCallWatcher::finished, &owner,
            [this, expectedGeneration, callback](QDBusPendingCallWatcher *finished) {
                finished->deleteLater();
                if (expectedGeneration == generation)
                    callback(*finished);
            });
    }

    [[nodiscard]] QDBusMessage remoteCall(const QString &method, const QVariantList &parameters) const
    {
        auto message = QDBusMessage::createMethodCall(portal, desktopPath, remoteDesktop, method);
        message.setArguments(parameters);
        return message;
    }

    void closeObject(const QString &path, const QString &interface)
    {
        if (!path.isEmpty()) {
            auto message = QDBusMessage::createMethodCall(portal, path, interface, QStringLiteral("Close"));
            message.setAutoStartService(false);
            bus.asyncCall(message, 1000);
        }
    }

    void unwatchRequest()
    {
        if (requestPath.isEmpty())
            return;
        bus.disconnect(portal, requestPath, requestInterface, QStringLiteral("Response"),
            &owner, SLOT(portalResponse(uint,QVariantMap,QDBusMessage)));
        requestPath.clear();
    }

    void release()
    {
        ++generation;
        stage = Stage::Idle;
        lockClear = false;
        setupTimer.stop();
        restoreId.clear();
        grantSaved = false;
        if (notifier) {
            notifier->setEnabled(false);
            notifier->deleteLater();
            notifier = nullptr;
        }
        for (auto *device : devices.keys())
            ei_device_unref(device);
        devices.clear();
        heldDevice = nullptr;
        heldButton = 0;
        if (context)
            context = ei_unref(context);
        nextSequence = 0;
        closeObject(requestPath, requestInterface);
        unwatchRequest();
        if (!sessionPath.isEmpty()) {
            bus.disconnect(portal, sessionPath, sessionInterface, QStringLiteral("Closed"),
                &owner, SLOT(portalClosed(QVariantMap,QDBusMessage)));
            closeObject(sessionPath, sessionInterface);
            sessionPath.clear();
        }
    }

    void finish(const QString &message)
    {
        release();
        lastReady = false;
        // A pending permission still needs a terminal signal when nothing
        // ever became ready (denial, timeout, lock, or explicit cancellation).
        emit owner.readyChanged(false);
        if (stage == Stage::Idle)
            emit owner.statusChanged(message);
    }

    void startRequest(Stage next, const QString &method, QVariantList parameters, QVariantMap options = {})
    {
        stage = next;
        const QString id = token();
        requestPath = desktopPath + QStringLiteral("/request/") + caller + QLatin1Char('/') + id;
        options.insert(QStringLiteral("handle_token"), id);
        parameters.append(options);
        if (!bus.connect(portal, requestPath, requestInterface, QStringLiteral("Response"),
                &owner, SLOT(portalResponse(uint,QVariantMap,QDBusMessage)))) {
            finish(pp::text("Could not receive the desktop permission response.", "دریافت پاسخ مجوز از میزکار ممکن نبود."));
            return;
        }

        const QString expectedPath = requestPath;
        call(remoteCall(method, parameters), 4000, [this, expectedPath](const QDBusPendingCall &pending) {
            QDBusPendingReply<QDBusObjectPath> reply(pending);
            if (reply.isError() || reply.value().path() != expectedPath) {
                if (!reply.isError())
                    closeObject(reply.value().path(), requestInterface);
                finish(pp::text("The desktop returned an invalid permission request.", "سرویس میزکار پاسخ نامعتبری برای درخواست مجوز داد."));
            }
        });
    }

    void createSession()
    {
        const QString id = token();
        sessionPath = desktopPath + QStringLiteral("/session/") + caller + QLatin1Char('/') + id;
        if (!bus.connect(portal, sessionPath, sessionInterface, QStringLiteral("Closed"),
                &owner, SLOT(portalClosed(QVariantMap,QDBusMessage)))) {
            finish(pp::text("Could not monitor the permission session.", "بررسی وضعیت نشست مجوز نشانگر ممکن نبود."));
            return;
        }
        startRequest(Stage::Creating, QStringLiteral("CreateSession"), {}, {{QStringLiteral("session_handle_token"), id}});
    }

    void registerAndCreate()
    {
        if (portalRegistered) {
            createSession();
            return;
        }
        stage = Stage::Registering;
        auto message = QDBusMessage::createMethodCall(portal, desktopPath, registry, QStringLiteral("Register"));
        message << QGuiApplication::desktopFileName() << QVariantMap{};
        call(message, 3500, [this](const QDBusPendingCall &pending) {
            const QDBusPendingReply<> reply(pending);
            portalRegistered = !reply.isError();
            if (!portalRegistered && !restoreId.isEmpty()) {
                finish(pp::text("KDE could not verify the app for restoring access.", "KDE نتونست هویت برنامه رو برای بازیابی مجوز ثبت کنه."));
                return;
            }
            createSession();
        });
    }

    void begin(Grant mode, bool restoreOnly = false)
    {
        if (stage != Stage::Idle)
            return;
        restoreId = mode == Grant::Remember ? storedGrant() : QString{};
        if (restoreOnly && restoreId.isEmpty()) return;
        grant = mode;
        restoreEnabled = mode == Grant::Remember;
        restoreAfterUnlock = false;
        if (!bus.isConnected()) {
            finish(pp::text("Cannot connect to the desktop session.", "ارتباط با نشست میزکار برقرار نشد."));
            return;
        }
        caller = bus.baseService();
        if (!caller.startsWith(QLatin1Char(':'))) {
            finish(pp::text("Cannot identify the desktop session.", "نشست فعلی میزکار شناسایی نشد."));
            return;
        }
        caller.remove(0, 1);
        caller.replace(QLatin1Char('.'), QLatin1Char('_'));
        stage = Stage::CheckingLock;
        setupTimer.start(90000);
        emit owner.requestStarted();
        emit owner.statusChanged(restoreId.isEmpty() ? pp::text("Waiting for KDE to approve pointer access…", "در حال درخواست مجوز کنترل ماوس از KDE.")
                                                     : pp::text("Restoring pointer access…", "در حال بازیابی مجوز کنترل ماوس."));
        if (stage != Stage::CheckingLock)
            return;
        if (!lockSubscribed)
            lockSubscribed = bus.connect(screenSaver, screenSaverPath, screenSaver,
                QStringLiteral("ActiveChanged"), &owner, SLOT(onLockChanged(bool)));
        if (!lockSubscribed) {
            finish(pp::text("Could not check whether the screen is locked.", "وضعیت قفل صفحه قابل بررسی نیست."));
            return;
        }
        auto message = QDBusMessage::createMethodCall(screenSaver, screenSaverPath, screenSaver, QStringLiteral("GetActive"));
        message.setAutoStartService(false);
        call(message, 2500, [this](const QDBusPendingCall &pending) {
            QDBusPendingReply<bool> reply(pending);
            if (reply.isError()) {
                finish(pp::text("Could not check whether the screen is locked.", "وضعیت قفل صفحه قابل بررسی نیست."));
                return;
            }
            if (reply.value()) {
                restoreAfterUnlock = !restoreId.isEmpty();
                finish(pp::text("Access can resume after unlocking.", "بعد از بازکردن قفل صفحه، مجوز قابل بازیابیه."));
                return;
            }
            lockClear = true;
            registerAndCreate();
        });
    }

    void revoke(const QString &id, bool notify = false)
    {
        if (id.isEmpty()) return;
        auto message = QDBusMessage::createMethodCall(permissionStore,
            QStringLiteral("/org/freedesktop/impl/portal/PermissionStore"), permissionStore, QStringLiteral("DeletePermission"));
        message << QStringLiteral("remote-desktop") << id << QGuiApplication::desktopFileName();
        if (!notify) {
            bus.asyncCall(message, 2500);
            return;
        }
        call(message, 2500, [this](const QDBusPendingCall &pending) {
            if (stage != Stage::Idle) return;
            const QDBusPendingReply<> reply(pending);
            emit owner.statusChanged(reply.isValid()
                ? pp::text("Pointer permission revoked.", "مجوز کنترل ماوس لغو شد.")
                : pp::text("Pointer stopped and local permission removed. KDE did not confirm revocation.",
                           "کنترل ماوس قطع شد و مجوز محلی پاک شد. KDE لغو مجوز رو تأیید نکرد."));
        });
    }

    void response(uint result, const QVariantMap &values, const QDBusMessage &message)
    {
        if (requestPath.isEmpty() || message.path() != requestPath)
            return;
        unwatchRequest();
        if (result != 0) {
            if (result == 1 && stage == Stage::Starting && !restoreId.isEmpty()) {
                revoke(restoreId);
                removeGrant();
                restoreEnabled = false;
            }
            finish(result == 1 ? pp::text("Pointer request cancelled.", "درخواست مجوز نشانگر لغو شد.") : pp::text("The desktop denied pointer access.", "میزکار مجوز کنترل نشانگر رو نداد."));
            return;
        }
        const auto handle = QVariant::fromValue(QDBusObjectPath(sessionPath));
        switch (stage) {
        case Stage::Creating: {
            if (objectPath(values.value(QStringLiteral("session_handle"))) != sessionPath) {
                finish(pp::text("The desktop returned an invalid session.", "میزکار نشست نامعتبری برای نشانگر برگردوند."));
                return;
            }
            const bool persistent = grant == Grant::Remember && portalRegistered;
            QVariantMap options{{QStringLiteral("types"), pointerType},
                               {QStringLiteral("persist_mode"), persistent ? persistentGrant : 0u}};
            if (persistent && !restoreId.isEmpty()) options.insert(restoreTokenKey, restoreId);
            startRequest(Stage::Selecting, QStringLiteral("SelectDevices"), {handle}, options);
            return;
        }
        case Stage::Selecting:
            startRequest(Stage::Starting, QStringLiteral("Start"), {handle, QString()});
            return;
        case Stage::Starting: {
            const auto id = values.value(restoreTokenKey).toString();
            if (values.value(QStringLiteral("devices")).metaType().id() != QMetaType::UInt
                || values.value(QStringLiteral("devices")).toUInt() != pointerType
                || values.value(QStringLiteral("clipboard_enabled")).toBool()
                || values.contains(QStringLiteral("streams"))) {
                if (portalRegistered && validGrant(id)) revoke(id);
                finish(pp::text("Access refused because the grant exceeded pointer control.", "مجوز دریافتی دقیقاً محدود به نشانگر نبود."));
                return;
            }
            if (grant == Grant::Remember && portalRegistered) {
                grantSaved = validGrant(id) && saveGrant(id);
                if (!grantSaved && validGrant(id)) revoke(id);
                if (!restoreId.isEmpty() && (!grantSaved || restoreId != id)) revoke(restoreId);
                if (!grantSaved) removeGrant();
            }
            stage = Stage::Connecting;
            call(remoteCall(QStringLiteral("ConnectToEIS"), {handle, QVariantMap{}}), 5000,
                [this](const QDBusPendingCall &pending) { connectEis(pending); });
            return;
        }
        default:
            finish(pp::text("Unexpected permission response. Access stopped.", "پاسخ مجوز میزکار خلاف ترتیب درخواست رسید."));
        }
    }

    void connectEis(const QDBusPendingCall &pending)
    {
        QDBusPendingReply<QDBusUnixFileDescriptor> reply(pending);
        if (reply.isError() || !reply.value().isValid()) {
            finish(pp::text("The desktop could not connect to the pointer.", "میزکار نتونست اتصال مجاز نشانگر رو برقرار کنه."));
            return;
        }
        context = ei_new_sender(nullptr);
        if (!context) {
            finish(pp::text("Could not initialize the pointer connection.", "راه‌اندازی ارتباط نشانگر ممکن نبود."));
            return;
        }
        ei_configure_name(context, "Personal Pointer");
        const int fd = fcntl(reply.value().fileDescriptor(), F_DUPFD_CLOEXEC, 0);
        if (fd < 0 || ei_setup_backend_fd(context, fd) < 0 || ei_get_fd(context) < 0) {
            finish(pp::text("The authorized pointer connection is unavailable.", "اتصال مجاز نشانگر آماده نشد."));
            return;
        }
        stage = Stage::Active;
        notifier = new QSocketNotifier(ei_get_fd(context), QSocketNotifier::Read, &owner);
        connect(notifier, &QSocketNotifier::activated, &owner, [this] { dispatch(); });
        dispatch();
    }

    void dispatch()
    {
        if (!context)
            return;
        ei_dispatch(context);
        for (int count = 0; count < 256; ++count) {
            auto *event = ei_get_event(context);
            if (!event) {
                notifyReady();
                return;
            }
            auto *device = ei_event_get_device(event);
            switch (ei_event_get_type(event)) {
            case EI_EVENT_SEAT_ADDED:
                ei_seat_bind_capabilities(ei_event_get_seat(event), EI_DEVICE_CAP_POINTER,
                    EI_DEVICE_CAP_POINTER_ABSOLUTE, EI_DEVICE_CAP_BUTTON, EI_DEVICE_CAP_SCROLL, nullptr);
                break;
            case EI_EVENT_DEVICE_ADDED:
                if (device && (supports(device, EI_DEVICE_CAP_POINTER_ABSOLUTE)
                        || supports(device, EI_DEVICE_CAP_POINTER)) && !devices.contains(device))
                    devices.insert(ei_device_ref(device), false);
                break;
            case EI_EVENT_DEVICE_PAUSED:
                if (device && device == heldDevice) {
                    ei_event_unref(event);
                    finish(pp::text("Access paused during a drag.", "دسترسی نشانگر هنگام کشیدن متوقف شد."));
                    return;
                }
                if (devices.contains(device))
                    devices[device] = false;
                break;
            case EI_EVENT_DEVICE_RESUMED:
                if (devices.contains(device))
                    devices[device] = true;
                break;
            case EI_EVENT_DEVICE_REMOVED:
                if (device && device == heldDevice) {
                    ei_event_unref(event);
                    finish(pp::text("Pointer disconnected during a drag.", "دستگاه نشانگر هنگام کشیدن قطع شد."));
                    return;
                }
                if (devices.remove(device))
                    ei_device_unref(device);
                break;
            case EI_EVENT_DISCONNECT:
                ei_event_unref(event);
                finish(pp::text("The pointer connection closed.", "اتصال مجاز نشانگر قطع شد."));
                return;
            default:
                break;
            }
            ei_event_unref(event);
        }
        // A pathological event burst must not delay screen-lock notifications or
        // leave an unchecked device usable while a pause waits in the queue.
        finish(pp::text("Event limit reached. Pointer control stopped.", "به‌خاطر تعداد زیاد رویدادها، کنترل نشانگر متوقف شد."));
    }

    void performClickOrScroll(ei_device *device, Action action, int clickCount) const
    {
        if (action == Action::Move)
            return;
        if (const uint32_t button = pointerButton(action)) {
            for (int click = 0; click < clickCount; ++click) {
                ei_device_button_button(device, button, true);
                ei_device_frame(device, ei_now(context));
                ei_device_button_button(device, button, false);
                ei_device_frame(device, ei_now(context));
            }
        } else {
            constexpr int wheelStep = 120;
            const int x = action == Action::ScrollLeft ? -wheelStep : action == Action::ScrollRight ? wheelStep : 0;
            const int y = action == Action::ScrollUp ? -wheelStep : action == Action::ScrollDown ? wheelStep : 0;
            ei_device_scroll_discrete(device, x, y);
            ei_device_frame(device, ei_now(context));
        }
    }

    bool prepare()
    {
        if (stage != Stage::Active || !context || !lockClear)
            return false;
        dispatch();
        return ready();
    }

    bool beginEmulation(ei_device *device)
    {
        if (!device)
            return false;
        if (nextSequence == std::numeric_limits<uint32_t>::max()) {
            finish(pp::text("The pointer session expired. Enable access again.", "مجوز نشانگر بسته شد. برای ادامه، دوباره فعالش کن."));
            return false;
        }
        ei_device_start_emulating(device, ++nextSequence);
        return true;
    }

    template <typename Send>
    bool emulate(ei_device *device, Send send)
    {
        const bool continuing = device && device == heldDevice;
        if (!continuing && !beginEmulation(device)) return false;
        send();
        if (!continuing) ei_device_stop_emulating(device);
        return true;
    }
};

PointerSession::PointerSession(QObject *parent, pp::Desktop desktop)
    : QObject(parent), state_(std::make_unique<State>(*this)), desktop_(desktop)
{
    if (desktop_ == pp::Desktop::Niri) {
        niri_ = std::make_unique<pp::NiriPointer>();
        connect(niri_.get(), &pp::NiriPointer::disconnected, this, [this] {
            emit readyChanged(false);
            emit statusChanged(pp::text("The display changed. Enable pointer control again.",
                                        "نمایشگر تغییر کرد. کنترل ماوس رو دوباره فعال کن."));
        });
    }
}
PointerSession::~PointerSession() { state_->release(); }

void PointerSession::request(Grant grant)
{
    if (niri_) {
        const bool active = niri_->enable();
        emit readyChanged(active);
        emit statusChanged(active
            ? pp::text("Pointer enabled in niri until you stop it or quit.", "کنترل ماوس تا وقتی برنامه رو ببندی یا متوقفش کنی فعاله.")
            : pp::text("Use one display and a niri session with virtual pointer support.",
                       "برای کنترل ماوس به یک نمایشگر و پشتیبانی ماوس مجازی در niri نیاز داری."));
    } else if (desktop_ == pp::Desktop::KDE) {
        state_->begin(grant);
    }
}

void PointerSession::restore()
{
    if (desktop_ == pp::Desktop::KDE) state_->begin(Grant::Remember, true);
}
void PointerSession::stop()
{
    if (niri_) niri_->stop();
    state_->restoreEnabled = state_->restoreAfterUnlock = false;
    state_->finish(pp::text("Pointer control stopped.", "دسترسی کنترل ماوس بسته شد."));
}

void PointerSession::forget()
{
    if (desktop_ != pp::Desktop::KDE) { stop(); return; }
    const auto id = storedGrant();
    const bool removed = removeGrant();
    state_->restoreEnabled = state_->restoreAfterUnlock = false;
    state_->finish(!removed
        ? pp::text("Pointer stopped, but the saved permission file could not be removed.",
                   "کنترل ماوس بسته شد. پاک‌کردن فایل یادآوری مجوز ممکن نبود.")
        : id.isEmpty() ? pp::text("Pointer session closed.", "نشست کنترل ماوس بسته شد.")
                       : pp::text("Pointer stopped. Waiting for KDE to confirm revocation…",
                                  "کنترل ماوس قطع شد. منتظر تأیید لغو مجوز از KDE…"));
    state_->revoke(id, removed);
}

bool PointerSession::remembered() const { return desktop_ == pp::Desktop::KDE && !storedGrant().isEmpty(); }
bool PointerSession::ready() const { return niri_ ? niri_->ready() : state_->ready(); }

void PointerSession::portalResponse(uint result, const QVariantMap &values, const QDBusMessage &message)
{
    state_->response(result, values, message);
}

void PointerSession::portalClosed(const QVariantMap &, const QDBusMessage &message)
{
    if (!state_->sessionPath.isEmpty() && message.path() == state_->sessionPath)
        state_->finish(pp::text("The desktop closed the pointer session.", "میزکار نشست مجوز نشانگر رو بست."));
}

void PointerSession::onLockChanged(bool locked)
{
    if (locked) {
        state_->restoreAfterUnlock = state_->restoreEnabled && remembered();
        if (state_->stage != State::Stage::Idle)
            state_->finish(pp::text("Pointer paused until you unlock the screen.", "کنترل ماوس تا بازشدن قفل صفحه متوقف شد."));
    } else if (std::exchange(state_->restoreAfterUnlock, false) && state_->restoreEnabled) {
        restore();
    }
}

bool PointerSession::perform(Action action, QPoint logicalGlobal, QRect screenGeometry, int clickCount)
{
    if (niri_) {
        if (clickCount < 1 || clickCount > (pointerButton(action) ? 3 : 1)
            || !niri_->moveTo(logicalGlobal, screenGeometry)) return false;
        return action == Action::Move || performHere(action, clickCount);
    }
    if (state_->heldDevice || !screenGeometry.contains(logicalGlobal) || !isCurrentScreen(screenGeometry)
        || clickCount < 1 || clickCount > (pointerButton(action) ? 3 : 1) || !state_->prepare())
        return false;
    auto *device = state_->deviceFor(EI_DEVICE_CAP_POINTER_ABSOLUTE, &screenGeometry);
    return state_->emulate(device, [&] {
        ei_device_pointer_motion_absolute(device, logicalGlobal.x(), logicalGlobal.y());
        ei_device_frame(device, ei_now(state_->context));
        state_->performClickOrScroll(device, action, clickCount);
    });
}

bool PointerSession::performHere(Action action, int clickCount)
{
    if (niri_) {
        const auto button = pointerButton(action);
        if (clickCount < 1 || clickCount > (button ? 3 : 1)) return false;
        if (!button) {
            const int x = action == Action::ScrollLeft ? -1 : action == Action::ScrollRight ? 1 : 0;
            const int y = action == Action::ScrollUp ? -1 : action == Action::ScrollDown ? 1 : 0;
            return niri_->scroll(x, y);
        }
        for (int i = 0; i < clickCount; ++i) {
            if (!niri_->press(button)) return false;
            niri_->release();
        }
        return true;
    }
    const bool button = pointerButton(action) != 0;
    if (action == Action::Move || (button && state_->heldDevice)
        || clickCount < 1 || clickCount > (button ? 3 : 1) || !state_->prepare())
        return false;
    auto *device = state_->deviceFor(EI_DEVICE_CAP_POINTER);
    return state_->emulate(device, [&] { state_->performClickOrScroll(device, action, clickCount); });
}

bool PointerSession::pressButton(Action action)
{
    const uint32_t button = pointerButton(action);
    if (niri_) return niri_->press(button);
    if (!button || state_->heldDevice || !state_->prepare()) return false;
    auto *device = state_->deviceFor(EI_DEVICE_CAP_POINTER);
    if (!device || !supports(device, EI_DEVICE_CAP_BUTTON) || !state_->beginEmulation(device)) return false;
    state_->heldDevice = device;
    state_->heldButton = button;
    ei_device_button_button(device, button, true);
    ei_device_frame(device, ei_now(state_->context));
    return true;
}

void PointerSession::releaseButton()
{
    if (niri_) { niri_->release(); return; }
    auto *device = std::exchange(state_->heldDevice, nullptr);
    if (!device) return;
    const auto button = std::exchange(state_->heldButton, 0u);
    if (!state_->context || !state_->lockClear || !state_->devices.value(device)) return;
    ei_device_button_button(device, button, false);
    ei_device_frame(device, ei_now(state_->context));
    ei_device_stop_emulating(device);
}

bool PointerSession::moveRelative(QPointF delta)
{
    if (niri_) return niri_->moveBy(delta);
    constexpr int maxDelta = 512;
    if (delta.isNull() || !std::isfinite(delta.x()) || !std::isfinite(delta.y())
        || delta.x() < -maxDelta || delta.x() > maxDelta
        || delta.y() < -maxDelta || delta.y() > maxDelta || !state_->prepare())
        return false;
    auto *device = state_->deviceFor(EI_DEVICE_CAP_POINTER);
    return state_->emulate(device, [&] {
        ei_device_pointer_motion(device, delta.x(), delta.y());
        ei_device_frame(device, ei_now(state_->context));
    });
}
