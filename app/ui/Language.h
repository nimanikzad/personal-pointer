#pragma once

#include <QString>
#include <QLocale>

namespace pp {

// Keep both strings at the call site so a new dialog or error cannot silently
// ship with a missing catalog entry. No font downloads or locale files.
inline bool persian = QLocale::system().language() == QLocale::Persian;

inline QString text(const char *english, const char *farsi)
{
    return QString::fromUtf8(persian ? farsi : english);
}

inline Qt::LayoutDirection direction() { return persian ? Qt::RightToLeft : Qt::LeftToRight; }

} // namespace pp
