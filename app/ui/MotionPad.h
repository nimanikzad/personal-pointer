#pragma once

#include "config/Preferences.h"
#include "policy/Interaction.h"

#include <QChronoTimer>
#include <QElapsedTimer>
#include <QWidget>

// A confined practice surface. No pointer session, desktop shortcuts or input injection.
class MotionPad final : public QWidget
{
public:
    explicit MotionPad(QWidget *parent = nullptr);
    void setOptions(const pp::Preferences &options);
    QPointF position() const { return cursor_; }
    bool moving() const { return timer_.isActive(); }
    void reset();

protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void keyReleaseEvent(QKeyEvent *) override;
    void focusOutEvent(QFocusEvent *) override;
    void hideEvent(QHideEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;

private:
    void keyChanged(QKeyEvent *, bool pressed);
    void advance(double elapsed);
    void stop();
    QPointF target(int i) const;
    pp::Preferences options_;
    pp::FreeMotion motion_;
    QSet<quint32> held_;
    QChronoTimer timer_;
    QElapsedTimer clock_;
    QPointF cursor_;
    int reached_ = 0;
};
