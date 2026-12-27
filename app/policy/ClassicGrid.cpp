#include "ClassicGrid.h"

#include <algorithm>
#include <span>

namespace pp {
namespace {

struct Key {
    quint32 scan;
    char16_t label;
};

// Grid edges and native XKB positions from the user's keyboard diagram.
// The lower dash is the ISO key beside left Shift. The plus is the
// physical =/+ key, so typing the label does not require a Shift chord.
constexpr int numberEdges[]{0,119,238,357,475,594,712,831,950,1069,1187,1296,1424};
constexpr int letterEdges[]{0,119,238,357,475,653,831,950,1069,1187,1296,1424};
constexpr int rowEdges[]{0,85,164,243,323};

constexpr Key numberKeys[]{
    {10,u'1'}, {11,u'2'}, {12,u'3'}, {13,u'4'}, {14,u'5'}, {15,u'6'},
    {16,u'7'}, {17,u'8'}, {18,u'9'}, {19,u'0'}, {20,u'-'}, {21,u'+'},
};
constexpr Key topKeys[]{
    {24,u'q'}, {25,u'w'}, {26,u'e'}, {27,u'r'}, {28,u't'}, {29,u'y'},
    {30,u'u'}, {31,u'i'}, {32,u'o'}, {33,u'p'}, {34,u'['},
};
constexpr Key homeKeys[]{
    {38,u'a'}, {39,u's'}, {40,u'd'}, {41,u'f'}, {42,u'g'}, {43,u'h'},
    {44,u'j'}, {45,u'k'}, {46,u'l'}, {47,u';'}, {48,u'‘'},
};
constexpr Key bottomKeys[]{
    {52,u'z'}, {53,u'x'}, {54,u'c'}, {55,u'v'}, {56,u'b'}, {57,u'n'},
    {58,u'm'}, {59,u','}, {60,u'.'}, {94,u'-'}, {61,u'/'},
};

constexpr std::size_t pointColumns = 4;
constexpr std::size_t pointRows = 3;
constexpr Key pointKeys[]{
    {27,u'R'}, {28,u'T'}, {29,u'Y'}, {30,u'U'},
    {41,u'F'}, {42,u'G'}, {43,u'H'}, {44,u'J'},
    {55,u'V'}, {56,u'B'}, {57,u'N'}, {58,u'M'},
};
static_assert(std::size(pointKeys) == pointColumns * pointRows);

struct Row {
    std::span<const Key> keys;
    std::span<const int> edges;
};
constexpr Row rows[]{
    {numberKeys, numberEdges}, {topKeys, letterEdges},
    {homeKeys, letterEdges}, {bottomKeys, letterEdges},
};

constexpr auto keyCount = std::size(numberKeys) + std::size(topKeys) + std::size(homeKeys) + std::size(bottomKeys);

constexpr bool validLayout()
{
    for (const auto &row : rows) {
        if (row.keys.size() + 1 != row.edges.size()) return false;
    }
    return std::size(rowEdges) == std::size(rows) + 1;
}
static_assert(validLayout());

QRect cellRect(QRect bounds, std::size_t rowIndex, std::size_t col)
{
    const auto &edges = rows[rowIndex].edges;
    const int x = int(qint64(edges[col]) * bounds.width() / edges.back());
    const int right = int(qint64(edges[col + 1]) * bounds.width() / edges.back());
    const int y = int(qint64(rowEdges[rowIndex]) * bounds.height() / rowEdges[std::size(rows)]);
    const int bottom = int(qint64(rowEdges[rowIndex + 1]) * bounds.height() / rowEdges[std::size(rows)]);
    return QRect(bounds.x() + x, bounds.y() + y, right - x, bottom - y);
}

QRectF schematicRect(std::size_t rowIndex, std::size_t col)
{
    const auto &edges = rows[rowIndex].edges;
    const auto width = qreal(edges.back());
    const auto height = qreal(rowEdges[std::size(rows)]);
    return {edges[col] / width, rowEdges[rowIndex] / height, (edges[col + 1] - edges[col]) / width,
            (rowEdges[rowIndex + 1] - rowEdges[rowIndex]) / height};
}

QRect cellFor(QRect bounds, quint32 scan)
{
    for (std::size_t rowIndex = 0; rowIndex < std::size(rows); ++rowIndex) {
        const auto keys = rows[rowIndex].keys;
        const auto key = std::find_if(keys.begin(), keys.end(), [scan](const Key &candidate) {
            return candidate.scan == scan;
        });
        if (key != keys.end()) return cellRect(bounds, rowIndex, std::size_t(key - keys.begin()));
    }
    return {};
}

QRect pointRect(QRect area, std::size_t index)
{
    const int width = area.width();
    // The outer columns mirror exactly; an odd pixel at the middle boundary
    // belongs to the left half. Every available pixel remains selectable.
    const int quarter = int((qint64(width) + 2) / 4);
    const int midpoint = width - width / 2;
    const std::array x{0, quarter, midpoint, width - quarter, width};
    const std::array y{0, area.height() / 3, area.height() - area.height() / 3, area.height()};
    const auto col = index % pointColumns;
    const auto row = index / pointColumns;
    return {area.x() + x[col], area.y() + y[row], x[col + 1] - x[col], y[row + 1] - y[row]};
}

QVector<Cell> pointCells(QRect area)
{
    QVector<Cell> result;
    result.reserve(std::size(pointKeys));
    for (std::size_t i = 0; i < std::size(pointKeys); ++i) {
        const auto rect = pointRect(area, i);
        if (rect.isValid()) {
            result.append({QChar(pointKeys[i].label), pointKeys[i].scan, rect,
                QRectF(qreal(i % pointColumns) / pointColumns, qreal(i / pointColumns) / pointRows,
                       1.0 / pointColumns, 1.0 / pointRows)});
        }
    }
    return result;
}

} // namespace

void ClassicGrid::reset(QRect bounds)
{
    bounds_ = bounds;
    depth_ = 0;
    target_.reset();
}

ClassicGrid::Result ClassicGrid::type(quint32 scan)
{
    const auto area = region();
    if (!area.isValid()) return Result::Ignored;
    if (depth_ == regions_.size()) {
        const auto key = std::find_if(std::begin(pointKeys), std::end(pointKeys), [scan](const Key &candidate) {
            return scan == candidate.scan;
        });
        if (key == std::end(pointKeys)) return Result::Ignored;
        const auto cell = pointRect(area, std::size_t(key - pointKeys));
        if (!cell.isValid()) return Result::Ignored;
        target_ = cell.center();
        return Result::Confirm;
    }
    const auto cell = cellFor(area, scan);
    if (!cell.isValid()) return Result::Ignored;
    regions_[depth_++] = cell;
    target_ = depth_ == regions_.size() ? std::optional(cell.center()) : std::nullopt;
    return Result::Narrowed;
}

bool ClassicGrid::back()
{
    if (!depth_ && !target_) return false;
    if (depth_) --depth_;
    target_.reset();
    return true;
}

bool ClassicGrid::nudge(QPoint delta)
{
    const QRect active = region();
    if (!active.isValid() || delta.isNull()) return false;
    const auto next = target_.value_or(active.center()) + delta;
    target_ = QPoint(std::clamp(next.x(), active.left(), active.right()),
                     std::clamp(next.y(), active.top(), active.bottom()));
    return true;
}

qsizetype ClassicGrid::depth() const
{
    return qsizetype(depth_);
}

QRect ClassicGrid::region() const
{
    return depth_ ? regions_[depth_ - 1] : bounds_;
}

QVector<Cell> ClassicGrid::cells() const
{
    const auto area = region();
    if (!area.isValid()) return {};
    if (depth_ == regions_.size()) return pointCells(area);
    QVector<Cell> result;
    result.reserve(keyCount);
    for (std::size_t rowIndex = 0; rowIndex < std::size(rows); ++rowIndex) {
        const auto keys = rows[rowIndex].keys;
        for (std::size_t col = 0; col < keys.size(); ++col) {
            const auto cell = cellRect(area, rowIndex, col);
            if (cell.isValid()) {
                result.push_back({QChar(keys[col].label), keys[col].scan, cell, schematicRect(rowIndex, col)});
            }
        }
    }
    return result;
}

const QVector<Cell> &ClassicGrid::keyboardDiagram()
{
    static const auto diagram = [] {
        ClassicGrid grid;
        grid.reset(QRect(0, 0, numberEdges[std::size(numberEdges) - 1], rowEdges[std::size(rows)]));
        return grid.cells();
    }();
    return diagram;
}

std::optional<QPoint> ClassicGrid::target() const
{
    return target_;
}

const QVector<Cell> &ClassicGrid::pointDiagram()
{
    static const auto diagram = pointCells(QRect(0, 0, pointColumns, pointRows));
    return diagram;
}

} // namespace pp
