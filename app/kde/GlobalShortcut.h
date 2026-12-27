#pragma once

#include "ControlState.h"

#include <QAction>
#include <QObject>

#include <memory>

class GlobalShortcut final : public QObject
{
    Q_OBJECT

public:
    explicit GlobalShortcut(QObject *parent = nullptr);
    void enable(bool control = true, bool shift = true);
    void setFallback(bool needed);
    void setGridKey(Qt::Key key);
    QString status(const QString &gridLabel, bool fallbackOnly) const;
    void suspend();
    bool handlesGrid() const { return gridBound_; }
    bool handlesTap(TapModifier modifier) const;

signals:
    void gridRequested();
    void freeRequested();
    void hintsRequested();

private:
    std::unique_ptr<QAction> grid_, fallback_;
    bool fallbackBound_ = false;
    std::array<bool, 2> requested_{};
    std::unique_ptr<QAction> free_;
    std::unique_ptr<QAction> hints_;
    ModifierState modifiers_;
    std::array<bool, 2> tapBound_{};
    Qt::Key gridKey_ = Qt::Key_unknown;
    bool gridBound_ = false;
};
