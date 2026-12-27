#pragma once

#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QRect>

struct wl_registry;
struct wl_output;
struct zwlr_virtual_pointer_manager_v1;
struct zwlr_virtual_pointer_v1;
class QScreen;

namespace pp {

// The compositor offers no per-application consent dialog for this protocol.
// Only explicit in-app activation creates a pointer. Never persist it.
class NiriPointer final : public QObject
{
    Q_OBJECT
public:
    NiriPointer();
    ~NiriPointer() override;
    bool enable();
    void stop();
    bool ready() const;
    bool moveTo(QPoint position, const QRect &bounds);
    bool moveBy(QPointF delta);
    bool press(quint32 button);
    void release();
    bool scroll(int horizontal, int vertical);

signals:
    void disconnected();

private:
    static void global(void *, wl_registry *, quint32, const char *, quint32);
    static void removed(void *, wl_registry *, quint32);
    void invalidate();
    void frame();

    wl_registry *registry_ = nullptr;
    zwlr_virtual_pointer_manager_v1 *manager_ = nullptr;
    zwlr_virtual_pointer_v1 *pointer_ = nullptr;
    wl_output *monitor_ = nullptr;
    quint32 outputName_ = 0;
    int transform_ = -1;
    quint32 name_ = 0;
    quint32 held_ = 0;
    QPointer<QScreen> output_;
    QRect bounds_;
    QMetaObject::Connection geometry_;
};

} // namespace pp
