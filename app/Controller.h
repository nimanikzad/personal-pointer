#pragma once

#ifndef PP_NATIVE_DESKTOP
#include "kde/GlobalShortcut.h"
#include "kde/HintSession.h"
#include "kde/PointerSession.h"
#else
#include "native/Desktop.h"
#endif
#include "policy/ClassicGrid.h"
#include "policy/HomeRowGrid.h"
#include "policy/HintKeys.h"
#include "policy/Interaction.h"
#include "ui/GridWindow.h"
#include "ui/SettingsWindow.h"

#include <QChronoTimer>
#include <QElapsedTimer>
#include <QMenu>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QSystemTrayIcon>
#include <QTimer>

class QScreen;
struct wl_callback;

class Controller final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "local.nima.PersonalPointer")

public:
    explicit Controller(bool shortcuts, pp::Desktop desktop = pp::Desktop::KDE);
    ~Controller() override;
    void requestPointerAccess();
    void restorePointerAccess();

public slots:
    Q_SCRIPTABLE void ShowSettings();
    Q_SCRIPTABLE void OpenGrid();
    Q_SCRIPTABLE void FreeMove();
    Q_SCRIPTABLE void Preview();
    Q_SCRIPTABLE void PreviewHints();
    Q_SCRIPTABLE void Quit();
    Q_SCRIPTABLE QString State() const;

private:
    enum class Mode { Idle, Grid, Free, Hints };
    using Action = PointerSession::Action;

    void setUpTray();
    void setControlEnabled(bool enabled);
    void updateTrayStatus();
    void updateShortcutStatus();
    void begin(Mode mode, bool preview);
    void beginGrid();
    void beginFree();
    void beginHints();
    pp::GridLayout gridLayout() const { return mode_ == Mode::Grid ? activeGridLayout_ : layout_; }
    bool homeLayout() const { return gridLayout() == pp::GridLayout::HomeRow; }
    bool keyboardLayout() const { return gridLayout() == pp::GridLayout::Keyboard; }
    qsizetype gridDepth() const;
    std::optional<QPoint> gridTarget() const;
    void cancel();
    void cancelPending();
    void clearMode();
    void resetOverlay();
    void receiveKey(QKeyEvent *event);
    void refresh();
    void commit(Action action, bool close);
#ifndef PP_NATIVE_DESKTOP
    void deliver();
#endif
    bool deliverNow(Action action, const QPoint &target, const QRect &region);
    void handleFree(QKeyEvent &event, quint32 scan);
    void handleGrid(QKeyEvent &event, quint32 scan);
    void handlePointGrid(QKeyEvent &event, quint32 scan);
#ifndef PP_NATIVE_DESKTOP
    void handleHints(QKeyEvent &event, quint32 scan);
    void showHints(pp::HintResult result);
#endif
    void configureMotionRate();
    void updateMotion();
    void advanceFree();
    void repeatScroll();
    void report(const QString &message);
    void pointerActionFailed();
#ifndef PP_NATIVE_DESKTOP
    static void syncDone(void *owner, wl_callback *callback, quint32 serial);

    struct HintClick { pp::ScreenGeometry scene; pp::HintTarget target; };
    struct Pending {
        Action action;
        QPoint target;
        QRect geometry;
        QPointer<QScreen> output;
        std::optional<HintClick> hint;
    };
    void deliverAfterDismiss(Pending pending);

#endif
    const pp::Desktop desktop_;
    pp::Preferences preferences_ = pp::Preferences::load();
    GridWindow grid_;
    SettingsWindow settings_;
    PointerSession pointer_;
    GlobalShortcut shortcuts_;
#ifndef PP_NATIVE_DESKTOP
    pp::HintSession hints_;
    pp::HintKeys hintKeys_;
    std::optional<std::pair<quint32, int>> pendingHint_;
    std::optional<pp::HintResult> hintResult_;
#endif
    QMenu trayMenu_;
    QSystemTrayIcon trayIcon_;
    QAction *trayToggle_ = nullptr;
    QAction *trayGrid_ = nullptr;
    QAction *trayFree_ = nullptr;
    QAction *trayHints_ = nullptr;
    pp::Selection selection_;
    pp::ClassicGrid classic_;
    pp::HomeRowGrid home_;
    pp::ReleaseGate keys_;
    QSet<quint32> freeHeld_;
    std::optional<quint32> freeButtonKey_;
    pp::FreeMotion motion_;
    QElapsedTimer freeClock_;
    QChronoTimer freeTimer_;
    QTimer scrollTimer_;
    QElapsedTimer modifierHold_;
    QElapsedTimer niriLocalControlTap_;
    std::optional<quint32> modifierScan_;
    std::optional<std::pair<quint32, Action>> confirm_;
    QPointer<QScreen> screen_;
    QMetaObject::Connection geometryChanged_;
    QTimer idleTimer_;
    QTimer focusTimer_;
#ifndef PP_NATIVE_DESKTOP
    QTimer commitTimer_;
    std::optional<Pending> pending_;
    wl_callback *sync_ = nullptr;
#endif
    Mode mode_ = Mode::Idle;
    const bool shortcutsRequested_;
    bool controlEnabled_ = true;
    bool preview_ = true;
    bool altAlone_ = false;
    bool permissionPending_ = false;
    pp::GridLayout layout_ = pp::GridLayout::HomeRow;
    pp::GridLayout activeGridLayout_ = pp::GridLayout::HomeRow;
    quint64 frames_ = 0;
};
