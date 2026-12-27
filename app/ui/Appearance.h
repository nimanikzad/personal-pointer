#pragma once
#include "config/Preferences.h"
#include "policy/Selection.h"

#include <QColor>
#include <QIcon>
#include <QWidget>

namespace pp
{
enum class Symbol {
    Pointer,
    Keyboard,
    Tune,
    Palette,
    Globe,
    Pause,
    Play,
    Power,
    Shield,
    Grid,
    Expand,
    Light,
    Dark,
    Screen,
    Reset,
    Arrow,
    Sliders,
    Check,
    Copy,
    Book,
    Search,
    Cross,
    Target,
    Bolt
};
QColor accentColor(int index, bool dark);
QColor tint(const QColor &fg, const QColor &bg, qreal amount);
QIcon symbol(Symbol id, const QColor &ink, const QColor &selected = {});
int labelPixels(qreal width, qreal height, const Preferences &options);
QColor labelBackground(const Preferences &options);
QColor pointTone(int index);
QVector<Cell> layoutDiagram(GridLayout layout, const KeyProfile &profile);

class GridSample final : public QWidget
{
public:
    explicit GridSample(QWidget *parent);
    void setLayoutPreview(GridLayout layout, const KeyProfile &profile);
    GridLayout layoutPreview() const { return layout_; }
    void setOptions(const Preferences &p)
    {
        options_ = p;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    Preferences options_;
    GridLayout layout_ = GridLayout::HomeRow;
    QVector<Cell> diagram_;
};
} // namespace pp
