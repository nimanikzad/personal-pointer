#pragma once

#include <QPoint>
#include <QRect>
#include <QString>
#include <QVector>

#include <array>
#include <optional>

namespace pp {

enum class GridLayout { HomeRow, Classic, Keyboard };

struct KeyProfile {
    static constexpr std::size_t keyCount = 35;

    // Row order, left half then right half. Values are native Qt/XKB scancodes.
    std::array<quint32, keyCount> scans{};

    static KeyProfile defaults();
    bool isValid() const;
    bool operator==(const KeyProfile &) const = default;
};

struct Cell {
    QString label;
    quint32 scan;
    QRect rect;
    QRectF schematic = {};
    int band = -1;
};

bool supportsPartition(QRect rect);
QVector<Cell> partition(QRect rect, const KeyProfile &profile = KeyProfile::defaults());

class Selection {
public:
    bool setKeyProfile(const KeyProfile &profile);
    void reset(QRect bounds);
    void clear();

    QRect bounds() const;
    QRect region() const;
    QVector<Cell> cells() const;
    qsizetype depth() const;
    std::optional<QPoint> target() const;

    bool select(quint32 scan);
    bool back();
    bool nudge(QPoint delta);

private:
    struct Frame {
        QRect region;
        QPoint target;
    };

    KeyProfile profile_ = KeyProfile::defaults();
    QRect bounds_;
    QVector<Frame> frames_;
};

} // namespace pp
