#pragma once

#include <QtCore/Qt>

#include <functional>
#include <optional>

struct wl_keyboard;
struct wl_array;
struct wl_surface;
struct xkb_context;
struct xkb_state;
class QWindow;

struct GridKeyMapping {
    Qt::Key key = Qt::Key_unknown;
    bool allLayouts = false;
    bool operator==(const GridKeyMapping &) const = default;
};

// Read keyboard metadata from Qt's Wayland seat without handling key events.
class CapsState final
{
public:
    CapsState(std::function<void()> changed, std::function<void()> mappingChanged);
    ~CapsState();
    CapsState(const CapsState &) = delete;
    CapsState &operator=(const CapsState &) = delete;

    void start(const QWindow *overlay);
    void stop();
    std::optional<bool> value() const;
    std::optional<GridKeyMapping> gridKeyMapping() const { return m_gridKeyMapping; }

private:
    static void keymap(void *, wl_keyboard *, unsigned format, int fd, unsigned size);
    static void enter(void *, wl_keyboard *, unsigned serial, wl_surface *, wl_array *);
    static void leave(void *, wl_keyboard *, unsigned serial, wl_surface *);
    static void key(void *, wl_keyboard *, unsigned serial, unsigned time, unsigned key, unsigned state);
    static void modifiers(void *, wl_keyboard *, unsigned serial, unsigned depressed,
                          unsigned latched, unsigned locked, unsigned group);
    static void repeatInfo(void *, wl_keyboard *, int rate, int delay);

    void publish(std::optional<bool> value);
    void publishGridMapping(std::optional<GridKeyMapping> mapping);

    std::function<void()> m_changed;
    std::function<void()> m_mappingChanged;
    const QWindow *m_overlay = nullptr;
    wl_keyboard *m_keyboard = nullptr;
    xkb_context *m_context = nullptr;
    xkb_state *m_state = nullptr;
    std::optional<bool> m_caps;
    std::optional<GridKeyMapping> m_gridKeyMapping;
    bool m_entered = false;
};
