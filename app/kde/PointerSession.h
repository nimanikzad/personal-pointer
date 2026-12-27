#pragma once

#include "config/Desktop.h"
#include <QDBusMessage>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QVariantMap>
#include <memory>

namespace pp { class NiriPointer; }

class PointerSession final : public QObject
{
    Q_OBJECT

public:
    enum class Action { Left, Right, Middle, Back, Forward, Move, ScrollUp, ScrollDown, ScrollLeft, ScrollRight };
    enum class Grant { Session, Remember };

    explicit PointerSession(QObject *parent = nullptr, pp::Desktop desktop = pp::Desktop::KDE);
    ~PointerSession() override;

    void request(Grant grant = Grant::Session);
    void restore();
    void stop();
    void forget();
    [[nodiscard]] bool remembered() const;
    [[nodiscard]] bool ready() const;

    // The target and rectangle are in the current screen's logical coordinates.
    [[nodiscard]] bool perform(Action action, QPoint logicalGlobal, QRect screenGeometry, int clickCount = 1);
    [[nodiscard]] bool performHere(Action action, int clickCount = 1);
    [[nodiscard]] bool moveRelative(QPointF delta);
    [[nodiscard]] bool pressButton(Action action);
    void releaseButton();

signals:
    void requestStarted();
    void statusChanged(const QString &message);
    void readyChanged(bool ready);

private slots:
    void portalResponse(uint result, const QVariantMap &values, const QDBusMessage &message);
    void portalClosed(const QVariantMap &details, const QDBusMessage &message);
    void onLockChanged(bool locked);

private:
    struct State;
    std::unique_ptr<State> state_;
    std::unique_ptr<pp::NiriPointer> niri_;
    const pp::Desktop desktop_;
};
