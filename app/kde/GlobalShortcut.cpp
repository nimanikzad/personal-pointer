#include "ui/Language.h"
#include "kde/GlobalShortcut.h"

#include <KGlobalAccel>
#include <QKeySequence>

namespace {
const auto component = QStringLiteral("local.nima.PersonalPointer");

bool bindShortcut(QAction &action, const QKeySequence &candidate)
{
    auto *service = KGlobalAccel::self();
    const bool wasSaved = service->globalShortcut(component, action.objectName()) == QList{candidate};
    service->setDefaultShortcut(&action, {candidate});
    if (!wasSaved && !KGlobalAccel::isGlobalShortcutAvailable(candidate, component)) return false;
    service->setShortcut(&action, {candidate}, wasSaved ? KGlobalAccel::Autoloading : KGlobalAccel::NoAutoloading);
    return service->shortcut(&action).contains(candidate);
}
}

GlobalShortcut::GlobalShortcut(QObject *parent)
    : QObject(parent)
    , modifiers_([this](TapModifier modifier) {
        if (modifier == TapModifier::Control) emit freeRequested();
        else emit hintsRequested();
    })
{
}

void GlobalShortcut::enable(bool control, bool shift)
{
    grid_ = std::make_unique<QAction>(pp::text("Pointer grid", "شبکه‌ی نشانگر"));
    free_ = std::make_unique<QAction>(pp::text("Free movement", "حرکت آزاد نشانگر"));
    hints_ = std::make_unique<QAction>(pp::text("Number hints", "کلیک با شماره"));
    grid_->setObjectName(QStringLiteral("ToggleGrid"));
    free_->setObjectName(QStringLiteral("ToggleFree"));
    hints_->setObjectName(QStringLiteral("ToggleHints"));
    for (auto *action : {grid_.get(), free_.get(), hints_.get()}) {
        action->setProperty("componentName", component);
        action->setProperty("componentDisplayName", pp::text("Personal Pointer", "نشانگر شخصی"));
        action->setAutoRepeat(false);
    }
    connect(grid_.get(), &QAction::triggered, this, &GlobalShortcut::gridRequested);
    connect(free_.get(), &QAction::triggered, this, [this] { modifiers_.activated(TapModifier::Control); });
    connect(hints_.get(), &QAction::triggered, this, [this] { modifiers_.activated(TapModifier::Shift); });

    setGridKey(Qt::Key_F24);
    tapBound_[std::size_t(TapModifier::Control)] = control && bindShortcut(*free_, QKeySequence(Qt::Key_Control));
    tapBound_[std::size_t(TapModifier::Shift)] = shift && bindShortcut(*hints_, QKeySequence(Qt::Key_Shift));
    requested_ = {control, shift};
    if (tapBound_[0] || tapBound_[1]) modifiers_.start();
}

void GlobalShortcut::setGridKey(Qt::Key key)
{
    if (!grid_ || gridKey_ == key) return;
    gridKey_ = key;
    gridBound_ = bindShortcut(*grid_, QKeySequence(key));
    if (!gridBound_) KGlobalAccel::self()->setShortcut(grid_.get(), {}, KGlobalAccel::NoAutoloading);
}

void GlobalShortcut::setFallback(bool needed)
{
    if (!needed) {
        fallback_.reset();
        fallbackBound_ = false;
        return;
    }
    if (fallback_ || !grid_) return;
    fallback_ = std::make_unique<QAction>(pp::text("Open grid without an ISO key", "شبکه با کیبورد بدون کلید ISO"));
    fallback_->setObjectName("GridWithoutISO");
    fallback_->setProperty("componentName", component);
    fallback_->setProperty("componentDisplayName", pp::text("Personal Pointer", "نشانگر شخصی"));
    fallback_->setAutoRepeat(false);
    connect(fallback_.get(), &QAction::triggered, this, &GlobalShortcut::gridRequested);
    fallbackBound_ = bindShortcut(*fallback_, QKeySequence(Qt::META | Qt::ALT | Qt::Key_Space));
}

QString GlobalShortcut::status(const QString &gridLabel, bool fallbackOnly) const
{
    const auto off = pp::text("Off", "خاموش");
    const auto unavailable = pp::text("Unavailable", "آزاد نیست");
    return pp::text("Grid %1  ·  Free move %2  ·  Hints %3", "شبکه %1  ·  حرکت آزاد %2  ·  شماره‌ها %3")
        .arg((fallbackOnly ? fallbackBound_ : gridBound_) ? gridLabel : unavailable,
             !requested_[0] ? off : tapBound_[0] ? QStringLiteral("\u2066Ctrl\u2069") : unavailable,
             !requested_[1] ? off : tapBound_[1] ? QStringLiteral("\u2066Shift\u2069") : unavailable);
}

bool GlobalShortcut::handlesTap(TapModifier modifier) const
{
    return tapBound_[std::size_t(modifier)] && modifiers_.ready(modifier);
}

void GlobalShortcut::suspend()
{
    // KGlobalAccel marks a destroyed action inactive while keeping its saved shortcut.
    setFallback(false);
    grid_.reset();
    free_.reset();
    hints_.reset();
    gridKey_ = Qt::Key_unknown;
    gridBound_ = false;
    tapBound_ = {};
    modifiers_.stop();
}
