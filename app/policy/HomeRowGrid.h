#pragma once

#include "Selection.h"

namespace pp {

class HomeRowGrid {
public:
    enum class Result { Ignored, Filtered, Located, Confirm };
    static constexpr int columns = 45;
    static constexpr int rows = 23;
    static constexpr quint32 isoScan = 94;

    static bool supports(QRect bounds);
    void reset(QRect bounds = {});
    Result type(quint32 scan);
    bool back();
    bool nudge(QPoint delta);

    int depth() const;
    QRect region() const;
    QVector<Cell> cells() const;
    QVector<Cell> bands() const;
    QString prefix() const;
    // Valid physical choices at the current step, also used by the trainer.
    QVector<Cell> choices() const;
    static const QVector<Cell> &pointDiagram();
    static quint32 pointScan(quint32 scan);
    static int pointDigit(int index);
    std::optional<QPoint> target() const { return target_; }

private:
    QRect bounds_;
    int band_ = -1;
    int row_ = -1;
    int slot_ = -1;
    std::optional<QPoint> target_;
};

} // namespace pp
