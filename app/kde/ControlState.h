#pragma once

#include "policy/Interaction.h"

#include <array>
#include <functional>

struct wl_proxy;
struct wl_registry;

enum class TapModifier { Control, Shift };

// KWin's metadata protocol delivers modifier and lock states only.
class ModifierState final
{
public:
    explicit ModifierState(std::function<void(TapModifier)> tapped);
    ~ModifierState();
    ModifierState(const ModifierState &) = delete;
    ModifierState &operator=(const ModifierState &) = delete;

    void start();
    void stop();
    void activated(TapModifier modifier);
    bool ready(TapModifier modifier) const { return ready_[std::size_t(modifier)]; }

private:
    static void global(void *, wl_registry *, quint32 name, const char *interface, quint32 version);
    static void globalRemoved(void *, wl_registry *, quint32 name);
    static void changed(void *, wl_proxy *, quint32 key, quint32 state);
    void resetProxy();

    std::function<void(TapModifier)> tapped_;
    wl_registry *registry_ = nullptr;
    wl_proxy *state_ = nullptr;
    quint32 name_ = 0;
    std::array<pp::ModifierTap, 2> taps_;
    std::array<bool, 2> ready_{};
};
