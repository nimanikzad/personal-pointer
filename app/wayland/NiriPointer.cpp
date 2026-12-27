#include "wayland/NiriPointer.h"
#include "virtual-pointer-client.h"

#include <QGuiApplication>
#include <QScreen>
#include <QtGui/qguiapplication_platform.h>
#include <QtGui/qscreen_platform.h>

#include <chrono>
#include <cmath>
#include <cstring>
#include <utility>
#include <wayland-client.h>

namespace {
quint32 timestamp()
{
    using namespace std::chrono;
    return quint32(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}
}

namespace pp {

NiriPointer::NiriPointer()
{
    auto *native = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!native || !native->display()) return;
    registry_ = wl_display_get_registry(native->display());
    static constexpr wl_registry_listener listener{global, removed};
    if (!registry_ || wl_registry_add_listener(registry_, &listener, this) != 0) return;
    connect(qGuiApp, &QGuiApplication::screenAdded, this, &NiriPointer::invalidate);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &NiriPointer::invalidate);
}

NiriPointer::~NiriPointer()
{
    stop();
    if (manager_) zwlr_virtual_pointer_manager_v1_destroy(manager_);
    if (monitor_) wl_output_destroy(monitor_);
    if (registry_) wl_registry_destroy(registry_);
}

void NiriPointer::global(void *data, wl_registry *registry, quint32 name, const char *interface, quint32 version)
{
    auto &self = *static_cast<NiriPointer *>(data);
    // Qt's screen orientation omits mirror transforms. Observe the output
    // independently rather than attaching a second listener to Qt's proxy.
    if (std::strcmp(interface, wl_output_interface.name) == 0 && !self.monitor_ && version >= 2) {
        self.monitor_ = static_cast<wl_output *>(wl_registry_bind(registry, name, &wl_output_interface, 2));
        self.outputName_ = name;
        static constexpr wl_output_listener listener{
            [](void *data, wl_output *, int, int, int, int, int, const char *, const char *, int transform) {
                auto &device = *static_cast<NiriPointer *>(data);
                if (device.transform_ != transform) device.invalidate();
                device.transform_ = transform;
            },
            [](void *, wl_output *, uint32_t, int, int, int) {},
            [](void *, wl_output *) {},
            [](void *, wl_output *, int) {},
            nullptr, nullptr,
        };
        if (self.monitor_) wl_output_add_listener(self.monitor_, &listener, data);
        return;
    }
    if (self.manager_ || version < 2 || std::strcmp(interface, zwlr_virtual_pointer_manager_v1_interface.name)) return;
    self.manager_ = static_cast<zwlr_virtual_pointer_manager_v1 *>(
        wl_registry_bind(registry, name, &zwlr_virtual_pointer_manager_v1_interface, 2));
    self.name_ = name;
}

void NiriPointer::removed(void *data, wl_registry *, quint32 name)
{
    auto &self = *static_cast<NiriPointer *>(data);
    if (self.monitor_ && name == self.outputName_) {
        self.invalidate();
        wl_output_destroy(std::exchange(self.monitor_, nullptr));
        self.transform_ = -1;
    }
    if (self.name_ != name || !self.manager_) return;
    self.invalidate();
    zwlr_virtual_pointer_manager_v1_destroy(std::exchange(self.manager_, nullptr));
    self.name_ = 0;
}

bool NiriPointer::enable()
{
    if (ready()) return true;
    stop();
    // Output binding is only a suggestion in the protocol. Refuse ambiguous
    // geometry until multi-output coordinates can be verified on this backend.
    const auto screens = QGuiApplication::screens();
    if (!manager_ || screens.size() != 1 || !monitor_) return false;
    if (transform_ != WL_OUTPUT_TRANSFORM_NORMAL && transform_ != WL_OUTPUT_TRANSFORM_FLIPPED_180) return false;
    auto *screen = screens.first();
    auto *native = screen->nativeInterface<QNativeInterface::QWaylandScreen>();
    auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!app || !native || !native->output() || !app->seat() || screen->geometry().isEmpty()) return false;
    pointer_ = zwlr_virtual_pointer_manager_v1_create_virtual_pointer_with_output(manager_, app->seat(), native->output());
    if (!pointer_) return false;
    output_ = screen;
    bounds_ = screen->geometry();
    geometry_ = connect(screen, &QScreen::geometryChanged, this, &NiriPointer::invalidate);
    return true;
}

void NiriPointer::invalidate()
{
    if (!pointer_) return;
    stop();
    emit disconnected();
}

void NiriPointer::stop()
{
    disconnect(geometry_);
    release();
    if (pointer_) zwlr_virtual_pointer_v1_destroy(std::exchange(pointer_, nullptr));
    output_.clear();
    bounds_ = {};
}

bool NiriPointer::ready() const
{
    return pointer_ && output_ && bounds_ == output_->geometry();
}

void NiriPointer::frame()
{
    zwlr_virtual_pointer_v1_frame(pointer_);
}

bool NiriPointer::moveTo(QPoint position, const QRect &bounds)
{
    if (!ready() || held_ || bounds != bounds_ || !bounds.contains(position)) return false;
    auto local = position - bounds.topLeft();
    if (transform_ == WL_OUTPUT_TRANSFORM_FLIPPED_180) local.setY(bounds.height() - local.y() - 1);
    zwlr_virtual_pointer_v1_motion_absolute(pointer_, timestamp(), local.x() * 2 + 1, local.y() * 2 + 1,
                                           bounds.width() * 2, bounds.height() * 2);
    frame();
    return true;
}

bool NiriPointer::moveBy(QPointF delta)
{
    if (!ready() || delta.isNull() || !std::isfinite(delta.x()) || !std::isfinite(delta.y())
        || std::abs(delta.x()) > 512 || std::abs(delta.y()) > 512) return false;
    zwlr_virtual_pointer_v1_motion(pointer_, timestamp(), wl_fixed_from_double(delta.x()), wl_fixed_from_double(delta.y()));
    frame();
    return true;
}

bool NiriPointer::press(quint32 button)
{
    if (!ready() || !button || held_) return false;
    held_ = button;
    zwlr_virtual_pointer_v1_button(pointer_, timestamp(), held_, WL_POINTER_BUTTON_STATE_PRESSED);
    frame();
    return true;
}

void NiriPointer::release()
{
    if (!pointer_ || !held_) return;
    zwlr_virtual_pointer_v1_button(pointer_, timestamp(), std::exchange(held_, 0u), WL_POINTER_BUTTON_STATE_RELEASED);
    frame();
}

bool NiriPointer::scroll(int horizontal, int vertical)
{
    if (!ready() || (!horizontal && !vertical)) return false;
    const auto axis = horizontal ? WL_POINTER_AXIS_HORIZONTAL_SCROLL : WL_POINTER_AXIS_VERTICAL_SCROLL;
    const int steps = horizontal ? horizontal : vertical;
    zwlr_virtual_pointer_v1_axis_source(pointer_, WL_POINTER_AXIS_SOURCE_WHEEL);
    zwlr_virtual_pointer_v1_axis_discrete(pointer_, timestamp(), axis, wl_fixed_from_int(steps * 15), steps);
    frame();
    return true;
}

} // namespace pp
