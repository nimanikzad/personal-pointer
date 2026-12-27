#pragma once

#include "Selection.h"

namespace pp {

class ClassicGrid {
public:
    enum class Result { Ignored, Narrowed, Confirm };

    void reset(QRect bounds = {});
    Result type(quint32 scan);
    bool back();
    bool nudge(QPoint delta);

    qsizetype depth() const;
    QRect region() const;
    QVector<Cell> cells() const;
    static const QVector<Cell> &keyboardDiagram();
    static const QVector<Cell> &pointDiagram();
    std::optional<QPoint> target() const;

private:
    QRect bounds_;
    std::array<QRect, 2> regions_;
    std::size_t depth_ = 0;
    std::optional<QPoint> target_;
};

} // namespace pp
