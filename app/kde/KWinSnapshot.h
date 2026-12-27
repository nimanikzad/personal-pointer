#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QObject>
#include <QRectF>
#include <QString>
#include <QTimer>
#include <QVector>

#include <functional>
#include <optional>

namespace pp {

struct WindowGeometry {
    QString id;
    uint pid;
    QRectF frame, client;
    bool active, eligible;
};

struct ScreenGeometry {
    QString output, desktop, activity;
    QRect bounds;
    double scale;
    QVector<WindowGeometry> windows; // KWin stacking order, bottom to top.
};

class KWinSnapshot final : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "local.nima.PersonalPointer.HintSnapshot")
public:
    using Callback = std::function<void(std::optional<ScreenGeometry>)>;
    KWinSnapshot();
    ~KWinSnapshot() override;
    void request(Callback callback);
    void cancel();

public slots:
    Q_SCRIPTABLE QString Ticket() const;
    Q_SCRIPTABLE void Publish(const QString &ticket, const QString &snapshot);

private:
    bool fromKWin() const;
    void finish(std::optional<ScreenGeometry> result);
    QDBusConnection bus_;
    QTimer timeout_;
    QString owner_, script_, ticket_;
    Callback callback_;
    bool registered_ = false;
};

} // namespace pp
