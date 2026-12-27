#include "kde/PointerSession.h"
#include "Controller.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QDBusVirtualObject>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QScreen>
#include <QSignalSpy>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUuid>

#include <libeis.h>
#include <linux/input-event-codes.h>
#include <cstring>
#include <wayland-client.h>

namespace {
const auto portal = QStringLiteral("org.freedesktop.portal.Desktop");
const auto desktop = QStringLiteral("/org/freedesktop/portal/desktop");
const auto screensaver = QStringLiteral("org.freedesktop.ScreenSaver");
const auto screensaverPath = QStringLiteral("/ScreenSaver");

// Exercise KDE's real shortcut routing on the isolated compositor started by
// virtual_kde.sh. This test peer is never part of the installed application.
class VirtualKeyboard
{
public:
    VirtualKeyboard()
    {
        if (qgetenv("PP_TEST_VIRTUAL_KDE") != "1" || qgetenv("WAYLAND_DISPLAY") != "pointer-test"
            || !qgetenv("XDG_RUNTIME_DIR").startsWith("/tmp/pointer-qa-")) return;
        display_ = wl_display_connect("pointer-test");
        if (!display_) return;
        auto *registry = wl_display_get_registry(display_);
        static constexpr wl_registry_listener listener{global, [](void *, wl_registry *, uint32_t) {}};
        wl_registry_add_listener(registry, &listener, this);
        wl_display_roundtrip(display_);
        wl_registry_destroy(registry);
        if (keyboard_) {
            wl_proxy_marshal_flags(keyboard_, 0, nullptr, 4, 0, "Personal Pointer tests", "Private virtual compositor");
            wl_display_roundtrip(display_);
        }
    }
    ~VirtualKeyboard()
    {
        if (keyboard_) wl_proxy_destroy(keyboard_);
        if (display_) wl_display_disconnect(display_);
    }
    bool ready() const { return keyboard_ != nullptr; }
    void key(uint32_t key, bool press)
    {
        wl_proxy_marshal_flags(keyboard_, 10, nullptr, 4, 0, key, uint32_t(press));
        wl_display_roundtrip(display_);
    }
    void tap(uint32_t keyCode)
    {
        key(keyCode, true);
        key(keyCode, false);
    }

private:
    static void global(void *data, wl_registry *registry, uint32_t name, const char *iface, uint32_t version)
    {
        static constexpr wl_message requests[]{{"authenticate","ss",nullptr},{"pointer_motion","ff",nullptr},
            {"button","uu",nullptr},{"axis","uf",nullptr},{"touch_down","2uff",nullptr},{"touch_motion","2uff",nullptr},
            {"touch_up","2u",nullptr},{"touch_cancel","2",nullptr},{"touch_frame","2",nullptr},
            {"pointer_motion_absolute","3ff",nullptr},{"keyboard_key","4uu",nullptr}};
        static constexpr wl_interface protocol{"org_kde_kwin_fake_input", 4, 11, requests, 0, nullptr};
        if (version >= 4 && !std::strcmp(iface, protocol.name))
            static_cast<VirtualKeyboard *>(data)->keyboard_ = static_cast<wl_proxy *>(wl_registry_bind(registry, name, &protocol, 4));
    }
    wl_display *display_ = nullptr;
    wl_proxy *keyboard_ = nullptr;
};

class EisPeer final : public QObject
{
public:
    explicit EisPeer(bool holdDevices) : holdDevices(holdDevices)
    {
        server = eis_new(nullptr);
        if (!server)
            return;
        eis_set_flag(server, EIS_FLAG_DEVICE_READY);
        if (eis_setup_backend_fd(server) < 0)
            return;
        notifier = new QSocketNotifier(eis_get_fd(server), QSocketNotifier::Read, this);
        connect(notifier, &QSocketNotifier::activated, this, [this] { dispatch(); });
    }

    ~EisPeer() override
    {
        if (notifier)
            notifier->setEnabled(false);
        for (auto *device : devices)
            eis_device_unref(device);
        if (server)
            eis_unref(server);
    }

    QDBusUnixFileDescriptor connectClient() const
    {
        QDBusUnixFileDescriptor descriptor;
        if (notifier)
            descriptor.giveFileDescriptor(eis_backend_fd_add_client(server));
        return descriptor;
    }

    void resumeDevices()
    {
        for (auto *device : devices)
            eis_device_resume(device);
    }

    void pauseDevices()
    {
        for (auto *device : devices)
            eis_device_pause(device);
    }

    int readyDevices = 0;
    int disconnectedClients = 0;
    bool pointerOnly = false;
    QStringList events;

private:
    void dispatch()
    {
        eis_dispatch(server);
        while (auto *event = eis_get_event(server)) {
            const auto *client = eis_event_get_client(event);
            switch (eis_event_get_type(event)) {
            case EIS_EVENT_CLIENT_CONNECT:
                addSeat(eis_event_get_client(event));
                break;
            case EIS_EVENT_CLIENT_DISCONNECT:
                ++disconnectedClients;
                for (auto *device : devices) eis_device_unref(device);
                devices.clear();
                break;
            case EIS_EVENT_SEAT_BIND:
                pointerOnly = eis_event_seat_has_capability(event, EIS_DEVICE_CAP_POINTER_ABSOLUTE)
                    && eis_event_seat_has_capability(event, EIS_DEVICE_CAP_POINTER)
                    && eis_event_seat_has_capability(event, EIS_DEVICE_CAP_BUTTON)
                    && eis_event_seat_has_capability(event, EIS_DEVICE_CAP_SCROLL)
                    && !eis_event_seat_has_capability(event, EIS_DEVICE_CAP_KEYBOARD)
                    && !eis_event_seat_has_capability(event, EIS_DEVICE_CAP_TOUCH);
                if (client && devices.isEmpty() && pointerOnly) {
                    addDevice(eis_event_get_seat(event), EIS_DEVICE_CAP_POINTER_ABSOLUTE);
                    addDevice(eis_event_get_seat(event), EIS_DEVICE_CAP_POINTER);
                }
                break;
            case EIS_EVENT_DEVICE_READY:
                ++readyDevices;
                if (!holdDevices)
                    eis_device_resume(eis_event_get_device(event));
                break;
            case EIS_EVENT_DEVICE_START_EMULATING:
                events << QStringLiteral("begin");
                break;
            case EIS_EVENT_DEVICE_STOP_EMULATING:
                events << QStringLiteral("end");
                break;
            case EIS_EVENT_FRAME:
                events << QStringLiteral("frame");
                break;
            case EIS_EVENT_POINTER_MOTION_ABSOLUTE:
                events << QStringLiteral("absolute %1 %2")
                    .arg(eis_event_pointer_get_absolute_x(event)).arg(eis_event_pointer_get_absolute_y(event));
                break;
            case EIS_EVENT_POINTER_MOTION:
                events << QStringLiteral("relative %1 %2")
                    .arg(eis_event_pointer_get_dx(event)).arg(eis_event_pointer_get_dy(event));
                break;
            case EIS_EVENT_BUTTON_BUTTON:
                events << QStringLiteral("button %1 %2")
                    .arg(eis_event_button_get_button(event)).arg(eis_event_button_get_is_press(event));
                break;
            case EIS_EVENT_SCROLL_DISCRETE:
                events << QStringLiteral("scroll %1 %2")
                    .arg(eis_event_scroll_get_discrete_dx(event)).arg(eis_event_scroll_get_discrete_dy(event));
                break;
            default:
                break;
            }
            eis_event_unref(event);
        }
    }

    static void addSeat(eis_client *client)
    {
        eis_client_connect(client);
        auto *seat = eis_client_new_seat(client, "Test seat");
        for (const auto capability : {EIS_DEVICE_CAP_POINTER_ABSOLUTE, EIS_DEVICE_CAP_POINTER,
                 EIS_DEVICE_CAP_BUTTON, EIS_DEVICE_CAP_SCROLL, EIS_DEVICE_CAP_KEYBOARD, EIS_DEVICE_CAP_TOUCH})
            eis_seat_configure_capability(seat, capability);
        eis_seat_add(seat);
        eis_seat_unref(seat);
    }

    void addDevice(eis_seat *seat, eis_device_capability capability)
    {
        auto *device = eis_seat_new_device(seat);
        eis_device_configure_name(device, "Mock pointer");
        eis_device_configure_type(device, EIS_DEVICE_TYPE_VIRTUAL);
        eis_device_configure_capability(device, capability);
        eis_device_configure_capability(device, EIS_DEVICE_CAP_BUTTON);
        eis_device_configure_capability(device, EIS_DEVICE_CAP_SCROLL);
        if (capability == EIS_DEVICE_CAP_POINTER_ABSOLUTE) {
            const auto geometry = QGuiApplication::primaryScreen()->geometry();
            auto *region = eis_device_new_region(device);
            eis_region_set_offset(region, uint(geometry.x()), uint(geometry.y()));
            eis_region_set_size(region, uint(geometry.width()), uint(geometry.height()));
            eis_region_add(region);
            eis_region_unref(region);
        }
        eis_device_add(device);
        devices << device;
    }

    bool holdDevices;
    eis *server = nullptr;
    QList<eis_device *> devices;
    QSocketNotifier *notifier = nullptr;
};

class FakePortal final : public QDBusVirtualObject
{
public:
    enum class Mode { Allow, Deny, ExtraDevice, Clipboard, Streams, WrongType, RevokeFailed, Revoked, BadSession, Locked, DelayedEis, NoFd };

    explicit FakePortal(Mode mode)
        : mode(mode), peer(mode == Mode::DelayedEis), name(QUuid::createUuid().toString(QUuid::Id128)),
          bus(QDBusConnection::connectToBus(QString::fromUtf8(qgetenv("DBUS_SESSION_BUS_ADDRESS")), name))
    {
        registered = bus.registerService(portal) && bus.registerService(screensaver)
            && bus.registerVirtualObject(desktop, this, QDBusConnection::SubPath)
            && bus.registerVirtualObject(screensaverPath, this)
            && bus.registerService(QStringLiteral("org.freedesktop.impl.portal.PermissionStore"))
            && bus.registerVirtualObject(QStringLiteral("/org/freedesktop/impl/portal/PermissionStore"), this);
    }

    ~FakePortal() override
    {
        bus.unregisterObject(screensaverPath);
        bus.unregisterObject(desktop, QDBusConnection::UnregisterTree);
        bus.unregisterObject(QStringLiteral("/org/freedesktop/impl/portal/PermissionStore"));
        bus.unregisterService(QStringLiteral("org.freedesktop.impl.portal.PermissionStore"));
        bus.unregisterService(screensaver);
        bus.unregisterService(portal);
        QDBusConnection::disconnectFromBus(name);
    }

    QString introspect(const QString &) const override { return {}; }

    bool handleMessage(const QDBusMessage &in, const QDBusConnection &connection) override
    {
        const auto method = in.member();
        const auto args = in.arguments();
        if (method == QStringLiteral("Register") && in.interface() == QStringLiteral("org.freedesktop.host.portal.Registry")) {
            appRegistrations.append(args.at(0).toString());
            connection.send(in.createReply());
            return true;
        }
        if (method == QStringLiteral("DeletePermission") && in.interface() == QStringLiteral("org.freedesktop.impl.portal.PermissionStore")) {
            revocations.append(args);
            connection.send(mode == Mode::RevokeFailed ? in.createErrorReply(QDBusError::Failed, "Refused") : in.createReply());
            return true;
        }
        if (method == QStringLiteral("GetActive")) {
            connection.send(in.createReply(QVariant(locked || mode == Mode::Locked)));
            return true;
        }
        if (method == QStringLiteral("Close")) {
            closedSession |= !sessionPath.isEmpty() && in.path() == sessionPath;
            connection.send(in.createReply());
            return true;
        }
        if (method == QStringLiteral("ConnectToEIS")) {
            ++eisAttempts;
            if (mode == Mode::NoFd)
                connection.send(in.createErrorReply(QDBusError::Failed, QStringLiteral("Test FD unavailable")));
            else
                connection.send(in.createReply(QVariant::fromValue(peer.connectClient())));
            return true;
        }
        if (method != QStringLiteral("CreateSession") && method != QStringLiteral("SelectDevices")
            && method != QStringLiteral("Start"))
            return false;

        const auto options = qdbus_cast<QVariantMap>(args.back());
        auto caller = in.service();
        caller.remove(0, 1);
        caller.replace(QLatin1Char('.'), QLatin1Char('_'));
        const auto token = options.value(QStringLiteral("handle_token")).toString();
        const auto path = desktop + QStringLiteral("/request/") + caller + QLatin1Char('/') + token;
        uint result = 0;
        QVariantMap values;
        if (method == QStringLiteral("CreateSession")) {
            ++createAttempts;
            const auto sessionToken = options.value(QStringLiteral("session_handle_token")).toString();
            sessionPath = desktop + QStringLiteral("/session/") + caller + QLatin1Char('/') + sessionToken;
            values.insert(QStringLiteral("session_handle"), mode == Mode::BadSession ? QStringLiteral("/invalid") : sessionPath);
        } else if (method == QStringLiteral("SelectDevices")) {
            selectedPersistence = options.value(QStringLiteral("persist_mode"), 999).toUInt();
            selectedRestoreToken = options.value(QStringLiteral("restore_token")).toString();
            selectedPointerOnly = args.size() == 2 && args[0].value<QDBusObjectPath>().path() == sessionPath
                && options.value(QStringLiteral("types")).metaType().id() == QMetaType::UInt
                && options.value(QStringLiteral("types")).toUInt() == 2
                && (selectedPersistence == 2 || selectedPersistence == 0);
        } else {
            if (mode == Mode::Revoked) {
                auto closed = QDBusMessage::createSignal(sessionPath, QStringLiteral("org.freedesktop.portal.Session"), QStringLiteral("Closed"));
                closed << QVariantMap{};
                QTimer::singleShot(0, this, [connection, closed] { connection.send(closed); });
            }
            result = mode == Mode::Deny ? 1 : 0;
            values.insert(QStringLiteral("devices"), mode == Mode::ExtraDevice ? 3u : 2u);
            if (mode == Mode::Clipboard) values.insert("clipboard_enabled", true);
            if (mode == Mode::Streams) values.insert("streams", QVariantList{});
            if (mode == Mode::WrongType) values.insert("devices", QStringLiteral("2"));
            if (!result && selectedPersistence == 2 && rememberGrants)
                values.insert(QStringLiteral("restore_token"), QStringLiteral("test_grant_pointer_%1").arg(createAttempts));
        }
        connection.send(in.createReply(QVariant::fromValue(QDBusObjectPath(path))));
        auto response = QDBusMessage::createSignal(path, QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"));
        response << result << values;
        QTimer::singleShot(4, this, [connection, response] { connection.send(response); });
        return true;
    }

    void dropLockService() { bus.unregisterService(screensaver); }

    void setLocked(bool value)
    {
        locked = value;
        auto signal = QDBusMessage::createSignal(screensaverPath, screensaver, QStringLiteral("ActiveChanged"));
        signal << value;
        bus.send(signal);
    }

    Mode mode;
    EisPeer peer;
    bool registered = false;
    bool selectedPointerOnly = false;
    bool closedSession = false;
    bool rememberGrants = false;
    uint selectedPersistence = 0;
    QString selectedRestoreToken;
    QStringList appRegistrations;
    QList<QVariantList> revocations;
    int createAttempts = 0;
    int eisAttempts = 0;

private:
    QString name;
    QString sessionPath;
    bool locked = false;
    QDBusConnection bus;
};
}

class PortalTest final : public QObject
{
    Q_OBJECT

private slots:
    void rejectsUnauthorizedSetup_data()
    {
        using Mode = FakePortal::Mode;
        QTest::addColumn<int>("mode");
        QTest::addColumn<int>("createAttempts");
        QTest::addColumn<bool>("selectedPointerOnly");
        QTest::addColumn<int>("eisAttempts");
        QTest::newRow("locked") << int(Mode::Locked) << 0 << false << 0;
        QTest::newRow("bad-session") << int(Mode::BadSession) << 1 << false << 0;
        QTest::newRow("denied") << int(Mode::Deny) << 1 << true << 0;
        QTest::newRow("clipboard") << int(Mode::Clipboard) << 1 << true << 0;
        QTest::newRow("streams") << int(Mode::Streams) << 1 << true << 0;
        QTest::newRow("wrong-device-type") << int(Mode::WrongType) << 1 << true << 0;
        QTest::newRow("extra-device") << int(Mode::ExtraDevice) << 1 << true << 0;
        QTest::newRow("revoked") << int(Mode::Revoked) << 1 << true << 0;
        QTest::newRow("unavailable-fd") << int(Mode::NoFd) << 1 << true << 1;
    }

    void rejectsUnauthorizedSetup()
    {
        QFETCH(int, mode);
        QFETCH(int, createAttempts);
        QFETCH(bool, selectedPointerOnly);
        QFETCH(int, eisAttempts);
        FakePortal portal{FakePortal::Mode(mode)};
        QVERIFY(portal.registered);
        PointerSession pointer;
        QSignalSpy transitions(&pointer, &PointerSession::readyChanged);
        pointer.request();
        QTRY_COMPARE_WITH_TIMEOUT(transitions.size(), 1, 1200);
        QCOMPARE(transitions[0][0].toBool(), false);
        QVERIFY(!pointer.ready());
        QVERIFY(!pointer.performHere(PointerSession::Action::Left));
        QVERIFY(!pointer.moveRelative({2, 1}));
        QCOMPARE(portal.createAttempts, createAttempts);
        QCOMPARE(portal.selectedPointerOnly, selectedPointerOnly);
        QCOMPARE(portal.eisAttempts, eisAttempts);
        QVERIFY(portal.peer.events.isEmpty());
    }

    void sendsPointerOnlyActions()
    {
        using Action = PointerSession::Action;
        FakePortal portal(FakePortal::Mode::Allow);
        QVERIFY(portal.registered);
        PointerSession pointer;
        pointer.request();
        pointer.request();
        QTRY_VERIFY_WITH_TIMEOUT(pointer.ready() && portal.peer.readyDevices == 2, 2000);
        QVERIFY(portal.selectedPointerOnly && portal.peer.pointerOnly);
        QCOMPARE(portal.selectedPersistence, 0u);
        pointer.request();
        QTest::qWait(30);
        QCOMPARE(portal.createAttempts, 1);
        QCOMPARE(portal.eisAttempts, 1);
        const auto geometry = QGuiApplication::primaryScreen()->geometry();
        const auto position = geometry.topLeft() + QPoint(30, 40);
        QVERIFY(!pointer.perform(Action::Left, geometry.bottomRight() + QPoint(1, 1), geometry));
        QVERIFY(!pointer.perform(Action::Left, position, geometry.adjusted(0, 0, -1, 0)));
        QVERIFY(!pointer.perform(Action::Left, position, geometry, 4));
        QVERIFY(!pointer.moveRelative({513, 0}));
        QVERIFY(portal.peer.events.isEmpty());
        QVERIFY(pointer.perform(Action::Right, position, geometry));
        QVERIFY(pointer.moveRelative({20, -10}));
        QVERIFY(pointer.performHere(Action::ScrollUp));
        QVERIFY(pointer.performHere(Action::Left, 2));
        QVERIFY(pointer.performHere(Action::Back));
        QVERIFY(pointer.performHere(Action::Forward));
        const QStringList expected{
            QStringLiteral("begin"), QStringLiteral("absolute %1 %2").arg(position.x()).arg(position.y()), QStringLiteral("frame"),
            QStringLiteral("button %1 1").arg(BTN_RIGHT), QStringLiteral("frame"),
            QStringLiteral("button %1 0").arg(BTN_RIGHT), QStringLiteral("frame"), QStringLiteral("end"),
            QStringLiteral("begin"), QStringLiteral("relative 20 -10"), QStringLiteral("frame"), QStringLiteral("end"),
            QStringLiteral("begin"), QStringLiteral("scroll 0 -120"), QStringLiteral("frame"), QStringLiteral("end"),
            QStringLiteral("begin"), QStringLiteral("button %1 1").arg(BTN_LEFT), QStringLiteral("frame"),
            QStringLiteral("button %1 0").arg(BTN_LEFT), QStringLiteral("frame"),
            QStringLiteral("button %1 1").arg(BTN_LEFT), QStringLiteral("frame"),
            QStringLiteral("button %1 0").arg(BTN_LEFT), QStringLiteral("frame"), QStringLiteral("end"),
            QStringLiteral("begin"), QStringLiteral("button %1 1").arg(BTN_SIDE), QStringLiteral("frame"),
            QStringLiteral("button %1 0").arg(BTN_SIDE), QStringLiteral("frame"), QStringLiteral("end"),
            QStringLiteral("begin"), QStringLiteral("button %1 1").arg(BTN_EXTRA), QStringLiteral("frame"),
            QStringLiteral("button %1 0").arg(BTN_EXTRA), QStringLiteral("frame"), QStringLiteral("end")};
        QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events, expected, 1500);

        portal.peer.pauseDevices();
        QTRY_VERIFY_WITH_TIMEOUT(!pointer.ready(), 1000);
        QVERIFY(!pointer.performHere(Action::Left));
        portal.peer.resumeDevices();
        QTRY_VERIFY_WITH_TIMEOUT(pointer.ready(), 1000);
        portal.dropLockService();
        QTRY_VERIFY_WITH_TIMEOUT(!pointer.ready() && portal.closedSession, 1000);
        QVERIFY(!pointer.performHere(Action::Left));
        QCOMPARE(portal.peer.events, expected);
    }

    void remembersPointerAcrossLaunchesAndUnlock()
    {
        using namespace Qt::StringLiterals;
        FakePortal portal(FakePortal::Mode::Allow);
        QVERIFY(portal.registered);
        portal.rememberGrants = true;
        const auto file = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + u"/pointer-permission"_s;
        {
            PointerSession pointer;
            pointer.restore();
            QVERIFY(!pointer.remembered());
            QCOMPARE(portal.createAttempts, 0);
            pointer.request(PointerSession::Grant::Remember);
            QTRY_VERIFY_WITH_TIMEOUT(pointer.ready() && pointer.remembered(), 2000);
            QCOMPARE(portal.selectedPersistence, 2u);
            QVERIFY(portal.selectedRestoreToken.isEmpty());
            const QFileInfo info(file);
            QVERIFY(info.isFile());
            QVERIFY(!(info.permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther)));
            QCOMPARE(portal.appRegistrations, QStringList{QGuiApplication::desktopFileName()});
            pointer.stop();
            QVERIFY(pointer.remembered());
            QTRY_VERIFY_WITH_TIMEOUT(portal.closedSession && portal.peer.disconnectedClients == 1, 1000);
        }
        PointerSession restored;
        restored.restore();
        QTRY_VERIFY_WITH_TIMEOUT(restored.ready(), 2000);
        QCOMPARE(portal.selectedRestoreToken, u"test_grant_pointer_1"_s);
        QCOMPARE(portal.appRegistrations.size(), 2);
        // The new token gets used on unlock and no input is available while locked.
        portal.setLocked(true);
        QTRY_VERIFY_WITH_TIMEOUT(!restored.ready() && portal.peer.disconnectedClients == 2, 1000);
        QVERIFY(!restored.performHere(PointerSession::Action::Left));
        QVERIFY(restored.remembered());
        portal.setLocked(false);
        QTRY_VERIFY_WITH_TIMEOUT(restored.ready(), 2000);
        QCOMPARE(portal.selectedRestoreToken, u"test_grant_pointer_2"_s);
        QCOMPARE(portal.appRegistrations.size(), 2);
        restored.forget();
        QVERIFY(!restored.ready() && !restored.remembered());
        QVERIFY(!QFileInfo::exists(file));
        QTRY_VERIFY_WITH_TIMEOUT(!portal.revocations.isEmpty() && portal.revocations.last().at(1) == u"test_grant_pointer_3"_s, 1000);
        QCOMPARE(portal.revocations.last().at(2), QGuiApplication::desktopFileName());
        restored.restore();
        QCOMPARE(portal.createAttempts, 3);
        QVERIFY(portal.peer.events.isEmpty());
    }

    void revokeFailureDoesNotClaimSuccess()
    {
        FakePortal portal(FakePortal::Mode::RevokeFailed);
        QVERIFY(portal.registered);
        portal.rememberGrants = true;
        PointerSession pointer;
        pointer.request(PointerSession::Grant::Remember);
        QTRY_VERIFY_WITH_TIMEOUT(pointer.ready() && pointer.remembered(), 2000);
        QSignalSpy messages(&pointer, &PointerSession::statusChanged);
        pointer.forget();
        QVERIFY(!pointer.ready() && !pointer.remembered());
        QTRY_COMPARE_WITH_TIMEOUT(messages.size(), 2, 1500);
        QVERIFY(messages.last().first().toString().contains("did not confirm")
                || messages.last().first().toString().contains(QStringLiteral("تأیید نکرد")));
        pointer.restore();
        QCOMPARE(portal.createAttempts, 1);
    }

    void rejectsPublicAndSymlinkedGrant()
    {
        FakePortal portal(FakePortal::Mode::Allow);
        QVERIFY(portal.registered);
        PointerSession pointer;
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        QVERIFY(QDir().mkpath(dir));
        const auto path = dir + "/pointer-permission";
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("synthetic_permission_only");
        file.close();
        QVERIFY(file.setPermissions(QFileDevice::ReadOwner | QFileDevice::ReadOther));
        pointer.restore();
        QVERIFY(!pointer.remembered());
        QVERIFY(file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner));
        QVERIFY(file.rename(path + ".private"));
        QVERIFY(QFile::link(file.fileName(), path));
        pointer.restore();
        QVERIFY(!pointer.remembered());
        QCOMPARE(portal.createAttempts, 0);
        QVERIFY(QFile::remove(path));
        QVERIFY(file.remove());
    }

    void stopBeforeDeviceResume()
    {
        FakePortal portal(FakePortal::Mode::DelayedEis);
        QVERIFY(portal.registered);
        PointerSession pointer;
        QSignalSpy transitions(&pointer, &PointerSession::readyChanged);
        pointer.request();
        QTRY_COMPARE_WITH_TIMEOUT(portal.peer.readyDevices, 2, 2000);
        QVERIFY(!pointer.ready());
        pointer.stop();
        QCOMPARE(transitions.size(), 1);
        QCOMPARE(transitions[0][0].toBool(), false);
        QTRY_VERIFY_WITH_TIMEOUT(portal.closedSession && portal.peer.disconnectedClients == 1, 1000);
        QVERIFY(!pointer.ready());
        QCOMPARE(transitions.size(), 1);
        QVERIFY(portal.peer.events.isEmpty());
    }

    void trayDisableReleasesPointer()
    {
        if (!QGuiApplication::platformName().startsWith(QStringLiteral("wayland")))
            QSKIP("Run the tray lifecycle test inside the isolated KWin Wayland session.");
        using namespace Qt::StringLiterals;
        FakePortal portal(FakePortal::Mode::Allow);
        QVERIFY(portal.registered);
        Controller controller(false);
        SettingsWindow *settings = nullptr;
        QMenu *menu = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (auto *window = qobject_cast<SettingsWindow *>(widget)) settings = window;
            if (widget->objectName() == u"pointerTrayMenu"_s) menu = qobject_cast<QMenu *>(widget);
        }
        QVERIFY(settings);
        QVERIFY(menu);
        auto *settingsAction = menu->findChild<QAction *>(u"pointerTraySettings"_s);
        auto *toggle = menu->findChild<QAction *>(u"pointerTrayToggle"_s);
        QVERIFY(settingsAction && toggle && menu->findChild<QAction *>(u"pointerTrayQuit"_s));
        auto *trayFree = menu->findChild<QAction *>("pointerTrayFree");
        auto *trayGrid = menu->findChild<QAction *>("pointerTrayGrid");
        auto *trayHints = menu->findChild<QAction *>("pointerTrayHints");
        QVERIFY(trayFree && trayHints && trayGrid);
        QVERIFY(trayGrid->isEnabled() && !trayFree->isEnabled() && !trayHints->isEnabled());
        const auto enabledText = toggle->text();

        settingsAction->trigger();
        QVERIFY(settings->isVisible());
        settings->requestPermission();
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"pointer=ready"_s), 2000);
        QVERIFY(trayFree->isEnabled() && trayHints->isEnabled());
        trayFree->trigger();
        const auto grid = [] { return qobject_cast<GridWindow *>(QGuiApplication::focusWindow()); };
        QTRY_VERIFY_WITH_TIMEOUT(grid() && grid()->isActive(), 1000);
        QKeyEvent space(QEvent::KeyPress, Qt::Key_Space, {}, 65, 0, 0);
        QCoreApplication::sendEvent(grid(), &space);
        QTRY_VERIFY_WITH_TIMEOUT(portal.peer.events.contains(u"button %1 1"_s.arg(BTN_LEFT)), 1000);

        toggle->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(portal.closedSession && portal.peer.disconnectedClients == 1, 1000);
        QVERIFY(portal.peer.events.contains(u"button %1 0"_s.arg(BTN_LEFT)));
        QVERIFY(controller.State().startsWith(u"mode=idle pointer=closed"_s));
        QVERIFY(controller.State().contains(u"enabled=0"_s));
        QVERIFY(toggle->text() != enabledText);
        QVERIFY(!trayFree->isEnabled() && !trayGrid->isEnabled() && !trayHints->isEnabled());
        settings->requestPermission();
        settings->startFree();
        QCOMPARE(portal.createAttempts, 1);
        QVERIFY(controller.State().startsWith(u"mode=idle pointer=closed"_s));

        toggle->trigger();
        QCOMPARE(toggle->text(), enabledText);
        QVERIFY(controller.State().contains(u"enabled=1"_s));
        QVERIFY(controller.State().startsWith(u"mode=idle pointer=closed"_s));
        QCOMPARE(portal.createAttempts, 1);
    }

    void arrowMovementLifecycle()
    {
        if (!QGuiApplication::platformName().startsWith(QStringLiteral("wayland")))
            QSKIP("Run the arrow input test inside the isolated KWin Wayland session.");
        using namespace Qt::StringLiterals;
        FakePortal portal(FakePortal::Mode::Allow);
        QVERIFY(portal.registered);
        Controller controller(false);
        SettingsWindow *settings = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (auto *window = qobject_cast<SettingsWindow *>(widget)) settings = window;
        }
        QVERIFY(settings);
        controller.ShowSettings();
        settings->requestPermission();
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"pointer=ready"_s), 2000);
        const auto grid = [] { return qobject_cast<GridWindow *>(QGuiApplication::focusWindow()); };
        const auto key = [&grid](QEvent::Type type, int qtKey, quint32 scan, Qt::KeyboardModifiers mods = {}) {
            QKeyEvent event(type, qtKey, mods, scan, 0, 0);
            if (auto *window = grid()) QCoreApplication::sendEvent(window, &event);
        };
        const auto tap = [&key](int qtKey, quint32 scan, Qt::KeyboardModifiers mods = {}) {
            key(QEvent::KeyPress, qtKey, scan, mods);
            key(QEvent::KeyRelease, qtKey, scan, mods);
        };

        settings->startGrid();
        QTRY_VERIFY_WITH_TIMEOUT(grid() && grid()->isActive(), 1000);
        key(QEvent::KeyPress, Qt::Key_Control, 37, Qt::ControlModifier);
        tap(Qt::Key_K, 45, Qt::ControlModifier);
        key(QEvent::KeyRelease, Qt::Key_Control, 37);
        QVERIFY(controller.State().startsWith(u"mode=grid"_s));

        const auto originalLayer = grid();
        key(QEvent::KeyPress, Qt::Key_Control, 37, Qt::ControlModifier);
        QTest::qWait(320);
        key(QEvent::KeyRelease, Qt::Key_Control, 37);
        QVERIFY(controller.State().startsWith(u"mode=grid"_s));
        tap(Qt::Key_Control, 37);
        QVERIFY(controller.State().startsWith(u"mode=free"_s));
        QCOMPARE(grid(), originalLayer);
        tap(Qt::Key_Left, 83, Qt::KeypadModifier);
        QTest::qWait(35);
        QVERIFY(portal.peer.events.isEmpty());

        tap(Qt::Key_Left, 113);
        tap(Qt::Key_Right, 114);
        tap(Qt::Key_Up, 111);
        tap(Qt::Key_Down, 116);
        tap(0x0647, 31); // physical I, Persian layout
        tap(0x062a, 44); // J
        tap(0x0646, 45); // K
        tap(0x0645, 46); // L
        const auto relative = [&] { return portal.peer.events.filter(u"relative "_s); };
        const auto readStep = [](const QString &event) {
            return QPointF(event.section(u' ', 1, 1).toDouble(), event.section(u' ', 2, 2).toDouble());
        };
        const qreal step = 420.0 / QGuiApplication::primaryScreen()->refreshRate();
        const QList<QPoint> directions{{-1,0}, {1,0}, {0,-1}, {0,1}, {0,-1}, {-1,0}, {0,1}, {1,0}};
        QTRY_COMPARE_WITH_TIMEOUT(relative().size(), directions.size(), 1000);
        for (qsizetype i = 0; i < directions.size(); ++i) {
            const auto difference = readStep(relative()[i]) - QPointF(directions[i]) * step;
            QVERIFY(qAbs(difference.x()) < .001 && qAbs(difference.y()) < .001);
        }

        const auto beforeBoost = relative().size();
        QTest::qWait(260);
        tap(Qt::Key_Right, 114);
        QTest::qWait(38);
        key(QEvent::KeyPress, Qt::Key_Right, 114);
        tap(Qt::Key_L, 46); // Alias shares the same direction.
        QTRY_VERIFY_WITH_TIMEOUT(relative().size() >= beforeBoost + 2, 100);
        QVERIFY(qAbs(readStep(relative()[beforeBoost]).x() - step) < .001);
        QVERIFY(qAbs(readStep(relative()[beforeBoost + 1]).x() - 2 * step) < .001);
        key(QEvent::KeyRelease, Qt::Key_Right, 114);
        QTest::qWait(40);
        const auto afterRelease = relative();
        QTest::qWait(75);
        QCOMPARE(relative(), afterRelease);

        key(QEvent::KeyPress, Qt::Key_Space, 65);
        key(QEvent::KeyPress, Qt::Key_Down, 116);
        const auto leftDown = u"button %1 1"_s.arg(BTN_LEFT);
        const auto leftUp = u"button %1 0"_s.arg(BTN_LEFT);
        QTRY_VERIFY_WITH_TIMEOUT(portal.peer.events.contains(leftDown) && relative().size() > afterRelease.size(), 1000);
        key(QEvent::KeyPress, Qt::Key_Escape, 9);
        QTRY_VERIFY_WITH_TIMEOUT(portal.peer.events.contains(leftUp), 1000);
        QVERIFY(controller.State().startsWith(u"mode=idle"_s));
        const auto afterCancel = portal.peer.events;
        QTest::qWait(75);
        QCOMPARE(portal.peer.events, afterCancel);
    }

    void homeGridLifecycle()
    {
        if (!QGuiApplication::platformName().startsWith(QStringLiteral("wayland")))
            QSKIP("Run the home grid test inside the isolated KWin Wayland session.");
        using namespace Qt::StringLiterals;
        FakePortal portal(FakePortal::Mode::Allow);
        QVERIFY(portal.registered);
        Controller controller(false);
        SettingsWindow *settings = nullptr;
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *window = qobject_cast<SettingsWindow *>(widget)) settings = window;
        QVERIFY(settings);
        QVERIFY(controller.State().contains(u"layout=home"_s));
        settings->requestPermission();
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"pointer=ready"_s), 2000);
        settings->startGrid();
        const auto grid = [] { return qobject_cast<GridWindow *>(QGuiApplication::focusWindow()); };
        QTRY_VERIFY_WITH_TIMEOUT(grid() && grid()->isActive(), 1000);
        const auto key = [&grid](QEvent::Type type, int qtKey, quint32 scan) {
            QKeyEvent event(type, qtKey, {}, scan, 0, 0);
            if (auto *window = grid()) QCoreApplication::sendEvent(window, &event);
        };
        const auto tap = [&key](int qtKey, quint32 scan) {
            key(QEvent::KeyPress, qtKey, scan);
            key(QEvent::KeyRelease, qtKey, scan);
        };
        tap(0x0628, 41); // physical F
        tap(0x0644, 42); // physical G
        QVERIFY(controller.State().contains(u"depth=2"_s));
        QVERIFY(portal.peer.events.isEmpty());
        tap(0x0645, 46); // physical L
        QVERIFY(controller.State().contains(u"depth=3"_s));
        pp::HomeRowGrid expected;
        expected.reset(QGuiApplication::primaryScreen()->geometry());
        for (auto scan : {41u, 42u, 46u}) expected.type(scan);
        QCOMPARE(grid()->displayedCells().size(), 9);
        const auto moves = [](QPoint point) {
            return QStringList { u"begin"_s, u"absolute %1 %2"_s.arg(point.x()).arg(point.y()), u"frame"_s, u"end"_s };
        };
        const auto center = *expected.target();
        QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events, moves(center), 1000);
        key(QEvent::KeyPress, 0x062a, 44); // physical J
        QCOMPARE(expected.type(44), pp::HomeRowGrid::Result::Confirm);
        const auto point = expected.target().value();
        QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events, moves(center) + moves(point), 1000);
        key(QEvent::KeyRelease, 0x062a, 44);
        const auto expectedEvents = moves(center) + moves(point)
            + QStringList { u"begin"_s, u"absolute %1 %2"_s.arg(point.x()).arg(point.y()), u"frame"_s,
                  u"button %1 1"_s.arg(BTN_LEFT), u"frame"_s, u"button %1 0"_s.arg(BTN_LEFT), u"frame"_s, u"end"_s };
        QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events, expectedEvents, 1000);
        QVERIFY(controller.State().startsWith(u"mode=idle"_s));

        portal.peer.events.clear();
        settings->startGrid();
        QTRY_VERIFY_WITH_TIMEOUT(grid() && grid()->isActive(), 1000);
        tap(Qt::Key_F24, 94); // physical ISO key closes without entering the code.
        QVERIFY(controller.State().startsWith(u"mode=idle"_s));
        QVERIFY(portal.peer.events.isEmpty());

        auto *layouts = settings->findChild<QComboBox *>("layout");
        QVERIFY(layouts);
        for (int index : { 1, 2, 0 }) {
            layouts->setCurrentIndex(index);
            QCOMPARE(layouts->currentIndex(), index);
            const auto name = index == 0 ? "home" : index == 1 ? "classic" : "keyboard";
            QVERIFY2(controller.State().contains(QString("layout=%1").arg(name)), qPrintable(controller.State()));
            for (int route : { 0, 1, 2 }) {
                if (route == 0) settings->findChild<QPushButton *>("tryGrid")->click();
                if (route == 1) controller.Preview();
                if (route == 2) controller.OpenGrid();
                QTRY_VERIFY_WITH_TIMEOUT(grid() && grid()->isActive(), 1000);
                QCOMPARE(grid()->displayedCells().size(), index == 1 ? 45 : index == 2 ? 35 : 1035);
                QCOMPARE(controller.State().contains("preview=yes"), route != 2);
                tap(Qt::Key_Escape, 9);
                QTRY_VERIFY_WITH_TIMEOUT(!grid(), 1000);
            }
        }
        QVERIFY(portal.peer.events.isEmpty());
    }

    void nativeShortcutsLifecycle()
    {
        if (qgetenv("PP_TEST_VIRTUAL_KDE") != "1") QSKIP("Requires the private KWin test session.");
        using namespace Qt::StringLiterals;
        VirtualKeyboard keyboard;
        QVERIFY(keyboard.ready());
        FakePortal portal(FakePortal::Mode::Allow);
        QVERIFY(portal.registered);
        Controller controller(true);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"control_tap=1"_s), 1500);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"grid_key=1"_s), 1500);

        QLineEdit editor;
        editor.show();
        editor.setFocus();
        QTRY_VERIFY_WITH_TIMEOUT(editor.isActiveWindow(), 1000);
        const auto modeIs = [&controller](const char *mode) {
            return controller.State().startsWith(QStringLiteral("mode=%1 ").arg(QString::fromLatin1(mode)));
        };
        const auto openGrid = [&keyboard] { keyboard.tap(KEY_102ND); };
        const auto modifier = [&keyboard](uint key, int milliseconds = 65) {
            keyboard.key(key, true);
            QTest::qWait(milliseconds);
            keyboard.key(key, false);
        };
        SettingsWindow *settings = nullptr;
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *window = qobject_cast<SettingsWindow *>(widget)) settings = window;
        QVERIFY(settings);
        settings->gridLayoutChanged(pp::GridLayout::Classic);
        QVERIFY(controller.State().contains(u"layout=classic"_s));

        // The first input is the bare physical ISO key, from another focused app.
        openGrid();
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().startsWith(u"mode=grid pointer=closed preview=yes"_s)
                                 && controller.State().contains(u"focused=1"_s), 1000);
        QVERIFY(controller.State().contains(u"layout=classic"_s));
        const auto overlay = [] { return qobject_cast<GridWindow *>(QGuiApplication::focusWindow()); };
        QVERIFY(overlay());
        QCOMPARE(overlay()->displayedCells().size(), 45);
        keyboard.tap(KEY_ESC);
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("idle") && editor.isActiveWindow(), 1000);
        QCOMPARE(portal.createAttempts, 0);

        settings->gridLayoutChanged(pp::GridLayout::HomeRow);
        settings->requestPermission();
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"pointer=ready"_s), 2000);
        const auto completeGridClick = [&] {
            portal.peer.events.clear();
            openGrid();
            QTRY_VERIFY_WITH_TIMEOUT(modeIs("grid") && controller.State().contains(u"focused=1"_s), 1000);
            QVERIFY(controller.State().contains(u"layout=home"_s));
            keyboard.tap(KEY_F);
            keyboard.tap(KEY_G);
            keyboard.tap(KEY_L);
            QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"depth=3"_s), 1000);
            QVERIFY(overlay());
            QCOMPARE(overlay()->displayedCells().size(), 9);
            pp::HomeRowGrid destination;
            destination.reset(QGuiApplication::primaryScreen()->geometry());
            for (auto scan : { 41u, 42u, 46u })
                destination.type(scan);
            const auto center = destination.target().value();
            QStringList expected { u"begin"_s, u"absolute %1 %2"_s.arg(center.x()).arg(center.y()), u"frame"_s,
                u"end"_s };
            QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events, expected, 1000);
            keyboard.key(KEY_J, true);
            destination.type(44);
            const auto point = destination.target().value();
            expected
                += QStringList { u"begin"_s, u"absolute %1 %2"_s.arg(point.x()).arg(point.y()), u"frame"_s, u"end"_s };
            QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events, expected, 1000);
            keyboard.key(KEY_J, false);
            QTRY_VERIFY_WITH_TIMEOUT(modeIs("idle") && editor.isActiveWindow(), 1000);
            expected += QStringList { u"begin"_s, u"absolute %1 %2"_s.arg(point.x()).arg(point.y()), u"frame"_s,
                u"button %1 1"_s.arg(BTN_LEFT), u"frame"_s, u"button %1 0"_s.arg(BTN_LEFT), u"frame"_s, u"end"_s };
            QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events, expected, 1000);
        };
        completeGridClick();

        // Enter remains an ordinary key in the previously focused application.
        QSignalSpy returns(&editor, &QLineEdit::returnPressed);
        portal.peer.events.clear();
        openGrid();
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("grid") && controller.State().contains(u"focused=1"_s), 1000);
        for (auto k : { KEY_F, KEY_G, KEY_L })
            keyboard.tap(k);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"depth=3"_s), 1000);
        keyboard.key(KEY_LEFTSHIFT, true);
        keyboard.tap(KEY_ENTER);
        keyboard.key(KEY_LEFTSHIFT, false);
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("idle") && editor.isActiveWindow(), 1000);
        QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events.count(u"button %1 0"_s.arg(BTN_RIGHT)), 1, 1000);
        QCOMPARE(portal.peer.events.count(u"button %1 1"_s.arg(BTN_RIGHT)), 1);
        QCOMPARE(portal.peer.events.count(u"button %1 1"_s.arg(BTN_LEFT)), 0);
        QCOMPARE(returns.size(), 0);
        keyboard.tap(KEY_ENTER);
        QTRY_COMPARE_WITH_TIMEOUT(returns.size(), 1, 1000);
        QVERIFY(modeIs("idle"));

        openGrid();
        QTRY_VERIFY2_WITH_TIMEOUT(modeIs("grid") && controller.State().contains(u"focused=1"_s),
                                  qPrintable(controller.State()), 1000);
        openGrid();
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("idle") && editor.isActiveWindow(), 1000);
        QVERIFY(editor.text().isEmpty());

        keyboard.key(KEY_LEFTSHIFT, true);
        keyboard.tap(KEY_A);
        keyboard.key(KEY_LEFTSHIFT, false);
        QTRY_COMPARE_WITH_TIMEOUT(editor.text(), u"A"_s, 1000);
        QVERIFY(modeIs("idle"));
        QApplication::clipboard()->setText(u"test clipboard"_s);
        editor.selectAll();
        keyboard.key(KEY_LEFTCTRL, true);
        QTest::qWait(40);
        keyboard.tap(KEY_C);
        keyboard.key(KEY_LEFTCTRL, false);
        QTRY_COMPARE_WITH_TIMEOUT(QApplication::clipboard()->text(), u"A"_s, 1000);
        modifier(KEY_LEFTCTRL, 350);
        modifier(KEY_LEFTSHIFT, 350);
        QTest::qWait(50);
        QVERIFY(modeIs("idle"));

        modifier(KEY_RIGHTCTRL);
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("free") && controller.State().contains(u"focused=1"_s), 1000);
        openGrid();
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("grid") && controller.State().contains(u"layout=home"_s), 1000);
        modifier(KEY_RIGHTCTRL);
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("free") && controller.State().contains(u"focused=1"_s), 1000);
        portal.peer.events.clear();
        keyboard.tap(KEY_ENTER);
        keyboard.tap(KEY_ENTER);
        keyboard.key(KEY_LEFTSHIFT, true);
        keyboard.tap(KEY_KPENTER);
        keyboard.key(KEY_LEFTSHIFT, false);
        QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events.count(u"button %1 0"_s.arg(BTN_RIGHT)), 1, 1000);
        QCOMPARE(portal.peer.events.count(u"button %1 1"_s.arg(BTN_RIGHT)), 1);
        QCOMPARE(portal.peer.events.count(u"button %1 1"_s.arg(BTN_LEFT)), 2);
        QCOMPARE(portal.peer.events.count(u"button %1 0"_s.arg(BTN_LEFT)), 2);
        QVERIFY(portal.peer.events.filter(u"absolute "_s).isEmpty());
        QVERIFY(portal.peer.events.filter(u"relative "_s).isEmpty());
        QVERIFY(modeIs("free"));
        keyboard.tap(KEY_I);
        keyboard.tap(KEY_RIGHT);
        QTRY_VERIFY_WITH_TIMEOUT(portal.peer.events.filter(u"relative "_s).size() == 2, 1000);
        modifier(KEY_LEFTSHIFT);
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("hints") && controller.State().contains(u"focused=1"_s), 1000);
        modifier(KEY_RIGHTSHIFT);
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("idle") && editor.isActiveWindow(), 1000);

        QDBusInterface layouts(u"org.kde.keyboard"_s, u"/Layouts"_s, u"org.kde.KeyboardLayouts"_s);
        keyboard.key(KEY_LEFTALT, true);
        QTest::qWait(22);
        keyboard.tap(KEY_LEFTSHIFT);
        keyboard.key(KEY_LEFTALT, false);
        QTRY_COMPARE_WITH_TIMEOUT(QDBusReply<uint>(layouts.call(u"getLayout"_s)).value(), 1u, 1000);
        editor.clear();
        keyboard.tap(KEY_BACKSLASH);
        QTRY_COMPARE_WITH_TIMEOUT(editor.text(), u"پ"_s, 1000);
        QVERIFY(modeIs("idle"));
        completeGridClick();
        QCOMPARE(editor.text(), u"پ"_s);
        openGrid();
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("grid") && controller.State().contains(u"focused=1"_s), 1000);
        keyboard.tap(KEY_F);
        keyboard.tap(KEY_G);
        keyboard.tap(KEY_L);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"depth=3"_s), 1000);
        modifier(KEY_LEFTCTRL);
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("free") && controller.State().contains(u"focused=1"_s), 1000);
        modifier(KEY_RIGHTCTRL);
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("idle") && editor.isActiveWindow(), 1000);
        openGrid();
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("grid"), 1000);
        openGrid();
        QTRY_VERIFY_WITH_TIMEOUT(modeIs("idle") && editor.isActiveWindow(), 1000);
        QCOMPARE(editor.text(), u"پ"_s);
        settings->gridLayoutChanged(pp::GridLayout::HomeRow);
    }

    void nativeShortcutsWithOldKeymap()
    {
        if (qgetenv("PP_VIRTUAL_NO_KEYMAP") != "1") QSKIP("Requires the private KWin session without the custom keymap.");
        using namespace Qt::StringLiterals;
        VirtualKeyboard keyboard;
        QVERIFY(keyboard.ready());
        Controller controller(true);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"grid_mapping=pending"_s), 1500);
        QVERIFY(controller.State().contains(u"grid_key=0"_s));
        QLineEdit editor;
        editor.show();
        editor.setFocus();
        QTRY_VERIFY_WITH_TIMEOUT(editor.isActiveWindow(), 1000);
        keyboard.key(KEY_LEFTMETA, true);
        keyboard.key(KEY_LEFTALT, true);
        keyboard.tap(KEY_SPACE);
        keyboard.key(KEY_LEFTALT, false);
        keyboard.key(KEY_LEFTMETA, false);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().startsWith(u"mode=grid"_s)
                                 && controller.State().contains(u"focused=1"_s), 1500);
        keyboard.tap(KEY_ESC);
        QTRY_VERIFY_WITH_TIMEOUT(editor.isActiveWindow(), 1000);
        keyboard.tap(KEY_102ND);
        QTRY_COMPARE_WITH_TIMEOUT(editor.text(), u"<"_s, 1000);
        QVERIFY(controller.State().startsWith(u"mode=idle"_s));

        keyboard.tap(KEY_LEFTSHIFT);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().startsWith(u"mode=hints pointer=closed preview=yes"_s)
                                 && controller.State().contains(u"focused=1"_s), 1000);
        keyboard.tap(KEY_102ND);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().startsWith(u"mode=grid pointer=closed preview=yes"_s), 1000);
        keyboard.tap(KEY_102ND);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().startsWith(u"mode=idle"_s) && editor.isActiveWindow(), 1000);
        QCOMPARE(editor.text(), u"<"_s);

        // Exercise the current KWin instance with the temporary stock XKB option.
        QCOMPARE(QProcess::execute(QStringLiteral("/usr/bin/kwriteconfig6"),
            {u"--file"_s, u"kxkbrc"_s, u"--group"_s, u"Layout"_s, u"--key"_s, u"Options"_s, u"--notify"_s,
             u"grp:alt_shift_toggle,nbsp:zwnj2,compose:102,personal_pointer:chapehzad"_s}), 0);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"grid_mapping=partial"_s), 1500);
        QVERIFY(controller.State().contains(u"grid_key=1"_s));
        editor.clear();
        keyboard.tap(KEY_102ND);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().startsWith(u"mode=grid pointer=closed preview=yes"_s)
                                 && controller.State().contains(u"focused=1"_s), 1000);
        keyboard.tap(KEY_F);
        keyboard.tap(KEY_G);
        keyboard.tap(KEY_L);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"depth=3"_s), 1000);
        keyboard.tap(KEY_J);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().startsWith(u"mode=idle"_s) && editor.isActiveWindow(), 1000);
        QVERIFY(editor.text().isEmpty());
        keyboard.key(KEY_LEFTSHIFT, true);
        keyboard.tap(KEY_COMMA);
        keyboard.key(KEY_LEFTSHIFT, false);
        QTRY_COMPARE_WITH_TIMEOUT(editor.text(), u"<"_s, 1000);

        keyboard.key(KEY_LEFTALT, true);
        QTest::qWait(22);
        keyboard.tap(KEY_LEFTSHIFT);
        keyboard.key(KEY_LEFTALT, false);
        QDBusInterface layouts(u"org.kde.keyboard"_s, u"/Layouts"_s, u"org.kde.KeyboardLayouts"_s);
        QTRY_COMPARE_WITH_TIMEOUT(QDBusReply<uint>(layouts.call(u"getLayout"_s)).value(), 1u, 1000);
        editor.clear();
        keyboard.tap(KEY_BACKSLASH);
        QTRY_COMPARE_WITH_TIMEOUT(editor.text(), u"پ"_s, 1000);
        QVERIFY(controller.State().startsWith(u"mode=idle"_s));
        keyboard.tap(KEY_RIGHTSHIFT);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().startsWith(u"mode=hints"_s)
                                 && controller.State().contains(u"focused=1"_s), 1000);
        keyboard.tap(KEY_102ND);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().startsWith(u"mode=grid"_s), 1000);
        keyboard.tap(KEY_ESC);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().startsWith(u"mode=idle"_s) && editor.isActiveWindow(), 1000);
        QCOMPARE(editor.text(), u"پ"_s);
    }

    void desktopHintsLifecycle()
    {
        if (qgetenv("PP_TEST_VIRTUAL_KDE") != "1") QSKIP("Requires the private KWin test session.");
        using namespace Qt::StringLiterals;
        VirtualKeyboard keyboard;
        QVERIFY(keyboard.ready());
        FakePortal portal(FakePortal::Mode::Allow);
        QVERIFY(portal.registered);
        QProcess fixture;
        fixture.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        fixture.start(QCoreApplication::applicationDirPath() + u"/pointer-test-target"_s, {u"--hints"_s});
        QVERIFY(fixture.waitForStarted(2000));
        QTRY_VERIFY_WITH_TIMEOUT(fixture.canReadLine(), 2500);
        QCOMPARE(fixture.readLine().trimmed(), QByteArray("ready"));

        std::optional<pp::ScreenGeometry> scene;
        bool received = false;
        {
            pp::KWinSnapshot probe;
            probe.request([&](auto result) { scene = std::move(result); received = true; });
            QTRY_VERIFY_WITH_TIMEOUT(received, 1400);
        }
        QVERIFY2(scene, "KWin did not return the requested snapshot.");
        QCOMPARE(scene->bounds, QGuiApplication::primaryScreen()->geometry());
        const auto requestedScale = qEnvironmentVariable("PP_VIRTUAL_SCALE", QStringLiteral("1")).toDouble();
        QCOMPARE(scene->scale, requestedScale);
        const auto window = std::find_if(scene->windows.cbegin(), scene->windows.cend(), [&](const auto &w) {
            return w.pid == uint(fixture.processId());
        });
        QVERIFY(window != scene->windows.cend());
        QVERIFY(window->eligible);
        QCOMPARE(window->client.size().toSize(), QSize(790, 470));
        const QPoint expected = window->client.topLeft().toPoint() + QRect(15, 15, 48, 24).center();

        Controller controller(true);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"shift_tap=1"_s), 1500);
        const auto openHints = [&keyboard] {
            keyboard.key(KEY_LEFTSHIFT, true);
            QTest::qWait(48);
            keyboard.key(KEY_LEFTSHIFT, false);
        };
        const auto loaded = [&controller] {
            const auto state = controller.State();
            return state.startsWith(u"mode=hints"_s) && state.contains(u"hint_scan=0"_s);
        };

        openHints();
        QTRY_VERIFY_WITH_TIMEOUT(loaded(), 2000);
        QVERIFY2(controller.State().contains(u"hints=112 "_s), qPrintable(controller.State()));
        QVERIFY(controller.State().contains(u"pointer=closed preview=yes"_s));
        keyboard.tap(KEY_0);
        keyboard.tap(KEY_0);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().startsWith(u"mode=idle"_s), 1000);
        QCOMPARE(portal.createAttempts, 0);
        QVERIFY(portal.peer.events.isEmpty());

        for (auto *widget : QApplication::topLevelWidgets()) {
            if (auto *settings = qobject_cast<SettingsWindow *>(widget)) settings->requestPermission();
        }
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"pointer=ready"_s), 2000);
        openHints();
        QTRY_VERIFY_WITH_TIMEOUT(loaded(), 2000);
        QVERIFY2(controller.State().contains(u"hints=112 "_s), qPrintable(controller.State()));
        keyboard.tap(KEY_TAB);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"hint_page=1"_s), 1000);
        keyboard.key(KEY_LEFTSHIFT, true);
        keyboard.tap(KEY_TAB);
        keyboard.key(KEY_LEFTSHIFT, false);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"hint_page=0"_s), 1000);

        keyboard.tap(KEY_0);
        keyboard.key(KEY_KP0, true);
        QTest::qWait(30);
        QVERIFY(portal.peer.events.isEmpty());
        keyboard.key(KEY_KP0, false);
        QTRY_VERIFY_WITH_TIMEOUT(portal.peer.events.contains(u"absolute %1 %2"_s.arg(expected.x()).arg(expected.y())), 1500);
        QCOMPARE(portal.peer.events.filter(u"button "_s).size(), 2);

        portal.peer.events.clear();
        openHints();
        QTRY_VERIFY_WITH_TIMEOUT(loaded(), 1700);
        // A fast typist can release the second digit before the first.
        auto *layer = qobject_cast<GridWindow *>(QGuiApplication::focusWindow());
        QVERIFY(layer && layer->displayedCells().size() >= 2);
        const auto second = layer->displayedCells().at(1).anchor;
        QVERIFY(second);
        keyboard.key(KEY_0, true);
        keyboard.key(KEY_1, true);
        keyboard.key(KEY_1, false);
        keyboard.key(KEY_0, false);
        QTRY_VERIFY_WITH_TIMEOUT(portal.peer.events.contains(u"absolute %1 %2"_s.arg(second->x()).arg(second->y())), 1800);
        QCOMPARE(portal.peer.events.filter(u"button "_s).size(), 2);
        portal.peer.events.clear();
        openHints();
        QTRY_VERIFY_WITH_TIMEOUT(loaded(), 1700);
        keyboard.tap(KEY_0);
        QCOMPARE(fixture.write("c"), 1);
        QTRY_VERIFY_WITH_TIMEOUT(fixture.canReadLine(), 1000);
        QCOMPARE(fixture.readLine().trimmed(), QByteArray("c"));
        keyboard.tap(KEY_0);
        QTest::qWait(550);
        QVERIFY(controller.State().startsWith(u"mode=idle"_s));
        QVERIFY(portal.peer.events.isEmpty());

        QCOMPARE(fixture.write("u"), 1);
        QTRY_VERIFY_WITH_TIMEOUT(fixture.canReadLine(), 1000);
        QCOMPARE(fixture.readLine().trimmed(), QByteArray("u"));
        openHints();
        QTRY_VERIFY_WITH_TIMEOUT(loaded(), 1700);
        keyboard.tap(KEY_0);
        QCOMPARE(fixture.write("m"), 1);
        QTRY_VERIFY_WITH_TIMEOUT(fixture.canReadLine(), 1000);
        QCOMPARE(fixture.readLine().trimmed(), QByteArray("m"));
        keyboard.tap(KEY_0);
        QTest::qWait(550);
        QVERIFY(controller.State().startsWith(u"mode=idle"_s));
        QVERIFY(portal.peer.events.isEmpty());
        fixture.write("q");
        QVERIFY(fixture.waitForFinished(1500));
    }

    void desktopHintProviders_data()
    {
        QTest::addColumn<QString>("provider");
        QTest::newRow("gtk") << QStringLiteral("gtk");
        QTest::newRow("firefox") << QStringLiteral("firefox");
    }

    void desktopHintProviders()
    {
        if (qgetenv("PP_TEST_VIRTUAL_KDE") != "1") QSKIP("Requires the private KWin test session.");
        QFETCH(QString, provider);
        using namespace Qt::StringLiterals;
        const auto dir = QFile::decodeName(qgetenv("PP_TEST_HINT_FIXTURES"));
        const bool firefox = provider == u"firefox";
        FakePortal portal(FakePortal::Mode::Allow);
        QVERIFY(portal.registered);
        VirtualKeyboard keyboard;
        QVERIFY(keyboard.ready());
        QProcess fixture;
        fixture.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert(u"GTK_A11Y"_s, u"atspi"_s);
        environment.insert(u"GSK_RENDERER"_s, u"cairo"_s);
        environment.insert(u"GIO_USE_PORTALS"_s, u"0"_s);
        QStringList args;
        if (firefox) {
            environment.insert(u"MOZ_ENABLE_WAYLAND"_s, u"1"_s);
            environment.insert(u"MOZ_CRASHREPORTER_DISABLE"_s, u"1"_s);
            environment.insert(u"LIBGL_ALWAYS_SOFTWARE"_s, u"1"_s);
            environment.insert(u"MOZ_WEBRENDER"_s, u"0"_s);
            environment.insert(u"MOZ_DISABLE_NONLOCAL_CONNECTIONS"_s, u"1"_s);
            const auto profile = QFile::decodeName(qgetenv("XDG_RUNTIME_DIR")) + u"/firefox-fixture"_s;
            QVERIFY(QDir().mkpath(profile));
            QFile prefs(profile + u"/user.js"_s);
            QVERIFY(prefs.open(QIODevice::WriteOnly));
            prefs.write("user_pref(\"network.proxy.type\", 1);\n"
                        "user_pref(\"network.proxy.http\", \"127.0.0.1\");\n"
                        "user_pref(\"network.proxy.http_port\", 1);\n"
                        "user_pref(\"network.proxy.ssl\", \"127.0.0.1\");\n"
                        "user_pref(\"network.proxy.ssl_port\", 1);\n"
                        "user_pref(\"network.trr.mode\", 5);\n"
                        "user_pref(\"datareporting.policy.dataSubmissionEnabled\", false);\n"
                        "user_pref(\"browser.startup.firstrunSkipsHomepage\", false);\n"
                        "user_pref(\"accessibility.force_disabled\", -1);\n"
                        "user_pref(\"browser.startup.homepage_override.mstone\", \"ignore\");\n"
                        "user_pref(\"browser.shell.checkDefaultBrowser\", false);\n"
                        "user_pref(\"browser.aboutwelcome.enabled\", false);\n"
                        "user_pref(\"network.captive-portal-service.enabled\", false);\n"
                        "user_pref(\"network.connectivity-service.enabled\", false);\n");
            prefs.close();
            args = {u"--no-remote"_s, u"--offline"_s, u"--profile"_s, profile, QUrl::fromLocalFile(dir + u"/hint_browser.html"_s).toString()};
        } else {
            args = {dir + u"/hint_gtk.py"_s};
        }
        fixture.setProcessEnvironment(environment);
        fixture.start(firefox ? u"/usr/bin/firefox"_s : u"/usr/bin/python3"_s, args);
        QVERIFY(fixture.waitForStarted(2000));

        const uint role = firefox ? 88u : 43u; // Link in the page, GTK push button.
        pp::HintResult result{pp::HintResult::State::NoWindow, {}, {}};
        QPoint point;
        {
            pp::HintSession finder;
            for (int attempt = 0; attempt < 27; ++attempt) {
                bool ready = false;
                finder.discover([&](auto discovered) { result = std::move(discovered); ready = true; });
                QTRY_VERIFY_WITH_TIMEOUT(ready, 1800);
                QVERIFY2(fixture.state() == QProcess::Running, qPrintable(u"Fixture stopped with exit %1"_s.arg(fixture.exitCode())));
                if (std::any_of(result.targets.cbegin(), result.targets.cend(), [&](const auto &target) {
                        return target.pid == uint(fixture.processId()) && target.role == role;
                    })) break;
                QTest::qWait(140);
            }
            const auto target = std::find_if(result.targets.cbegin(), result.targets.cend(), [&](const auto &hint) {
                return hint.pid == uint(fixture.processId()) && hint.role == role;
            });
            QVERIFY2(target != result.targets.cend(), qPrintable(u"No matching target, found %1, state %2"_s
                     .arg(result.targets.size()).arg(int(result.state))));
            QVERIFY(result.screen);
            QVERIFY(result.screen->bounds.contains(target->point));
            QVERIFY(target->visible.contains(target->point));
            point = target->point;
            bool checked = false, accepted = false;
            finder.confirm(*result.screen, *target, [&](bool valid) { checked = true; accepted = valid; });
            QTRY_VERIFY_WITH_TIMEOUT(checked, 1500);
            QVERIFY2(accepted, "Toolkit hit test did not confirm this control.");
        }
        Controller controller(true);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"shift_tap=1"_s), 1500);
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (auto *settings = qobject_cast<SettingsWindow *>(widget)) settings->requestPermission();
        }
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"pointer=ready"_s), 2000);
        keyboard.key(KEY_LEFTSHIFT, true);
        QTest::qWait(48);
        keyboard.key(KEY_LEFTSHIFT, false);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().startsWith(u"mode=hints"_s)
                                 && controller.State().contains(u"hint_scan=0"_s), 1800);
        const auto *layer = qobject_cast<GridWindow *>(QGuiApplication::focusWindow());
        QVERIFY(layer);
        const auto &labels = layer->displayedCells();
        const auto label = std::find_if(labels.cbegin(), labels.cend(), [&](const auto &cell) {
            return cell.anchor == point;
        });
        QVERIFY2(label != labels.cend(), "The target is missing from the rendered hints.");
        const int code = label->label.toInt();
        const auto numberKey = [](int digit) { return digit ? KEY_1 + digit - 1 : KEY_0; };
        keyboard.tap(numberKey(code / 10));
        keyboard.tap(numberKey(code % 10));
        QTRY_VERIFY_WITH_TIMEOUT(!portal.peer.events.filter(u"button "_s).isEmpty(), 1500);
        QVERIFY2(portal.peer.events.contains(u"absolute %1 %2"_s.arg(point.x()).arg(point.y())),
                 qPrintable(portal.peer.events.join(u" | "_s) + u" / "_s + controller.State()));
        QCOMPARE(portal.peer.events.filter(u"button "_s).size(), 2);
        fixture.terminate();
        QVERIFY(fixture.waitForFinished(3500));
    }

    void desktopInputLifecycle()
    {
        if (!QGuiApplication::platformName().startsWith(QStringLiteral("wayland")))
            QSKIP("Run the desktop input test inside the isolated KWin Wayland session.");
        using namespace Qt::StringLiterals;
        const auto leftDown = u"button %1 1"_s.arg(BTN_LEFT);
        const auto leftUp = u"button %1 0"_s.arg(BTN_LEFT);
        const auto rightDown = u"button %1 1"_s.arg(BTN_RIGHT);
        const auto rightUp = u"button %1 0"_s.arg(BTN_RIGHT);
        FakePortal portal(FakePortal::Mode::Allow);
        QVERIFY(portal.registered);
        Controller controller(false);
        SettingsWindow *settings = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (auto *window = qobject_cast<SettingsWindow *>(widget)) settings = window;
        }
        QVERIFY(settings);
        settings->gridLayoutChanged(pp::GridLayout::Classic);
        controller.ShowSettings();
        settings->requestPermission();
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains(u"pointer=ready"_s), 2000);
        const auto grid = [] { return qobject_cast<GridWindow *>(QGuiApplication::focusWindow()); };
        const auto key = [](QEvent::Type type, int qtKey, quint32 scan, Qt::KeyboardModifiers mods = {},
                            bool repeat = false) {
            QKeyEvent event(type, qtKey, mods, scan, 0, 0, {}, repeat);
            if (auto *window = qobject_cast<GridWindow *>(QGuiApplication::focusWindow()))
                QCoreApplication::sendEvent(window, &event);
        };
        const auto tap = [&key](int qtKey, quint32 scan, Qt::KeyboardModifiers mods = {}) {
            key(QEvent::KeyPress, qtKey, scan, mods);
            key(QEvent::KeyRelease, qtKey, scan, mods);
        };
        const auto choose = [&] {
            // Physically roll Q+A: key-up order must not affect the code.
            key(QEvent::KeyPress, Qt::Key_Q, 24);
            key(QEvent::KeyPress, 0x0634, 38);
            key(QEvent::KeyRelease, 0x0634, 38);
            key(QEvent::KeyRelease, Qt::Key_Q, 24);
        };

        settings->startGrid();
        QTRY_VERIFY_WITH_TIMEOUT(grid() && grid()->isActive(), 1000);
        tap(Qt::Key_Space, 65);
        QCOMPARE(portal.peer.events.size(), 0);
        choose();
        QCOMPARE(grid()->capsLock(), std::nullopt);
        QVERIFY(controller.State().contains(u"depth=2"_s));
        QTest::qWait(25);
        QVERIFY(portal.peer.events.isEmpty());
        pp::ClassicGrid expected;
        expected.reset(QGuiApplication::primaryScreen()->geometry());
        expected.type(24);
        expected.type(38);
        const auto center = expected.target().value();
        tap(Qt::Key_Space, 65);
        QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events.count(leftUp), 1, 1000);
        QVERIFY(portal.peer.events.contains(u"absolute %1 %2"_s.arg(center.x()).arg(center.y())));
        QCOMPARE(portal.peer.events.count(leftDown), 1);
        QVERIFY(controller.State().startsWith(u"mode=idle"_s));

        portal.peer.events.clear();
        settings->startGrid();
        QTRY_VERIFY_WITH_TIMEOUT(grid() && grid()->isActive(), 1000);
        choose();
        QCOMPARE(expected.type(28), pp::ClassicGrid::Result::Confirm);
        const auto subcell = expected.target().value() + QPoint(1, -1);
        key(QEvent::KeyPress, Qt::Key_T, 28, Qt::ShiftModifier);
        key(QEvent::KeyPress, Qt::Key_T, 28, Qt::ShiftModifier, true);
        tap(Qt::Key_Right, 114);
        tap(Qt::Key_Up, 111);
        QTest::qWait(40);
        QVERIFY(portal.peer.events.isEmpty());
        key(QEvent::KeyRelease, Qt::Key_T, 28);
        QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events.count(rightUp), 1, 1000);
        QCOMPARE(portal.peer.events.count(rightDown), 1);
        QVERIFY(portal.peer.events.contains(u"absolute %1 %2"_s.arg(subcell.x()).arg(subcell.y())));

        portal.peer.events.clear();
        settings->startGrid();
        QTRY_VERIFY_WITH_TIMEOUT(grid() && grid()->isActive(), 1000);
        choose();
        tap(Qt::Key_T, 28, Qt::AltModifier);
        QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events.size(), 4, 1000);
        const QPoint moveOnly = expected.target().value();
        QVERIFY(portal.peer.events.contains(u"absolute %1 %2"_s.arg(moveOnly.x()).arg(moveOnly.y())));
        QVERIFY(portal.peer.events.filter(u"button "_s).isEmpty());

        portal.peer.events.clear();
        settings->startGrid();
        QTRY_VERIFY_WITH_TIMEOUT(grid() && grid()->isActive(), 1000);
        choose();
        QCOMPARE(expected.type(30), pp::ClassicGrid::Result::Confirm);
        const auto upperRight = expected.target().value();
        tap(Qt::Key_PageUp, 81, Qt::KeypadModifier);
        tap(Qt::Key_9, 81, Qt::KeypadModifier);
        QTest::qWait(25);
        QVERIFY(portal.peer.events.isEmpty());
        // Use a Persian keysym at the physical U position as with Q+A above.
        tap(0x0639, 30);
        QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events.count(leftUp), 1, 1000);
        QVERIFY(portal.peer.events.contains(u"absolute %1 %2"_s.arg(upperRight.x()).arg(upperRight.y())));
        QVERIFY(portal.peer.events.filter(u"scroll "_s).isEmpty());

        portal.peer.events.clear();
        settings->startGrid();
        QTRY_VERIFY_WITH_TIMEOUT(grid() && grid()->isActive(), 1000);
        choose();
        key(QEvent::KeyPress, Qt::Key_U, 30);
        tap(Qt::Key_Escape, 9);
        key(QEvent::KeyRelease, Qt::Key_U, 30);
        QTest::qWait(50);
        QVERIFY(portal.peer.events.isEmpty());
        QVERIFY(controller.State().startsWith(u"mode=idle"_s));

        settings->startFree();
        QTRY_VERIFY_WITH_TIMEOUT(grid() && grid()->isActive(), 1000);
        key(QEvent::KeyPress, Qt::Key_Space, 65);
        key(QEvent::KeyPress, Qt::Key_L, 46);
        tap(Qt::Key_M, 58);
        QTRY_VERIFY_WITH_TIMEOUT(portal.peer.events.filter(u"relative "_s).size() >= 3, 1000);
        QVERIFY(portal.peer.events.count(leftDown) == 1);
        QVERIFY(portal.peer.events.contains(u"scroll 0 -120"_s));
        QVERIFY(!portal.peer.events.contains(leftUp));
        tap(Qt::Key_Escape, 9);
        QTRY_COMPARE_WITH_TIMEOUT(portal.peer.events.count(leftUp), 1, 1000);
        const auto afterCancel = portal.peer.events;
        QTest::qWait(50);
        QCOMPARE(portal.peer.events, afterCancel);
        settings->gridLayoutChanged(pp::GridLayout::HomeRow);
    }
};

int main(int argc, char **argv)
{
    if (qgetenv("PP_PORTAL_TEST_PRIVATE_BUS") != "1"
        || (qgetenv("QT_QPA_PLATFORM") != "offscreen" && qgetenv("PP_TEST_VIRTUAL_KDE") != "1"))
        return 2;
    QTemporaryDir config;
    if (qgetenv("PP_TEST_VIRTUAL_KDE") != "1") {
        if (!config.isValid()) return 4;
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(config.path()));
    }
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("pointer-test"));
    app.setApplicationName(QStringLiteral("Personal Pointer Portal Test"));
    app.setDesktopFileName(QStringLiteral("local.nima.PersonalPointer.Test"));
    if (qgetenv("PP_TEST_VIRTUAL_KDE") == "1" &&
        !QDBusConnection::sessionBus().registerService(QStringLiteral("local.nima.PersonalPointer"))) return 3;
    app.setQuitOnLastWindowClosed(false);
    PortalTest tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "tst_portal.moc"
