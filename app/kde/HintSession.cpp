#include "kde/HintSession.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDeadlineTimer>
#include <QRegion>
#include <QSet>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <deque>
#include <tuple>

namespace {
using namespace pp;
using namespace Qt::StringLiterals;

const auto accessible = u"org.a11y.atspi.Accessible"_s;
const auto component = u"org.a11y.atspi.Component"_s;
const auto rootPath = QDBusObjectPath(u"/org/a11y/atspi/accessible/root"_s);
const AccessibleRef registry{u"org.a11y.atspi.Registry"_s, rootPath};

// Values from the AT-SPI D-Bus API. Only roles and state flags are read.
enum Role : uint {
    CheckBox = 7, CheckMenuItem = 8, ComboBox = 11, DesktopIcon = 13, Dialog = 16, Frame = 23,
    ListItem = 32, Menu = 33, MenuItem = 35, PageTab = 37, Password = 40, Button = 43,
    RadioButton = 44, RadioMenuItem = 45, ScrollPane = 49, Slider = 51, SpinButton = 52,
    TableCell = 56, Text = 61, ToggleButton = 62, Viewport = 68, Window = 69,
    Entry = 79, Link = 88, TreeItem = 91, DocumentWeb = 95, ButtonMenu = 129, Switch = 130
};
enum State : uint {
    Active = 1, Defunct = 6, Editable = 7, Expandable = 9, Focusable = 11,
    Iconified = 15, Opaque = 19, Selectable = 22, Sensitive = 24, Showing = 25, Stale = 27, Visible = 30
};
constexpr int maxNodes = 3600;
constexpr int maxDepth = 42;
constexpr int maxTargets = 900;
constexpr uint windowCoordinates = 1;

quint64 flag(State bit) { return quint64(1) << bit; }

enum class Eligibility { None, Control, Editing, Choice };

Eligibility eligibility(uint role)
{
    switch (role) {
    case CheckBox: case CheckMenuItem: case ComboBox: case DesktopIcon: case Menu: case MenuItem:
    case PageTab: case Password: case Button: case RadioButton: case RadioMenuItem:
    case Slider: case SpinButton: case ToggleButton: case Entry: case Link: case ButtonMenu: case Switch:
        return Eligibility::Control;
    case Text: return Eligibility::Editing;
    case ListItem: case TreeItem: case TableCell: return Eligibility::Choice;
    default: return Eligibility::None;
    }
}

bool actionable(Eligibility role, quint64 state)
{
    // GTK reports sensitivity for disabled controls without the Enabled flag.
    const auto required = flag(Sensitive) | flag(Showing) | flag(Visible);
    if ((state & required) != required || (state & (flag(Defunct) | flag(Stale)))) return false;
    return role == Eligibility::Control || (role == Eligibility::Editing && state & flag(Editable))
        || (role == Eligibility::Choice && state & (flag(Focusable) | flag(Selectable) | flag(Expandable)));
}

AccessibleRef readRef(const QDBusArgument &argument)
{
    AccessibleRef result;
    argument.beginStructure();
    argument >> result.service >> result.path;
    argument.endStructure();
    return result;
}

QVariant arg(const QDBusMessage &message)
{
    return message.type() == QDBusMessage::ReplyMessage && message.arguments().size() == 1
        ? message.arguments().constFirst() : QVariant{};
}

class Accessibility
{
public:
    Accessibility(const std::atomic_bool &cancelled, int milliseconds)
        : cancelled_(cancelled), deadline_(milliseconds),
          name_(u"personal-pointer-atspi-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces)),
          bus_(name_)
    {
        const auto request = QDBusMessage::createMethodCall(u"org.a11y.Bus"_s, u"/org/a11y/bus"_s,
                                                           u"org.a11y.Bus"_s, u"GetAddress"_s);
        if (cancelled_) return;
        const auto address = arg(QDBusConnection::sessionBus().call(request, QDBus::Block, 250)).toString();
        if (address.startsWith(u"unix:") && !address.contains(u';') && !cancelled_)
            bus_ = QDBusConnection::connectToBus(address, name_);
    }

    ~Accessibility() { QDBusConnection::disconnectFromBus(name_); }
    bool available() const { return bus_.isConnected(); }
    bool expired() const { return cancelled_ || deadline_.hasExpired(); }

    QVector<AccessibleRef> children(const AccessibleRef &ref) const
    {
        const auto argument = call(ref, accessible, u"GetChildren"_s).value<QDBusArgument>();
        QVector<AccessibleRef> refs;
        if (argument.currentSignature() != u"a(so)") return refs;
        argument.beginArray();
        while (!argument.atEnd() && refs.size() < maxNodes) {
            auto child = readRef(argument);
            if (child.valid()) refs.push_back(std::move(child));
            // Count malformed references against the visit budget too.
            else if (++malformed_ >= maxNodes) break;
        }
        argument.endArray();
        return refs;
    }

    uint pid(const QString &service) const
    {
        const AccessibleRef dbus{u"org.freedesktop.DBus"_s, QDBusObjectPath(u"/org/freedesktop/DBus"_s)};
        return call(dbus, dbus.service, u"GetConnectionUnixProcessID"_s, {service}).toUInt();
    }

    uint role(const AccessibleRef &ref) const
    {
        return call(ref, accessible, u"GetRole"_s).toUInt();
    }

    quint64 state(const AccessibleRef &ref) const
    {
        const auto v = qdbus_cast<QList<uint>>(call(ref, accessible, u"GetState"_s));
        return v.size() == 2 ? quint64(v[0]) | (quint64(v[1]) << 32) : 0;
    }

    QRect extents(const AccessibleRef &ref) const
    {
        const auto a = call(ref, component, u"GetExtents"_s, {windowCoordinates}).value<QDBusArgument>();
        if (a.currentSignature() != u"(iiii)") return {};
        int x, y, w, h;
        a.beginStructure();
        a >> x >> y >> w >> h;
        a.endStructure();
        if (w <= 0 || h <= 0 || w > 1000000 || h > 1000000
            || std::abs(qint64(x)) > 1000000 || std::abs(qint64(y)) > 1000000) return {};
        return {x, y, w, h};
    }

    QString toolkit(const QString &service) const
    {
        return call({service, rootPath}, u"org.freedesktop.DBus.Properties"_s, u"Get"_s,
                    {u"org.a11y.atspi.Application"_s, u"ToolkitName"_s}).value<QDBusVariant>().variant().toString();
    }

    bool hits(const AccessibleRef &root, const AccessibleRef &target, QPoint local, QPoint hitPoint) const
    {
        const auto fromRoot = hitFrom(root, target, hitPoint);
        if (fromRoot == Hit::Other) return false;
        if (fromRoot == Hit::Target) return clearPath(root, target, local);

        // Some web document providers don't hit-test descendants from their
        // top-level window. A nested container can still confirm the target.
        auto ancestor = parent(target);
        for (int depth = 0; depth < 12 && ancestor.valid() && ancestor != root && !expired(); ++depth) {
            if (ancestor.service != root.service) return false;
            const auto result = hitFrom(ancestor, target, hitPoint);
            if (result == Hit::Other) return false;
            if (result == Hit::Target) return clearPath(root, target, local);
            const auto next = parent(ancestor);
            if (next == ancestor) break;
            ancestor = next;
        }
        return false;
    }

private:
    enum class Hit { Missing, Target, Other };
    Hit hitFrom(const AccessibleRef &root, const AccessibleRef &target, QPoint local) const
    {
        auto hit = root;
        for (int depth = 0; depth < 24 && !expired(); ++depth) {
            const auto result = call(hit, component, u"GetAccessibleAtPoint"_s,
                                     {local.x(), local.y(), windowCoordinates}).value<QDBusArgument>();
            if (result.currentSignature() != u"(so)") break;
            const auto next = readRef(result);
            if (!next.valid() || next.service != root.service || next == hit) break;
            if (next == target) return Hit::Target;
            hit = next;
        }
        // GTK and browser providers can report the innermost child, such as
        // the text within a button, rather than the actionable ancestor.
        if (hit == root) return Hit::Missing;
        for (int depth = 0; depth < 12 && hit != root && !expired(); ++depth) {
            const auto up = parent(hit);
            if (!up.valid() || up.service != root.service || up == hit) break;
            if (up == target) return Hit::Target;
            hit = up;
        }
        return Hit::Other;
    }

    AccessibleRef parent(const AccessibleRef &ref) const
    {
        const auto prop = call(ref, u"org.freedesktop.DBus.Properties"_s, u"Get"_s, {accessible, u"Parent"_s})
            .value<QDBusVariant>().variant().value<QDBusArgument>();
        return prop.currentSignature() == u"(so)" ? readRef(prop) : AccessibleRef{};
    }

    bool clearPath(const AccessibleRef &root, AccessibleRef node, QPoint local) const
    {
        // Toolkit hit tests can return the first accessible child even when
        // a sibling is stacked above it. An ambiguous point never clicks.
        for (int depth = 0; depth < maxDepth && node != root && !expired(); ++depth) {
            const auto up = parent(node);
            if (!up.valid() || up.service != root.service || up == node) return false;
            const auto siblings = children(up);
            if (!siblings.contains(node)) return false;
            for (const auto &other : siblings) {
                if (other.service != root.service || other == node || !extents(other).contains(local)) continue;
                const auto flags = state(other);
                const auto visible = flag(Showing) | flag(Visible);
                if ((flags & visible) == visible && !(flags & (flag(Defunct) | flag(Stale)))
                    && ((flags & flag(Opaque)) || eligibility(role(other)) != Eligibility::None)) return false;
            }
            node = up;
        }
        return node == root && !expired();
    }

    QVariant call(const AccessibleRef &ref, const QString &interface, const QString &method,
                  const QVariantList &arguments = {}) const
    {
        if (expired()) return {};
        auto message = QDBusMessage::createMethodCall(ref.service, ref.path.path(), interface, method);
        message.setArguments(arguments);
        return arg(bus_.call(message, QDBus::Block, int(std::clamp(deadline_.remainingTime(), qint64(1), qint64(90)))));
    }

    const std::atomic_bool &cancelled_;
    QDeadlineTimer deadline_;
    QString name_;
    QDBusConnection bus_;
    mutable int malformed_ = 0;
};

struct Root {
    AccessibleRef ref;
    QRect extent;
    bool active;
};

std::optional<double> unitsFor(const QRect &extent, const QRectF &client, double scale)
{
    // Toolkit bridges can supply surface coordinates or physical pixels.
    const auto fits = [&](double units) {
        return std::abs(extent.width() / units - client.width()) <= 2
            && std::abs(extent.height() / units - client.height()) <= 2;
    };
    if (extent.isEmpty() || client.isEmpty()) return {};
    if (fits(1)) return 1;
    return fits(scale) ? std::optional{scale} : std::nullopt;
}

QRect project(const QRect &source, const QRect &root, const QRectF &client, double units)
{
    if (source.isEmpty()) return {};
    const auto pos = (QPointF(source.topLeft()) - root.topLeft()) / units + client.topLeft();
    return QRectF(pos, QSizeF(source.size()) / units).toRect();
}

QRegion windowVisible(const ScreenGeometry &scene, qsizetype index)
{
    QRegion visible(scene.windows[index].client.toRect().intersected(scene.bounds));
    for (qsizetype i = index + 1; i < scene.windows.size() && !visible.isEmpty(); ++i)
        visible -= scene.windows[i].frame.toAlignedRect();
    return visible;
}

QRect bestVisibleRect(const QRegion &region)
{
    QRect best;
    const auto area = [](const QRect &r) { return qint64(r.width()) * r.height(); };
    for (const QRect &rect : region)
        if (rect.height() >= 4 && rect.width() >= 4 && area(rect) > area(best)) best = rect;
    return best;
}

QString activeWindow(const ScreenGeometry &screen)
{
    const auto it = std::find_if(screen.windows.cbegin(), screen.windows.cend(),
                                 [](const auto &w) { return w.active && w.eligible; });
    return it != screen.windows.cend() ? it->id : QString{};
}

QVector<Root> rootsFor(Accessibility &bus, const QVector<AccessibleRef> &apps, uint pid)
{
    QVector<Root> roots;
    for (const auto &app : apps) {
        if (bus.expired()) break;
        if (bus.pid(app.service) != pid) continue;
        for (const auto &ref : bus.children(app)) {
            if (bus.expired()) break;
            if (ref.service != app.service) continue;
            const auto flags = bus.state(ref);
            if (!flags || flags & (flag(Defunct) | flag(Stale) | flag(Iconified))) continue;
            const QRect extent = bus.extents(ref);
            if (!extent.isEmpty()) roots.push_back({ref, extent, bool(flags & flag(Active))});
        }
    }
    return roots;
}

std::optional<Root> matchingRoot(const ScreenGeometry &scene, qsizetype index, const QVector<Root> &roots)
{
    const auto &w = scene.windows[index];
    QVector<Root> matches;
    for (const auto &root : roots)
        if (unitsFor(root.extent, w.client, scene.scale)) matches.push_back(root);
    if (matches.isEmpty()) return {};
    const auto competingWindows = std::count_if(scene.windows.cbegin(), scene.windows.cend(), [&](const auto &other) {
        return other.pid == w.pid && other.eligible
            && std::any_of(matches.cbegin(), matches.cend(), [&](const auto &r) {
                return unitsFor(r.extent, other.client, scene.scale).has_value();
            });
    });
    if (matches.size() == 1 && competingWindows == 1) return matches.first();
    if (!w.active) return {};
    const auto isActive = [](const Root &root) { return root.active; };
    if (std::count_if(matches.cbegin(), matches.cend(), isActive) != 1) return {};
    return *std::find_if(matches.cbegin(), matches.cend(), isActive);
}

void scanWindow(Accessibility &bus, const WindowGeometry &window, const Root &root, double units,
                const QRegion &visible, int &visited, QVector<HintTarget> &targets)
{
    struct Node { AccessibleRef ref; QRect clip; int depth; };
    std::deque<Node> todo;
    todo.push_back({root.ref, window.client.toRect(), 0});
    QSet<QString> seen;
    QVector<HintTarget> found;
    while (!todo.empty() && ++visited <= maxNodes && targets.size() + found.size() < maxTargets && !bus.expired()) {
        const auto item = std::move(todo.front());
        todo.pop_front();
        if (seen.contains(item.ref.path.path())) continue;
        seen.insert(item.ref.path.path());
        const auto role = bus.role(item.ref);
        auto clip = item.clip;
        if (role == ScrollPane || role == Viewport || role == DocumentWeb) {
            const auto area = project(bus.extents(item.ref), root.extent, window.client, units);
            if (!area.isEmpty()) clip = clip.intersected(area);
            if (clip.isEmpty() || !visible.intersects(clip)) continue;
        }
        const auto kind = eligibility(role);
        if (item.depth && kind != Eligibility::None && actionable(kind, bus.state(item.ref))) {
            const auto local = bus.extents(item.ref);
            const auto rect = project(local, root.extent, window.client, units).intersected(clip);
            const auto unobstructed = bestVisibleRect(visible.intersected(rect));
            if (!unobstructed.isEmpty() && std::none_of(found.cbegin(), found.cend(), [&](const auto &other) {
                    return other.visible == unobstructed;
                })) {
                auto point = unobstructed.center();
                if (role == Link && unobstructed.width() > 4 * unobstructed.height())
                    point.setX(unobstructed.left() + std::min(12, unobstructed.height() / 2));
                found.push_back({item.ref, root.ref, window.id, window.pid, role, local, root.extent, window.client,
                                 units, unobstructed, point});
            }
        }
        if (item.depth >= maxDepth) continue;
        for (const auto &ref : bus.children(item.ref)) {
            if (qsizetype(todo.size()) + visited >= maxNodes) break;
            if (ref.service == root.ref.service) todo.push_back({ref, clip, item.depth + 1});
        }
    }
    std::stable_sort(found.begin(), found.end(), [](const auto &a, const auto &b) {
        const auto rowKey = [](const auto &hint) {
            return std::tuple{hint.visible.top() / 18, hint.visible.left(), hint.visible.top()};
        };
        return rowKey(a) < rowKey(b);
    });
    targets.append(std::move(found));
}

HintResult readHints(ScreenGeometry scene, const std::atomic_bool &cancelled)
{
    Accessibility bus(cancelled, 720);
    if (!bus.available()) return {HintResult::State::AccessibilityUnavailable, std::move(scene), {}};
    const auto apps = bus.children(registry);
    QVector<HintTarget> targets;
    QHash<uint, QVector<Root>> roots;
    QList<qsizetype> order;
    for (qsizetype i = scene.windows.size(); i-- > 0;) {
        if (!scene.windows[i].eligible || !scene.windows[i].pid) continue;
        if (scene.windows[i].active) order.prepend(i);
        else order.append(i);
    }
    int visited = 0;
    for (const auto index : order) {
        if (bus.expired() || visited >= maxNodes || targets.size() >= maxTargets) break;
        const auto region = windowVisible(scene, index);
        if (region.isEmpty()) continue;
        const auto &window = scene.windows[index];
        if (!roots.contains(window.pid)) roots.insert(window.pid, rootsFor(bus, apps, window.pid));
        if (const auto root = matchingRoot(scene, index, roots.value(window.pid))) {
            const auto units = unitsFor(root->extent, window.client, scene.scale).value();
            scanWindow(bus, window, *root, units, region, visited, targets);
        }
    }
    return {HintResult::State::Ready, std::move(scene), std::move(targets),
            bus.expired() || visited >= maxNodes || targets.size() >= maxTargets};
}

bool possiblySameWindow(const WindowGeometry &window, const HintTarget &target, double scale)
{
    return window.id != target.window && window.pid == target.pid && window.eligible
        && unitsFor(target.rootExtent, window.client, scale).has_value();
}

bool verifyAccessible(const ScreenGeometry &scene, const HintTarget &target, const std::atomic_bool &cancelled)
{
    Accessibility bus(cancelled, 320);
    if (!bus.available() || bus.pid(target.node.service) != target.pid
        || bus.extents(target.root) != target.rootExtent || bus.extents(target.node) != target.local
        || bus.role(target.node) != target.role || !actionable(eligibility(target.role), bus.state(target.node))) return false;

    if (std::any_of(scene.windows.cbegin(), scene.windows.cend(), [&](const auto &other) {
            return possiblySameWindow(other, target, scene.scale);
        })) {
        const auto window = std::find_if(scene.windows.cbegin(), scene.windows.cend(),
                                        [&](const auto &w) { return w.id == target.window; });
        if (window == scene.windows.cend()) return false;
        const auto roots = rootsFor(bus, bus.children(registry), target.pid);
        const auto root = matchingRoot(scene, window - scene.windows.cbegin(), roots);
        if (!root || root->ref != target.root) return false;
    }
    const auto local = (QPointF(target.point) - target.client.topLeft()) * target.units
                     + target.rootExtent.topLeft();
    // Gecko publishes logical extents but its ATK point query takes device pixels.
    const auto hitPoint = scene.scale != 1 && bus.toolkit(target.node.service).compare(u"Gecko"_s, Qt::CaseInsensitive) == 0
        ? local * (scene.scale / target.units) : local;
    return bus.hits(target.root, target.node, local.toPoint(), hitPoint.toPoint());
}

bool verifyWindow(const ScreenGeometry &before, const ScreenGeometry &now, const HintTarget &target)
{
    if (before.output != now.output || before.bounds != now.bounds || before.scale != now.scale
        || before.desktop != now.desktop || before.activity != now.activity) return false;
    const auto active = activeWindow(before);
    if (!active.isEmpty() && activeWindow(now) != active) return false;
    const auto window = std::find_if(now.windows.cbegin(), now.windows.cend(), [&](const auto &w) {
        return w.id == target.window && w.pid == target.pid && w.eligible && w.client == target.client;
    });
    if (window == now.windows.cend() || !windowVisible(now, window - now.windows.cbegin()).contains(target.point)) return false;
    return std::none_of(now.windows.cbegin(), now.windows.cend(), [&](const auto &other) {
        return possiblySameWindow(other, target, now.scale)
            && std::none_of(before.windows.cbegin(), before.windows.cend(), [&](const auto &old) {
                return other.id == old.id && other.client == old.client;
            });
    });
}
} // namespace

namespace pp {

bool AccessibleRef::valid() const
{
    return service.startsWith(u':') && !path.path().isEmpty() && path.path() != u"/org/a11y/atspi/null";
}

HintSession::HintSession()
{
    pool_.setMaxThreadCount(1);
    pool_.setExpiryTimeout(5000);
}

HintSession::~HintSession()
{
    cancel();
    pool_.waitForDone();
}

void HintSession::cancel()
{
    compositor_.cancel();
    if (cancelled_) cancelled_->store(true);
    cancelled_.reset();
    pool_.clear();
}

std::shared_ptr<std::atomic_bool> HintSession::startRequest()
{
    cancel();
    return cancelled_ = std::make_shared<std::atomic_bool>(false);
}

void HintSession::discover(std::function<void(HintResult)> callback)
{
    const auto token = startRequest();
    compositor_.request([this, callback = std::move(callback), token](std::optional<ScreenGeometry> scene) mutable {
        if (!scene) { callback({HintResult::State::NoWindow, {}, {}}); return; }
        pool_.start([this, callback = std::move(callback), token, scene = std::move(*scene)]() mutable {
            auto result = readHints(std::move(scene), *token);
            if (*token) return;
            QMetaObject::invokeMethod(this, [token, callback = std::move(callback), result = std::move(result)]() mutable {
                if (!*token) callback(std::move(result));
            }, Qt::QueuedConnection);
        });
    });
}

void HintSession::confirm(ScreenGeometry scene, HintTarget target, std::function<void(bool)> callback)
{
    const auto token = startRequest();
    pool_.start([this, token, scene = std::move(scene), target = std::move(target),
                 callback = std::move(callback)]() mutable {
        const bool verified = verifyAccessible(scene, target, *token);
        if (*token) return;
        const QDeadlineTimer fresh(220);
        QMetaObject::invokeMethod(this, [this, token, verified, fresh, scene = std::move(scene),
                                        target = std::move(target), callback = std::move(callback)]() mutable {
            if (*token) return;
            if (!verified || fresh.hasExpired()) { callback(false); return; }
            // Ask KWin after the toolkit check to keep compositor state fresh at injection.
            compositor_.request([fresh, scene = std::move(scene), target = std::move(target),
                                 callback = std::move(callback)](auto current) {
                callback(!fresh.hasExpired() && current && verifyWindow(scene, *current, target));
            });
        }, Qt::QueuedConnection);
    });
}

} // namespace pp
