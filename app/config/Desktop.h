#pragma once

namespace pp {
enum class Desktop { KDE, Niri, Practice, Windows, MacOS };
constexpr bool nativeDesktop(Desktop d) { return d == Desktop::Windows || d == Desktop::MacOS; }
}
