#include "native/Desktop.h"
#include "ui/CapsState.h"
#include "ui/Language.h"

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>
#include <algorithm>
#include <cmath>
#include <utility>

PointerSession::PointerSession(QObject *parent, pp::Desktop) : QObject(parent) {}
PointerSession::~PointerSession() { releaseButton(); }

void PointerSession::request(Grant)
{
    if (enabled_) return;
    emit requestStarted();
    enabled_ = pp::native::permitted(true);
    emit readyChanged(enabled_);
    if (!enabled_) emit statusChanged(pp::text(
        "Allow Personal Pointer under Privacy & Security → Accessibility, then enable control again.",
        "در بخش Privacy & Security و بعد Accessibility به نشانگر شخصی اجازه بده، بعد کنترل رو دوباره فعال کن."));
}

void PointerSession::stop()
{
    releaseButton();
    fraction_ = {};
    if (std::exchange(enabled_, false)) emit readyChanged(false);
}

bool PointerSession::perform(Action action, QPoint global, QRect bounds, int clicks)
{
    if (!enabled_ || !bounds.contains(global) || clicks < 1 || clicks > 2) return false;
    const auto *screen = QGuiApplication::screenAt(global);
    if (!screen || screen->geometry() != bounds) return false;
    fraction_ = {};
    if (!pp::native::moveTo(global, held_)) { stop(); return false; }
    if (action == Action::Move) return true;
    // Do not click if the position was clipped by another program or screen.
    if ((QCursor::pos() - global).manhattanLength() > 2) return false;
    return performHere(action, clicks);
}

bool PointerSession::performHere(Action action, int clicks)
{
    if (!enabled_ || held_ || clicks < 1 || clicks > 2) return false;
    if (action == Action::Move) return true;
    if (action >= Action::ScrollUp) return pp::native::scroll(action);
    for (int number = 1; number <= clicks; ++number) {
        if (!pp::native::button(action, true, number)) return false;
        if (!pp::native::button(action, false, number)) {
            pp::native::button(action, false, number);
            return false;
        }
    }
    return true;
}

bool PointerSession::pressButton(Action button)
{
    if (!enabled_ || held_ || button >= Action::Move) return false;
    if (!pp::native::button(button, true, 1)) return false;
    held_ = button;
    return true;
}

void PointerSession::releaseButton()
{
    if (auto button = std::exchange(held_, std::nullopt)) {
        if (!pp::native::button(*button, false, 1)) pp::native::button(*button, false, 1);
    }
}

bool PointerSession::moveRelative(QPointF delta)
{
    if (!enabled_ || !std::isfinite(delta.x()) || !std::isfinite(delta.y())) return false;
    // Fractional motion accumulates instead of rounding each 144 Hz step.
    fraction_ += delta;
    const QPoint step = fraction_.toPoint();
    fraction_ -= step;
    if (step.isNull()) return true;
    const auto current = QCursor::pos();
    const auto *screen = QGuiApplication::screenAt(current);
    if (!screen) return false;
    const QRect area = screen->geometry();
    const auto target = current + step;
    const QPoint next(std::clamp(target.x(), area.left(), area.right()),
                      std::clamp(target.y(), area.top(), area.bottom()));
    if (pp::native::moveTo(next, held_)) return true;
    stop();
    return false;
}

CapsState::CapsState(std::function<void()> changed, std::function<void()> mappingChanged)
    : m_changed(std::move(changed)), m_mappingChanged(std::move(mappingChanged)) {}
CapsState::~CapsState() = default;
void CapsState::start(const QWindow *overlay) { m_overlay = overlay; }
void CapsState::stop() { m_overlay = nullptr; }
std::optional<bool> CapsState::value() const
{
    return m_overlay ? std::optional{pp::native::capsLock()} : std::nullopt;
}
