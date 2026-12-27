#include "GridWindow.h"
#include "ui/Appearance.h"
#include "ui/Language.h"

#include "policy/ClassicGrid.h"
#include "policy/HomeRowGrid.h"

#ifdef PP_NATIVE_DESKTOP
#include "native/Desktop.h"
#else
#include <LayerShellQt/Window>
#endif
#include <QBackingStore>
#include <QCloseEvent>
#include <QEvent>
#include <QFocusEvent>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRegion>
#include <QScreen>
#include <QSurfaceFormat>
#include <QtMath>

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

namespace {

const QColor panel(16, 23, 31, 244);
const QColor mainText(248, 250, 252);
const QColor targetAccent(125, 230, 215);
const QColor cellLine(237, 244, 250, 132);

void card(QPainter &painter, const QRectF &rect, const QColor &fill, const QColor &stroke, qreal radius)
{
    painter.setPen(stroke.isValid() ? QPen(stroke, 1) : QPen(Qt::NoPen));
    painter.setBrush(fill);
    painter.drawRoundedRect(rect, radius, radius);
}

bool drawKey(QPainter &painter, const QRectF &cell, const QString &label, const QPointF *crosshair)
{
    if (cell.width() < 13 || cell.height() < 14) {
        return false;
    }
    QFont keyFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    keyFont.setWeight(QFont::DemiBold);
    const auto shorterSide = std::min(cell.width(), cell.height());
    keyFont.setPixelSize(std::clamp(qFloor(shorterSide * .48), 9, 24));
    painter.setFont(keyFont);
    const QFontMetricsF metrics(keyFont);
    const qreal textWidth = metrics.horizontalAdvance(label);
    const qreal chipWidth = std::max(textWidth + 12, metrics.height() + 6);
    const qreal chipHeight = metrics.height() + 5;
    if (chipWidth > cell.width() || chipHeight > cell.height()) {
        return false;
    }
    QPointF center = cell.center();
    if (crosshair && std::abs(crosshair->x() - center.x()) < chipWidth / 2 + 14
        && std::abs(crosshair->y() - center.y()) < chipHeight / 2 + 14 && cell.height() >= 65) {
        center.ry() -= chipHeight / 2 + 16;
    }
    const QRectF chip(center.x() - chipWidth / 2, center.y() - chipHeight / 2, chipWidth, chipHeight);
    const bool markTarget = crosshair && chip.adjusted(-6, -6, 6, 6).contains(*crosshair);
    card(painter, chip, panel, markTarget ? targetAccent : QColor(255, 255, 255, 45), std::min(chipHeight / 3, 8.0));
    painter.setPen(mainText);
    painter.drawText(chip, Qt::AlignCenter | Qt::TextSingleLine, label);
    return markTarget;
}

QFont hintFont(int pixels)
{
    auto font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setWeight(QFont::DemiBold);
    font.setPixelSize(pixels);
    return font;
}

QFont glassLabelFont(int pixels)
{
    static const auto base = [] {
        auto font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        const auto family = QStringLiteral("Noto Sans Mono");
        if (QFontDatabase::families().contains(family, Qt::CaseInsensitive)) {
            font = QFont(QStringList{family, font.family()});
        }
        font.setWeight(QFont::Black);
        return font;
    }();
    auto font = base;
    font.setPixelSize(pixels);
    return font;
}

QRectF projectCell(const QRectF &cell, const QRectF &region, const QRectF &map)
{
    const auto xScale = map.width() / region.width();
    const auto yScale = map.height() / region.height();
    return {map.left() + (cell.left() - region.left()) * xScale,
            map.top() + (cell.top() - region.top()) * yScale,
            cell.width() * xScale, cell.height() * yScale};
}

const std::array<QColor, 45> &glassPalette()
{
    static const auto palette = [] {
        // Different hue families share no edge, including where the two
        // wide letter keys border three columns of the number row.
        constexpr std::array families{
            0, 1, 2, 0, 1, 2, 0, 1, 2, 0, 1, 2,
            1, 2, 0, 1, 0, 1, 2, 0, 1, 2, 0,
            2, 0, 1, 2, 1, 2, 0, 1, 2, 0, 1,
            0, 1, 2, 0, 2, 0, 1, 2, 0, 1, 2,
        };
        constexpr std::array hues{149, 216, 183};
        std::array<int, hues.size()> tones{};
        std::array<QColor, families.size()> colors;
        for (std::size_t i = 0; i < families.size(); ++i) {
            const auto family = families[i];
            const auto tone = tones[family]++;
            colors[i] = QColor::fromHsl(hues[family] + (tone % 5 - 2) * 4,
                                        142 + (tone % 3) * 13, 73 + (tone / 5) * 10, 69);
        }
        return colors;
    }();
    return palette;
}

void drawCenteredGlyph(QPainter &painter, const QRectF &cell, const QString &label, const QFont &font,
                       const QColor &ink, const QPen &halo = QPen(Qt::NoPen), bool fitNarrowCell = false)
{
    QPainterPath glyph;
    glyph.addText(QPointF(), font, label);
    if (fitNarrowCell && !glyph.isEmpty()) {
        const auto bounds = glyph.boundingRect();
        const auto xScale = std::min(1.0, std::max(1.0, cell.width() - 1.5) / bounds.width());
        const auto yScale = std::min(1.0, std::max(1.0, cell.height() - 2) / bounds.height());
        glyph = QTransform::fromScale(xScale, yScale).map(glyph);
    }
    glyph.translate(cell.center() - glyph.boundingRect().center());
    if (halo.style() != Qt::NoPen) painter.strokePath(glyph, halo);
    if (fitNarrowCell && cell.width() < 9)
        painter.strokePath(glyph, QPen(ink, .35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.fillPath(glyph, ink);
}

void drawGlassLabel(QPainter &painter, const QRectF &cell, const QString &label, const QFont &font,
                    bool available = true)
{
    const auto ink = available ? QColor(Qt::white) : QColor(118, 139, 154);
    const QPen halo(Qt::black, font.pixelSize() >= 12 ? 1.5 : .95,
                    Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    drawCenteredGlyph(painter, cell, label.toUpper(), font, ink, halo);
}

bool drawGlassGrid(QPainter &painter, const QRectF &region, const QVector<OverlayCell> &cells, QPoint origin)
{
    int shortest = std::numeric_limits<int>::max();
    QPainterPath dividers;
    const auto &keyboard = pp::ClassicGrid::keyboardDiagram();
    const auto &palette = glassPalette();
    for (const auto &cell : cells) {
        const QRectF rect(cell.rect.translated(-origin));
        const auto key = std::find_if(keyboard.cbegin(), keyboard.cend(), [&cell](const pp::Cell &item) {
            return item.schematic == cell.schematic;
        });
        painter.fillRect(rect, key != keyboard.cend() ? palette.at(std::size_t(key - keyboard.cbegin()))
                                                      : QColor(16, 24, 29, 69));
        shortest = std::min({shortest, cell.rect.width(), cell.rect.height()});
        if (rect.top() > region.top()) {
            dividers.moveTo(rect.topLeft());
            dividers.lineTo(rect.topRight());
        }
        if (rect.left() > region.left()) {
            dividers.moveTo(rect.topLeft());
            dividers.lineTo(rect.bottomLeft());
        }
    }
    painter.strokePath(dividers, QPen(QColor(9, 21, 29, 90), 2));
    painter.strokePath(dividers, QPen(QColor(201, 233, 235, 121), 1));
    painter.setPen(QPen(QColor(174, 220, 222, 194), 1.1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(region.adjusted(.5, .5, -.5, -.5));

    const auto pixels = std::clamp(qFloor(shortest * .80), 6, 17);
    const auto font = glassLabelFont(pixels);
    for (const auto &cell : cells) {
        if (cell.rect.width() < 6 || cell.rect.height() < 7) continue;
        drawGlassLabel(painter, QRectF(cell.rect.translated(-origin)), cell.label, font);
    }
    return pixels >= 12;
}

constexpr QSizeF referenceSize(424, 156);
constexpr QSizeF pointMapSize(224, 174);
constexpr QSizeF homePointMapSize(199, 157);

enum class HintMap { Glass, ClassicPoint, HomePoint };

QSizeF mapSize(HintMap hint)
{
    switch (hint) {
    case HintMap::Glass: return referenceSize;
    case HintMap::ClassicPoint: return pointMapSize;
    case HintMap::HomePoint: return homePointMapSize;
    }
    return {};
}

const QVector<pp::Cell> &mapKeys(HintMap hint)
{
    if (hint == HintMap::Glass) return pp::ClassicGrid::keyboardDiagram();
    if (hint == HintMap::HomePoint) return pp::HomeRowGrid::pointDiagram();
    return pp::ClassicGrid::pointDiagram();
}

QColor pointColor(qsizetype index, bool onScreen)
{
    // Alternate blue and green along both axes, with a distinct shade
    // for each key. Use the same hues on the desktop and its legend.
    constexpr std::array<QRgb, 12> shades{
        0x255493, 0x286e45, 0x205a96, 0x22754d,
        0x267447, 0x244c84, 0x277b4d, 0x255c8e,
        0x274e94, 0x226c50, 0x215090, 0x207451,
    };
    auto color = QColor::fromRgb(shades.at(std::size_t(index)));
    color.setAlpha(onScreen ? 40 : 230);
    return color;
}

QColor mapPointColor(HintMap hint, qsizetype index, bool onScreen)
{
    if (hint != HintMap::HomePoint) return pointColor(index, onScreen);
    auto color = pp::pointTone(int(index));
    color.setAlpha(onScreen ? 39 : 240);
    return color;
}

void drawHomeGrid(QPainter &painter, const QRect &bounds, const QRectF &region, const QVector<OverlayCell> &cells,
                  const QVector<OverlayCell> &bands, QPoint origin, int depth, bool practice,
                  const pp::Preferences &options)
{
    constexpr std::array<QRgb, 6> hues{0x76b6fa, 0xa7a8f0, 0x91c8ed, 0x6accc7, 0x97dbc0, 0xabd5ac};
    if (depth > 0) {
        painter.save();
        painter.setClipRegion(QRegion(bounds).subtracted(QRegion(region.toAlignedRect())));
        painter.fillRect(bounds, QColor(9, 17, 27, 52));
        painter.restore();
    }
    for (qsizetype i = 0; i < cells.size(); ++i) {
        auto tint = QColor::fromRgb(hues.at(std::size_t(cells[i].band)));
        tint.setAlpha((depth ? 44 : 27) + int(i % 2) * 9);
        painter.fillRect(cells[i].rect.translated(-origin), tint);
    }
    QPainterPath dividers;
    for (int col = 1; col < pp::HomeRowGrid::columns; ++col) {
        const auto x = qreal(qint64(bounds.width()) * col / pp::HomeRowGrid::columns) + .5;
        dividers.moveTo(x, 0);
        dividers.lineTo(x, bounds.height());
    }
    for (int row = 1; row < pp::HomeRowGrid::rows; ++row) {
        const auto y = qreal(qint64(bounds.height()) * row / pp::HomeRowGrid::rows) + .5;
        dividers.moveTo(0, y);
        dividers.lineTo(bounds.width(), y);
    }
    painter.strokePath(dividers, QPen(QColor(3, 13, 27, 105), 1.4));
    painter.strokePath(dividers, QPen(QColor(210, 233, 252, 81), .7));
    painter.setBrush(Qt::NoBrush);
    for (qsizetype i = 0; i < bands.size(); ++i) {
        const auto rect = QRectF(bands[i].rect.translated(-origin)).adjusted(.55, .55, -.55, -.55);
        auto line = QColor::fromRgb(hues.at(std::size_t(i)));
        line.setAlpha(rect.toAlignedRect().intersects(region.toAlignedRect()) ? 188 : 67);
        painter.setPen(QPen(line, i == 2 ? 1.5 : 1.05));
        painter.drawRect(rect);
    }
    if (depth > 0) {
        painter.setPen(QPen(pp::accentColor(options.accent, true), 1.35));
        painter.drawRect(region.adjusted(.65, .65, -.65, -.65));
    }

    const auto w = qreal(bounds.width()) / pp::HomeRowGrid::columns;
    const auto h = qreal(bounds.height()) / pp::HomeRowGrid::rows;
    const qreal headerHeight = h >= 28 ? std::min(19.0, std::floor(h * .43)) : 0.0;
    const auto font = glassLabelFont(pp::labelPixels(w, h, options));
    painter.setFont(font);
    const QFontMetricsF metrics(font);
    for (const auto &cell : cells) {
        QRectF rect(cell.rect.translated(-origin));
        if (rect.top() == bounds.top()) rect.adjust(0, headerHeight, 0, 0);
        const auto badgeHeight = std::min(rect.height() - 2, metrics.height() + 3);
        const auto width = std::min(rect.width() - 1.5, metrics.horizontalAdvance(cell.label) + 8);
        const QRectF badge(rect.center().x() - width / 2, rect.center().y() - badgeHeight / 2, width, badgeHeight);
        card(painter, badge, pp::labelBackground(options), QColor(230, 244, 255, 40), 4);
        painter.setPen(mainText);
        painter.drawText(badge, Qt::AlignCenter | Qt::TextSingleLine | Qt::TextForceLeftToRight, cell.label);
    }
    if (headerHeight == 0) return;
    painter.setFont(glassLabelFont(std::max(10, qFloor(headerHeight - 4))));
    for (qsizetype i = 0; i < bands.size(); ++i) {
        const auto &band = bands[i];
        const auto local = band.rect.translated(-origin);
        const QRectF header(local.left() + 2, bounds.top() + 1, local.width() - 4, headerHeight - 1);
        const bool selected = QRectF(local).intersects(region);
        auto tint = QColor::fromRgb(hues.at(std::size_t(i)));
        tint.setAlpha(selected ? 148 : 54);
        card(painter, header, QColor(16, 23, 33, selected ? 216 : 148), tint, 4);
        painter.setPen(selected ? QColor::fromRgb(hues.at(std::size_t(i))) : mainText);
        const auto title = practice && i == 0 && !depth
            ? pp::text("S   ·   Practice", "⁦S⁩   ·   تمرین") : band.label;
        painter.drawText(header, Qt::AlignCenter | Qt::TextSingleLine, title);
    }
}

QRectF placeReference(const QRectF &bounds, const QRectF &region, QSizeF desiredSize)
{
    const auto safe = bounds.adjusted(12, 12, -12, -12);
    constexpr qreal gap = 14;
    const std::array<QRectF, 4> available{
        QRectF(QPointF(safe.left(), region.bottom() + gap), safe.bottomRight()),
        QRectF(safe.topLeft(), QPointF(safe.right(), region.top() - gap)),
        QRectF(QPointF(region.right() + gap, safe.top()), safe.bottomRight()),
        QRectF(safe.topLeft(), QPointF(region.left() - gap, safe.bottom())),
    };
    QRectF best;
    qreal bestScale = 0;
    for (const auto &space : available) {
        const auto scale = std::min({1.0, space.width() / desiredSize.width(), space.height() / desiredSize.height()});
        if (scale <= bestScale) continue;
        const auto size = desiredSize * scale;
        const auto x = std::clamp(region.center().x() - size.width() / 2, space.left(),
                                  std::max(space.left(), space.right() - size.width()));
        const auto y = std::clamp(region.center().y() - size.height() / 2, space.top(),
                                  std::max(space.top(), space.bottom() - size.height()));
        best = QRectF(QPointF(x, y), size);
        bestScale = scale;
    }
    return bestScale >= .35 ? best : QRectF{};
}

void drawReference(QPainter &painter, const QRectF &map, const QRectF &region, const QVector<OverlayCell> &cells,
                   const std::optional<QPoint> &target, HintMap hint)
{
    const bool glass = hint == HintMap::Glass;
    const bool home = hint == HintMap::HomePoint;
    const auto scale = map.width() / mapSize(hint).width();
    const auto closest = [](QPointF p, const QRectF &r) {
        return QPointF(std::clamp(p.x(), r.left(), r.right()), std::clamp(p.y(), r.top(), r.bottom()));
    };
    const auto anchor = closest(map.center(), region);
    painter.setPen(QPen(QColor(13, 24, 33, 210), 3, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(anchor, closest(anchor, map));
    painter.setPen(QPen(QColor(163, 232, 225, 185), 1, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(anchor, closest(anchor, map));

    card(painter, map, QColor(14, 21, 31, 247), QColor(132, 173, 192, 152), 11 * scale);
    const auto padding = 9 * scale;
    const auto keys = map.adjusted(padding, padding, -padding, -padding);
    const auto gutter = (glass || home ? 1.5 : 2.5) * scale;
    const auto pixels = std::max(6, qRound((glass ? 16 : 22) * scale));
    const auto font = glass || home ? glassLabelFont(pixels) : hintFont(pixels);
    painter.setFont(font);
    const auto &keyboard = mapKeys(hint);
    for (qsizetype i = 0; i < keyboard.size(); ++i) {
        const auto &key = keyboard[i];
        const auto tile = projectCell(key.schematic, QRectF(0, 0, 1, 1), keys)
                              .adjusted(gutter, gutter, -gutter, -gutter);
        const auto hit = std::find_if(cells.cbegin(), cells.cend(), [&key](const OverlayCell &cell) {
            return cell.schematic == key.schematic;
        });
        const bool available = hit != cells.cend();
        const bool selected = available && target && hit->rect.contains(*target);
        const auto fill = available ? (glass ? glassPalette().at(std::size_t(i)) : mapPointColor(hint, i, false))
                                    : QColor(21, 31, 42);
        const auto borderAlpha = available ? (glass ? 41 : 60) : 22;
        const auto outline = selected ? QColor(187, 249, 236) : QColor(177, 208, 224, borderAlpha);
        const auto selectedFill = glass ? QColor(152, 226, 214) : fill.lighter(135);
        card(painter, tile, selected ? selectedFill : fill, outline, (glass || home ? 5 : 8) * scale);
        if (home && scale >= .72) {
            const QRectF label = tile.adjusted(0, 0, -10 * scale, 0);
            drawGlassLabel(painter, label, key.label, font, available);
            painter.setFont(hintFont(qRound(12 * scale)));
            painter.setPen(QColor(209, 234, 250));
            painter.drawText(tile.adjusted(0, 3 * scale, -6 * scale, 0),
                Qt::AlignTop | Qt::AlignRight | Qt::AlignAbsolute,
                QString::number(pp::HomeRowGrid::pointDigit(int(i))));
        } else if (glass || home) {
            drawGlassLabel(painter, tile, key.label, font, available);
        } else {
            const auto ink = available ? mainText : QColor(118, 139, 154);
            drawCenteredGlyph(painter, tile, key.label, font, ink);
        }
    }
}

bool drawPointGrid(QPainter &painter, const QRectF &region, const QVector<OverlayCell> &cells,
                   QPoint origin, const std::optional<QPoint> &target, HintMap hint)
{
    painter.save();
    painter.setClipRect(region);
    QPainterPath dividers;
    const auto &diagram = mapKeys(hint);
    QRectF selection;
    bool centered = false;
    for (qsizetype i = 0; i < diagram.size(); ++i) {
        const auto cell = std::find_if(cells.cbegin(), cells.cend(), [&diagram, i](const OverlayCell &entry) {
            return entry.schematic == diagram[i].schematic;
        });
        if (cell == cells.cend()) continue;
        const QRectF rect(cell->rect.translated(-origin));
        painter.fillRect(rect, mapPointColor(hint, i, true));
        if (target && cell->rect.contains(*target)) {
            selection = rect.adjusted(.5, .5, -.5, -.5);
            centered = cell->rect.center() == *target;
        }
        if (rect.top() > region.top()) {
            dividers.moveTo(rect.topLeft());
            dividers.lineTo(rect.topRight());
        }
        if (rect.left() > region.left()) {
            dividers.moveTo(rect.topLeft());
            dividers.lineTo(rect.bottomLeft());
        }
    }
    painter.strokePath(dividers, QPen(QColor(16, 29, 41, 125), 1.4));
    painter.strokePath(dividers, QPen(QColor(195, 228, 232, 132), .7));
    if (selection.isValid()) {
        painter.setPen(QPen(QColor(189, 244, 230, 222), .8));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(selection);
    }
    for (const auto &cell : cells) {
        const QRectF rect(cell.rect.translated(-origin));
        // Fit the glyph across the cell without giving up usable height in
        // the narrow columns near the edge of an ultrawide screen.
        const auto pixels = std::clamp(qFloor(std::min(rect.height() * .70, 6.0 + rect.width() * .66)), 5, 14);
        auto font = hintFont(pixels);
        font.setWeight(QFont::Bold);
        const QPen halo(QColor(8, 15, 23, 232), rect.width() < 9 ? .65 : 1.15,
                        Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.save();
        painter.setClipRect(rect, Qt::IntersectClip);
        drawCenteredGlyph(painter, rect, cell.label, font, mainText, halo, true);
        painter.restore();
    }
    painter.restore();
    return centered && selection.isValid();
}

QRegion drawHints(QPainter &painter, const QRect &bounds, const QVector<OverlayCell> &cells, QPoint origin)
{
    struct Badge { QRect label; QPoint anchor; const OverlayCell *cell; };
    constexpr int width = 26, height = 19;
    const auto safe = bounds.adjusted(2, 2, -2, -2);
    QRegion occupied;
    QVector<Badge> badges;
    for (const auto &cell : cells) {
        const auto target = cell.rect.translated(-origin);
        const auto anchor = cell.anchor.value_or(cell.rect.center()) - origin;
        const QPoint ideal(target.left(), target.top() - height - 3);
        const std::array nearby{ideal, QPoint(target.right() + 4, target.top()),
            QPoint(target.left(), target.bottom() + 4), QPoint(target.left() - width - 4, target.top()),
            QPoint(anchor.x() - width / 2, anchor.y() - height / 2)};
        auto findPosition = [&](QPoint pos) {
            const QRect badge(pos, QSize(width, height));
            if (!safe.contains(badge) || occupied.intersects(badge.adjusted(-2, -2, 2, 2))) return false;
            occupied += badge;
            badges.push_back({badge, anchor, &cell});
            return true;
        };
        if (std::any_of(nearby.cbegin(), nearby.cend(), findPosition)) continue;
        // Keep labels distinct in dense toolbars and connect moved labels to their control.
        for (int ring = 1, placed = 0; ring <= 14 && !placed; ++ring) {
            for (int offset = -ring; offset <= ring && !placed; ++offset) {
                placed = findPosition(nearby[4] + QPoint(offset * (width + 3), -ring * (height + 3)))
                    || findPosition(nearby[4] + QPoint(offset * (width + 3), ring * (height + 3)))
                    || findPosition(nearby[4] + QPoint(-ring * (width + 3), offset * (height + 3)))
                    || findPosition(nearby[4] + QPoint(ring * (width + 3), offset * (height + 3)));
            }
        }
    }
    const auto font = glassLabelFont(13);
    painter.setFont(font);
    // Paint connectors first, so a displaced label can't cover another code.
    for (const auto &badge : badges) {
        if (!badge.cell->highlighted || badge.label.contains(badge.anchor)) continue;
        const QPoint tip(std::clamp(badge.anchor.x(), badge.label.left(), badge.label.right()),
                         std::clamp(badge.anchor.y(), badge.label.top(), badge.label.bottom()));
        painter.setPen(QPen(QColor(9, 15, 24, 210), 2.5));
        painter.drawLine(tip, badge.anchor);
        painter.setPen(QPen(QColor(163, 234, 220), 1));
        painter.drawLine(tip, badge.anchor);
    }
    for (const auto &badge : badges) {
        const bool active = badge.cell->highlighted;
        card(painter, badge.label, active ? QColor(15, 27, 40, 250) : QColor(19, 27, 36, 145),
             active ? QColor(160, 233, 221, 195) : QColor(172, 184, 194, 72), 5);
        painter.setPen(active ? Qt::white : QColor(196, 209, 216, 132));
        painter.drawText(badge.label, Qt::AlignCenter | Qt::TextSingleLine | Qt::TextForceLeftToRight,
                         badge.cell->label);
    }
    return occupied;
}

} // namespace

GridWindow::GridWindow()
    : m_capsState([this] {
        if (m_engaged && m_trackCaps) {
            requestUpdate();
            emit capsLockChanged();
        }
    }, [this] { emit gridKeyMappingChanged(); })
{
    setTitle(pp::text("Pointer grid", "شبکه‌ی نشانگر"));
    setSurfaceType(QSurface::RasterSurface);
    QSurfaceFormat alphaFormat = requestedFormat();
    alphaFormat.setAlphaBufferSize(8);
    setFormat(alphaFormat);
#ifndef PP_NATIVE_DESKTOP
    // Qt Wayland uses an empty wl_surface pointer input region for this flag.
    // Keyboard focus is requested independently through the layer-shell role.
    setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowTransparentForInput);
    if (QGuiApplication::platformName().startsWith(QStringLiteral("wayland"))) {
        auto *layer = LayerShellQt::Window::get(this);
        layer->setScope(QStringLiteral("personal-pointer-grid"));
        layer->setLayer(LayerShellQt::Window::LayerOverlay);
        layer->setAnchors({LayerShellQt::Window::AnchorTop, LayerShellQt::Window::AnchorBottom,
                           LayerShellQt::Window::AnchorLeft, LayerShellQt::Window::AnchorRight});
        layer->setExclusiveZone(-1);
        layer->setWantsToBeOnActiveScreen(false);
        layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        m_capsState.start(this);
    }
#elif defined(Q_OS_MACOS)
    // Cocoa refuses keyboard focus for WindowTransparentForInput. Keep
    // this a key window and let activateOverlay pass through only mouse
    // events using NSWindow.ignoresMouseEvents.
    setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint);
#else
    setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
             | Qt::WindowTransparentForInput | Qt::NoDropShadowWindowHint);
#endif
}

GridWindow::~GridWindow() = default;

void GridWindow::present(QScreen *output, bool trackCaps)
{
    if (!output) {
        return;
    }
    if (m_engaged) {
        dismiss();
    }
    m_backing = std::make_unique<QBackingStore>(this);
    setScreen(output);
    m_origin = output->geometry().topLeft();
    setGeometry(output->geometry());
    m_hadFocus = false;
    m_painted = false;
    m_engaged = true;
    m_trackCaps = trackCaps;
#ifndef PP_NATIVE_DESKTOP
    if (QGuiApplication::platformName().startsWith(QStringLiteral("wayland"))) {
        auto *layer = LayerShellQt::Window::get(this);
        layer->setScreen(output);
        layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
        m_capsState.start(this);
    }
#else
    m_capsState.start(this);
#endif
    show();
#ifdef PP_NATIVE_DESKTOP
    raise();
    pp::native::activateOverlay(this);
    requestActivate();
#endif
    requestUpdate();
}

void GridWindow::setFrame(QRect region, QVector<OverlayCell> cells, std::optional<QPoint> target,
                          int depth, QString modeText, Appearance appearance, QVector<OverlayCell> bands, bool practice)
{
    m_practice = practice;
    m_region = region;
    m_cells = std::move(cells);
    m_bands = std::move(bands);
    m_target = target;
    m_depth = depth;
    m_mode = std::move(modeText);
    m_appearance = appearance;
    if (m_engaged) {
        requestUpdate();
    }
}

void GridWindow::stopTrackingCaps()
{
    m_trackCaps = false;
}

void GridWindow::trackCaps()
{
#ifndef PP_NATIVE_DESKTOP
    if (m_engaged && !m_trackCaps && QGuiApplication::platformName().startsWith(QStringLiteral("wayland"))) {
        m_trackCaps = true;
        m_capsState.start(this);
    }
#else
    if (m_engaged) m_trackCaps = true;
#endif
}

void GridWindow::dismiss()
{
    if (!m_engaged) {
        return;
    }
    m_engaged = false;
    m_hadFocus = false;
    stopTrackingCaps();
#ifndef PP_NATIVE_DESKTOP
    if (QGuiApplication::platformName().startsWith(QStringLiteral("wayland"))) {
        LayerShellQt::Window::get(this)->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
    }
#else
    m_capsState.stop();
#endif
    hide();
    m_backing.reset();
#ifdef Q_OS_WIN
    // A hidden layered HWND can keep stale activation state on re-entry.
    // Recreate this small native surface next time. The QWindow survives.
    destroy();
#endif
    m_cells = {};
    m_bands = {};
    m_target.reset();
    m_mode.clear();
}

bool GridWindow::engaged() const
{
    return m_engaged;
}

std::optional<bool> GridWindow::capsLock() const
{
    return m_engaged && m_trackCaps ? m_capsState.value() : std::nullopt;
}

bool GridWindow::event(QEvent *event)
{
    if (event->type() == QEvent::UpdateRequest) {
        render();
        return true;
    }
    if (m_engaged && event->type() == QEvent::ShortcutOverride) {
        event->accept();
        return true;
    }
    return QWindow::event(event);
}

void GridWindow::exposeEvent(QExposeEvent *)
{
    render();
}

void GridWindow::resizeEvent(QResizeEvent *)
{
    if (m_engaged) {
        requestUpdate();
    }
}

void GridWindow::focusInEvent(QFocusEvent *event)
{
    QWindow::focusInEvent(event);
    if (m_engaged) {
        m_hadFocus = true;
        if (m_trackCaps) emit capsLockChanged();
    }
}

void GridWindow::focusOutEvent(QFocusEvent *event)
{
    QWindow::focusOutEvent(event);
    if (m_hadFocus) {
        loseFocus();
    }
}

void GridWindow::closeEvent(QCloseEvent *event)
{
    loseFocus();
    event->accept();
}

void GridWindow::keyPressEvent(QKeyEvent *event)
{
    if (m_engaged) {
        event->accept();
        emit keyInput(event);
    }
}

void GridWindow::keyReleaseEvent(QKeyEvent *event)
{
    if (m_engaged) {
        event->accept();
        emit keyInput(event);
    }
}

void GridWindow::loseFocus()
{
    if (m_engaged) {
        dismiss();
        emit focusLost();
    }
}

void GridWindow::render()
{
    if (!m_engaged || !isExposed() || size().isEmpty()) {
        return;
    }
    if (m_backing->size() != size()) {
        m_backing->resize(size());
    }
    const QRegion region(QRect(QPoint(), size()));
    m_backing->beginPaint(region);
    {
        QPainter painter(m_backing->paintDevice());
        paint(painter);
    }
    m_backing->endPaint();
    m_backing->flush(region);
    if (!m_painted) {
        m_painted = true;
        emit firstFramePresented();
    }
}

void GridWindow::paint(QPainter &painter) const
{
    const QRect bounds(QPoint(), size());
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(bounds, Qt::transparent);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF region = m_region.translated(-m_origin);
    const bool freeMode = m_appearance == Appearance::Free;
    const bool hintMode = m_appearance == Appearance::Hints;
    const auto accent = pp::accentColor(options_.accent, true);
    const bool homeGrid = m_appearance == Appearance::HomeGrid;
    const bool homeFine = m_appearance == Appearance::HomePoint;
    const bool glassGrid = m_appearance == Appearance::Classic && m_depth == 1;
    const bool fineGrid = homeFine || (m_appearance == Appearance::Classic && m_depth == 2);
    const auto hint = homeFine ? HintMap::HomePoint : fineGrid ? HintMap::ClassicPoint : HintMap::Glass;
    QRectF referenceMap;
    QRegion hintBadges;
    bool targetMarked = false;
    if (hintMode) {
        hintBadges = drawHints(painter, bounds, m_cells, m_origin);
    } else if (homeGrid) {
        drawHomeGrid(painter, bounds, region, m_cells, m_bands, m_origin, m_depth, m_practice, options_);
    } else if (!freeMode && !region.isEmpty()) {
        if (glassGrid || fineGrid) {
            painter.save();
            painter.setClipRegion(QRegion(bounds).subtracted(QRegion(region.toAlignedRect())));
            painter.fillRect(bounds, QColor(7, 14, 23, homeFine ? 50 : glassGrid ? 48 : 92));
            painter.restore();
        } else {
            painter.fillRect(bounds, QColor(7, 14, 23, m_depth > 0 ? 104 : 42));
        }
        if (m_depth > 0 && !glassGrid) {
            painter.setPen(QPen(fineGrid ? QColor(160, 225, 215, 185) : accent, fineGrid ? 1.15 : 2));
            painter.setBrush(fineGrid ? QBrush(Qt::NoBrush) : QBrush(QColor(125, 230, 215, 25)));
            painter.drawRect(fineGrid ? region.adjusted(.5, .5, -.5, -.5) : region);
        }

        auto drawMap = [&](const QRectF &mapBounds) {
            const QPointF target = m_target ? QPointF(*m_target - m_origin) : QPointF();
            const bool projected = mapBounds != region;
            for (const auto &cell : m_cells) {
                const auto mapped = projectCell(cell.rect.translated(-m_origin), region, mapBounds);
                painter.setPen(QPen(cellLine, 1));
                painter.setBrush(Qt::NoBrush);
                painter.drawRect(mapped);
                targetMarked |= drawKey(painter, mapped, cell.label, m_target && !projected ? &target : nullptr);
            }
            if (m_trackCaps) {
                painter.setPen(QPen(accent, 1));
                painter.drawLine(QPointF(mapBounds.center().x(), mapBounds.top()),
                                 QPointF(mapBounds.center().x(), mapBounds.bottom()));
            }
        };
        bool needsReference = fineGrid;
        if (glassGrid) {
            needsReference = !drawGlassGrid(painter, region, m_cells, m_origin);
        } else if (fineGrid) {
            targetMarked = drawPointGrid(painter, region, m_cells, m_origin, m_target, hint);
        } else {
            drawMap(region);
        }
        if (needsReference) {
            referenceMap = placeReference(bounds, region, mapSize(hint));
            if (!referenceMap.isEmpty()) drawReference(painter, referenceMap, region, m_cells, m_target, hint);
        }

        // At deep zoom, a projected hint map keeps the tiny real subdivisions
        // legible without moving their target coordinates.
        if (m_trackCaps && m_depth > 0 && !m_cells.isEmpty()) {
            const auto tiny = std::find_if(m_cells.begin(), m_cells.end(), [](const OverlayCell &cell) {
                return cell.rect.width() < 27 || cell.rect.height() < 23;
            });
            if (tiny != m_cells.end() && bounds.width() >= 440 && bounds.height() >= 250) {
                constexpr qreal mapWidth = 392;
                constexpr qreal mapHeight = 116;
                const qreal x = region.center().x() < bounds.width() / 2.0 ? bounds.width() - mapWidth - 34 : 34;
                const qreal y = region.center().y() < bounds.height() / 2.0 ? bounds.height() - mapHeight - 80 : 34;
                const QRectF map(x, y, mapWidth, mapHeight);
                card(painter, map.adjusted(-8, -8, 8, 8), panel, QColor(255, 255, 255, 65), 10);
                drawMap(map);
            }
        }
    }

    if (m_target && !freeMode && !targetMarked) {
        const QPointF target = *m_target - m_origin;
        const qreal radius = fineGrid ? 3 : 6;
        const qreal inner = radius + 1;
        const qreal outer = fineGrid ? 9 : 14;
        auto crosshair = [&] {
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(target, radius, radius);
            painter.drawLine(target + QPointF(-outer, 0), target + QPointF(-inner, 0));
            painter.drawLine(target + QPointF(inner, 0), target + QPointF(outer, 0));
            painter.drawLine(target + QPointF(0, -outer), target + QPointF(0, -inner));
            painter.drawLine(target + QPointF(0, inner), target + QPointF(0, outer));
        };
        painter.setPen(QPen(QColor(11, 19, 24), fineGrid ? 3 : 4));
        crosshair();
        painter.setPen(QPen(accent, fineGrid ? 1 : 2));
        crosshair();
    }

    if ((homeGrid && m_depth == 0 && (!m_practice || bounds.height() >= 28 * pp::HomeRowGrid::rows)) || bounds.width() < 72 || bounds.height() < 40) {
        return;
    }
    const bool hintWithoutBadges = hintMode && m_cells.isEmpty();
    QFont font = QGuiApplication::font();
    font.setPixelSize(hintWithoutBadges ? 18 : freeMode ? 13 : 15);
    if (hintWithoutBadges) font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    QString status = (pp::persian ? QStringLiteral("\u200f") : QStringLiteral("\u200e")) + m_mode;
    if (m_trackCaps) {
        const auto caps = capsLock();
        const QString capsStatus = !caps ? pp::text("Caps Lock unknown", "وضعیت \u2066Caps Lock\u2069 نامشخص")
            : *caps ? pp::text("Caps Lock on", "\u2066Caps Lock\u2069 روشن") : pp::text("Caps Lock off", "\u2066Caps Lock\u2069 خاموش");
        if (!m_mode.isEmpty()) {
            status += QStringLiteral("   ·   ");
        }
        status += capsStatus;
        status += pp::text("   ·   Enter to confirm", "   ·   \u2066Enter\u2069 تأیید");
    }
    status += pp::text("   ·   Esc to exit", "   ·   \u2066Esc\u2069 خروج");
    const QFontMetrics metrics(font);
    const int statusWidth = std::min(bounds.width() - 24, metrics.horizontalAdvance(status) + (hintWithoutBadges ? 44 : 30));
    const int statusHeight = hintWithoutBadges ? 44 : 33;
    const auto top = hintWithoutBadges ? (bounds.height() - statusHeight) / 2.0 : bounds.height() - 47.0;
    QRectF pill((bounds.width() - statusWidth) / 2.0, top, statusWidth, statusHeight);
    if (homeGrid || glassGrid || fineGrid || hintMode) {
        const auto targetArea = region.adjusted(-8, -8, 8, 8);
        const auto mapArea = referenceMap.isEmpty() ? QRectF{} : referenceMap.adjusted(-8, -8, 8, 8);
        const auto fits = [&](const QRectF &candidate) {
            return QRectF(bounds).contains(candidate) && !candidate.intersects(targetArea)
                && !candidate.intersects(mapArea) && !hintBadges.intersects(candidate.toAlignedRect());
        };
        const std::array candidates{
            pill, pill.translated(0, 14 - pill.top()),
            QRectF(12, pill.top(), pill.width(), pill.height()),
            QRectF(bounds.width() - pill.width() - 12, pill.top(), pill.width(), pill.height()),
            QRectF(12, 14, pill.width(), pill.height()),
            QRectF(bounds.width() - pill.width() - 12, 14, pill.width(), pill.height()),
        };
        const auto placement = std::find_if(candidates.begin(), candidates.end(), fits);
        if (placement == candidates.end()) return;
        pill = *placement;
    }
    card(painter, pill, panel, freeMode || hintWithoutBadges ? QColor(137, 228, 217, 105) : QColor(255, 255, 255, 50), 9);
    painter.setPen(mainText);
    painter.drawText(pill.adjusted(10, 0, -10, 0), Qt::AlignCenter | Qt::TextSingleLine,
                     metrics.elidedText(status, Qt::ElideMiddle, statusWidth - 20));
}
