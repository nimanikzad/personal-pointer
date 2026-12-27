#pragma once

#include "policy/ClassicGrid.h"
#include "policy/HomeRowGrid.h"

#include <QColor>
#include <QWidget>

// Uses the production selection models, without a pointer session or activation shortcuts.
class Practice final : public QWidget
{
    Q_OBJECT
public:
    explicit Practice(QWidget *parent);
    void configure(pp::GridLayout layout, const pp::KeyProfile &profile, bool clickOnPoint);
    int progress() const;
    void reset();
    void setAccent(const QColor &accent)
    {
        accent_ = accent;
        update();
    }
    QRectF keyRect(quint32 scan) const;
    QRectF mapRect() const;
    QString goal() const;
    bool completed() const { return complete_; }
    qsizetype keyCount() const { return keys_.size(); }

protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QRectF keyRect(const pp::Cell &cell) const;
    QRectF keyArea() const;
    quint32 hit(QPointF point) const;
    void acceptKey(quint32 scan, Qt::KeyboardModifiers mods = {});
    void releaseKey(quint32 scan);
    void refresh();
    void drawMap(QPainter &p);
    bool canConfirm() const;
    void back();
    QString suggestedKey() const;
    pp::GridLayout layout_ = pp::GridLayout::HomeRow;
    pp::KeyProfile profile_ = pp::KeyProfile::defaults();
    pp::HomeRowGrid home_;
    pp::ClassicGrid classic_;
    pp::Selection keyboard_;
    QVector<pp::Cell> keys_;
    QColor accent_ { "#85baff" };
    QString sequence_;
    int goalIndex_ = 11 * pp::HomeRowGrid::columns + 22;
    quint32 hover_ = 0, down_ = 0, held_ = 0;
    bool clickOnPoint_ = true, wrong_ = false, complete_ = false, selectingGoal_ = false;
};
