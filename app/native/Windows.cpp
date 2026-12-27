#include "native/Desktop.h"
#include "ui/Language.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QCursor>
#include <QWindow>
#include <qt_windows.h>

struct GlobalShortcut::Backend final : QAbstractNativeEventFilter
{
    explicit Backend(GlobalShortcut *parent) : owner(parent) {}
    GlobalShortcut *owner;
    static constexpr int gridId = 0x4e47, freeId = 0x4e46;
    bool grid = false, free = false;

    bool nativeEventFilter(const QByteArray &, void *message, qintptr *) override
    {
        const MSG *event = static_cast<MSG *>(message);
        if (event->message != WM_HOTKEY) return false;
        if (event->wParam == gridId && grid) emit owner->gridRequested();
        else if (event->wParam == freeId && free) emit owner->freeRequested();
        else return false;
        return true;
    }
};

GlobalShortcut::GlobalShortcut() : backend_(std::make_unique<Backend>(this))
{
    QCoreApplication::instance()->installNativeEventFilter(backend_.get());
}
GlobalShortcut::~GlobalShortcut()
{
    suspend();
    QCoreApplication::instance()->removeNativeEventFilter(backend_.get());
}
void GlobalShortcut::enable(bool, bool)
{
    suspend();
    constexpr UINT mods = MOD_CONTROL | MOD_ALT | MOD_NOREPEAT;
    backend_->grid = RegisterHotKey(nullptr, Backend::gridId, mods, 'G');
    backend_->free = RegisterHotKey(nullptr, Backend::freeId, mods, 'F');
}
void GlobalShortcut::suspend()
{
    if (backend_->grid) UnregisterHotKey(nullptr, Backend::gridId);
    if (backend_->free) UnregisterHotKey(nullptr, Backend::freeId);
    backend_->grid = backend_->free = false;
}
bool GlobalShortcut::handlesGrid() const { return backend_->grid; }
QString GlobalShortcut::status() const
{
    const auto busy = pp::text(" (in use)", " (اشغال)");
    return pp::text("Grid · Ctrl+Alt+G%1     Free · Ctrl+Alt+F%2",
                    "شبکه ⁦Ctrl+Alt+G⁩%1     حرکت آزاد ⁦Ctrl+Alt+F⁩%2")
        .arg(backend_->grid ? QString{} : busy, backend_->free ? QString{} : busy);
}

namespace pp::native {
bool permitted(bool) { return true; }
bool capsLock() { return (GetKeyState(VK_CAPITAL) & 1) != 0; }
void activateOverlay(QWindow *window)
{
    SetForegroundWindow(reinterpret_cast<HWND>(window->winId()));
}
bool moveTo(QPoint point, std::optional<Action>)
{
    // The Qt Windows plugin converts logical coordinates per monitor.
    QCursor::setPos(point);
    return (QCursor::pos() - point).manhattanLength() <= 2;
}
static bool sendMouse(DWORD flags, DWORD data = 0)
{
    INPUT event{};
    event.type = INPUT_MOUSE;
    event.mi.dwFlags = flags;
    event.mi.mouseData = data;
    return SendInput(1, &event, sizeof(event)) == 1;
}
bool button(Action action, bool down, int)
{
    switch (action) {
    case Action::Left: return sendMouse(down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP);
    case Action::Right: return sendMouse(down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP);
    case Action::Middle: return sendMouse(down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP);
    case Action::Back: case Action::Forward:
        return sendMouse(down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP,
                         action == Action::Back ? XBUTTON1 : XBUTTON2);
    default: return false;
    }
}
bool scroll(Action action)
{
    const bool horizontal = action == Action::ScrollLeft || action == Action::ScrollRight;
    const bool positive = action == Action::ScrollUp || action == Action::ScrollRight;
    return sendMouse(horizontal ? MOUSEEVENTF_HWHEEL : MOUSEEVENTF_WHEEL,
                     static_cast<DWORD>(positive ? WHEEL_DELTA : -WHEEL_DELTA));
}
} // namespace pp::native
