#include "ControlState.h"

#include <QGuiApplication>
#include <QtGui/qguiapplication_platform.h>

#include <cstring>
#include <utility>
#include <wayland-client.h>

namespace {
// ABI of KDE's keystate.xml, protocol v5. v5 added depressed modifier state.
constexpr quint32 modifierProtocolVersion = 5;
constexpr quint32 controlKey = 4, shiftKey = 5;
constexpr quint32 pressedState = 3;
enum Request : quint32 { FetchStates, Destroy };
constexpr wl_message requests[]{{"fetchStates", "", nullptr}, {"destroy", "4", nullptr}};
constexpr wl_message events[]{{"stateChanged", "uu", nullptr}};
constexpr wl_interface protocol{"org_kde_kwin_keystate", modifierProtocolVersion, 2, requests, 1, events};
}

ModifierState::ModifierState(std::function<void(TapModifier)> tapped) : tapped_(std::move(tapped)) {}
ModifierState::~ModifierState() { stop(); }

void ModifierState::start()
{
    if (registry_) return;
    auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!wayland || !wayland->display()) return;
    registry_ = wl_display_get_registry(wayland->display());
    static constexpr wl_registry_listener listener{global, globalRemoved};
    if (!registry_ || wl_registry_add_listener(registry_, &listener, this) < 0) {
        stop();
        return;
    }
    wl_display_flush(wayland->display());
}

void ModifierState::stop()
{
    resetProxy();
    if (auto *registry = std::exchange(registry_, nullptr)) wl_registry_destroy(registry);
}

void ModifierState::resetProxy()
{
    if (auto *proxy = std::exchange(state_, nullptr)) {
        wl_proxy_marshal_flags(proxy, Destroy, nullptr, wl_proxy_get_version(proxy), WL_MARSHAL_FLAG_DESTROY);
    }
    name_ = 0;
    ready_ = {};
    taps_ = {};
}

void ModifierState::activated(TapModifier modifier)
{
    const auto index = std::size_t(modifier);
    if (ready_[index] && taps_[index].shortcut(pp::ModifierTap::Clock::now())) tapped_(modifier);
}

void ModifierState::global(void *data, wl_registry *registry, quint32 name, const char *interface, quint32 version)
{
    auto &self = *static_cast<ModifierState *>(data);
    if (self.state_ || version < modifierProtocolVersion || std::strcmp(interface, protocol.name)) return;
    auto *proxy = static_cast<wl_proxy *>(wl_registry_bind(registry, name, &protocol, modifierProtocolVersion));
    if (!proxy) return;
    self.state_ = proxy;
    self.name_ = name;
    static struct { decltype(&ModifierState::changed) handler; } listener{changed};
    if (wl_proxy_add_listener(proxy, reinterpret_cast<void (**)(void)>(&listener), data) < 0) {
        self.resetProxy();
        return;
    }
    wl_proxy_marshal_flags(proxy, FetchStates, nullptr, modifierProtocolVersion, 0);
}

void ModifierState::globalRemoved(void *data, wl_registry *, quint32 name)
{
    auto &self = *static_cast<ModifierState *>(data);
    if (self.name_ == name) self.resetProxy();
}

void ModifierState::changed(void *data, wl_proxy *, quint32 key, quint32 state)
{
    if (key != controlKey && key != shiftKey) return;
    auto &self = *static_cast<ModifierState *>(data);
    const auto modifier = key == controlKey ? TapModifier::Control : TapModifier::Shift;
    const auto index = std::size_t(modifier);
    self.ready_[index] = true;
    if (self.taps_[index].stateChanged(state == pressedState, pp::ModifierTap::Clock::now())) self.tapped_(modifier);
}
