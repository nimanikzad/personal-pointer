#pragma once

#include "config/Desktop.h"
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QTimer>
#include <memory>
#include <optional>

class QWindow;
enum class TapModifier { Control, Shift };

// Narrow platform boundary. No input monitor runs in the background.
class GlobalShortcut final : public QObject
{
    Q_OBJECT
public:
    GlobalShortcut();
    ~GlobalShortcut() override;
    void enable(bool, bool);
    void suspend();
    bool handlesGrid() const;
    bool handlesTap(TapModifier) const { return false; }
    QString status() const;

signals:
    void gridRequested();
    void freeRequested();

private:
    struct Backend;
    std::unique_ptr<Backend> backend_;
};

class PointerSession final : public QObject
{
    Q_OBJECT
public:
    enum class Action { Left, Right, Middle, Back, Forward, Move, ScrollUp, ScrollDown, ScrollLeft, ScrollRight };
    enum class Grant { Session, Remember };
    PointerSession(QObject *parent, pp::Desktop);
    ~PointerSession() override;
    void request(Grant grant = Grant::Session);
    void stop();
    void forget() { stop(); }
    bool ready() const { return enabled_; }
    bool perform(Action action, QPoint global, QRect bounds, int clicks = 1);
    bool performHere(Action action, int clicks = 1);
    bool pressButton(Action button);
    void releaseButton();
    bool moveRelative(QPointF delta);
    static constexpr bool remembered() { return false; }
    void restore() {} // Enabling control is an explicit action each run.

signals:
    void statusChanged(const QString &message);
    void readyChanged(bool ready);
    void requestStarted();

private:
    bool enabled_ = false;
    std::optional<Action> held_;
    QPointF fraction_;
};

namespace pp::native {
#ifdef Q_OS_WIN
inline constexpr Desktop platform = Desktop::Windows;
#else
inline constexpr Desktop platform = Desktop::MacOS;
#endif
using Action = PointerSession::Action;
bool permitted(bool prompt);
bool capsLock();
void activateOverlay(QWindow *window);
bool moveTo(QPoint position, std::optional<Action> drag);
bool button(Action button, bool down, int clickNumber);
bool scroll(Action direction);
} // namespace pp::native
