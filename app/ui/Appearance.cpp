#include "ui/Appearance.h"
#include "policy/ClassicGrid.h"
#include "policy/HomeRowGrid.h"
#include "ui/Language.h"

#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <array>

namespace pp
{

QColor accentColor(int index, bool dark)
{
    static constexpr std::array<QRgb, 5> light { 0x1264cf, 0x007858, 0x7541cd, 0xb4416a, 0x9c520b };
    static constexpr std::array<QRgb, 5> night { 0x85baff, 0x61e2be, 0xb9a2ff, 0xff97bb, 0xffbf79 };
    return QColor::fromRgb((dark ? night : light)[std::clamp(index, 0, 4)]);
}

QColor tint(const QColor &fg, const QColor &bg, qreal amount)
{
    const auto c = [amount](int a, int b) { return qRound(a * amount + b * (1 - amount)); };
    return QColor(c(fg.red(), bg.red()), c(fg.green(), bg.green()), c(fg.blue(), bg.blue()));
}

namespace
{
QPixmap makeIcon(Symbol id, QColor ink)
{
    QPixmap image(72, 72);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.scale(3, 3);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const auto rect
        = [&](double x, double y, double w, double h, double r = 2) { p.drawRoundedRect(QRectF(x, y, w, h), r, r); };
    const auto dot = [&](double x, double y) { p.drawPoint(QPointF(x, y)); };
    const auto line = [&](double x, double y, double x2, double y2) { p.drawLine(QPointF(x, y), QPointF(x2, y2)); };
    const auto path = [&](std::initializer_list<QPointF> points) { p.drawPolyline(QPolygonF(points)); };
    switch (id) {
    case Symbol::Pointer:
        path({ { 4, 3 }, { 20, 10 }, { 13, 12.5 }, { 10, 20 }, { 4, 3 } });
        line(13, 13, 20, 20);
        break;
    case Symbol::Keyboard:
        rect(2, 5, 20, 14, 3);
        for (int i = 0; i < 5; ++i) {
            dot(6 + i * 3, 9);
            dot(6 + i * 3, 12);
        }
        line(9, 15, 15, 15);
        break;
    case Symbol::Tune:
        line(3, 7, 7, 7);
        line(13, 7, 21, 7);
        line(3, 17, 11, 17);
        line(17, 17, 21, 17);
        p.drawEllipse(QPoint(10, 7), 3, 3);
        p.drawEllipse(QPoint(14, 17), 3, 3);
        break;
    case Symbol::Palette: {
        QPainterPath a;
        a.moveTo(12, 2.5);
        a.cubicTo(25, 2.5, 24, 17, 16, 15);
        a.cubicTo(10, 14, 17, 21.5, 11, 21.5);
        a.cubicTo(-1, 21, 0, 2.5, 12, 2.5);
        p.drawPath(a);
        dot(7, 13);
        dot(8, 8);
        dot(12.5, 6.5);
        dot(17, 9);
        break;
    }
    case Symbol::Globe:
        p.drawEllipse(QPoint(12, 12), 9, 9);
        p.drawEllipse(QPoint(12, 12), 4, 9);
        line(3, 12, 21, 12);
        break;
    case Symbol::Pause:
        rect(5, 4, 5, 16, 1.4);
        rect(14, 4, 5, 16, 1.4);
        break;
    case Symbol::Play:
        path({ { 6, 4 }, { 20, 12 }, { 6, 20 }, { 6, 4 } });
        break;
    case Symbol::Power:
        line(12, 2, 12, 11);
        p.drawArc(QRectF(3, 3.5, 18, 18), 130 * 16, 280 * 16);
        break;
    case Symbol::Shield:
        path({ { 12, 2 }, { 20, 5 }, { 20, 12 }, { 18, 17 }, { 12, 22 }, { 6, 17 }, { 4, 12 }, { 4, 5 }, { 12, 2 } });
        path({ { 8.5, 11.5 }, { 11, 14 }, { 15.5, 9.5 } });
        break;
    case Symbol::Grid:
        for (int i : { 3, 13 }) {
            for (int j : { 3, 13 })
                rect(i, j, 8, 8, 2);
        }
        break;
    case Symbol::Expand:
        for (int i = 0; i < 4; ++i) {
            path({ { 3, 9 }, { 3, 3 }, { 9, 3 } });
            p.translate(24, 0);
            p.rotate(90);
        }
        break;
    case Symbol::Light:
        p.drawEllipse(QPoint(12, 12), 4, 4);
        p.translate(12, 12);
        for (int i = 0; i < 8; ++i) {
            line(0, -8, 0, -10);
            p.rotate(45);
        }
        break;
    case Symbol::Dark: {
        QPainterPath moon;
        moon.moveTo(20.5, 14.6);
        moon.cubicTo(17, 25.5, 0, 21.4, 3.5, 9);
        moon.cubicTo(4.5, 5.8, 7, 3.8, 10.4, 3.2);
        moon.cubicTo(6.3, 10.1, 13.4, 18.1, 20.5, 14.6);
        p.drawPath(moon);
        break;
    }
    case Symbol::Screen:
        rect(2, 4, 20, 13, 2.5);
        line(12, 17, 12, 21);
        line(8, 21, 16, 21);
        break;
    case Symbol::Reset:
        path({ { 3, 4 }, { 3, 10 }, { 9, 10 } });
        p.drawArc(QRect(4, 4, 16, 16), 160 * 16, -300 * 16);
        break;
    case Symbol::Arrow:
        line(3, 12, 20, 12);
        path({ { 14, 6 }, { 20, 12 }, { 14, 18 } });
        break;
    case Symbol::Sliders:
        path({ { 3, 17 }, { 3, 11 }, { 8, 5 }, { 16, 5 }, { 21, 11 }, { 21, 17 } });
        line(5, 19, 19, 19);
        line(12, 15, 16, 10);
        p.drawEllipse(QPoint(12, 15), 1, 1);
        break;
    case Symbol::Check:
        path({ { 4, 12 }, { 10, 18 }, { 20, 6 } });
        break;
    case Symbol::Copy:
        rect(8, 8, 13, 13);
        path({ { 16, 5 }, { 16, 3 }, { 3, 3 }, { 3, 16 }, { 5, 16 } });
        break;
    case Symbol::Book:
        rect(4, 3, 16, 18, 2);
        line(8, 4, 8, 20);
        line(12, 9, 16, 9);
        line(12, 13, 15, 13);
        break;
    case Symbol::Search:
        p.drawEllipse(QPoint(10, 10), 7, 7);
        line(15, 15, 21, 21);
        break;
    case Symbol::Cross:
        line(6, 6, 18, 18);
        line(18, 6, 6, 18);
        break;
    case Symbol::Target:
        p.drawEllipse(QPoint(12, 12), 8, 8);
        p.drawEllipse(QPoint(12, 12), 3, 3);
        line(12, 2, 12, 5);
        line(12, 19, 12, 22);
        line(2, 12, 5, 12);
        line(19, 12, 22, 12);
        break;
    case Symbol::Bolt:
        path({ { 14, 2 }, { 4, 14 }, { 11, 14 }, { 10, 22 }, { 20, 10 }, { 13, 10 }, { 14, 2 } });
        break;
    }
    p.end();
    image.setDevicePixelRatio(3);
    return image;
}
}

QIcon symbol(Symbol id, const QColor &ink, const QColor &selected)
{
    QIcon icon(makeIcon(id, ink));
    if (selected.isValid()) icon.addPixmap(makeIcon(id, selected), QIcon::Normal, QIcon::On);
    return icon;
}

int labelPixels(qreal w, qreal h, const Preferences &options)
{
    const auto base = std::clamp(qFloor(std::min(h * .48, w * .33)), 6, 16);
    // Preserve the three-letter address at high scale on small outputs.
    const auto cap = qMax(6, qFloor(std::min(w * .43, h * .56)));
    return std::clamp(qRound(base * options.labelScale / 100.), 6, cap);
}

QColor labelBackground(const Preferences &options)
{
    return QColor(16, 23, 33, qRound(options.labelOpacity * 2.55));
}

QColor pointTone(int index)
{
    // The four sides share a green tint, the corners are blue and the center is teal.
    static constexpr std::array<QRgb, 9> colors { 0x214b81, 0x166344, 0x224f87, 0x176844, 0x165566, 0x186647, 0x234e85,
        0x186647, 0x20487e };
    return QColor::fromRgb(colors.at(std::size_t(index)));
}

QVector<Cell> layoutDiagram(GridLayout layout, const KeyProfile &profile)
{
    if (layout == GridLayout::Classic) return ClassicGrid::keyboardDiagram();
    if (layout != GridLayout::Keyboard) return {};
    const QRect reference(0, 0, 420, 90);
    auto cells = partition(reference, profile);
    for (auto &c : cells)
        c.schematic = QRectF(double(c.rect.left()) / reference.width(), double(c.rect.top()) / reference.height(),
            double(c.rect.width()) / reference.width(), double(c.rect.height()) / reference.height());
    return cells;
}

void GridSample::setLayoutPreview(GridLayout layout, const KeyProfile &profile)
{
    layout_ = layout;
    diagram_ = layoutDiagram(layout, profile);
    setFixedHeight(layout == GridLayout::HomeRow ? 120 : layout == GridLayout::Classic ? 187 : 155);
    setAccessibleName(layout == GridLayout::HomeRow ? text("Six-band preview", "پیش‌نمایش 6 نوار")
            : layout == GridLayout::Classic
            ? text("Classic preview", "پیش‌نمایش کلاسیک")
            : text("Keyboard map preview", "پیش‌نمایش نقشه‌ی کیبورد"));
    update();
}

GridSample::GridSample(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(120);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAccessibleName(
        text("Six-band grid label preview", "پیش‌نمایش برچسب‌های شبکه‌ی 6 نواری"));
}

void GridSample::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setLayoutDirection(Qt::LeftToRight);
    const auto accent = accentColor(options_.accent, true);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(rect()), 12, 12);
    p.setClipPath(clip);
    QLinearGradient backdrop(0, 0, width(), 0);
    backdrop.setColorAt(0, QColor("#142439"));
    backdrop.setColorAt(.5, tint(accent, QColor("#263958"), .35));
    backdrop.setColorAt(1, QColor("#edf4ff"));
    p.fillRect(rect(), backdrop);
    if (layout_ != GridLayout::HomeRow) {
        const auto surface = QColor("#122035");
        p.fillRect(rect(), surface);
        const auto map = QRectF(rect()).adjusted(8, 8, -8, -8);
        auto font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        font.setWeight(QFont::Bold);
        for (const auto &cell : diagram_) {
            const auto &s = cell.schematic;
            const auto box = QRectF(map.x() + s.x() * map.width(), map.y() + s.y() * map.height(),
                s.width() * map.width(), s.height() * map.height())
                                 .adjusted(1.5, 1.5, -1.5, -1.5);
            font.setPixelSize(std::clamp(int(std::min(18., box.width() / (cell.label.size() * .76 + 0.3))), 7, 18));
            p.setFont(font);
            const auto tone = layout_ == GridLayout::Keyboard && s.x() >= .5 ? QColor("#69d6bd") : accent;
            p.setPen(QPen(tint(tone, surface, .49), 1));
            p.setBrush(tint(tone, surface, .15));
            p.drawRoundedRect(box, 5, 5);
            p.setPen(Qt::white);
            p.drawText(box, Qt::AlignCenter, cell.label);
        }
        return;
    }
    const auto cols = std::clamp(width() / 87, 3, 11);
    const qreal w = qreal(width()) / cols, h = height() / 2.;
    auto f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    if (QFontDatabase::families().contains("Noto Sans Mono")) f.setFamily("Noto Sans Mono");
    f.setWeight(QFont::Black);
    f.setPixelSize(labelPixels(w, h, options_));
    p.setFont(f);
    const QFontMetricsF metrics(f);
    pp::HomeRowGrid grid;
    grid.reset({ 0, 0, 3840, 1080 });
    const auto cells = grid.cells();
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < cols; ++x) {
            const QRectF r(x * w, y * h, w, h);
            const auto &cell = cells.at((10 + y) * HomeRowGrid::columns + 22 - cols / 2 + x);
            p.setBrush((x + y) % 2 ? QColor(255, 255, 255, 17) : QColor(4, 14, 28, 10));
            p.setPen(QColor(12, 31, 55, 72));
            p.drawRect(r);
            const bool target = y && x == cols / 2;
            if (target) {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(accent, 2));
                p.drawRect(r.adjusted(1, 1, -1, -1));
            }
            const QSizeF s(metrics.horizontalAdvance(cell.label) + 8, metrics.height() + 3);
            const QRectF badge(r.center() - QPointF(s.width() / 2, s.height() / 2), s);
            p.setBrush(labelBackground(options_));
            p.setPen(QColor(230, 244, 255, 40));
            p.drawRoundedRect(badge, 4, 4);
            p.setPen(Qt::white);
            p.drawText(badge, Qt::AlignCenter, cell.label);
        }
}
} // namespace pp
