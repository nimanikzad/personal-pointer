#include "policy/Interaction.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

namespace pp {

SelectionAction chooseCell(Selection &selection, quint32 scan, std::optional<bool> capsLock)
{
    if (!selection.select(scan)) {
        return SelectionAction::None;
    }
    return capsLock.value_or(false) ? SelectionAction::Click : SelectionAction::Move;
}

void ReleaseGate::press(quint32 key, bool autoRepeat, Qt::KeyboardModifiers mods)
{
    if (!autoRepeat && !pressed_.contains(key)) {
        pressed_.insert(key, mods);
    }
}

std::optional<Qt::KeyboardModifiers> ReleaseGate::release(quint32 key, bool autoRepeat)
{
    if (autoRepeat || !pressed_.contains(key)) return std::nullopt;
    return pressed_.take(key);
}

void ReleaseGate::clear()
{
    pressed_.clear();
}

namespace {
constexpr auto eventWindow = std::chrono::milliseconds(160);
}

bool ModifierTap::stateChanged(bool pressed, Clock::time_point now)
{
    const auto previous = std::exchange(pressed_, pressed);
    if (!previous || *previous == pressed) return false;
    if (pressed) {
        press_ = now;
        release_.reset();
        shortcut_.reset();
        return false;
    }
    const auto start = std::exchange(press_, std::nullopt);
    const auto signal = std::exchange(shortcut_, std::nullopt);
    // KWin has already ruled out combinations. A burst of Wayland events can
    // deliver the press and release together even for an ordinary short tap.
    if (!start || now - *start > maximumHold) return false;
    if (signal && now - *signal <= eventWindow) return true;
    release_ = now;
    return false;
}

bool ModifierTap::shortcut(Clock::time_point now)
{
    if (pressed_ == true && press_ && now - *press_ <= maximumHold + eventWindow) {
        shortcut_ = now;
        return false;
    }
    const auto released = std::exchange(release_, std::nullopt);
    return released && now - *released <= eventWindow;
}

// XKB positions shared by live free movement and its settings preview.
unsigned movementForScan(quint32 scan)
{
    switch (scan) {
    case 44: case 113: return Left;  // J, left
    case 46: case 114: return Right; // L, right
    case 31: case 111: return Up;    // I, up
    case 45: case 116: return Down;  // K, down
    default: return 0;
    }
}

unsigned heldDirections(const QSet<quint32> &keys)
{
    unsigned directions=0;
    for (const auto key : keys) directions|=movementForScan(key);
    return directions;
}

void FreeMotion::setDirections(unsigned directions, Clock::time_point now)
{
    if (directions == directions_) return;
    constexpr auto shortHold = std::chrono::milliseconds(180);
    constexpr auto doubleTap = std::chrono::milliseconds(240);
    if (directions == 0 && started_ && !fast_ && now - *started_ <= shortHold) {
        tap_ = std::pair{directions_, now};
    } else if (directions != 0) {
        const bool newTap = directions_ == 0 && std::has_single_bit(directions);
        fast_ = newTap && tap_ && tap_->first == directions && now - tap_->second <= doubleTap;
        started_ = newTap ? std::optional{now} : std::nullopt;
        tap_.reset();
    }
    if (directions == 0) {
        fast_ = false;
        started_.reset();
    }
    directions_ = directions;
    const int x = bool(directions & Right) - bool(directions & Left);
    const int y = bool(directions & Down) - bool(directions & Up);
    unit_ = x || y ? QPointF(x, y) / std::hypot(x, y) : QPointF{};
}

QPointF FreeMotion::step(double seconds, bool precision, int normalSpeed, int precisionSpeed, bool doubleTap) const
{
    if (!moving() || !std::isfinite(seconds)) return {};
    const auto speed = precision ? std::clamp(precisionSpeed, 30, 150)
                                 : std::clamp(normalSpeed, 160, 900) * (fast_ && doubleTap ? 2 : 1);
    // Drop time lost to a stalled event loop instead of catching up in a jump.
    const double dt = std::clamp(seconds, 0.0, .021);
    return unit_ * (speed * dt);
}

} // namespace pp
