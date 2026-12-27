#include "CapsState.h"

#include <QGuiApplication>
#include <QSettings>
#include <QStandardPaths>
#include <QWindow>
#include <QtGui/qguiapplication_platform.h>

#include <sys/mman.h>
#include <unistd.h>
#include <utility>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon-keysyms.h>
#include <xkbcommon/xkbcommon-names.h>
#include <xkbcommon/xkbcommon.h>

namespace {
bool composeIsReservedForPointer()
{
    const auto file = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/kxkbrc");
    const QSettings settings(file, QSettings::IniFormat);
    const auto options = settings.value(QStringLiteral("Layout/Options")).toStringList();
    return options.contains(QStringLiteral("personal_pointer:chapehzad"))
        && options.contains(QStringLiteral("compose:102"));
}

bool otherKeyHasCompose(xkb_keymap *keymap, xkb_keycode_t iso)
{
    for (auto code = xkb_keymap_min_keycode(keymap); code <= xkb_keymap_max_keycode(keymap); ++code) {
        if (code == iso) continue;
        for (xkb_layout_index_t group = 0; group < xkb_keymap_num_layouts_for_key(keymap, code); ++group) {
            for (xkb_level_index_t level = 0; level < xkb_keymap_num_levels_for_key(keymap, code, group); ++level) {
                const xkb_keysym_t *symbols = nullptr;
                const int count = xkb_keymap_key_get_syms_by_level(keymap, code, group, level, &symbols);
                for (int index = 0; index < count; ++index)
                    if (symbols[index] == XKB_KEY_Multi_key) return true;
            }
        }
    }
    return false;
}

GridKeyMapping gridMapping(xkb_keymap *keymap)
{
    const auto iso = xkb_keymap_key_by_name(keymap, "LSGT");
    const auto groups = xkb_keymap_num_layouts(keymap);
    if (iso == XKB_KEYCODE_INVALID || !groups) return {};
    xkb_layout_index_t function = 0, compose = 0;
    for (xkb_layout_index_t group = 0; group < groups; ++group) {
        const xkb_keysym_t *symbols = nullptr;
        if (xkb_keymap_key_get_syms_by_level(keymap, iso, group, 0, &symbols) != 1) continue;
        function += symbols[0] == XKB_KEY_F24;
        compose += symbols[0] == XKB_KEY_Multi_key;
    }
    if (function == groups) return {Qt::Key_F24, true};
    if (compose && composeIsReservedForPointer() && !otherKeyHasCompose(keymap, iso))
        return {Qt::Key_Multi_key, compose == groups};
    return {};
}
} // namespace

CapsState::CapsState(std::function<void()> changed, std::function<void()> mappingChanged)
    : m_changed(std::move(changed))
    , m_mappingChanged(std::move(mappingChanged))
{
}

CapsState::~CapsState()
{
    stop();
}

void CapsState::start(const QWindow *overlay)
{
    if (m_keyboard) return;
    auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!wayland || !wayland->seat() || !wayland->keyboard()) {
        return;
    }

    m_context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (!m_context) {
        return;
    }

    // The extra keyboard object belongs to this app's existing seat/connection.
    // Its listener uses only the keymap and modifier snapshot. It drops key events.
    m_overlay = overlay;
    m_keyboard = wl_seat_get_keyboard(wayland->seat());
    static constexpr wl_keyboard_listener listener = {
        keymap, enter, leave, key, modifiers, repeatInfo,
    };
    if (!m_keyboard || wl_keyboard_add_listener(m_keyboard, &listener, this) < 0) {
        stop();
    }
}

void CapsState::stop()
{
    if (m_keyboard) {
        if (wl_keyboard_get_version(m_keyboard) >= WL_KEYBOARD_RELEASE_SINCE_VERSION) {
            wl_keyboard_release(m_keyboard);
        } else {
            wl_keyboard_destroy(m_keyboard);
        }
        m_keyboard = nullptr;
    }
    if (m_state) {
        xkb_state_unref(m_state);
        m_state = nullptr;
    }
    if (m_context) {
        xkb_context_unref(m_context);
        m_context = nullptr;
    }
    m_overlay = nullptr;
    m_entered = false;
    m_caps.reset();
    m_gridKeyMapping.reset();
}

std::optional<bool> CapsState::value() const
{
    if (!m_keyboard || !m_entered || QGuiApplication::focusWindow() != m_overlay) {
        return std::nullopt;
    }
    return m_caps;
}

void CapsState::publish(std::optional<bool> value)
{
    if (m_caps != value) {
        m_caps = value;
        m_changed();
    }
}

void CapsState::publishGridMapping(std::optional<GridKeyMapping> mapping)
{
    if (m_gridKeyMapping != mapping) {
        m_gridKeyMapping = mapping;
        m_mappingChanged();
    }
}

void CapsState::keymap(void *data, wl_keyboard *, unsigned format, int fd, unsigned size)
{
    auto &self = *static_cast<CapsState *>(data);
    if (self.m_state) {
        xkb_state_unref(self.m_state);
        self.m_state = nullptr;
    }
    self.publish(std::nullopt);

    constexpr unsigned maxKeymapBytes = 4 * 1024 * 1024;
    if (!self.m_context || format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1
            || size < 2 || size > maxKeymapBytes) {
        close(fd);
        self.publishGridMapping(std::nullopt);
        return;
    }
    const auto *keymapData = static_cast<const char *>(mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0));
    close(fd);
    if (keymapData == MAP_FAILED) {
        self.publishGridMapping(std::nullopt);
        return;
    }
    std::optional<GridKeyMapping> mapping;
    if (keymapData[size - 1] == '\0') {
        if (auto *keymap = xkb_keymap_new_from_buffer(self.m_context, keymapData, size - 1,
                    XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS)) {
            self.m_state = xkb_state_new(keymap);
            mapping = gridMapping(keymap);
            xkb_keymap_unref(keymap);
        }
    }
    munmap(const_cast<char *>(keymapData), size);
    self.publishGridMapping(mapping);
}

void CapsState::enter(void *data, wl_keyboard *, unsigned, wl_surface *surface, wl_array *)
{
    auto &self = *static_cast<CapsState *>(data);
    self.m_entered = surface != nullptr;
    self.publish(std::nullopt);
}

void CapsState::leave(void *data, wl_keyboard *, unsigned, wl_surface *)
{
    auto &self = *static_cast<CapsState *>(data);
    self.m_entered = false;
    self.publish(std::nullopt);
}

void CapsState::key(void *, wl_keyboard *, unsigned, unsigned, unsigned, unsigned) {}

void CapsState::modifiers(void *data, wl_keyboard *, unsigned, unsigned depressed,
                          unsigned latched, unsigned locked, unsigned group)
{
    auto &self = *static_cast<CapsState *>(data);
    if (!self.m_entered || !self.m_state) {
        return;
    }
    xkb_state_update_mask(self.m_state, depressed, latched, locked, 0, 0, group);
    const int lockedCaps = xkb_state_mod_name_is_active(self.m_state, XKB_MOD_NAME_CAPS, XKB_STATE_MODS_LOCKED);
    self.publish(lockedCaps < 0 ? std::nullopt : std::optional<bool>(lockedCaps == 1));
}

void CapsState::repeatInfo(void *, wl_keyboard *, int, int) {}
