#include "ui/PhysicalKey.h"
#include "ui/Language.h"
#include "Controller.h"

#include "config/ProfileStore.h"
#include "policy/HintKeys.h"

#include <QApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QKeyEvent>
#include <QScreen>
#include <QSettings>
#ifndef PP_NATIVE_DESKTOP
#include <QtGui/qguiapplication_platform.h>
#include <wayland-client.h>
#else
#include <QCursor>
#endif
#include <algorithm>
#include <cmath>
#include <utility>

namespace {
constexpr quint32 scanQ = 24, scanW = 25, scanE = 26, scanR = 27;
constexpr quint32 scanA = 38, scanS = 39, scanD = 40, scanF = 41;
constexpr quint32 scanM = 58, scanComma = 59, scanDot = 60, scanSlash = 61;
constexpr quint32 scanIso = 94;
constexpr auto reservedMods = Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;

std::optional<PointerSession::Action> wheelForKey(int key)
{
    if (key == Qt::Key_PageUp) return PointerSession::Action::ScrollUp;
    if (key == Qt::Key_PageDown) return PointerSession::Action::ScrollDown;
    return {};
}

std::optional<PointerSession::Action> freeWheel(quint32 scan)
{
    using Action = PointerSession::Action;
    switch (scan) {
    case scanM: return Action::ScrollUp;
    case scanComma: return Action::ScrollDown;
    case scanDot: return Action::ScrollLeft;
    case scanSlash: return Action::ScrollRight;
    default: return std::nullopt;
    }
}

std::optional<PointerSession::Action> freeButton(int key, quint32 scan)
{
    using Action = PointerSession::Action;
    if (key == Qt::Key_Space) return Action::Left;
    switch (scan) {
    case scanR: return Action::Right;
    case scanE: return Action::Middle;
    case scanQ: return Action::Back;
    case scanW: return Action::Forward;
    default: return std::nullopt;
    }
}
}

Controller::Controller(bool shortcuts, pp::Desktop desktop)
    : desktop_(desktop)
    , settings_(desktop)
    , pointer_(nullptr, desktop)
    , trayIcon_(this)
    , shortcutsRequested_(shortcuts && (desktop == pp::Desktop::KDE || pp::nativeDesktop(desktop)))
    , controlEnabled_(preferences_.enabled)
{
    const auto config = pp::ProfileStore{}.load();
    selection_.setKeyProfile(config.profile);
    settings_.setKeyProfile(config.profile);
    const QSettings preferences;
    const auto previous = preferences.value(QStringLiteral("legacyGrid"), false).toBool()
        ? pp::GridLayout::Keyboard : pp::GridLayout::HomeRow;
    const auto saved = preferences.value(QStringLiteral("gridLayout"), int(previous)).toInt();
    if (saved >= int(pp::GridLayout::HomeRow) && saved <= int(pp::GridLayout::Keyboard))
        layout_ = pp::GridLayout(saved);
    settings_.setGridLayout(layout_);
    grid_.setAppearance(preferences_);
    connect(&settings_, &SettingsWindow::preferencesChanged, this, [this](pp::Preferences p) {
        const bool bindingsChanged = p.controlTap != preferences_.controlTap || p.shiftTap != preferences_.shiftTap;
        preferences_ = p;
        grid_.setAppearance(p);
        if (p.enabled != controlEnabled_) setControlEnabled(p.enabled);
        else if (bindingsChanged && controlEnabled_ && shortcutsRequested_) {
            cancel();
            shortcuts_.suspend();
            shortcuts_.enable(p.controlTap, p.shiftTap);
            updateShortcutStatus();
        }
    });
    connect(&settings_, &SettingsWindow::languageChanged, this, [this] {
        trayMenu_.setLayoutDirection(pp::direction());
        trayMenu_.findChild<QAction *>("pointerTraySettings")->setText(pp::text("Settings", "تنظیمات"));
        trayMenu_.findChild<QAction *>("pointerTrayQuit")->setText(pp::text("Quit Personal Pointer", "خروج از برنامه"));
        updateTrayStatus();
        updateShortcutStatus();
    });

    idleTimer_.setSingleShot(true);
    idleTimer_.setInterval(45000);
    connect(&idleTimer_, &QTimer::timeout, this, &Controller::cancel);
    focusTimer_.setSingleShot(true);
    focusTimer_.setInterval(750);
    connect(&focusTimer_, &QTimer::timeout, this, [this] {
        if (mode_ != Mode::Idle && !grid_.isActive()) {
            cancel();
            report(pp::text("Could not acquire keyboard focus. Try opening the grid again.", "نشانگر نتونست کنترل کیبورد رو بگیره."));
        }
    });
    freeTimer_.setTimerType(Qt::PreciseTimer);
    connect(&freeTimer_, &QChronoTimer::timeout, this, &Controller::advanceFree);
    scrollTimer_.setSingleShot(true);
    connect(&scrollTimer_, &QTimer::timeout, this, &Controller::repeatScroll);
#ifndef PP_NATIVE_DESKTOP
    commitTimer_.setSingleShot(true);
    commitTimer_.setInterval(250);
    connect(&commitTimer_, &QTimer::timeout, this, [this] {
        cancel();
        report(pp::text("Click cancelled because the grid did not close in time.", "کلیک انجام نشد، چون شبکه به‌موقع بسته نشد."));
    });

#endif
    connect(&grid_, &GridWindow::keyInput, this, &Controller::receiveKey);
    connect(&grid_, &GridWindow::focusLost, this, [this] { if (mode_ != Mode::Idle) cancel(); });
    connect(&grid_, &GridWindow::firstFramePresented, this, [this] { ++frames_; });
    connect(&grid_, &GridWindow::capsLockChanged, this, &Controller::refresh);
    connect(&grid_, &GridWindow::gridKeyMappingChanged, this, &Controller::updateShortcutStatus);
    connect(&settings_, &SettingsWindow::startGrid, this, [this] { begin(Mode::Grid, false); });
    connect(&settings_, &SettingsWindow::startFree, this, &Controller::beginFree);
    connect(&settings_, &SettingsWindow::startHints, this, &Controller::beginHints);
    connect(&settings_, &SettingsWindow::startPreview, this, &Controller::Preview);
    connect(&settings_, &SettingsWindow::quitRequested, this, &Controller::Quit);
    connect(&settings_, &SettingsWindow::gridLayoutChanged, this, [this](pp::GridLayout layout) {
        cancel();
        layout_ = layout;
        updateTrayStatus();
    });
    connect(&settings_, &SettingsWindow::keyProfileChanged, this, [this](const pp::KeyProfile &profile) {
        cancel();
        QString error;
        if (!pp::ProfileStore{}.save(profile, &error)) {
            settings_.setKeyProfile(pp::ProfileStore{}.load().profile);
            report(error);
            return;
        }
        selection_.setKeyProfile(profile);
        settings_.setKeyProfile(profile);
        report(pp::text("Key map saved.", "نقشه‌ی کلیدها ذخیره شد."));
    });
    connect(&settings_, &SettingsWindow::requestPermission, this, &Controller::requestPointerAccess);
    connect(&pointer_, &PointerSession::requestStarted, this, [this] {
        permissionPending_ = true;
        updateTrayStatus();
        settings_.setPermission(false, true, controlEnabled_, pointer_.remembered());
    });
    connect(&settings_, &SettingsWindow::stopPermission, this, [this] {
        cancel();
        pointer_.forget();
    });
    connect(&pointer_, &PointerSession::statusChanged, this, &Controller::report);
    connect(&pointer_, &PointerSession::readyChanged, this, [this](bool ready) {
        permissionPending_ = false;
        updateTrayStatus();
        settings_.setPermission(ready && controlEnabled_, false, controlEnabled_, pointer_.remembered());
        if (!ready && !preview_) cancel();
    });
    connect(&shortcuts_, &GlobalShortcut::gridRequested, this, &Controller::beginGrid);
    connect(&shortcuts_, &GlobalShortcut::freeRequested, this, &Controller::beginFree);
#ifndef PP_NATIVE_DESKTOP
    connect(&shortcuts_, &GlobalShortcut::hintsRequested, this, &Controller::beginHints);
    connect(qApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow *window) {
        if (pending_ && window != &grid_) QTimer::singleShot(0, this, &Controller::deliver);
    });
    connect(qApp, &QGuiApplication::screenRemoved, this, [this](QScreen *screen) {
        if (screen == screen_ || (pending_ && pending_->output == screen)) cancel();
    });
#else
    connect(qApp, &QGuiApplication::screenRemoved, this, [this](QScreen *screen) {
        if (screen == screen_) cancel();
    });
#endif
    if (shortcutsRequested_ && controlEnabled_) shortcuts_.enable(preferences_.controlTap, preferences_.shiftTap);
    updateShortcutStatus();
    setUpTray();
    settings_.setPermission(false, false, controlEnabled_, pointer_.remembered());
    if (!config.error.isEmpty()) report(config.error);
}

Controller::~Controller()
{
    cancel();
}

void Controller::setUpTray()
{
    trayMenu_.setObjectName(QStringLiteral("pointerTrayMenu"));
    trayMenu_.setLayoutDirection(pp::direction());
    auto *settingsAction = trayMenu_.addAction(pp::text("Settings", "تنظیمات"));
    settingsAction->setObjectName(QStringLiteral("pointerTraySettings"));
    trayMenu_.addSeparator();
    trayGrid_ = trayMenu_.addAction(QString{}, this, &Controller::OpenGrid);
    trayFree_ = trayMenu_.addAction(QString{}, this, &Controller::FreeMove);
    trayHints_ = trayMenu_.addAction(QString{}, this, &Controller::beginHints);
    trayGrid_->setObjectName("pointerTrayGrid");
    trayFree_->setObjectName("pointerTrayFree");
    trayHints_->setObjectName("pointerTrayHints");
    trayMenu_.addSeparator();
    trayToggle_ = trayMenu_.addAction(QString{});
    trayToggle_->setObjectName(QStringLiteral("pointerTrayToggle"));
    trayMenu_.addSeparator();
    auto *quitAction = trayMenu_.addAction(pp::text("Quit Personal Pointer", "خروج از برنامه"));
    quitAction->setObjectName(QStringLiteral("pointerTrayQuit"));
    connect(settingsAction, &QAction::triggered, this, &Controller::ShowSettings);
    connect(trayToggle_, &QAction::triggered, this, [this] { setControlEnabled(!controlEnabled_); });
    connect(quitAction, &QAction::triggered, this, &Controller::Quit);
    connect(&trayIcon_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) ShowSettings();
    });
    trayIcon_.setObjectName(QStringLiteral("pointerTrayIcon"));
    trayIcon_.setContextMenu(&trayMenu_);
    updateTrayStatus();
    trayIcon_.show();
}

void Controller::setControlEnabled(bool enabled)
{
    if (controlEnabled_ == enabled) return;
    controlEnabled_ = enabled;
    preferences_.enabled = enabled;
    const bool saved = preferences_.save();
    if (enabled) {
        if (shortcutsRequested_ && controlEnabled_) shortcuts_.enable(preferences_.controlTap, preferences_.shiftTap);
        settings_.setPermission(false, false, true, pointer_.remembered());
        report(pp::text("Pointer control is on. Enable access to click.", "کنترل نشانگر فعاله. برای کلیک، دسترسی نشانگر رو فعال کن."));
        restorePointerAccess();
    } else {
        cancel();
        pointer_.stop();
        shortcuts_.suspend();
        settings_.setPermission(false, false, false, pointer_.remembered());
        report(pp::text("Control paused. Resume here or from the tray.", "کنترل نشانگر خاموشه. از منوی کنار ساعت میتونی فعالش کنی."));
    }
    updateShortcutStatus();
    updateTrayStatus();
    if (!saved) report(pp::text("Could not save the pause state.", "وضعیت توقف ذخیره نشد."));
}

void Controller::updateShortcutStatus()
{
    if (!controlEnabled_) settings_.setShortcutStatus(pp::text("Shortcuts are paused.", "میانبرها تا فعال‌شدن کنترل نشانگر متوقفن."));
    else if (desktop_ == pp::Desktop::Niri) settings_.setShortcutStatus(pp::text(
        "Set up niri bindings in Motion and shortcuts. Number hints require KDE.",
        "برای تنظیم کلیدهای niri برو به «حرکت و میانبرها». کلیک با شماره مخصوص KDE است."));
    else if (!shortcutsRequested_) settings_.setShortcutStatus(pp::text("Global shortcuts are off.", "میانبر سراسری غیرفعاله."));
    else {
#ifndef PP_NATIVE_DESKTOP
        const auto mapping = grid_.gridKeyMapping();
        const auto key = mapping ? mapping->key : Qt::Key_unknown;
        shortcuts_.setGridKey(key == Qt::Key_unknown ? Qt::Key_F24 : key);
        const auto label = !mapping ? pp::text("Checking…", "در حال بررسی")
            : key == Qt::Key_unknown ? QStringLiteral("\u2066Meta+Alt+Space\u2069")
            : mapping->allLayouts ? pp::text("ISO key", "چپه‌زد") : pp::text("ISO key in first layout only", "چپه‌زد فعلاً در چیدمان اول");
        shortcuts_.setFallback(!mapping || !mapping->allLayouts || key == Qt::Key_unknown);
        settings_.setShortcutStatus(shortcuts_.status(label, key == Qt::Key_unknown));
#else
        settings_.setShortcutStatus(shortcuts_.status());
#endif
    }
}

void Controller::updateTrayStatus()
{
    const auto brandIcon = QIcon::fromTheme(QStringLiteral("local.nima.PersonalPointer"), qApp->windowIcon());
    const auto icon = brandIcon.isNull() ? QIcon::fromTheme(QStringLiteral("input-mouse")) : brandIcon;
    trayIcon_.setIcon(controlEnabled_ || icon.isNull()
        ? icon : QIcon(icon.pixmap(64, 64, QIcon::Disabled)));
    trayIcon_.setToolTip(controlEnabled_ ? pp::text("Personal Pointer · Active", "نشانگر شخصی · فعال") : pp::text("Personal Pointer · Paused", "نشانگر شخصی · غیرفعال"));
    const bool ready = pointer_.ready() && controlEnabled_ && !permissionPending_;
    trayGrid_->setText(ready ? pp::text("Open grid", "بازکردن شبکه") : pp::text("Practice grid", "تمرین با شبکه"));
    trayFree_->setText(pp::text("Free move", "حرکت آزاد"));
    trayHints_->setText(pp::text("Number hints", "کلیک با شماره"));
    trayGrid_->setEnabled(controlEnabled_ && !permissionPending_ && desktop_ != pp::Desktop::Practice);
    trayFree_->setEnabled(ready);
    trayHints_->setVisible(desktop_ == pp::Desktop::KDE);
    trayHints_->setEnabled(ready);
    trayToggle_->setVisible(desktop_ != pp::Desktop::Practice);
    trayToggle_->setText(controlEnabled_ ? pp::text("Pause pointer control", "غیرفعال‌کردن کنترل نشانگر") : pp::text("Resume pointer control", "فعال‌کردن کنترل نشانگر"));
}

void Controller::ShowSettings()
{
    cancel();
    settings_.show();
    settings_.raise();
    settings_.activateWindow();
}

void Controller::requestPointerAccess()
{
    if (!controlEnabled_ || permissionPending_ || pointer_.ready()) return;
    cancel();
    pointer_.request(preferences_.rememberAccess || pointer_.remembered()
        ? PointerSession::Grant::Remember : PointerSession::Grant::Session);
}

void Controller::restorePointerAccess()
{
    if (controlEnabled_ && preferences_.rememberAccess) pointer_.restore();
}

void Controller::OpenGrid()
{
    if (!controlEnabled_) { ShowSettings(); return; }
    beginGrid();
}

void Controller::FreeMove()
{
    if (!controlEnabled_) { ShowSettings(); return; }
    // niri consumes the non-modifier of a global shortcut. If Ctrl comes
    // up before the spawned client arrives, the overlay has already toggled
    // on that apparent Ctrl tap. Coalesce only that one external activation.
    if (niriLocalControlTap_.isValid()) {
        const bool duplicate = niriLocalControlTap_.durationElapsed() <= pp::ModifierTap::maximumHold;
        niriLocalControlTap_.invalidate();
        if (duplicate) return;
    }
    beginFree();
}

void Controller::Preview()
{
    begin(Mode::Grid, true);
}

void Controller::PreviewHints()
{
    begin(Mode::Hints, true);
}

void Controller::Quit()
{
    trayIcon_.hide();
    cancel();
    pointer_.stop();
    qApp->quit();
}

QString Controller::State() const
{
    const auto mode = mode_ == Mode::Idle ? "idle" : mode_ == Mode::Grid ? "grid" : mode_ == Mode::Free ? "free" : "hints";
    const auto caps = grid_.capsLock();
    const auto mapping = grid_.gridKeyMapping();
    const bool hasMapping = pp::nativeDesktop(desktop_) || (mapping && mapping->key != Qt::Key_unknown);
    const auto layoutName = homeLayout() ? QStringLiteral("home")
        : keyboardLayout() ? QStringLiteral("keyboard") : QStringLiteral("classic");
    const auto hz = mode_ == Mode::Free ? qRound(1.0 / std::chrono::duration<double>(freeTimer_.interval()).count()) : 0;
    return QStringLiteral("mode=%1 pointer=%2 preview=%3 frames=%4 depth=%5 focused=%6 caps=%7 enabled=%8 tray=%9")
        .arg(QString::fromLatin1(mode), pointer_.ready() ? QStringLiteral("ready") : QStringLiteral("closed"),
             preview_ ? QStringLiteral("yes") : QStringLiteral("no"))
        .arg(frames_).arg(gridDepth()).arg(grid_.isActive() ? 1 : 0)
        .arg(caps ? (*caps ? QStringLiteral("on") : QStringLiteral("off")) : QStringLiteral("unknown"))
        .arg(controlEnabled_ ? 1 : 0).arg(trayIcon_.isVisible() && QSystemTrayIcon::isSystemTrayAvailable() ? 1 : 0)
        + QStringLiteral(" layout=%1 motion_hz=%2 control_tap=%3 shift_tap=%4 grid_key=%5 hints=%6 hint_page=%7 hint_scan=%8 grid_mapping=%9")
            .arg(layoutName).arg(hz).arg(shortcuts_.handlesTap(TapModifier::Control) ? 1 : 0)
            .arg(shortcuts_.handlesTap(TapModifier::Shift) ? 1 : 0).arg(shortcuts_.handlesGrid() && hasMapping ? 1 : 0)
#ifndef PP_NATIVE_DESKTOP
            .arg(hintResult_ ? hintResult_->targets.size() : 0).arg(hintKeys_.pageIndex())
            .arg(mode_ == Mode::Hints && !hintResult_ ? 1 : 0)
#else
            .arg(0).arg(0).arg(0)
#endif
            .arg(!mapping ? QStringLiteral("unknown") : !hasMapping ? QStringLiteral("pending")
                : mapping->allLayouts ? QStringLiteral("active") : QStringLiteral("partial"))
        + QStringLiteral(" pointer_saved=%1 pointer_pending=%2 settings=%3")
            .arg(pointer_.remembered() ? 1 : 0).arg(permissionPending_ ? 1 : 0).arg(settings_.isVisible() ? 1 : 0);
}

qsizetype Controller::gridDepth() const
{
    return homeLayout() ? home_.depth() : keyboardLayout() ? selection_.depth() : classic_.depth();
}

std::optional<QPoint> Controller::gridTarget() const
{
    return homeLayout() ? home_.target() : keyboardLayout() ? selection_.target() : classic_.target();
}

void Controller::begin(Mode mode, bool preview)
{
    if (desktop_ == pp::Desktop::Practice || (mode == Mode::Hints && desktop_ != pp::Desktop::KDE)) {
        ShowSettings();
        settings_.focusPractice();
        return;
    }
    if (settings_.calibrationActive() || permissionPending_ || (!preview && !controlEnabled_)) return;
    if (!preview && !pointer_.ready()) {
        if (mode == Mode::Free) {
            ShowSettings();
            if (desktop_ == pp::Desktop::Niri || pp::nativeDesktop(desktop_)) settings_.focusEnableControl();
            return;
        }
        preview = true;
    }
    const auto nextGridLayout = layout_;
    if (mode_ == mode && preview_ == preview
        && (mode != Mode::Grid || activeGridLayout_ == nextGridLayout)) {
        cancel();
        return;
    }
    const bool retainOverlay = screen_ && grid_.engaged();
    auto *screen = retainOverlay ? screen_.data() : QGuiApplication::primaryScreen();
#ifdef PP_NATIVE_DESKTOP
    if (!retainOverlay) {
        if (auto *current = QGuiApplication::screenAt(QCursor::pos())) screen = current;
    }
#endif
    if (!screen) return;
    if (mode == Mode::Grid && nextGridLayout == pp::GridLayout::HomeRow && !pp::HomeRowGrid::supports(screen->geometry())) {
        ShowSettings();
        report(pp::text("This display is too small for the 45 × 23 grid. Choose a different layout.", "اندازه‌ی این نمایشگر برای شبکه‌ی ۴۵ × ۲۳ کافی نیست. از تنظیمات طرح قبلی را انتخاب کن."));
        return;
    }

    cancelPending();
    clearMode();
    preview_ = preview;
    if (!preview || mode == Mode::Hints) settings_.hide();
    mode_ = mode;
    screen_ = screen;
    if (!retainOverlay) geometryChanged_ = connect(screen, &QScreen::geometryChanged, this, &Controller::cancel);
    if (mode == Mode::Free) configureMotionRate();
    if (mode == Mode::Grid) {
        activeGridLayout_ = nextGridLayout;
        if (homeLayout()) home_.reset(screen->geometry());
        else if (keyboardLayout()) selection_.reset(screen->geometry());
        else classic_.reset(screen->geometry());
    }
    refresh();
    if (!retainOverlay) grid_.present(screen, keyboardLayout() && mode == Mode::Grid);
    else if (keyboardLayout() && mode == Mode::Grid) grid_.trackCaps();
    focusTimer_.start();
    idleTimer_.start();
#ifndef PP_NATIVE_DESKTOP
    if (mode == Mode::Hints) hints_.discover([this](auto result) { showHints(std::move(result)); });
#endif
}

void Controller::beginGrid()
{
    begin(Mode::Grid, mode_ != Mode::Idle && preview_);
}

void Controller::beginFree()
{
    begin(Mode::Free, mode_ != Mode::Idle && preview_);
}

void Controller::beginHints()
{
    begin(Mode::Hints, mode_ != Mode::Idle && preview_);
}

void Controller::clearMode()
{
    idleTimer_.stop();
    focusTimer_.stop();
    freeTimer_.stop();
    scrollTimer_.stop();
    freeButtonKey_.reset();
    pointer_.releaseButton();
    keys_.clear();
    freeHeld_.clear();
    motion_ = {};
    confirm_.reset();
    altAlone_ = false;
    modifierHold_.invalidate();
    niriLocalControlTap_.invalidate();
    modifierScan_.reset();
    selection_.clear();
    classic_.reset();
    home_.reset();
#ifndef PP_NATIVE_DESKTOP
    hintKeys_.reset();
    pendingHint_.reset();
    hintResult_.reset();
#endif
    grid_.stopTrackingCaps();
}

void Controller::resetOverlay()
{
    clearMode();
    mode_ = Mode::Idle;
    preview_ = true;
    disconnect(geometryChanged_);
    screen_.clear();
    grid_.dismiss();
}

void Controller::cancelPending()
{
#ifndef PP_NATIVE_DESKTOP
    commitTimer_.stop();
    if (sync_) {
        wl_callback_destroy(sync_);
        sync_ = nullptr;
    }
    pending_.reset();
    hints_.cancel();
#endif
}

void Controller::cancel()
{
    cancelPending();
    resetOverlay();
}

void Controller::report(const QString &message)
{
    settings_.setStatus(message);
}

void Controller::refresh()
{
    if (mode_ == Mode::Idle) return;
#ifndef PP_NATIVE_DESKTOP
    if (mode_ == Mode::Hints) {
        using HintState = pp::HintResult::State;
        QVector<OverlayCell> labels;
        QString text;
        if (!hintResult_) text = pp::text("Finding clickable controls…", "دارم عناصر قابل‌کلیک رو پیدا می‌کنم…");
        else if (hintResult_->state == HintState::NoWindow) text = pp::text("Window unavailable   ·   Try the grid", "جای پنجره پیدا نشد   ·   چپه‌زد شبکه");
        else if (hintResult_->state == HintState::AccessibilityUnavailable) text = pp::text("Accessibility unavailable   ·   Try the grid", "دسترس‌پذیری در دسترس نیست   ·   چپه‌زد شبکه");
        else if (hintResult_->targets.isEmpty()) text = pp::text("No controls found   ·   Try the grid", "دکمه‌ای برای شماره‌گذاری پیدا نشد   ·   چپه‌زد برای شبکه");
        else {
            for (int i = 0; i < hintKeys_.visibleCount(); ++i) {
                const auto &target = hintResult_->targets.at(hintKeys_.offset() + i);
                labels.push_back({target.visible, QStringLiteral("%1").arg(i, 2, 10, QLatin1Char('0')),
                                  {}, -1, hintKeys_.highlighted(i), target.point});
            }
            const auto prefix = hintKeys_.prefix();
            text = prefix ? pp::text("Type the second digit   ·   %1_", "رقم دوم رو بزن   ·   ⁦%1_⁩").arg(*prefix) : pp::text("Type a two-digit code", "کد دورقمی رو بزن");
            if (hintKeys_.pageCount() > 1)
                text += pp::text("   ·   Page %1 of %2   ·   Tab", "   ·   صفحه %1 از %2   ·   ⁦Tab⁩").arg(hintKeys_.pageIndex() + 1).arg(hintKeys_.pageCount());
            if (hintResult_->partial) text += pp::text("   ·   Partial results", "   ·   بخشی از هدف‌ها");
        }
        if (preview_) text = pp::text("Practice only   ·   ", "تمرین بدون کلیک   ·   ") + text;
        grid_.setFrame({}, std::move(labels), {}, 0, text, GridWindow::Appearance::Hints, {});
        return;
    }
#endif
    const auto depth = gridDepth();
    const bool showGrid = mode_ == Mode::Grid;
    auto appearance = GridWindow::Appearance::Free;
    QString modeText;
    if (mode_ == Mode::Free) {
        modeText = pp::text("Free move   ·   I J K L or arrows   ·   Enter click   ·   Shift+Enter right-click   ·   A precision",
            "حرکت آزاد   ·   ⁦I J K L⁩ یا فلش‌ها   ·   ⁦Enter⁩ کلیک   ·   ⁦Shift+Enter⁩ راست‌کلیک   ·   ⁦A⁩ حرکت دقیق");
    } else if (homeLayout()) {
        appearance = depth == 3 ? GridWindow::Appearance::HomePoint : GridWindow::Appearance::HomeGrid;
        if (depth == 3) {
            modeText = preferences_.clickOnPoint
                ? pp::text("Point key to click   ·   Enter clicks here   ·   Shift+Enter right-clicks",
                      "کلید نقطه برای کلیک   ·   ⁦Enter⁩ کلیک همین‌جا   ·   ⁦Shift+Enter⁩ راست‌کلیک")
                : pp::text("Point key to move   ·   Enter clicks   ·   Shift+Enter right-clicks",
                      "کلید نقطه برای حرکت   ·   ⁦Enter⁩ کلیک   ·   ⁦Shift+Enter⁩ راست‌کلیک");
        } else {
            modeText = pp::text("1 of 2   ·   Type the three keys on your target", "۱ از ۲   ·   سه حرف خونه‌ی مقصد رو بزن");
        }
        if (depth) modeText += QStringLiteral("   ·   \u2066%1\u2069").arg(home_.prefix());
        if (confirm_) modeText = pp::text("Adjust with arrows   ·   Release to finish", "با فلش‌ها موقعیت رو دقیق کن   ·   کلید رو رها کن");
    } else if (keyboardLayout()) {
        appearance = GridWindow::Appearance::Keyboard;
        modeText = grid_.capsLock() == true ? pp::text("Auto-click on", "کلیک خودکار روشن") : pp::text("Keyboard map", "نقشه‌ی کیبورد");
    } else {
        appearance = GridWindow::Appearance::Classic;
        if (depth == 0) modeText = pp::text("1 of 3   ·   Select an area", "1 از 3   ·   کلید ناحیه‌ی مقصد رو بزن");
        if (depth == 1) modeText = pp::text("2 of 3   ·   Narrow the area   ·   Backspace to go back", "2 از 3   ·   ناحیه‌ی کوچیک‌تر رو انتخاب کن   ·   \u2066Backspace\u2069 برگشت");
        if (depth == 2) {
            modeText = pp::text("3 of 3   ·   Select a point   ·   Space for center", "3 از 3   ·   حرف خونه‌ی هدف رو بزن   ·   \u2066Space\u2069 کلیک در مرکز");
            if (confirm_) {
                modeText = confirm_->second == Action::Move
                    ? pp::text("Adjust with arrows   ·   Release to move", "با جهت‌ها دقیق کن   ·   برای جابه‌جایی کلید رو رها کن")
                    : pp::text("Adjust with arrows   ·   Release to click", "با جهت‌ها دقیق کن   ·   برای کلیک کلید رو رها کن");
            }
        }
    }
    if (preview_) modeText = pp::text("Practice only   ·   ", "تمرین بدون کلیک   ·   ") + modeText;
    QVector<OverlayCell> cells;
    QVector<OverlayCell> bands;
    if (showGrid) {
        const auto options = homeLayout() ? home_.cells() : keyboardLayout() ? selection_.cells() : classic_.cells();
        cells.reserve(options.size());
        for (const auto &cell : options) {
            cells.push_back({cell.rect, cell.label, cell.schematic, cell.band});
        }
        if (appearance == GridWindow::Appearance::HomeGrid)
            for (const auto &band : home_.bands()) bands.append({band.rect, band.label});
    }
    const auto region = showGrid ? (homeLayout() ? home_.region() : keyboardLayout() ? selection_.region() : classic_.region()) : QRect{};
    auto target = showGrid ? gridTarget() : std::nullopt;
    if (appearance == GridWindow::Appearance::Classic && depth == 2 && !confirm_ && target == region.center()) target.reset();
    grid_.setFrame(region, std::move(cells), target, showGrid ? int(depth) : 0, modeText,
                   appearance, std::move(bands), preview_);
}

void Controller::receiveKey(QKeyEvent *event)
{
    if (mode_ == Mode::Idle) return;
    if ((desktop_ == pp::Desktop::Niri || pp::nativeDesktop(desktop_)) && QGuiApplication::focusWindow() != &grid_) { cancel(); return; }
    const auto scan = pp::physicalKey(*event);
    const bool down = event->type() == QEvent::KeyPress;
    if (event->type() == QEvent::KeyPress && event->key() == Qt::Key_Escape) {
        cancel();
        return;
    }
    const auto mapping = grid_.gridKeyMapping();
    const bool localGrid = (event->key() == Qt::Key_F24 && !shortcuts_.handlesGrid())
        || (shortcutsRequested_ && scan == scanIso && mapping && !mapping->allLayouts);
    if (localGrid
        && down && !event->isAutoRepeat() && event->modifiers() == Qt::NoModifier) {
        beginGrid();
        return;
    }
    idleTimer_.start();
    if (!event->isAutoRepeat()) {
        const bool ctrl = event->key() == Qt::Key_Control;
        if (ctrl && down) niriLocalControlTap_.invalidate();
        const bool shift = event->key() == Qt::Key_Shift;
        const auto own = ctrl ? Qt::ControlModifier : Qt::ShiftModifier;
        const auto modifier = ctrl ? TapModifier::Control : TapModifier::Shift;
        const bool local = !pp::nativeDesktop(desktop_) && ((ctrl && preferences_.controlTap)
            || (shift && preferences_.shiftTap && desktop_ == pp::Desktop::KDE)) && !shortcuts_.handlesTap(modifier);
        const bool alone = local && !(event->modifiers() & ~Qt::KeyboardModifiers(own));
        if (down && alone && !modifierScan_) {
            modifierScan_ = scan;
            modifierHold_.start();
        } else if (down || (local && modifierScan_ == scan)) {
            const bool activate = !down && alone && modifierHold_.isValid()
                && modifierHold_.durationElapsed() <= pp::ModifierTap::maximumHold;
            modifierScan_.reset();
            modifierHold_.invalidate();
            if (activate) {
                if (ctrl) {
                    beginFree();
                    if (desktop_ == pp::Desktop::Niri) niriLocalControlTap_.start();
                } else {
                    beginHints();
                }
                return;
            }
        }
    }
    if (mode_ == Mode::Free) handleFree(*event, scan);
#ifndef PP_NATIVE_DESKTOP
    else if (mode_ == Mode::Hints) handleHints(*event, scan);
#endif
    else if (keyboardLayout()) handleGrid(*event, scan);
    else handlePointGrid(*event, scan);
}

#ifndef PP_NATIVE_DESKTOP
void Controller::showHints(pp::HintResult result)
{
    if (mode_ != Mode::Hints) return;
    if (result.screen) {
        const auto screens = QGuiApplication::screens();
        const auto found = std::find_if(screens.cbegin(), screens.cend(), [&](auto *s) {
            return s->name() == result.screen->output && s->geometry() == result.screen->bounds;
        });
        if (found == screens.cend()) {
            result = {pp::HintResult::State::NoWindow, {}, {}};
        } else if (*found != screen_) {
            grid_.dismiss();
            disconnect(geometryChanged_);
            screen_ = *found;
            geometryChanged_ = connect(*found, &QScreen::geometryChanged, this, &Controller::cancel);
            grid_.present(*found, false);
            focusTimer_.start();
        }
    }
    hintKeys_.reset(int(result.targets.size()));
    hintResult_ = std::move(result);
    refresh();
}

void Controller::handleHints(QKeyEvent &event, quint32 scan)
{
    if (event.isAutoRepeat() || !hintResult_ || hintResult_->targets.isEmpty()) return;
    const auto key = event.key();
    const auto identity = scan ? scan : quint32(key);
    const auto modifiers = event.modifiers();
    // Enter digits in press order, even when typing overlaps. Only release of
    // the second physical key may commit. A chord cancels an armed selection.
    if (event.type() == QEvent::KeyPress) {
        if (pendingHint_) {
            pendingHint_.reset();
            refresh();
            return;
        }
        if (modifiers & reservedMods) return;
        if (key == Qt::Key_Tab || key == Qt::Key_Backtab) {
            if (hintKeys_.page(key == Qt::Key_Backtab || modifiers.testFlag(Qt::ShiftModifier) ? -1 : 1)) refresh();
            return;
        }
        if (modifiers.testFlag(Qt::ShiftModifier)) return;
        if (key == Qt::Key_Backspace) { hintKeys_.back(); refresh(); return; }
        const auto digit = pp::hintDigit(scan);
        if (!digit) return;
        const auto chosen = hintKeys_.digit(*digit);
        if (chosen) pendingHint_ = std::pair{identity, *chosen};
        else refresh();
        return;
    }
    if (!pendingHint_ || pendingHint_->first != identity) return;
    const int chosen = pendingHint_->second;
    pendingHint_.reset();
    if (modifiers & (reservedMods | Qt::ShiftModifier)) { refresh(); return; }
    if (preview_) { cancel(); return; }
    if (!pointer_.ready() || !grid_.isActive() || !screen_ || !hintResult_->screen) { cancel(); return; }
    const auto &target = hintResult_->targets.at(chosen);
    deliverAfterDismiss({Action::Left, target.point, screen_->geometry(), screen_,
                         HintClick{*hintResult_->screen, target}});
}

#endif
void Controller::handleGrid(QKeyEvent &event, quint32 scan)
{
    const int key = event.key();
    const auto mods = event.modifiers();
    const quint32 identity = scan ? scan : quint32(key);

    if (event.type() == QEvent::KeyPress) {
        keys_.press(identity, event.isAutoRepeat(), mods);
        if (key == Qt::Key_Alt && !event.isAutoRepeat()) altAlone_ = true;
        else altAlone_ = false;
        if (!(mods & reservedMods)) {
            QPoint delta;
            const int step = mods.testFlag(Qt::ShiftModifier) ? 8 : 1;
            if (key == Qt::Key_Left) delta.setX(-step);
            if (key == Qt::Key_Right) delta.setX(step);
            if (key == Qt::Key_Up) delta.setY(-step);
            if (key == Qt::Key_Down) delta.setY(step);
            if (!delta.isNull() && selection_.nudge(delta)) {
                refresh();
                commit(Action::Move, false);
            }
        }
        return;
    }
    const auto pressedWith = keys_.release(identity, event.isAutoRepeat());
    if (!pressedWith) return;
    if (key == Qt::Key_Alt && altAlone_) {
        altAlone_ = false;
        commit(Action::Move, true);
        return;
    }
    if ((*pressedWith | mods) & reservedMods) return;
    switch (key) {
    case Qt::Key_Tab: ShowSettings(); return;
    case Qt::Key_Backspace:
        if (selection_.back()) { refresh(); commit(Action::Move, false); }
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        commit(pressedWith->testFlag(Qt::ShiftModifier) ? Action::Right : Action::Left, true);
        return;
    default: break;
    }
    if (const auto scroll = wheelForKey(key)) {
        commit(*scroll, true);
        return;
    }
    const auto result = pp::chooseCell(selection_, scan, grid_.capsLock());
    if (result == pp::SelectionAction::None) return;
    refresh();
    if (result == pp::SelectionAction::Click) {
        commit(pressedWith->testFlag(Qt::ShiftModifier) ? Action::Right : Action::Left, false);
    } else {
        commit(Action::Move, false);
    }
}

void Controller::handlePointGrid(QKeyEvent &event, quint32 scan)
{
    const auto mods = event.modifiers();
    // Num Lock off may turn KP4 into Left, even without Qt::KeypadModifier.
    const bool digit = homeLayout() && pp::hintDigit(scan).has_value();
    const int key
        = digit || (mods.testFlag(Qt::KeypadModifier) && event.key() != Qt::Key_Enter) ? Qt::Key_unknown : event.key();
    const auto blockedModifiers = Qt::ControlModifier | Qt::MetaModifier;
    const quint32 identity = scan ? scan : quint32(key);
    if (event.type() == QEvent::KeyRelease) {
        if (event.isAutoRepeat()) return;
        if (confirm_ && confirm_->first == identity) {
            const auto action = confirm_->second;
            confirm_.reset();
            if (!(mods & blockedModifiers) && (!mods.testFlag(Qt::AltModifier) || action == Action::Move))
                commit(action, true);
            else refresh();
        } else if (key == Qt::Key_Alt && std::exchange(altAlone_, false)) {
            commit(Action::Move, true);
        }
        return;
    }
    if (key == Qt::Key_Alt) {
        if (!confirm_ && !event.isAutoRepeat() && !(mods & blockedModifiers))
            altAlone_ = true;
        return;
    }
    altAlone_ = false;
    const bool moveOnly = mods.testFlag(Qt::AltModifier);
    if (key == Qt::Key_Control || key == Qt::Key_Meta || mods & blockedModifiers) {
        if (confirm_) {
            confirm_.reset();
            refresh();
        }
        return;
    }
    if (moveOnly && gridDepth() != (homeLayout() ? 3 : 2)) return;
    const int step = mods.testFlag(Qt::ShiftModifier) ? 8 : 1;
    QPoint delta;
    if (key == Qt::Key_Left) delta.setX(-step);
    if (key == Qt::Key_Right) delta.setX(step);
    if (key == Qt::Key_Up) delta.setY(-step);
    if (key == Qt::Key_Down) delta.setY(step);
    if (!delta.isNull()) {
        if (homeLayout() ? home_.nudge(delta) : classic_.nudge(delta)) {
            if (homeLayout()) commit(Action::Move, false);
            if (mode_ == Mode::Grid) refresh();
        }
        return;
    }
    if (confirm_ || event.isAutoRepeat()) return;
    const auto action = moveOnly ? Action::Move : mods.testFlag(Qt::ShiftModifier) ? Action::Right : Action::Left;
    switch (key) {
    case Qt::Key_Tab: ShowSettings(); return;
    case Qt::Key_Backspace:
        if (homeLayout() ? home_.back() : classic_.back()) refresh();
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (gridTarget()) {
            confirm_ = std::pair{identity, action};
            refresh();
        }
        return;
    default: break;
    }
    if (const auto scroll = wheelForKey(key); scroll && !moveOnly && gridTarget()) {
        confirm_ = std::pair{identity, *scroll};
        return;
    }
    if (homeLayout()) {
        const auto result = home_.type(scan);
        if (result == pp::HomeRowGrid::Result::Ignored) return;
        // Locating an address is never a click. Keep focus on the overlay so
        // Enter only confirms a selection during this particular interaction.
        if (result == pp::HomeRowGrid::Result::Located || result == pp::HomeRowGrid::Result::Confirm) {
            commit(Action::Move, false);
            if (mode_ != Mode::Grid) return;
        }
        if (result == pp::HomeRowGrid::Result::Confirm && (preferences_.clickOnPoint || action != Action::Left))
            confirm_ = std::pair { identity, action };
        refresh();
        return;
    }
    const auto result = classic_.type(scan);
    if (result == pp::ClassicGrid::Result::Ignored) return;
    if (result == pp::ClassicGrid::Result::Confirm) confirm_ = std::pair{identity, action};
    refresh();
}

void Controller::handleFree(QKeyEvent &event, quint32 scan)
{
    if (event.isAutoRepeat()) return;
    const quint32 identity = scan ? scan : quint32(event.key());
    if (event.type() == QEvent::KeyRelease) {
        freeHeld_.remove(identity);
        if (!freeHeld_.contains(scanM) && !freeHeld_.contains(scanComma)
            && !freeHeld_.contains(scanDot) && !freeHeld_.contains(scanSlash)) scrollTimer_.stop();
        updateMotion();
        if (freeButtonKey_ == identity) {
            freeButtonKey_.reset();
            pointer_.releaseButton();
        }
        return;
    }

    if (event.key() == Qt::Key_Tab) { ShowSettings(); return; }
    if (preview_ || !grid_.isActive() || !pointer_.ready()) return;
    if (event.modifiers() & reservedMods || event.key() == Qt::Key_Control || event.key() == Qt::Key_Alt
        || event.key() == Qt::Key_Meta || event.key() == Qt::Key_AltGr) {
        freeHeld_.clear();
        freeButtonKey_.reset();
        pointer_.releaseButton();
        scrollTimer_.stop();
        freeTimer_.stop();
        motion_ = {};
        return;
    }
    if (event.key() == Qt::Key_Return || event.key() == Qt::Key_Enter) {
        // A single, complete button click at the current pointer position.
        // Leave double-click timing and distance to the receiving application.
        // Space remains the drag key. Never interrupt a button already held.
        if (freeButtonKey_ || freeHeld_.contains(identity)) return;
        freeHeld_.insert(identity);
        const auto action = event.modifiers().testFlag(Qt::ShiftModifier) ? Action::Right : Action::Left;
        if (!pointer_.performHere(action)) pointerActionFailed();
        return;
    }
#ifdef PP_NATIVE_DESKTOP
    // A click may transfer keyboard focus to another application. Send
    // both complete clicks from one shortcut while the overlay has focus.
    if (event.key() == Qt::Key_Space && event.modifiers().testFlag(Qt::ShiftModifier)) {
        if (freeButtonKey_ || freeHeld_.contains(identity)) return;
        freeHeld_.insert(identity);
        if (!pointer_.performHere(Action::Left, 2)) pointerActionFailed();
        return;
    }
#endif
    if (const auto button = freeButton(event.key(), scan)) {
        if (freeButtonKey_) return;
        if (pointer_.pressButton(*button)) freeButtonKey_ = identity;
        else pointerActionFailed();
        return;
    }
    const bool direction = pp::movementForScan(scan) != 0;
    const bool speedKey = scan == scanA || scan == scanS || scan == scanD || scan == scanF;
    const auto wheel = freeWheel(scan);
    if ((!direction && !speedKey && !wheel) || freeHeld_.contains(scan)) return;
    freeHeld_.insert(scan);
    if (wheel) {
        if (!pointer_.performHere(*wheel)) { pointerActionFailed(); return; }
        scrollTimer_.start(180);
    }
    updateMotion();
}

void Controller::configureMotionRate()
{
    const auto refresh = screen_ ? screen_->refreshRate() : 60.0;
    const auto hz = std::isfinite(refresh) ? std::clamp(refresh, 30.0, 240.0) : 60.0;
    freeTimer_.setInterval(std::chrono::round<std::chrono::nanoseconds>(std::chrono::duration<double>(1 / hz)));
}

void Controller::updateMotion()
{
    motion_.setDirections(pp::heldDirections(freeHeld_), pp::FreeMotion::Clock::now());
    if (!motion_.moving()) { freeTimer_.stop(); return; }
    if (!freeTimer_.isActive()) {
        const auto interval = std::chrono::duration<double>(freeTimer_.interval()).count();
        if (!pointer_.moveRelative(motion_.step(interval, freeHeld_.contains(scanA), preferences_.speed,
                preferences_.precisionSpeed, preferences_.doubleTap))) {
            pointerActionFailed();
            return;
        }
        freeClock_.start();
        freeTimer_.start();
    }
}

void Controller::advanceFree()
{
    if (mode_ != Mode::Free || preview_ || !grid_.isActive() || !pointer_.ready()) {
        cancel();
        return;
    }
    const auto elapsed = std::chrono::duration<double>(freeClock_.durationElapsed()).count();
    freeClock_.restart();
    const auto delta = motion_.step(elapsed, freeHeld_.contains(scanA), preferences_.speed,
                preferences_.precisionSpeed, preferences_.doubleTap);
    if (!delta.isNull() && !pointer_.moveRelative(delta)) pointerActionFailed();
}

void Controller::repeatScroll()
{
    if (mode_ != Mode::Free || preview_ || !grid_.isActive() || !pointer_.ready()) {
        cancel();
        return;
    }
    bool repeat = false;
    for (auto scan : {scanM, scanComma, scanDot, scanSlash}) {
        if (!freeHeld_.contains(scan)) continue;
        if (!pointer_.performHere(*freeWheel(scan))) { pointerActionFailed(); return; }
        repeat = true;
    }
    if (repeat) {
        const int boost = freeHeld_.contains(scanS) + freeHeld_.contains(scanD) + freeHeld_.contains(scanF);
        scrollTimer_.start(freeHeld_.contains(scanA) ? 230 : 105 - 20 * boost);
    }
}

void Controller::commit(Action action, bool close)
{
    const auto target = gridTarget();
    if (!target || !screen_) return;
    const QRect bounds = screen_->geometry();
    if (!bounds.contains(*target) || (keyboardLayout() && bounds != selection_.bounds())) return;

    if (preview_) {
        if (close) cancel();
        return;
    }
    if (!pointer_.ready() || !grid_.isActive()) {
        cancel();
        return;
    }
#ifndef PP_NATIVE_DESKTOP
    // niri sends pointer requests on this exact Wayland connection. Submit
    // only during focused input, while the overlay's pointer region is empty.
    // There is no delayed click waiting for a future focus or unlock event.
    if (desktop_ == pp::Desktop::Niri) {
        if (QGuiApplication::focusWindow() != &grid_) { cancel(); return; }
        deliverNow(action, *target, bounds);
        if (close) cancel();
        return;
    }
    if (!close) {
        deliverNow(action, *target, bounds);
        return;
    }

    deliverAfterDismiss({action, *target, bounds, screen_, std::nullopt});
}

void Controller::deliverAfterDismiss(Pending pending)
{
    auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!wayland || !wayland->display()) { cancel(); return; }
    pending_ = std::move(pending);
    resetOverlay();

    // The sync request follows removal of the layer surface on Qt's Wayland connection.
    // A separate EIS connection may deliver events quickly, so do not submit until acknowledged.
    static const wl_callback_listener listener{&Controller::syncDone};
    sync_ = wl_display_sync(wayland->display());
    if (!sync_) { cancel(); return; }
    wl_callback_add_listener(sync_, &listener, this);
    wl_display_flush(wayland->display());
    commitTimer_.start();
}

void Controller::syncDone(void *owner, wl_callback *callback, quint32)
{
    auto *self = static_cast<Controller *>(owner);
    wl_callback_destroy(callback);
    self->sync_ = nullptr;
    QTimer::singleShot(0, self, [self] { self->deliver(); });
}

void Controller::deliver()
{
    // The compositor's ack can reach us before Qt finishes delivering the
    // keyboard focus change. Keep the commit pending until both have arrived.
    if (sync_ || !pending_ || grid_.isActive()) return;
    commitTimer_.stop();
    const auto pending = std::exchange(pending_, std::nullopt);
    if (!pending || !pending->output || pending->output->geometry() != pending->geometry
        || grid_.isVisible() || grid_.isActive()) {
        return;
    }
    const auto action = pending->action;
    const auto point = pending->target;
    const auto geometry = pending->geometry;
    if (!pending->hint) {
        deliverNow(action, point, geometry);
        return;
    }
    hints_.confirm(std::move(pending->hint->scene), std::move(pending->hint->target),
        [this, action, point, geometry, output = pending->output](bool valid) {
            if (mode_ != Mode::Idle || grid_.engaged() || !pointer_.ready()) return;
            if (valid && output && output->geometry() == geometry) {
                deliverNow(action, point, geometry);
            } else {
                const auto text = pp::text("The target moved. Tap Shift to scan again.", "موقعیت هدف عوض شد. برای اسکن دوباره Shift رو بزن.");
                report(text);
                trayIcon_.showMessage(pp::text("Number hints", "کلیک با شماره"), text, QSystemTrayIcon::Information, 1800);
            }
        });
}

#else
    // There is no Wayland round trip on Windows/macOS. Dismiss the
    // overlay synchronously before dispatching a final action.
    if (QGuiApplication::focusWindow() != &grid_) { cancel(); return; }
    if (close) cancel();
    deliverNow(action, *target, bounds);
}

#endif
bool Controller::deliverNow(Action action, const QPoint &target, const QRect &region)
{
    if (pointer_.perform(action, target, region)) return true;
    pointerActionFailed();
    return false;
}

void Controller::pointerActionFailed()
{
    cancel();
    report(pp::text("Pointer unavailable. Check access and your display in Settings.", "کنترل نشانگر در دسترس نیست. مجوز و نمایشگر رو در تنظیمات بررسی کن."));
}
