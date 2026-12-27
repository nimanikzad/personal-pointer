#pragma once

#include <QKeyEvent>

namespace pp {

// Internally all three grids, the trainer, profiles and motion use the same
// physical positions as the original Linux release, regardless of the IME.
constexpr quint32 windowsPosition(quint32 scan)
{
    const auto code = scan & 0xff;
    if (scan & 0xff00) {
        switch (code) {
        case 0x1c: return 104; // keypad Enter
        case 0x1d: return 105;
        case 0x35: return 106;
        case 0x38: return 108;
        case 0x48: return 111;
        case 0x49: return 112;
        case 0x4b: return 113;
        case 0x4d: return 114;
        case 0x50: return 116;
        case 0x51: return 117;
        default: return 0;
        }
    }
    return code && code <= 0x58 ? code + 8 : 0;
}

constexpr quint32 macPosition(quint32 code)
{
    // Hardware virtual key codes from Carbon Events.h. 0x00 is a real A.
    constexpr quint8 positions[] = {
        38,39,40,41,43,42,52,53,54,55,94,56,24,25,26,27, // A S D F H G Z X C V ISO B Q W E R
        29,28,10,11,12,13,15,14,21,18,16,20,17,19,35,32, // Y T 1 2 3 4 6 5 = 9 7 - 8 0 ] O
        30,34,31,33,36,46,44,48,45,47,51,59,61,57,58,60, // U [ I P Enter L J ' K ; backslash , / N M .
        23,65,49,22,0,9,134,133,50,66,64,37,62,108,105,0,
        0,91,0,63,0,86,0,77,0,0,0,106,104,0,82,0,
        0,0,90,87,88,89,83,84,85,79,0,80,81,0,0,0,
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
        0,0,0,0,112,0,0,0,0,117,0,113,114,116,111,0
    };
    return code < sizeof positions ? positions[code] : 0;
}

inline quint32 physicalKey(const QKeyEvent &event)
{
#ifdef Q_OS_WIN
    if (!event.modifiers().testFlag(Qt::KeypadModifier)) {
        // Some Qt platform plugins omit E0. Keep the real keypad distinct.
        switch (event.key()) {
        case Qt::Key_Left: return 113;
        case Qt::Key_Right: return 114;
        case Qt::Key_Up: return 111;
        case Qt::Key_Down: return 116;
        default: break;
        }
    }
    return windowsPosition(event.nativeScanCode());
#elif defined(Q_OS_MACOS)
    return macPosition(event.nativeVirtualKey());
#else
    return event.nativeScanCode();
#endif
}

} // namespace pp
