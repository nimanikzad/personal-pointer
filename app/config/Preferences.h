#pragma once

#include <QString>

namespace pp {

struct Preferences {
    bool enabled = true;
    bool controlTap = true;
    bool shiftTap = true;
    bool rememberAccess = true;
    int speed = 420;
    int precisionSpeed = 95;
    bool doubleTap = true;
    bool clickOnPoint = true;
    int theme = 0; // desktop, light, dark
    int accent = 0;
    int labelOpacity = 88;
    int labelScale = 100;
    bool operator==(const Preferences &) const = default;

    static Preferences load();
    bool save() const;
};

class Autostart {
public:
    enum class State { Off, On, Custom };
    static State state();
    static bool setEnabled(bool enable);
};

} // namespace pp
