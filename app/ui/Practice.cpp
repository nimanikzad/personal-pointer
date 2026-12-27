#include "ui/PhysicalKey.h"
#include "ui/Practice.h"
#include "policy/HintKeys.h"
#include "ui/Appearance.h"
#include "ui/Language.h"

#include <QAccessible>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <algorithm>

namespace
{
using pp::GridLayout;
using pp::text;
constexpr int columns = pp::HomeRowGrid::columns;
constexpr int rows = pp::HomeRowGrid::rows;
// Exact integer grid units so projecting the first and last cell never loses a pixel.
constexpr QRect scene(0, 0, columns * 100, rows * 100);
const QColor base("#101c2f"), success("#69e3bf");
const QVector<pp::Cell> &addresses()
{
    static const auto cells = [] {
        pp::HomeRowGrid g;
        g.reset(scene);
        return g.cells();
    }();
    return cells;
}
QFont keyFont(int pixels)
{
    auto font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setWeight(QFont::Bold);
    font.setPixelSize(pixels);
    return font;
}
void tile(QPainter &p, QRectF box, qreal r, QColor fill, QColor edge = Qt::transparent, qreal thickness = 1)
{
    p.setPen(edge == Qt::transparent ? QPen(Qt::NoPen) : QPen(edge, thickness));
    p.setBrush(fill);
    p.drawRoundedRect(box, r, r);
}
QRectF project(QRectF unit, QRectF area)
{
    return { area.x() + unit.x() * area.width(), area.y() + unit.y() * area.height(), unit.width() * area.width(),
        unit.height() * area.height() };
}
}

Practice::Practice(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("practice");
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMinimumHeight(300);
    setLayoutDirection(Qt::LeftToRight);
    setMouseTracking(true);
    setAccessibleName(text("Practice the selected grid", "تمرین با شبکه‌ی انتخابی"));
    reset();
}

void Practice::configure(GridLayout layout, const pp::KeyProfile &profile, bool clickOnPoint)
{
    if (layout_ == layout && profile_ == profile && clickOnPoint_ == clickOnPoint) return;
    layout_ = layout;
    profile_ = profile;
    clickOnPoint_ = clickOnPoint;
    keyboard_.setKeyProfile(profile);
    reset();
}

void Practice::reset()
{
    home_.reset(scene);
    classic_.reset(scene);
    keyboard_.reset(scene);
    sequence_.clear();
    complete_ = wrong_ = selectingGoal_ = false;
    hover_ = held_ = down_ = 0;
    refresh();
}

int Practice::progress() const
{
    const int depth = layout_ == GridLayout::HomeRow ? home_.depth()
        : layout_ == GridLayout::Classic             ? int(classic_.depth())
                                                     : int(keyboard_.depth());
    return depth + int(complete_);
}

QString Practice::goal() const
{
    if (layout_ == GridLayout::HomeRow) return addresses().at(goalIndex_).label;
    return layout_ == GridLayout::Classic ? QStringLiteral("FGH") : QStringLiteral("F");
}

bool Practice::canConfirm() const
{
    if (layout_ == GridLayout::HomeRow) return home_.target().has_value();
    return layout_ == GridLayout::Classic ? classic_.target().has_value() : keyboard_.target().has_value();
}

QString Practice::suggestedKey() const
{
    if (complete_ || held_) return {};
    if (layout_ == GridLayout::HomeRow) {
        if (home_.depth() == 3) return sequence_.size() > 3 ? QString {} : QStringLiteral("J");
        if (goal().startsWith(home_.prefix())) return goal().mid(home_.depth(), 1);
        return {};
    }
    return goal().mid(progress(), 1);
}

void Practice::refresh()
{
    if (layout_ == GridLayout::HomeRow)
        keys_ = home_.choices();
    else if (layout_ == GridLayout::Classic)
        keys_ = classic_.cells();
    else
        keys_ = keyboard_.cells().isEmpty() ? QVector<pp::Cell> {} : pp::layoutDiagram(layout_, profile_);
    const bool fine = layout_ == GridLayout::HomeRow && home_.depth() == 3;
    QString message;
    if (complete_)
        message = text("Done! Enter to repeat", "انجام شد! برای تکرار ⁦Enter⁩ رو بزن");
    else if (held_)
        message = text("Release to finish", "کلید رو رها کن");
    else if (wrong_)
        message = text("Use a key shown here", "یکی از کلیدهای روی کادر رو بزن");
    else if (fine)
        message = clickOnPoint_
            ? text("Choose a point or press Enter", "یه نقطه رو بزن یا با ⁦Enter⁩ تأیید کن")
            : text("Choose a point, then Enter", "بعد از انتخاب نقطه ⁦Enter⁩ رو بزن");
    else if (layout_ == GridLayout::Keyboard && !canConfirm())
        message = text("Choose a key", "یه کلید رو انتخاب کن");
    else if (layout_ == GridLayout::Keyboard && keys_.isEmpty())
        message = text("Press Enter to finish", "برای تأیید ⁦Enter⁩ رو بزن");
    else if (layout_ == GridLayout::Keyboard && canConfirm())
        message = text("Zoom again or press Enter", "دوباره انتخاب کن یا ⁦Enter⁩ رو بزن");
    else if (layout_ == GridLayout::Classic)
        message = text("Step %1 of 3", "مرحله‌ی %1 از 3").arg(progress() + 1);
    else if (home_.depth() == 0)
        message = text("Choose a band", "نوار رو انتخاب کن");
    else if (home_.depth() == 1)
        message = text("Choose a row", "ردیف رو انتخاب کن");
    else
        message = text("Choose a column", "ستون رو انتخاب کن");
    const auto hint = suggestedKey();
    if (!hint.isEmpty() && !wrong_) message += QStringLiteral("   ·   ⁦%1⁩").arg(hint);
    if (message != accessibleDescription()) {
        setAccessibleDescription(message);
        QAccessibleEvent event(this, QAccessible::DescriptionChanged);
        QAccessible::updateAccessibility(&event);
    }
    update();
}

void Practice::back()
{
    if (complete_) {
        reset();
        return;
    }
    if (layout_ == GridLayout::HomeRow) {
        home_.back();
        sequence_ = home_.prefix();
    } else {
        const bool changed = layout_ == GridLayout::Classic ? classic_.back() : keyboard_.back();
        if (changed) sequence_.chop(1);
    }
    wrong_ = false;
    refresh();
}

void Practice::acceptKey(quint32 scan, Qt::KeyboardModifiers mods)
{
    if (complete_ || held_) return;
    const bool fine = layout_ == GridLayout::HomeRow && home_.depth() == 3;
    const auto mapped = fine ? pp::HomeRowGrid::pointScan(scan) : scan;
    const auto it = std::find_if(keys_.cbegin(), keys_.cend(), [mapped](const auto &c) { return c.scan == mapped; });
    wrong_ = it == keys_.cend();
    if (!wrong_) {
        if (layout_ == GridLayout::HomeRow) {
            const auto result = home_.type(scan);
            sequence_ = home_.prefix();
            if (result == pp::HomeRowGrid::Result::Confirm) {
                sequence_ += it->label;
                if (clickOnPoint_ || mods.testAnyFlags(Qt::ShiftModifier | Qt::AltModifier)) held_ = scan;
            }
        } else if (layout_ == GridLayout::Classic) {
            if (classic_.type(scan) == pp::ClassicGrid::Result::Confirm) held_ = scan;
            sequence_ += it->label.toUpper();
        } else if (keyboard_.select(scan))
            sequence_ += it->label;
    }
    hover_ = 0;
    refresh();
}

void Practice::releaseKey(quint32 scan)
{
    if (!held_ || held_ != scan) return;
    held_ = 0;
    complete_ = true;
    refresh();
}

void Practice::keyPressEvent(QKeyEvent *event)
{
    if (event->modifiers().testAnyFlags(Qt::ControlModifier | Qt::MetaModifier) || event->key() == Qt::Key_Escape)
        return QWidget::keyPressEvent(event);
    if (down_) return;
    const auto key = event->key();
    if (layout_ == GridLayout::HomeRow && !complete_ && home_.target() && !pp::hintDigit(pp::physicalKey(*event))) {
        QPoint delta;
        const int step = event->modifiers().testFlag(Qt::ShiftModifier) ? 8 : 1;
        if (key == Qt::Key_Left) delta.setX(-step);
        if (key == Qt::Key_Right) delta.setX(step);
        if (key == Qt::Key_Up) delta.setY(-step);
        if (key == Qt::Key_Down) delta.setY(step);
        if (home_.nudge(delta)) {
            wrong_ = false;
            refresh();
            return;
        }
    }
    if (event->isAutoRepeat() || held_) return;
    if (key == Qt::Key_Shift || key == Qt::Key_Alt) return;
    if (key == Qt::Key_Backspace) {
        back();
        return;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) {
        if (complete_)
            reset();
        else if (canConfirm()) {
            held_ = pp::physicalKey(*event) ? pp::physicalKey(*event) : quint32(key);
            refresh();
        }
        return;
    }
    if (event->modifiers().testFlag(Qt::AltModifier) && !canConfirm()) return;
    acceptKey(pp::physicalKey(*event), event->modifiers());
}

void Practice::keyReleaseEvent(QKeyEvent *event)
{
    if (!event->isAutoRepeat() && !down_)
        releaseKey(pp::physicalKey(*event) ? pp::physicalKey(*event) : quint32(event->key()));
}

void Practice::focusOutEvent(QFocusEvent *event)
{
    if (held_ || down_) reset();
    selectingGoal_ = false;
    QWidget::focusOutEvent(event);
}

QRectF Practice::keyArea() const
{
    const bool compact = width() < 510;
    const double margin = compact ? 12 : 24;
    const qreal bottom = height() - (compact ? 67 : 60);
    if (layout_ != GridLayout::HomeRow) return { margin, margin, width() - 2 * margin, bottom - margin };
    // Reserve a stable area for the three rows so the target never jumps
    // vertically between a single row of keys and a three-row diagram.
    const qreal reserved = std::clamp((bottom - 16) * .42, 84., 172.);
    const bool isMatrix = home_.depth() == 1 || home_.depth() == 3;
    const qreal h = isMatrix ? reserved : std::clamp(reserved * .56, 46., 88.);
    const qreal w = home_.depth() == 3 ? qMin(width() - 2 * margin, h * 2.45) : width() - 2 * margin;
    return { (width() - w) / 2, bottom - (reserved + h) / 2, w, h };
}

QRectF Practice::mapRect() const
{
    if (layout_ != GridLayout::HomeRow) return {};
    const int inset = width() < 510 ? 12 : 24;
    const int y = height() < 350 ? 33 : 49;
    const qreal bottom = height() - (width() < 510 ? 67 : 60);
    const qreal reserved = std::clamp((bottom - 16) * .42, 84., 172.);
    return { qreal(inset), qreal(y), qreal(width() - 2 * inset), bottom - reserved - y - (height() < 350 ? 9 : 18) };
}

QRectF Practice::keyRect(const pp::Cell &cell) const
{
    const double gap = width() < 510 ? 1.6 : 3.;
    return project(cell.schematic, keyArea()).adjusted(gap, gap, -gap, -gap);
}

QRectF Practice::keyRect(quint32 scan) const
{
    for (const auto &c : keys_)
        if (c.scan == scan) return keyRect(c);
    return {};
}

quint32 Practice::hit(QPointF pos) const
{
    for (const auto &c : keys_)
        if (keyRect(c).contains(pos)) return c.scan;
    return 0;
}

void Practice::mouseMoveEvent(QMouseEvent *event)
{
    const auto pos = event->position();
    const auto scan = hit(pos);
    setCursor(mapRect().contains(pos) ? Qt::CrossCursor : scan ? Qt::PointingHandCursor : Qt::ArrowCursor);
    if (scan == hover_) return;
    hover_ = scan;
    update();
}

void Practice::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || held_) return;
    setFocus(Qt::MouseFocusReason);
    selectingGoal_ = mapRect().contains(event->position());
    down_ = hit(event->position());
    update();
}

void Practice::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) return;
    const auto pos = event->position();
    const auto map = mapRect();
    if (selectingGoal_ && map.contains(pos)) {
        const int col = qBound(0, int((pos.x() - map.x()) / map.width() * columns), columns - 1);
        const int row = qBound(0, int((pos.y() - map.y()) / map.height() * rows), rows - 1);
        goalIndex_ = row * columns + col;
        reset();
    } else if (down_ && down_ == hit(pos)) {
        acceptKey(down_, event->modifiers());
        releaseKey(down_);
    }
    selectingGoal_ = false;
    down_ = 0;
    update();
}

void Practice::leaveEvent(QEvent *event)
{
    hover_ = 0;
    update();
    QWidget::leaveEvent(event);
}

void Practice::drawMap(QPainter &p)
{
    const auto map = mapRect();
    const auto bands = home_.bands();
    const auto &goalCell = addresses().at(goalIndex_);
    const auto selected = home_.depth() ? home_.region() : goalCell.rect;
    const int current = home_.depth() ? int(std::find_if(bands.cbegin(), bands.cend(),
                                                [&](const auto &b) { return b.rect.contains(selected.center()); })
                                            - bands.cbegin())
                                      : goalCell.band;
    const auto rectFor = [&](QRect r) {
        return project({ double(r.x()) / scene.width(), double(r.y()) / scene.height(),
                           double(r.width()) / scene.width(), double(r.height()) / scene.height() },
            map);
    };
    const int head = height() < 350 ? 23 : 31;
    const qreal dx = map.width() / columns, dy = map.height() / rows;
    const bool tiny = dy < 5;
    const auto accent = complete_ ? success : accent_;
    for (const auto &b : bands) {
        const auto r = rectFor(b.rect);
        const auto tone = b.band == current ? accent : QColor(b.band < 3 ? "#85ade5" : "#76d3c4");
        const auto active = b.band == current;
        tile(p, r.adjusted(.7, -head, -.7, 0), 5, pp::tint(tone, base, active ? .14 : .045),
            pp::tint(tone, base, active ? .86 : .28));
        p.setPen(active ? accent : QColor("#bfcee0"));
        p.setFont(keyFont(height() < 350 ? 13 : 16));
        p.drawText(QRectF(r.left(), map.top() - head, r.width(), head), Qt::AlignCenter, b.label);
    }
    const auto region = rectFor(selected);
    if (home_.depth() == 2) {
        p.fillRect(region, pp::tint(accent, base, .46));
        p.setPen(QPen(accent, 1));
        p.drawLine(region.topLeft(), region.topRight());
        p.drawLine(region.bottomLeft(), region.bottomRight());
    }
    // Show what the key under the pointer would select before a mouse press.
    if (hover_ && !complete_ && !held_ && home_.depth() < 3) {
        auto preview = home_;
        if (preview.type(hover_) != pp::HomeRowGrid::Result::Ignored)
            p.fillRect(rectFor(preview.region()), QColor(accent.red(), accent.green(), accent.blue(), 76));
    }
    // Every dot, hit target and address uses the same 45 by 23 coordinates.
    p.setPen(Qt::NoPen);
    for (const auto &cell : addresses()) {
        const auto box = rectFor(cell.rect);
        const bool lit = cell.band == current && (home_.depth() < 2 || selected.contains(cell.rect));
        p.setBrush(pp::tint(accent, base, lit ? .78 : .25));
        const auto radius = qMin(tiny ? .9 : 1.7, dy * .23);
        p.drawEllipse(box.center(), radius, radius);
    }
    if (home_.depth() < 3 && !goal().startsWith(home_.prefix())) return;
    const auto mark = rectFor(home_.depth() == 3 ? home_.region() : goalCell.rect);
    const auto line = qMin(1.6, dy * .26);
    const auto inset = line / 2 + qMin(.75, dy * .065);
    const auto marker = mark.adjusted(inset, inset, -inset, -inset);
    // Keep the entire highlight inside its cell, even for the very last column of a band.
    tile(p, marker, qMin(2., dy * .18), accent, Qt::white, line);
    if (dy >= 7) {
        p.setPen(Qt::NoPen);
        p.setBrush(base);
        const auto center = home_.target() ? rectFor(QRect(*home_.target(), QSize(1, 1))).center() : mark.center();
        const auto radius = qMin(dx * .14, dy * .18);
        p.drawEllipse(center, radius, radius);
    }
}

void Practice::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    p.setLayoutDirection(Qt::LeftToRight);
    const bool compact = width() < 510;
    const auto accent = complete_ ? success : accent_;
    tile(p, QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5), 16, base, hasFocus() ? accent : QColor("#314159"),
        hasFocus() ? 2 : 1);
    const bool fine = layout_ == GridLayout::HomeRow && home_.depth() == 3;
    if (layout_ == GridLayout::HomeRow) drawMap(p);
    const auto next = suggestedKey();
    const auto fineCells = fine ? home_.cells() : QVector<pp::Cell> {};
    for (int i = 0; i < keys_.size(); ++i) {
        const auto &cell = keys_[i];
        const auto box = keyRect(cell);
        if (box.isEmpty()) continue;
        const bool selected = fine && fineCells.at(i).rect.contains(*home_.target());
        const bool suggested = !complete_ && !held_ && cell.label.toUpper() == next;
        const bool pressed
            = down_ == cell.scan || (held_ && (fine ? pp::HomeRowGrid::pointScan(held_) : held_) == cell.scan);
        const auto fill = suggested ? accent
            : pressed               ? success
            : hover_ == cell.scan   ? QColor("#405875")
            : fine                  ? pp::pointTone(i)
                                    : QColor("#223550");
        const auto border = selected ? Qt::white : suggested ? accent.lighter(115) : QColor("#435a76");
        const auto key = box.adjusted(0, pressed ? 1.5 : 0, 0, -1.5);
        tile(p, box, 6, fill.darker(143));
        tile(p, key, 6, fill, border, selected ? 2 : 1);
        const auto ink = suggested || pressed ? QColor("#09182c") : QColor("#e4efff");
        p.setPen(ink);
        const int px = qBound(7, int(std::min(key.width() / (cell.label.size() * .7 + .3), key.height() * .56)), 24);
        p.setFont(keyFont(px));
        p.drawText(key, Qt::AlignCenter, cell.label);
        if (fine) {
            if (selected) {
                const auto &r = fineCells.at(i).rect;
                const auto pos = *home_.target() - r.topLeft();
                const auto area = key.adjusted(5, 4, -5, -4);
                const QPointF dot(area.left() + area.width() * (pos.x() + .5) / r.width(),
                    area.top() + area.height() * (pos.y() + .5) / r.height());
                if (key.height() > 35 && (dot - key.center()).manhattanLength() > 15) {
                    p.setBrush(ink);
                    p.setPen(Qt::NoPen);
                    p.drawEllipse(dot, 2.5, 2.5);
                }
            }
            p.setFont(keyFont(key.height() < 29 ? 9 : compact ? 11 : 14));
            p.setPen(ink);
            p.drawText(key.adjusted(0, 2, -7, 0), Qt::AlignTop | Qt::AlignRight | Qt::AlignAbsolute,
                QString::number(pp::HomeRowGrid::pointDigit(i)));
        }
    }
    const auto footer = rect().adjusted(compact ? 12 : 26, height() - (compact ? 65 : 53), compact ? -12 : -26, -6);
    auto display = sequence_;
    if (display.isEmpty())
        display = goal();
    else if (layout_ == GridLayout::HomeRow && goal().startsWith(sequence_))
        display = goal();
    const auto count = display.size();
    const int step = compact ? 25 : 31;
    const auto start = compact ? (width() - step * count) / 2 : footer.left();
    for (int i = 0; i < count; ++i) {
        const auto color = i < sequence_.size() ? success : i == sequence_.size() ? accent : QColor("#b4c7df");
        const QRectF box(start + i * step, footer.top() + (compact ? 2 : 9), step - 4, step - 4);
        tile(p, box, 5, pp::tint(color, base, .16), i == sequence_.size() ? color : Qt::transparent);
        p.setFont(keyFont(compact ? 13 : 15));
        p.setPen(color);
        p.drawText(box, Qt::AlignCenter, QString(display[i]));
    }
    const auto status = compact ? footer.adjusted(0, 26, 0, 0) : footer.adjusted(step * count + 14, 0, 0, 0);
    p.setLayoutDirection(pp::direction());
    p.setFont(font());
    p.setPen(wrong_ ? QColor("#ffc38f") : complete_ ? success : QColor("#e4edfe"));
    p.drawText(status, (compact ? Qt::AlignHCenter : Qt::AlignRight) | Qt::AlignAbsolute | Qt::AlignVCenter,
        fontMetrics().elidedText(accessibleDescription(), Qt::ElideRight, status.width()));
}
