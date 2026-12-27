#include "ui/PhysicalKey.h"
#include "MotionPad.h"
#include "ui/Appearance.h"
#include "ui/Language.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <algorithm>
#include <cmath>

namespace
{
constexpr int numTargets = 3;
constexpr int precision = 38;
}

MotionPad::MotionPad(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setObjectName("motionPad");
    setAccessibleName(pp::text("Movement practice. Move with arrows or I J K L. Enter restarts.",
        "تمرین حرکت با فلش‌ها یا ⁦I J K L⁩. با Enter دوباره شروع کن."));
    setFixedHeight(157);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QChronoTimer::timeout, this, [this] {
        const auto seconds = std::chrono::duration<double>(clock_.durationElapsed()).count();
        clock_.restart();
        advance(seconds);
    });
    reset();
}

void MotionPad::setOptions(const pp::Preferences &options)
{
    options_ = options;
    update();
}

void MotionPad::stop()
{
    timer_.stop();
    held_.clear();
    motion_ = {};
}

void MotionPad::reset()
{
    stop();
    reached_ = 0;
    cursor_ = { width() * .50, height() * .50 };
    update();
}

void MotionPad::resizeEvent(QResizeEvent *)
{
    reset();
}
void MotionPad::hideEvent(QHideEvent *e)
{
    stop();
    QWidget::hideEvent(e);
}
void MotionPad::focusOutEvent(QFocusEvent *e)
{
    stop();
    QWidget::focusOutEvent(e);
}
void MotionPad::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) setFocus(Qt::MouseFocusReason);
}

void MotionPad::keyPressEvent(QKeyEvent *e)
{
    keyChanged(e, true);
}
void MotionPad::keyReleaseEvent(QKeyEvent *e)
{
    keyChanged(e, false);
}

void MotionPad::keyChanged(QKeyEvent *e, bool pressed)
{
    if (e->modifiers().testAnyFlags(Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) {
        stop();
        e->ignore();
        return;
    }
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        if (pressed && !e->isAutoRepeat()) reset();
        return;
    }
    const auto scan = pp::physicalKey(*e);
    if (scan != precision && !pp::movementForScan(scan)) {
        e->ignore();
        return;
    }
    if (e->isAutoRepeat()) return;
    if (pressed)
        held_.insert(scan);
    else
        held_.remove(scan);
    motion_.setDirections(pp::heldDirections(held_), pp::FreeMotion::Clock::now());
    if (!motion_.moving()) {
        timer_.stop();
    } else if (!timer_.isActive()) {
        const double rate = screen() ? screen()->refreshRate() : 60.;
        const double hz = std::isfinite(rate) ? std::clamp(rate, 30., 240.) : 60.;
        timer_.setInterval(std::chrono::round<std::chrono::nanoseconds>(std::chrono::duration<double>(1 / hz)));
        advance(1 / hz);
        clock_.start();
        timer_.start();
    }
}

QPointF MotionPad::target(int i) const
{
    return i == 0 ? QPointF(width() * .22, height() * .32)
        : i == 1  ? QPointF(width() * .72, height() * .68)
                  : QPointF(width() * .86, height() * .32);
}

void MotionPad::advance(double elapsed)
{
    auto next = cursor_
        + motion_.step(elapsed, held_.contains(precision), options_.speed, options_.precisionSpeed, options_.doubleTap);
    next.setX(std::clamp(next.x(), 12., qMax(12., width() - 12.)));
    next.setY(std::clamp(next.y(), 12., height() - 12.));
    if (next == cursor_) return;
    cursor_ = next;
    for (int i = 0; i < numTargets; ++i) {
        if (QLineF(cursor_, target(i)).length() <= 11.) reached_ |= 1 << i;
    }
    update();
}

void MotionPad::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor accent = pp::accentColor(options_.accent, true);
    const QColor base("#101c2e");
    p.setBrush(base);
    p.setPen(QPen(hasFocus() ? accent : QColor("#45566c"), hasFocus() ? 2 : 1));
    p.drawRoundedRect(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5), 12, 12);
    p.setPen(QPen(QColor("#32455d"), 2, Qt::SolidLine, Qt::RoundCap));
    for (int y = height() / 2 % 20 + 10; y < height() - 9; y += 20)
        for (int x = width() / 2 % 20 + 10; x < width() - 8; x += 20)
            p.drawPoint(x, y);
    for (int i = 0; i < numTargets; i++) {
        const auto t = target(i);
        const bool hit = reached_ & (1 << i);
        const auto color = hit ? QColor("#63e5bf") : accent;
        p.setPen(QPen(color, 1.8));
        p.setBrush(pp::tint(color, base, .18));
        p.drawEllipse(t, 12, 12);
        if (hit)
            pp::symbol(pp::Symbol::Check, color).paint(&p, QRect(t.toPoint() - QPoint(8, 8), QSize(16, 16)));
        else {
            p.setBrush(color);
            p.drawEllipse(t, 2, 2);
        }
    }
    p.translate(cursor_);
    p.setBrush(QColor("#f5faff"));
    p.setPen(QPen(base, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPolygon(QPolygonF { { 0, 0 }, { 6, 21 }, { 10, 14 }, { 16, 21 }, { 20, 17 }, { 13, 11 }, { 21, 9 } });
}
