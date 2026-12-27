#include "policy/HintKeys.h"

#include <algorithm>
#include <utility>

namespace pp {

std::optional<int> hintDigit(quint32 scan)
{
    if (scan >= 10 && scan <= 19) return int((scan - 9) % 10);
    if (scan >= 79 && scan <= 81) return int(scan - 72);
    if (scan >= 83 && scan <= 85) return int(scan - 79);
    if (scan >= 87 && scan <= 89) return int(scan - 86);
    if (scan == 90) return 0;
    return std::nullopt;
}

void HintKeys::reset(int count)
{
    count_ = count;
    page_ = 0;
    prefix_.reset();
}

int HintKeys::visibleCount() const
{
    return std::min(count_ - offset(), pageSize);
}

bool HintKeys::page(int step)
{
    const int next = page_ + step;
    if (next < 0 || next >= pageCount()) return false;
    page_ = next;
    prefix_.reset();
    return true;
}

std::optional<int> HintKeys::digit(int digit)
{
    if (digit < 0 || digit > 9) return std::nullopt;
    const auto prefix = std::exchange(prefix_, std::nullopt);
    if (!prefix) {
        if (digit * 10 < visibleCount()) prefix_ = digit;
        return std::nullopt;
    }
    const int code = *prefix * 10 + digit;
    return code < visibleCount() ? std::optional{offset() + code} : std::nullopt;
}

} // namespace pp
