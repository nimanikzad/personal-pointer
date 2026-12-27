#pragma once

#include "policy/Selection.h"

#include <QHash>
#include <QSet>
#include <QtCore/Qt>

#include <chrono>

namespace pp {

enum class SelectionAction { None, Move, Click };

// Selection is independent of Wayland permission and never performs an action itself.
SelectionAction chooseCell(Selection &selection, quint32 scan, std::optional<bool> capsLock);

class ReleaseGate {
public:
    void press(quint32 key, bool autoRepeat, Qt::KeyboardModifiers mods = {});
    std::optional<Qt::KeyboardModifiers> release(quint32 key, bool autoRepeat);
    void clear();

private:
    QHash<quint32, Qt::KeyboardModifiers> pressed_;
};

class ModifierTap {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr auto maximumHold = std::chrono::milliseconds(280);

    // KWin reports the modifier state over Wayland and the bare shortcut over D-Bus.
    // Both must describe the same release. Either channel may reach us first.
    bool stateChanged(bool pressed, Clock::time_point now);
    bool shortcut(Clock::time_point now);

private:
    std::optional<bool> pressed_;
    std::optional<Clock::time_point> press_, release_, shortcut_;
};

enum Direction : unsigned { Left = 1, Right = 2, Up = 4, Down = 8 };

unsigned movementForScan(quint32 scan);
unsigned heldDirections(const QSet<quint32> &keys);

class FreeMotion {
public:
    using Clock = std::chrono::steady_clock;
    void setDirections(unsigned directions, Clock::time_point now);
    QPointF step(double seconds, bool precision, int normalSpeed = 420,
                 int precisionSpeed = 95, bool doubleTap = true) const;
    bool moving() const { return !unit_.isNull(); }

private:
    unsigned directions_ = 0;
    QPointF unit_;
    std::optional<Clock::time_point> started_;
    std::optional<std::pair<unsigned, Clock::time_point>> tap_;
    bool fast_ = false;
};

} // namespace pp
