#include "Selection.h"

#include <algorithm>
#include <cstdint>

namespace pp {
namespace {

struct PhysicalKey {
    const char *label;
    quint32 evdevCode;
};

// Labels describe physical positions on the marked keyboard, independent of
// the currently active keyboard language. The two backslash-like keys are
// deliberately distinct: standard BKSL and the ISO key next to left Shift.
constexpr std::array<PhysicalKey, KeyProfile::keyCount> keyPositions{{
    {"Q", 16}, {"W", 17}, {"E", 18}, {"R", 19}, {"T", 20},
    {"Y", 21}, {"U", 22}, {"I", 23}, {"O", 24}, {"P", 25}, {"[", 26}, {"]", 27},
    {"A", 30}, {"S", 31}, {"D", 32}, {"F", 33}, {"G", 34},
    {"H", 35}, {"J", 36}, {"K", 37}, {"L", 38}, {";", 39}, {"'", 40}, {"\\", 43},
    {"ISO", 86}, {"Z", 44}, {"X", 45}, {"C", 46}, {"V", 47}, {"B", 48},
    {"N", 49}, {"M", 50}, {",", 51}, {".", 52}, {"/", 53},
}};

struct Row {
    int left;
    int right;
};

constexpr std::array<Row, 3> rows{{{5, 7}, {5, 7}, {6, 5}}};
constexpr quint32 xkbOffset = 8;
constexpr quint32 maxNativeScan = 775; // Linux KEY_MAX (767) plus the XKB offset.
constexpr std::array<quint32, 21> reservedEvdev{{
    1, 14, 15, 28, 29, 42, 54, 56, 57, 58, 96, 97, 100, 103, 104, 105, 106, 108,
    109, 125, 126,
}}; // Escape, Backspace, Tab, Enter, modifiers, Space, Caps and navigation.

int boundary(int extent, int index, int count)
{
    return int(qint64(extent) * index / count);
}

int nudgedCoordinate(int value, int delta, int min, int max)
{
    return int(std::clamp(qint64(value) + delta, qint64(min), qint64(max)));
}

} // namespace

KeyProfile KeyProfile::defaults()
{
    KeyProfile profile;
    for (std::size_t i = 0; i < keyPositions.size(); ++i)
        profile.scans[i] = keyPositions[i].evdevCode + xkbOffset;
    return profile;
}

bool KeyProfile::isValid() const
{
    auto ordered = scans;
    std::sort(ordered.begin(), ordered.end());
    return ordered.front() > xkbOffset && ordered.back() <= maxNativeScan
        && std::adjacent_find(ordered.cbegin(), ordered.cend()) == ordered.cend()
        && std::none_of(ordered.cbegin(), ordered.cend(), [](quint32 scan) {
               return std::binary_search(reservedEvdev.cbegin(), reservedEvdev.cend(),
                                         scan - xkbOffset);
           });
}

bool supportsPartition(QRect rect)
{
    if (!rect.isValid() || rect.height() < int(rows.size()))
        return false;
    const int left = rect.width() / 2;
    const int right = rect.width() - left;
    return std::all_of(rows.cbegin(), rows.cend(), [left, right](Row row) {
        return left >= row.left && right >= row.right;
    });
}

QVector<Cell> partition(QRect rect, const KeyProfile &profile)
{
    if (!profile.isValid() || !supportsPartition(rect)) return {};
    QVector<Cell> cells;
    cells.reserve(KeyProfile::keyCount);
    const int half = rect.width() / 2;
    std::size_t key = 0;
    constexpr auto rowCount = static_cast<int>(rows.size());
    for (int row = 0; row < rowCount; ++row) {
        const int y = rect.y() + boundary(rect.height(), row, rowCount);
        const int end = rect.y() + boundary(rect.height(), row + 1, rowCount);
        const auto addHalf = [&](int start, int width, int count) {
            for (int col = 0; col < count; ++col, ++key) {
                const int left = start + boundary(width, col, count);
                const int right = start + boundary(width, col + 1, count);
                cells.append({ QString::fromLatin1(keyPositions[key].label), profile.scans[key],
                    QRect(left, y, right - left, end - y) });
            }
        };
        addHalf(rect.x(), half, rows[row].left);
        addHalf(rect.x() + half, rect.width() - half, rows[row].right);
    }
    return cells;
}

bool Selection::setKeyProfile(const KeyProfile &profile)
{
    if (!profile.isValid())
        return false;
    profile_ = profile;
    frames_.clear();
    return true;
}

void Selection::reset(QRect bounds)
{
    bounds_ = bounds.isValid() ? bounds : QRect{};
    frames_.clear();
}

void Selection::clear()
{
    reset({});
}

QRect Selection::bounds() const
{
    return bounds_;
}

QRect Selection::region() const
{
    return frames_.isEmpty() ? bounds_ : frames_.last().region;
}

QVector<Cell> Selection::cells() const
{
    return partition(region(), profile_);
}

qsizetype Selection::depth() const
{
    return frames_.size();
}

std::optional<QPoint> Selection::target() const
{
    if (frames_.isEmpty())
        return std::nullopt;
    return frames_.last().target;
}

bool Selection::select(quint32 scan)
{
    const auto choices = cells();
    const auto found = std::find_if(choices.cbegin(), choices.cend(), [scan](const Cell &cell) {
        return cell.scan == scan;
    });
    if (found == choices.cend())
        return false;

    const QRect rect = found->rect;
    const QPoint midpoint(rect.x() + rect.width() / 2, rect.y() + rect.height() / 2);
    frames_.append({rect, midpoint});
    return true;
}

bool Selection::back()
{
    if (frames_.isEmpty())
        return false;
    frames_.removeLast();
    return true;
}

bool Selection::nudge(QPoint delta)
{
    if (frames_.isEmpty())
        return false;
    Frame &frame = frames_.last();
    const QRect rect = frame.region;
    const QPoint point(nudgedCoordinate(frame.target.x(), delta.x(), rect.left(), rect.right()),
                       nudgedCoordinate(frame.target.y(), delta.y(), rect.top(), rect.bottom()));
    const bool changed = point != frame.target;
    frame.target = point;
    return changed;
}

} // namespace pp
