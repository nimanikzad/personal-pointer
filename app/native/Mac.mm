#include "native/Desktop.h"
#include "ui/Language.h"

#include <QCursor>
#include <QWindow>
#import <AppKit/AppKit.h>
#include <Carbon/Carbon.h>
#include <CoreGraphics/CoreGraphics.h>

struct GlobalShortcut::Backend
{
    explicit Backend(GlobalShortcut *p) : owner(p) {}
    GlobalShortcut *owner;
    EventHandlerRef handler = nullptr;
    EventHotKeyRef grid = nullptr, free = nullptr;
    static constexpr UInt32 signature = 0x4e505054; // NPPT

    static OSStatus onHotKey(EventHandlerCallRef, EventRef event, void *data)
    {
        auto *self = static_cast<Backend *>(data);
        EventHotKeyID id{};
        if (GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, nullptr,
                              sizeof(id), nullptr, &id) != noErr || id.signature != signature)
            return eventNotHandledErr;
        if (id.id == 1 && self->grid) emit self->owner->gridRequested();
        else if (id.id == 2 && self->free) emit self->owner->freeRequested();
        else return eventNotHandledErr;
        return noErr;
    }
};

GlobalShortcut::GlobalShortcut() : backend_(std::make_unique<Backend>(this)) {}
GlobalShortcut::~GlobalShortcut() { suspend(); }
void GlobalShortcut::enable(bool, bool)
{
    suspend();
    auto *b = backend_.get();
    const EventTypeSpec spec = { kEventClassKeyboard, kEventHotKeyPressed };
    if (InstallEventHandler(GetApplicationEventTarget(), &Backend::onHotKey, 1, &spec, b, &b->handler) != noErr)
        return;
    const UInt32 mods = controlKey | optionKey;
    if (RegisterEventHotKey(kVK_ANSI_G, mods, { Backend::signature, 1 }, GetApplicationEventTarget(), 0, &b->grid) != noErr)
        b->grid = nullptr;
    if (RegisterEventHotKey(kVK_ANSI_F, mods, { Backend::signature, 2 }, GetApplicationEventTarget(), 0, &b->free) != noErr)
        b->free = nullptr;
}
void GlobalShortcut::suspend()
{
    auto *b = backend_.get();
    if (b->grid) UnregisterEventHotKey(b->grid);
    if (b->free) UnregisterEventHotKey(b->free);
    if (b->handler) RemoveEventHandler(b->handler);
    b->grid = b->free = nullptr;
    b->handler = nullptr;
}
bool GlobalShortcut::handlesGrid() const { return backend_->grid; }
QString GlobalShortcut::status() const
{
    const auto busy = pp::text(" (in use)", " (اشغال)");
    return pp::text("Grid · ⌃⌥G%1     Free · ⌃⌥F%2",
                    "شبکه ⁦⌃⌥G⁩%1     حرکت آزاد ⁦⌃⌥F⁩%2")
        .arg(backend_->grid ? QString{} : busy, backend_->free ? QString{} : busy);
}

namespace pp::native {
bool permitted(bool prompt)
{
    return CGPreflightPostEventAccess() || (prompt && CGRequestPostEventAccess());
}
bool capsLock() { return CGEventSourceFlagsState(kCGEventSourceStateCombinedSessionState) & kCGEventFlagMaskAlphaShift; }
void activateOverlay(QWindow *window)
{
    NSView *view = reinterpret_cast<NSView *>(window->winId());
    NSWindow *overlay = [view window];
    [overlay setIgnoresMouseEvents:YES];
    [overlay setCollectionBehavior:NSWindowCollectionBehaviorMoveToActiveSpace | NSWindowCollectionBehaviorFullScreenAuxiliary];
    [NSApp activateIgnoringOtherApps:YES];
    [overlay makeKeyAndOrderFront:nil];
}
static bool post(CGEventRef event)
{
    if (!event) return false;
    CGEventSetFlags(event, 0);
    CGEventPost(kCGHIDEventTap, event);
    CFRelease(event);
    return true;
}
static CGMouseButton mouseButton(Action action)
{
    switch (action) {
    case Action::Left: return kCGMouseButtonLeft;
    case Action::Right: return kCGMouseButtonRight;
    case Action::Middle: return kCGMouseButtonCenter;
    case Action::Back: return CGMouseButton(3);
    default: return CGMouseButton(4);
    }
}
bool moveTo(QPoint point, std::optional<Action> drag)
{
    if (!permitted(false)) return false;
    // Qt and Quartz both describe the virtual desktop in points relative
    // to the top-left of the primary screen, even on Retina displays.
    const auto location = CGPointMake(point.x(), point.y());
    if (!drag && CGWarpMouseCursorPosition(location) != kCGErrorSuccess) return false;
    const auto type = !drag ? kCGEventMouseMoved : *drag == Action::Left ? kCGEventLeftMouseDragged
                    : *drag == Action::Right ? kCGEventRightMouseDragged : kCGEventOtherMouseDragged;
    return post(CGEventCreateMouseEvent(nullptr, type, location, mouseButton(drag.value_or(Action::Left))));
}
bool button(Action action, bool down, int clickNumber)
{
    if (down && !permitted(false)) return false;
    const auto button = mouseButton(action);
    const auto type = action == Action::Left ? (down ? kCGEventLeftMouseDown : kCGEventLeftMouseUp)
                    : action == Action::Right ? (down ? kCGEventRightMouseDown : kCGEventRightMouseUp)
                    : (down ? kCGEventOtherMouseDown : kCGEventOtherMouseUp);
    const auto pos = QCursor::pos();
    auto event = CGEventCreateMouseEvent(nullptr, type, CGPointMake(pos.x(), pos.y()), button);
    if (!event) return false;
    CGEventSetIntegerValueField(event, kCGMouseEventClickState, clickNumber);
    CGEventSetIntegerValueField(event, kCGMouseEventButtonNumber, button);
    return post(event);
}
bool scroll(Action direction)
{
    if (!permitted(false)) return false;
    const int y = int(direction == Action::ScrollUp) - int(direction == Action::ScrollDown);
    const int x = int(direction == Action::ScrollLeft) - int(direction == Action::ScrollRight);
    return post(CGEventCreateScrollWheelEvent(nullptr, kCGScrollEventUnitLine, 2, y, x));
}
} // namespace pp::native
