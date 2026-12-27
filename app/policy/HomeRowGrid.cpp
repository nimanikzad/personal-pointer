#include "HomeRowGrid.h"
#include "HintKeys.h"

#include <algorithm>
#include <span>

namespace pp {
namespace {
struct Key {
    char16_t label;
    quint32 scan;
};

constexpr std::array<Key, 6> prefixes{{{u'S',39}, {u'D',40}, {u'F',41}, {u'J',44}, {u'K',45}, {u'L',46}}};
constexpr std::array<Key, 9> points { {
    { u'U', 30 },
    { u'I', 31 },
    { u'O', 32 },
    { u'J', 44 },
    { u'K', 45 },
    { u'L', 46 },
    { u'M', 58 },
    { u',', 59 },
    { u'.', 60 },
} };
constexpr std::array digits { 7, 8, 9, 4, 5, 6, 1, 2, 3 };
static_assert(points.size() == digits.size());

QVector<Cell> pointCells(QRect rect)
{
    if (rect.width() < 3 || rect.height() < 3) return {};
    // Put the remainder in the middle or evenly on both sides. The middle
    // tile shares the parent center, including at negative output origins.
    const auto edges = [](int n) {
        const int outer = (n + 1) / 3;
        return std::array { 0, outer, n - outer, n };
    };
    const auto x = edges(rect.width()), y = edges(rect.height());
    QVector<Cell> result;
    result.reserve(9);
    for (int i = 0; i < 9; ++i) {
        const int col = i % 3, row = i / 3;
        result.append({ QChar(points[i].label), points[i].scan,
            QRect(rect.x() + x[col], rect.y() + y[row], x[col + 1] - x[col], y[row + 1] - y[row]),
            QRectF(col / 3., row / 3., 1. / 3, 1. / 3) });
    }
    return result;
}

constexpr std::array edges{0, 8, 15, 23, 30, 37, HomeRowGrid::columns};
constexpr Key rowKeys[]{
    {u'W',25}, {u'E',26}, {u'R',27}, {u'T',28}, {u'Y',29}, {u'U',30}, {u'I',31}, {u'O',32},
    {u'S',39}, {u'D',40}, {u'F',41}, {u'G',42}, {u'H',43}, {u'J',44}, {u'K',45}, {u'L',46},
    {u'X',53}, {u'C',54}, {u'V',55}, {u'B',56}, {u'N',57}, {u'M',58}, {u',',59},
};
constexpr Key wide[]{
    {u'S',39}, {u'D',40}, {u'F',41}, {u'G',42}, {u'H',43}, {u'J',44}, {u'K',45}, {u'L',46},
};
constexpr Key narrowLeft[]{{u'S',39}, {u'D',40}, {u'F',41}, {u'G',42}, {u'J',44}, {u'K',45}, {u'L',46}};
constexpr Key narrowRight[]{{u'S',39}, {u'D',40}, {u'F',41}, {u'H',43}, {u'J',44}, {u'K',45}, {u'L',46}};
static_assert(std::size(rowKeys) == HomeRowGrid::rows);

std::span<const Key> slotsFor(int band)
{
    if (edges[band + 1] - edges[band] == int(std::size(wide))) return wide;
    return band < 3 ? std::span(narrowLeft) : std::span(narrowRight);
}

int indexOf(std::span<const Key> keys, quint32 scan)
{
    const auto it = std::find_if(keys.begin(), keys.end(), [scan](Key key) { return key.scan == scan; });
    return it == keys.end() ? -1 : int(it - keys.begin());
}

QRect area(QRect bounds, int x0, int x1, int y0, int y1)
{
    const auto x = [&](int col) { return int(qint64(bounds.width()) * col / HomeRowGrid::columns); };
    const auto y = [&](int row) { return int(qint64(bounds.height()) * row / HomeRowGrid::rows); };
    return {bounds.x() + x(x0), bounds.y() + y(y0), x(x1) - x(x0), y(y1) - y(y0)};
}
} // namespace

bool HomeRowGrid::supports(QRect bounds)
{
    // Leave space for the original three-character addresses on small displays.
    return bounds.width() >= 13 * columns && bounds.height() >= 3 * rows;
}

void HomeRowGrid::reset(QRect bounds)
{
    bounds_ = supports(bounds) ? bounds : QRect{};
    band_ = row_ = slot_ = -1;
    target_.reset();
}

int HomeRowGrid::depth() const
{
    return int(band_ >= 0) + int(row_ >= 0) + int(slot_ >= 0);
}

QString HomeRowGrid::prefix() const
{
    QString code;
    if (band_ >= 0) code += QChar(prefixes[band_].label);
    if (row_ >= 0) code += QChar(rowKeys[row_].label);
    if (slot_ >= 0) code += QChar(slotsFor(band_)[slot_].label);
    return code;
}

QRect HomeRowGrid::region() const
{
    if (band_ < 0) return bounds_;
    if (row_ < 0) return area(bounds_, edges[band_], edges[band_ + 1], 0, rows);
    if (slot_ < 0) return area(bounds_, edges[band_], edges[band_ + 1], row_, row_ + 1);
    const int x = edges[band_] + slot_;
    return area(bounds_, x, x + 1, row_, row_ + 1);
}

HomeRowGrid::Result HomeRowGrid::type(quint32 scan)
{
    if (!bounds_.isValid()) return Result::Ignored;
    if (band_ < 0) {
        band_ = indexOf(prefixes, scan);
        return band_ < 0 ? Result::Ignored : Result::Filtered;
    }
    if (row_ < 0) {
        row_ = indexOf(rowKeys, scan);
        return row_ < 0 ? Result::Ignored : Result::Filtered;
    }
    if (slot_ < 0) {
        slot_ = indexOf(slotsFor(band_), scan);
        if (slot_ < 0) return Result::Ignored;
        target_ = region().center();
        return Result::Located;
    }
    scan = pointScan(scan);
    const auto options = pointCells(region());
    const auto it = std::find_if(options.cbegin(), options.cend(), [scan](const Cell &cell) { return cell.scan == scan; });
    if (it == options.cend()) return Result::Ignored;
    target_ = it->rect.center();
    return Result::Confirm;
}

bool HomeRowGrid::back()
{
    if (slot_ >= 0) { slot_ = -1; target_.reset(); }
    else if (row_ >= 0) row_ = -1;
    else if (band_ >= 0) band_ = -1;
    else return false;
    return true;
}

bool HomeRowGrid::nudge(QPoint delta)
{
    if (!target_ || delta.isNull()) return false;
    const auto rect = region();
    const auto next = *target_ + delta;
    target_ = QPoint(std::clamp(next.x(), rect.left(), rect.right()),
                     std::clamp(next.y(), rect.top(), rect.bottom()));
    return true;
}

QVector<Cell> HomeRowGrid::cells() const
{
    if (!bounds_.isValid()) return {};
    if (slot_ >= 0) return pointCells(region());
    QVector<Cell> result;
    result.reserve(band_ < 0 ? columns * rows : qsizetype(slotsFor(band_).size()) * (row_ < 0 ? rows : 1));
    const auto appendBand = [&](int band, int row) {
        const auto keys = slotsFor(band);
        for (int slot = 0; slot < int(keys.size()); ++slot) {
            QString label;
            if (band_ < 0) label += QChar(prefixes[band].label);
            if (row_ < 0) label += QChar(rowKeys[row].label);
            label += QChar(keys[slot].label);
            const int col = edges[band] + slot;
            result.append({std::move(label), keys[slot].scan,
                           area(bounds_, col, col + 1, row, row + 1), {}, band});
        }
    };
    for (int row = 0; row < rows; ++row) {
        if (row_ >= 0 && row_ != row) continue;
        for (int band = 0; band < int(prefixes.size()); ++band) {
            if (band_ < 0 || band_ == band) appendBand(band, row);
        }
    }
    return result;
}

QVector<Cell> HomeRowGrid::bands() const
{
    QVector<Cell> result;
    if (!bounds_.isValid()) return result;
    for (int n = 0; n < int(prefixes.size()); ++n) {
        result.append({QChar(prefixes[n].label), prefixes[n].scan,
                       area(bounds_, edges[n], edges[n + 1], 0, rows), {}, n});
    }
    return result;
}

int HomeRowGrid::pointDigit(int index)
{
    return index >= 0 && index < int(digits.size()) ? digits[index] : 0;
}

quint32 HomeRowGrid::pointScan(quint32 scan)
{
    if (const auto digit = hintDigit(scan); digit && *digit != 0) {
        const auto pos = std::find(digits.begin(), digits.end(), *digit);
        if (pos != digits.end()) return points[std::size_t(pos - digits.begin())].scan;
    }
    return scan;
}

QVector<Cell> HomeRowGrid::choices() const
{
    if (!bounds_.isValid()) return {};
    if (slot_ >= 0) return pointDiagram();
    const auto keys = band_ < 0 ? std::span<const Key>(prefixes)
        : row_ < 0              ? std::span<const Key>(rowKeys)
                                : slotsFor(band_);
    QVector<Cell> result;
    const bool selectingRow = depth() == 1;
    const int count = int(keys.size());
    for (int i = 0; i < count; ++i) {
        if (band_ < 0) {
            result.append({ QChar(keys[i].label), keys[i].scan, {},
                QRectF(double(edges[i]) / columns, 0., double(edges[i + 1] - edges[i]) / columns, 1.) });
            continue;
        }
        const int row = selectingRow ? i / 8 : 0;
        const int col = selectingRow ? i % 8 : i;
        const int cols = selectingRow ? 8 : count;
        const double offset = selectingRow && row == 2 ? .5 : 0.;
        result.append({ QChar(keys[i].label), keys[i].scan, {},
            QRectF((col + offset) / cols, selectingRow ? row / 3. : 0., 1. / cols, selectingRow ? 1. / 3 : 1.) });
    }
    return result;
}

const QVector<Cell> &HomeRowGrid::pointDiagram()
{
    static const auto keys = pointCells(QRect(0, 0, 3, 3));
    return keys;
}

} // namespace pp
