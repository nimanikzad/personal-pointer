#pragma once

#include "kde/KWinSnapshot.h"

#include <QDBusObjectPath>
#include <QThreadPool>

#include <atomic>
#include <memory>

namespace pp {

struct AccessibleRef {
    QString service;
    QDBusObjectPath path;
    bool valid() const;
    bool operator==(const AccessibleRef &) const = default;
};

struct HintTarget {
    AccessibleRef node, root;
    QString window;
    uint pid = 0;
    uint role = 0;
    QRect local, rootExtent;
    QRectF client;
    double units = 1;
    QRect visible;
    QPoint point;
};

struct HintResult {
    enum class State { Ready, NoWindow, AccessibilityUnavailable };
    State state;
    std::optional<ScreenGeometry> screen;
    QVector<HintTarget> targets;
    bool partial = false;
};

class HintSession final : public QObject
{
public:
    HintSession();
    ~HintSession() override;
    void discover(std::function<void(HintResult)> callback);
    void confirm(ScreenGeometry scene, HintTarget target, std::function<void(bool)> callback);
    void cancel();

private:
    std::shared_ptr<std::atomic_bool> startRequest();
    KWinSnapshot compositor_;
    QThreadPool pool_;
    std::shared_ptr<std::atomic_bool> cancelled_;
};

} // namespace pp
