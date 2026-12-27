#include "ui/PhysicalKey.h"
#include "SettingsWindow.h"
#include "ui/Language.h"

#include "ui/Appearance.h"
#include "ui/MotionPad.h"
#include "ui/Practice.h"
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QStyle>
#include <QStylePainter>
#include <QTimer>
#include <QVBoxLayout>
#include <array>

#include <algorithm>

namespace
{

QLabel *wrapLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    return label;
}

QLabel *shortcut(QGridLayout *layout, int row, const QString &operation, const QString &keys)
{
    auto *description = wrapLabel(operation, layout->parentWidget());
    layout->addWidget(description, row, 1);
    auto *key = new QLabel(keys, layout->parentWidget());
    key->setTextFormat(Qt::PlainText);
    key->setLayoutDirection(Qt::LeftToRight);
    key->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    key->setAlignment(Qt::AlignCenter);
    key->setObjectName("key");
    key->setMinimumHeight(32);
    layout->addWidget(key, row, 0);
    return key;
}

class CalibrationDialog final : public QDialog
{
public:
    CalibrationDialog(const pp::KeyProfile &profile, QWidget *parent)
        : QDialog(parent)
        , m_draft(profile)
    {
        setWindowTitle(pp::text("Map keyboard positions", "تنظیم کلیدهای شبکه"));
        setLayoutDirection(pp::direction());
        setMinimumWidth(380);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(20, 20, 20, 20);
        layout->setSpacing(12);
        layout->addWidget(wrapLabel(pp::text("Choose a position, then press its new physical key.",
                                        "جای کلید رو انتخاب کن، بعد کلید فیزیکی دلخواه رو بزن."),
            this));
        auto *form = new QFormLayout;
        m_positions = new QComboBox(this);
        m_positions->setLayoutDirection(Qt::LeftToRight);
        m_positions->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        for (const auto &cell : pp::partition(QRect(0, 0, 3840, 1080))) {
            m_positions->addItem(cell.label);
        }
        form->addRow(pp::text("Position", "جای کلید"), m_positions);
        m_value = new QLabel(this);
        m_value->setTextFormat(Qt::PlainText);
        form->addRow(pp::text("Current scan code", "کد فیزیکی فعلی"), m_value);
        layout->addLayout(form);

        m_capture = new QPushButton(pp::text("Capture key", "دریافت کلید"), this);
        m_capture->setAutoDefault(false);
        m_capture->installEventFilter(this);
        layout->addWidget(m_capture);
        m_status = wrapLabel({}, this);
        m_status->setMinimumHeight(m_status->fontMetrics().height() * 2);
        layout->addWidget(m_status);

        auto *buttons = new QDialogButtonBox(this);
        auto *apply = buttons->addButton(pp::text("Save", "ذخیره"), QDialogButtonBox::AcceptRole);
        auto *reset = buttons->addButton(
            pp::text("Restore defaults", "برگرداندن پیش‌فرض"), QDialogButtonBox::ResetRole);
        auto *cancel = buttons->addButton(pp::text("Cancel", "لغو"), QDialogButtonBox::RejectRole);
        for (auto *button : { apply, reset, cancel }) {
            button->setMinimumHeight(34);
            button->setAutoDefault(false);
        }
        layout->addWidget(buttons);

        connect(m_positions, &QComboBox::currentIndexChanged, this, [this] {
            disarm();
            updateValue();
        });
        connect(m_capture, &QPushButton::clicked, this, [this] {
            m_armed = true;
            m_capture->setFocus();
            m_capture->setText(pp::text("Press a key", "کلید رو بزن"));
            m_status->setText(pp::text("Press Esc to cancel.", "برای لغو، Esc رو بزن."));
        });
        connect(apply, &QPushButton::clicked, this, &QDialog::accept);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        connect(reset, &QPushButton::clicked, this, [this] {
            m_draft = pp::KeyProfile::defaults();
            disarm();
            updateValue();
            m_status->setText(pp::text("Defaults restored. Select Save to apply.",
                "پیش‌فرض‌ها برگشتن. برای اعمال، ذخیره رو بزن."));
        });
        updateValue();
    }

    const pp::KeyProfile &profile() const { return m_draft; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched != m_capture || !m_armed) {
            return QDialog::eventFilter(watched, event);
        }
        if (event->type() == QEvent::FocusOut || event->type() == QEvent::WindowDeactivate) {
            disarm();
            m_status->clear();
            return false;
        }
        if (event->type() == QEvent::ShortcutOverride) {
            event->accept();
            return true;
        }
        if (event->type() != QEvent::KeyPress || !m_capture->hasFocus() || !isActiveWindow()) {
            return QDialog::eventFilter(watched, event);
        }
        auto &key = *static_cast<QKeyEvent *>(event);
        if (key.key() == Qt::Key_Escape) {
            disarm();
            m_status->clear();
        } else if (!key.isAutoRepeat()) {
            capture(key);
        }
        return true;
    }

private:
    void disarm()
    {
        m_armed = false;
        m_capture->setText(pp::text("Capture key", "دریافت کلید"));
    }

    void updateValue()
    {
        const auto index = m_positions->currentIndex();
        if (index >= 0) {
            m_value->setText(QString::number(m_draft.scans.at(std::size_t(index))));
        }
    }

    void capture(const QKeyEvent &event)
    {
        const int index = m_positions->currentIndex();
        const quint32 scan = pp::physicalKey(event);
        constexpr auto modifiers = Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;
        if (index < 0 || !scan || event.modifiers().testAnyFlags(modifiers)) {
            m_status->setText(pp::text("Press a single key without modifiers.",
                "یه کلید معمولی رو به‌تنهایی بزن."));
            return;
        }
        pp::KeyProfile candidate = m_draft;
        auto &destination = candidate.scans.at(std::size_t(index));
        const auto existing = std::find(candidate.scans.begin(), candidate.scans.end(), scan);
        const bool swapped = existing != candidate.scans.end() && &*existing != &destination;
        if (swapped) {
            std::swap(destination, *existing);
        } else {
            destination = scan;
        }
        if (!candidate.isValid()) {
            m_status->setText(pp::text("This key is reserved or unavailable.",
                "این کلید برای یه فرمان رزرو شده یا قابل‌استفاده نیست."));
            return;
        }
        m_draft = candidate;
        disarm();
        updateValue();
        m_status->setText(swapped
                ? pp::text("Two keys swapped. Select Save to apply.", "جای 2 کلید عوض شد. ذخیره رو بزن.")
                : pp::text("Key captured. Select Save to apply.", "کلید ثبت شد. ذخیره رو بزن."));
    }

    pp::KeyProfile m_draft;
    QComboBox *m_positions = nullptr;
    QLabel *m_value = nullptr;
    QPushButton *m_capture = nullptr;
    QLabel *m_status = nullptr;
    bool m_armed = false;
};

} // namespace

void SettingsWindow::setKeyProfile(const pp::KeyProfile &profile)
{
    if (profile.isValid()) {
        m_keyProfile = profile;
        syncGridUi();
    }
}

void SettingsWindow::setGridLayout(pp::GridLayout layout)
{
    layout_ = layout;
    const QSignalBlocker blocker(m_gridType);
    m_gridType->setCurrentIndex(int(layout));
    m_calibration->setVisible(layout == pp::GridLayout::Keyboard);
    syncGridUi();
}

void SettingsWindow::syncGridUi()
{
    using pp::text;
    const bool home = layout_ == pp::GridLayout::HomeRow;
    labelSettings_->setVisible(home);
    clickOnPoint_->setVisible(home);
    sample_->setLayoutPreview(layout_, m_keyProfile);
    practice_->configure(layout_, m_keyProfile, preferences_.clickOnPoint);
    if (home) {
        previewTitle_->setText(text("Six-band labels", "حروف شبکه‌ی 6 نواری"));
        layoutHelp_->setText(text(
            "Three keys move to a cell. Press Enter to click, Shift+Enter to right-click, or Esc to leave the pointer there.",
            "با 3 حرف به مرکز خونه برو. ⁦Enter⁩ کلیک می‌کنه، ⁦Shift+Enter⁩ راست‌کلیک می‌کنه و ⁦Esc⁩ ماوس رو همون‌جا می‌ذاره."));
        intro_->setText(preferences_.clickOnPoint
                ? text(
                      "Try F G L, then J, or choose your own code. Click a dot to set a new goal. This exercise never moves your mouse.",
                      "مثلاً ⁦F G L⁩ و بعد ⁦J⁩ رو بزن. با کلیک روی هر نقطه میتونی هدف تمرین رو عوض کنی. ماوس واقعی تکون نمی‌خوره.")
                : text("Try F G L, then J and Enter. Pick another goal on the map. Your mouse stays put.",
                      "مثلاً ⁦F G L⁩ و بعد ⁦J⁩ رو بزن. با ⁦Enter⁩ تأیید کن. برای تغییر هدف، روی نقشه بزن. ماوس واقعی تکون نمی‌خوره."));
    } else if (layout_ == pp::GridLayout::Classic) {
        previewTitle_->setText(text("Classic grid", "شبکه‌ی کلاسیک"));
        layoutHelp_->setText(text(
            "Choose an area twice, then one of 12 points. Practice and all grid shortcuts now use this layout.",
            "2 بار ناحیه رو انتخاب کن و بعد یکی از 12 نقطه رو بزن. تمرین و میانبر شبکه هم از همین طرح استفاده می‌کنن."));
        intro_->setText(text("Try F, G, then H. Each key narrows the area. The last key simulates one click.",
            "برای تمرین، ⁦F⁩ و بعد ⁦G⁩ رو بزن تا محدوده کوچیک‌تر بشه. با ⁦H⁩ کلیک رو شبیه‌سازی کن."));
    } else {
        previewTitle_->setText(text("Keyboard map", "نقشه‌ی کیبورد"));
        layoutHelp_->setText(text(
            "Each key narrows the selection. In live control, Caps Lock clicks after each move. Keep it off for manual clicks.",
            "هر کلید محدوده رو کوچیک‌تر می‌کنه. اگه ⁦Caps Lock⁩ روشن باشه، توی حالت واقعی هر حرکت با یه کلیک همراه میشه."));
        intro_->setText(text(
            "Pick keys to zoom, then Enter to confirm. This practice never clicks, even with Caps Lock on.",
            "با هر کلید به نقطه نزدیک‌تر شو و آخرش ⁦Enter⁩ رو بزن. این تمرین حتی با روشن‌بودن ⁦Caps Lock⁩ کلیک واقعی نمی‌کنه."));
    }
}

bool SettingsWindow::calibrationActive() const
{
    return m_calibrationActive;
}

void SettingsWindow::calibrateKeys()
{
    if (m_calibrationActive) {
        return;
    }
    m_calibrationActive = true;
    CalibrationDialog dialog(m_keyProfile, this);
    const int result = dialog.exec();
    m_calibrationActive = false;
    if (result == QDialog::Accepted && dialog.profile() != m_keyProfile) {
        emit keyProfileChanged(dialog.profile());
    }
}

namespace
{
using pp::Symbol;
using pp::text;

QString titleFor(int index)
{
    switch (index) {
    case 1:
        return text("Appearance and grid", "ظاهر و شبکه");
    case 2:
        return text("Motion and shortcuts", "حرکت و میانبرها");
    case 3:
        return text("Key guide", "راهنمای کلیدها");
    default:
        return text("Pointer control", "کنترل نشانگر");
    }
}

// QSS text-align mirrors the icon and the caption independently on some
// RTL styles. Keep the pair together, and let the platform draw the button.
class MenuButton final : public QPushButton
{
public:
    using QPushButton::QPushButton;

protected:
    void paintEvent(QPaintEvent *event) override
    {
        if (text().isEmpty()) return QPushButton::paintEvent(event);
        QStyleOptionButton option;
        initStyleOption(&option);
        option.text.clear();
        option.icon = QIcon();
        QStylePainter painter(this);
        painter.drawControl(QStyle::CE_PushButton, option);
        const auto bounds = rect().adjusted(12, 0, -12, 0);
        const auto pos
            = QStyle::visualRect(layoutDirection(), rect(), QRect(bounds.left(), (height() - 20) / 2, 20, 20));
        icon().paint(&painter, pos, Qt::AlignCenter, QIcon::Normal, isChecked() ? QIcon::On : QIcon::Off);
        auto f = font();
        if (isChecked()) f.setWeight(QFont::DemiBold);
        painter.setFont(f);
        const auto caption = QStyle::visualRect(layoutDirection(), rect(), bounds.adjusted(30, 0, 0, 0));
        painter.setPen(isChecked() ? property("selectedInk").value<QColor>() : palette().buttonText().color());
        painter.drawText(caption,
            Qt::AlignAbsolute | Qt::AlignVCenter | (isRightToLeft() ? Qt::AlignRight : Qt::AlignLeft),
            painter.fontMetrics().elidedText(text(), Qt::ElideRight, caption.width()));
    }
};

QPushButton *button(const QString &label, const QString &name, Symbol icon = Symbol::Cross)
{
    const bool menu = name.startsWith("navigation") || name == "quit" || name == "pause" || name == "language";
    auto *b = menu ? new MenuButton(label) : new QPushButton(label);
    b->setObjectName(name);
    b->setAccessibleName(label);
    if (menu) b->setProperty("navigation", true);
    b->setMinimumHeight(40);
    b->setIconSize({ 19, 19 });
    if (icon != Symbol::Cross) b->setProperty("symbol", int(icon));
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

QLabel *heading(const QString &title)
{
    auto *label = new QLabel(title);
    // A wider fallback font must not push adjacent buttons off a narrow page.
    label->setWordWrap(true);
    label->setObjectName("heading");
    return label;
}

QLabel *note(const QString &label)
{
    auto *hint = wrapLabel(label, nullptr);
    hint->setObjectName("muted");
    return hint;
}

QFrame *rule()
{
    auto *line = new QFrame;
    line->setObjectName("rule");
    line->setFixedHeight(1);
    return line;
}

QVBoxLayout *panel(QVBoxLayout *parent)
{
    auto *box = new QFrame;
    box->setObjectName("section");
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);
    parent->addWidget(box);
    return layout;
}

QVBoxLayout *page(QStackedWidget *tabs)
{
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setFocusPolicy(Qt::NoFocus);
    auto *content = new QWidget;
    content->setObjectName("page");
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(3, 3, 3, 8);
    layout->setSpacing(18);
    scroll->setWidget(content);
    tabs->addWidget(scroll);
    return layout;
}

// Paint the current value and chevron consistently across desktop styles.
// Keep the native combo box keyboard handling, popup and accessibility.
class LayoutCombo final : public QComboBox
{
public:
    LayoutCombo() { setView(new QListView); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QStylePainter painter(this);
        QStyleOptionComboBox option;
        initStyleOption(&option);
        option.currentText.clear();
        painter.drawComplexControl(QStyle::CC_ComboBox, option);
        const bool rtl = isRightToLeft();
        const auto box = rect().adjusted(rtl ? 42 : 15, 0, rtl ? -15 : -42, 0);
        painter.setPen(palette().color(QPalette::Text));
        painter.drawText(box, Qt::AlignVCenter | Qt::AlignAbsolute | (rtl ? Qt::AlignRight : Qt::AlignLeft),
            fontMetrics().elidedText(currentText(), Qt::ElideRight, box.width()));
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(rtl ? 22 : width() - 22, height() / 2);
        painter.setPen(QPen(palette().color(QPalette::Text), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolyline(QPolygonF { { -5, -2 }, { 0, 3 }, { 5, -2 } });
    }
};

class Switch final : public QCheckBox
{
public:
    explicit Switch(const QString &label)
        : QCheckBox(label)
    {
        setMinimumHeight(38);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
    }
    QSize sizeHint() const override { return { qMin(260, fontMetrics().horizontalAdvance(text()) + 68), 38 }; }
    QSize minimumSizeHint() const override { return { 90, 38 }; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override
    {
        return qMax(
            38, fontMetrics().boundingRect(0, 0, qMax(40, w - 66), 200, Qt::TextWordWrap, text()).height() + 10);
    }
    bool hitButton(const QPoint &pos) const override { return rect().contains(pos); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        auto accent = palette().color(QPalette::Highlight);
        const auto ink = palette().color(QPalette::WindowText);
        if (!isEnabled()) p.setOpacity(.54);
        if (hasFocus()) {
            p.setPen(QPen(accent, 1.8));
            p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 6, 6);
        }
        const auto track = QStyle::visualRect(layoutDirection(), rect(), { width() - 48, (height() - 24) / 2, 43, 24 });
        const auto label = QStyle::visualRect(layoutDirection(), rect(), { 5, 0, width() - 64, height() });
        p.setPen(ink);
        p.drawText(label,
            Qt::AlignVCenter | Qt::AlignAbsolute | (isRightToLeft() ? Qt::AlignRight : Qt::AlignLeft)
                | Qt::TextWordWrap,
            text());
        p.setPen(Qt::NoPen);
        const auto off = palette().color(QPalette::Mid);
        auto fill = isChecked() ? accent : off;
        p.setBrush(underMouse() ? fill.lighter(110) : fill);
        p.drawRoundedRect(track, 12, 12);
        p.setBrush(isChecked() ? palette().color(QPalette::HighlightedText) : QColor(Qt::white));
        const bool right = isChecked() != isRightToLeft();
        p.drawEllipse(QPointF(track.left() + (right ? 31 : 12), track.top() + 12), 8., 8.);
    }
};

QSlider *rangeRow(
    QVBoxLayout *layout, const QString &title, const char *name, int min, int max, int value, const QString &format)
{
    auto *labels = new QHBoxLayout;
    auto *caption = wrapLabel(title, nullptr);
    auto *readout = new QLabel;
    readout->setObjectName("readout");
    readout->setLayoutDirection(Qt::LeftToRight);
    labels->addWidget(caption, 1);
    labels->addWidget(readout);
    layout->addLayout(labels);
    auto *slider = new QSlider(Qt::Horizontal);
    slider->setAccessibleName(title);
    caption->setBuddy(slider);
    slider->setObjectName(name);
    slider->setLayoutDirection(Qt::LeftToRight);
    slider->setRange(min, max);
    slider->setSingleStep(max > 200 ? 10 : 1);
    slider->setPageStep(max > 200 ? 50 : 5);
    slider->setMinimumHeight(27);
    slider->setCursor(Qt::PointingHandCursor);
    slider->setTracking(false);
    slider->setValue(value);
    const auto display = [readout, format](int n) { readout->setText(format.arg(n)); };
    display(value);
    QObject::connect(slider, &QSlider::valueChanged, slider, display);
    QObject::connect(slider, &QSlider::sliderMoved, slider, display);
    layout->addWidget(slider);
    return slider;
}

void pairRow(QVBoxLayout *parent, QWidget *title, QWidget *control)
{
    auto *row = new QHBoxLayout;
    row->setSpacing(10);
    row->addWidget(title, 1);
    row->addWidget(control);
    parent->addLayout(row);
}
}

SettingsWindow::SettingsWindow(pp::Desktop desktop)
    : desktop_(desktop)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    setObjectName("settings");
    setAttribute(Qt::WA_StyledBackground);
    setMinimumSize(460, 390);
    const auto screen = QGuiApplication::primaryScreen();
    const auto available = screen ? screen->availableGeometry().size() : QSize(1280, 800);
    resize(std::min(1060, available.width() - 36), std::min(840, available.height() - 60));
    build();
    connect(new QShortcut(QKeySequence(Qt::Key_Escape), this), &QShortcut::activated, this, &QWidget::hide);
    for (int i = 0; i < 4; ++i) {
        auto *shortcut = new QShortcut(QKeySequence(QString("Ctrl+%1").arg(i + 1)), this);
        connect(shortcut, &QShortcut::activated, this, [this, i] { selectPage(i); });
    }
    for (const int step : { -1, 1 }) {
        auto *shortcut = new QShortcut(QKeySequence(desktop_ == pp::Desktop::MacOS ? (step == 1 ? "Meta+Tab" : "Meta+Shift+Tab")
                                                                                           : (step == 1 ? "Ctrl+Tab" : "Ctrl+Shift+Tab")), this);
        connect(shortcut, &QShortcut::activated, this,
            [this, step] { selectPage((tabs_->currentIndex() + step + tabs_->count()) % tabs_->count()); });
    }
    connect(new QShortcut(QKeySequence::Find, this), &QShortcut::activated, this, [this] {
        selectPage(3);
        auto *filter = contents_->findChild<QLineEdit *>("filter");
        filter->setFocus();
        filter->selectAll();
    });
}

void SettingsWindow::build()
{
    const auto current = tabs_ ? tabs_->currentIndex() : 0;
    if (contents_) {
        layout()->removeWidget(contents_);
        contents_->hide();
        contents_->deleteLater();
    }
    setWindowTitle(text("Personal Pointer", "نشانگر شخصی"));
    setLayoutDirection(pp::direction());
    auto f = qApp->font();
    if (pp::persian && QFontDatabase::families().contains("Vazirmatn")) f.setFamily("Vazirmatn");
    if (f.pointSizeF() > 0) f.setPointSizeF(std::max(f.pointSizeF(), pp::persian ? 12. : 10.5));
    setFont(f);
    contents_ = new QWidget(this);
    layout()->addWidget(contents_);
    auto *shell = new QHBoxLayout(contents_);
    shell->setContentsMargins(0, 0, 0, 0);
    shell->setSpacing(0);
    rail_ = new QFrame;
    rail_->setObjectName("rail");
    shell->addWidget(rail_);
    auto *menu = new QVBoxLayout(rail_);
    menu->setSpacing(6);
    auto *identity = new QHBoxLayout;
    identity->setSpacing(10);
    logo_ = new QLabel;
    logo_->setAlignment(Qt::AlignCenter);
    logo_->setPixmap(windowIcon().pixmap(QSize(46, 46), devicePixelRatioF()));
    identity->addWidget(logo_);
    brand_ = new QWidget;
    auto *brand = new QVBoxLayout(brand_);
    brand->setContentsMargins(0, 0, 0, 0);
    brand->setSpacing(2);
    auto *brandName = heading(windowTitle());
    brandName->setObjectName("brand");
    brand->addWidget(brandName);
    const auto desktopLabel = desktop_ == pp::Desktop::KDE ? "KDE" : desktop_ == pp::Desktop::Niri ? "niri"
        : desktop_ == pp::Desktop::Windows ? "Windows" : desktop_ == pp::Desktop::MacOS ? "macOS" : "Wayland";
    auto *version = new QLabel(QString("⁦%1   ·   %2⁩").arg(desktopLabel, QCoreApplication::applicationVersion()));
    version->setObjectName("version");
    version->setAlignment((pp::persian ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignAbsolute | Qt::AlignVCenter);
    brand->addWidget(version);
    identity->addWidget(brand_, 1);
    menu->addLayout(identity);
    menu->addSpacing(22);
    nav_ = new QButtonGroup(rail_);
    const std::array icons { Symbol::Pointer, Symbol::Palette, Symbol::Tune, Symbol::Keyboard };
    for (int i = 0; i < 4; ++i) {
        auto *b = button(titleFor(i), QString("navigation%1").arg(i), icons[i]);
        b->setToolTip(titleFor(i) + QString(desktop_ == pp::Desktop::MacOS ? "   ⁦⌘+%1⁩" : "   ⁦Ctrl+%1⁩").arg(i + 1));
        b->setCheckable(true);
        b->setMinimumHeight(46);
        nav_->addButton(b, i);
        menu->addWidget(b);
    }
    menu->addStretch(1);
    language_ = button(text("فارسی", "English"), "language", Symbol::Globe);
    language_->setAccessibleName(text("Switch to Persian", "تغییر زبان به انگلیسی"));
    pause_ = button({}, "pause", Symbol::Pause);
    quit_ = button(text("Quit completely", "خروج کامل"), "quit", Symbol::Power);
    menu->addWidget(language_);
    menu->addWidget(rule());
    for (auto *b : { pause_, quit_ })
        menu->addWidget(b);
    for (auto *b : { language_, pause_, quit_ }) {
        b->setToolTip(b->accessibleName());
    }
    auto *main = new QWidget;
    main->setObjectName("main");
    auto *center = new QHBoxLayout;
    center->setContentsMargins(0, 0, 0, 0);
    center->addWidget(main);
    main->setMaximumWidth(1060);
    shell->addLayout(center, 1);
    body_ = new QVBoxLayout(main);
    body_->setSpacing(17);
    auto *header = new QHBoxLayout;
    header->setSpacing(12);
    title_ = new QLabel;
    title_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    title_->setObjectName("title");
    header->addWidget(title_, 1);
    badge_ = new QLabel;
    badge_->setObjectName("badge");
    badge_->setAlignment(Qt::AlignCenter);
    header->addWidget(badge_);
    close_ = button(text("Close", "بستن"), "close");
    close_->setToolTip(text("Close settings  ·  Esc", "بستن تنظیمات با Esc"));
    header->addWidget(close_);
    body_->addLayout(header);
    body_->addWidget(rule());
    error_ = wrapLabel({}, contents_);
    error_->setObjectName("feedback");
    error_->hide();
    body_->addWidget(error_);
    tabs_ = new QStackedWidget;
    tabs_->setObjectName("pages");
    body_->addWidget(tabs_, 1);
    buildControl(page(tabs_));
    buildPreferences(page(tabs_));
    buildMovement(page(tabs_));
    buildGuide(page(tabs_));
    connect(nav_, &QButtonGroup::idClicked, this, &SettingsWindow::selectPage);
    connect(tabs_, &QStackedWidget::currentChanged, this, [this](int i) {
        nav_->button(i)->setChecked(true);
        title_->setText(titleFor(i));
    });
    selectPage(current);
    connect(quit_, &QPushButton::clicked, this, &SettingsWindow::quitRequested);
    connect(close_, &QPushButton::clicked, this, &QWidget::hide);
    connect(pause_, &QPushButton::clicked, this, [this] {
        auto draft = preferences_;
        draft.enabled = !draft.enabled;
        savePreferences(draft);
    });
    connect(language_, &QPushButton::clicked, this, [this] {
        QSettings settings;
        settings.setValue("language", pp::persian ? "en" : "fa");
        settings.sync();
        if (settings.status() != QSettings::NoError) {
            showFeedback(text("Could not save the language.", "زبان برنامه ذخیره نشد."), true);
            return;
        }
        pp::persian = !pp::persian;
        build();
        emit languageChanged();
        language_->setFocus();
    });
    adjustLayout();
    applyTheme();
    setPermission(ready_, pending_, preferences_.enabled, remembered_);
    setGridLayout(layout_);
    setShortcutStatus(shortcutText_);
    if (isVisible()) contents_->show();
}

void SettingsWindow::selectPage(int index)
{
    if (index < 0 || index >= tabs_->count()) return;
    tabs_->setCurrentIndex(index);
    nav_->button(index)->setChecked(true);
    title_->setText(titleFor(index));
    if (index == 0 && practice_) practice_->setFocus(Qt::OtherFocusReason);
}

void SettingsWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (contents_) adjustLayout();
}

void SettingsWindow::adjustLayout()
{
    const bool compact = width() < 846;
    const bool tiny = width() < 625;
    title_->setWordWrap(tiny);
    const int inset = tiny ? 14 : width() < 985 ? 25 : 42;
    const int top = height() < 650 ? 13 : height() < 810 ? 22 : 34;
    body_->setContentsMargins(inset, top, inset, top / 2);
    body_->setSpacing(tiny ? 10 : height() > 860 ? 22 : 15);
    rail_->setFixedWidth(compact ? 68 : pp::persian ? 230 : 263);
    rail_->layout()->setContentsMargins(compact ? 8 : 15, top, compact ? 8 : 15, top);
    brand_->setVisible(!compact);
    rail_->layout()->itemAt(1)->spacerItem()->changeSize(0, height() < 530 ? 3 : 22);
    for (auto *b : rail_->findChildren<QPushButton *>()) {
        b->setMinimumHeight(height() < 490 ? 34 : 44);
        if (b->property("compact").isValid() && b->property("compact").toBool() == compact) continue;
        b->setProperty("compact", compact);
        const auto label = b == language_ ? text("فارسی", "English") : b->accessibleName();
        b->setText(compact ? QString {} : label);
        b->style()->unpolish(b);
        b->style()->polish(b);
    }
    close_->setVisible(!tiny);
    practice_->setFixedHeight(std::clamp(height() - 425, 292, width() < 650 ? 354 : 505));
    accessLine_->setDirection(tiny ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    modes_->setDirection(tiny && desktop_ == pp::Desktop::KDE ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    preview_->setText(tiny ? text("Full screen", "تمام‌صفحه")
                           : text("Full-screen practice", "تمرین تمام‌صفحه"));
}

void SettingsWindow::buildControl(QVBoxLayout *layout)
{
    auto *access = panel(layout);
    auto *line = new QHBoxLayout;
    line->setSpacing(16);
    accessLine_ = line;
    auto *summary = new QVBoxLayout;
    summary->setSpacing(5);
    accessTitle_ = heading({});
    summary->addWidget(accessTitle_);
    m_status = note({});
    m_status->setObjectName("status");
    summary->addWidget(m_status);
    line->addLayout(summary, 1);
    m_enable = button(text("Enable control", "فعال‌کردن کنترل"), "enable", Symbol::Shield);
    m_enable->setProperty("primary", true);
    m_stop = button({}, "revoke");
    line->addWidget(m_enable);
    line->addWidget(m_stop);
    access->addLayout(line);
    remember_ = new Switch(text("Ask KDE to remember access", "مجوز رو برای دفعات بعد هم ذخیره کن"));
    remember_->setObjectName("remember");
    remember_->setChecked(preferences_.rememberAccess);
    access->addWidget(remember_);
    connect(remember_, &QCheckBox::clicked, this, [this](bool on) {
        auto draft = preferences_;
        draft.rememberAccess = on;
        savePreferences(draft);
    });
    modes_ = new QBoxLayout(QBoxLayout::LeftToRight);
    m_activate = button(text("Open grid", "بازکردن شبکه"), "grid", Symbol::Grid);
    m_activate->setProperty("primary", true);
    m_free = button(text("Free move", "حرکت آزاد"), "free", Symbol::Pointer);
    m_hints = button(text("Number hints", "کلیک با شماره"), "hints", Symbol::Target);
    for (auto *b : { m_activate, m_free, m_hints })
        modes_->addWidget(b, 1);
    access->addLayout(modes_);

    auto *exercise = new QVBoxLayout;
    exercise->setSpacing(8);
    auto *line1 = new QHBoxLayout;
    line1->addWidget(heading(text("Keyboard practice", "تمرین با کیبورد")), 1);
    auto *replay = button({}, "replay", Symbol::Reset);
    replay->setAccessibleName(text("Restart practice", "شروع دوباره‌ی تمرین"));
    replay->setToolTip(replay->accessibleName());
    replay->setFixedWidth(42);
    line1->addWidget(replay);
    preview_ = button(text("Full-screen practice", "تمرین تمام‌صفحه"), "preview", Symbol::Expand);
    line1->addWidget(preview_);
    exercise->addLayout(line1);
    intro_ = note({});
    intro_->setObjectName("practiceInstructions");
    exercise->addWidget(intro_);
    layout->addLayout(exercise);
    practice_ = new Practice(this);
    layout->addWidget(practice_);
    auto *hint = new QHBoxLayout;
    hint->setSpacing(12);
    m_shortcutStatus = note({});
    m_shortcutStatus->setObjectName("shortcutStatus");
    hint->addWidget(m_shortcutStatus, 1);
    auto *guide = button(text("Key guide", "راهنمای کلیدها"), "showGuide", Symbol::Keyboard);
    hint->addWidget(guide);
    layout->addLayout(hint);
    layout->addStretch();
    connect(guide, &QPushButton::clicked, this, [this] { selectPage(3); });
    connect(replay, &QPushButton::clicked, this, &SettingsWindow::focusPractice);
    connect(m_enable, &QPushButton::clicked, this, &SettingsWindow::requestPermission);
    connect(m_stop, &QPushButton::clicked, this, &SettingsWindow::stopPermission);
    connect(m_activate, &QPushButton::clicked, this, &SettingsWindow::startGrid);
    connect(m_free, &QPushButton::clicked, this, &SettingsWindow::startFree);
    connect(m_hints, &QPushButton::clicked, this, &SettingsWindow::startHints);
    connect(preview_, &QPushButton::clicked, this, &SettingsWindow::startPreview);
}

void SettingsWindow::buildPreferences(QVBoxLayout *layout)
{
    auto *appearance = panel(layout);
    auto *reset = button(text("Reset", "پیش‌فرض"), "resetAppearance", Symbol::Reset);
    pairRow(appearance, heading(text("Window theme", "پوسته‌ی برنامه")), reset);
    auto *options = new QHBoxLayout;
    options->setSpacing(6);
    themes_ = new QButtonGroup(contents_);
    const std::array names { text("System", "سیستم"), text("Light", "روشن"), text("Dark", "تیره") };
    const std::array icons { Symbol::Screen, Symbol::Light, Symbol::Dark };
    for (int i = 0; i < 3; ++i) {
        auto *b = button(names[i], QString("theme%1").arg(i), icons[i]);
        b->setProperty("segment", true);
        b->setCheckable(true);
        themes_->addButton(b, i);
        options->addWidget(b, 1);
    }
    appearance->addLayout(options);
    themes_->button(preferences_.theme)->setChecked(true);
    connect(themes_, &QButtonGroup::idClicked, this, [this](int id) {
        auto draft = preferences_;
        draft.theme = id;
        savePreferences(draft);
    });
    auto *colors = new QHBoxLayout;
    colors->addWidget(note(text("Accent color", "رنگ اصلی")), 1);
    colors->setSpacing(6);
    swatches_ = new QButtonGroup(contents_);
    const std::array labels { text("Blue", "آبی"), text("Mint", "نعنایی"), text("Violet", "بنفش"),
        text("Rose", "صورتی"), text("Amber", "کهربایی") };
    for (int i = 0; i < 5; ++i) {
        auto *b = button({}, QString("accent%1").arg(i));
        b->setAccessibleName(labels[i]);
        b->setToolTip(labels[i]);
        b->setCheckable(true);
        b->setFixedSize(36, 36);
        swatches_->addButton(b, i);
        colors->addWidget(b);
    }
    swatches_->button(preferences_.accent)->setChecked(true);
    appearance->addLayout(colors);
    connect(swatches_, &QButtonGroup::idClicked, this, [this](int id) {
        auto draft = preferences_;
        draft.accent = id;
        savePreferences(draft);
    });

    auto *grid = panel(layout);
    grid->addWidget(heading(text("Grid layout", "چیدمان شبکه")));
    m_gridType = new LayoutCombo;
    m_gridType->setObjectName("layout");
    m_gridType->setAccessibleName(
        text("Grid for shortcuts, practice and live control", "طرح شبکه برای میانبرها، تمرین و کنترل ماوس"));
    m_gridType->setMinimumHeight(43);
    m_gridType->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_gridType->addItem(text("Six bands  ·  45 × 23", "‏6 نوار عمودی  ·  ⁦45 × 23⁩"));
    m_gridType->addItem(text("Classic  ·  Three stages", "کلاسیک  ·  3 مرحله"));
    m_gridType->addItem(text("Keyboard map  ·  Caps Lock auto-click",
        "نقشه‌ی کیبورد  ·  کلیک خودکار با ⁦Caps Lock⁩"));
    grid->addWidget(m_gridType);
    layoutHelp_ = note({});
    grid->addWidget(layoutHelp_);
    clickOnPoint_ = new Switch(
        text("Click on release of a point key in the 3 × 3 grid", "با رهاکردن کلید یکی از 9 نقطه، کلیک کن"));
    clickOnPoint_->setObjectName("clickOnPoint");
    clickOnPoint_->setChecked(preferences_.clickOnPoint);
    grid->addWidget(clickOnPoint_);
    connect(clickOnPoint_, &QCheckBox::clicked, this, [this](bool on) {
        auto draft = preferences_;
        draft.clickOnPoint = on;
        savePreferences(draft);
        syncGridUi();
    });
    m_calibration = button(text("Map physical keys", "تنظیم کلیدهای فیزیکی"), "calibrate", Symbol::Keyboard);
    grid->addWidget(m_calibration);
    connect(m_calibration, &QPushButton::clicked, this, &SettingsWindow::calibrateKeys);
    connect(m_gridType, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index < 0 || index > 2) return;
        QSettings settings;
        settings.setValue("gridLayout", index);
        settings.sync();
        if (settings.status() != QSettings::NoError) {
            setGridLayout(layout_);
            showFeedback(text("Could not save the layout.", "طرح شبکه ذخیره نشد."), true);
            return;
        }
        setGridLayout(static_cast<pp::GridLayout>(index));
        emit gridLayoutChanged(layout_);
    });

    auto *visual = panel(layout);
    auto *tryGrid = button(text("Preview grid", "پیش‌نمایش شبکه"), "tryGrid", Symbol::Expand);
    tryGrid->setVisible(desktop_ != pp::Desktop::Practice);
    previewTitle_ = heading({});
    previewTitle_->setObjectName("layoutPreviewTitle");
    pairRow(visual, previewTitle_, tryGrid);
    connect(tryGrid, &QPushButton::clicked, this, &SettingsWindow::startPreview);
    sample_ = new pp::GridSample(nullptr);
    sample_->setObjectName("gridSample");
    sample_->setOptions(preferences_);
    visual->addWidget(sample_);
    labelSettings_ = new QWidget;
    auto *sliderRows = new QVBoxLayout(labelSettings_);
    sliderRows->setContentsMargins(0, 0, 0, 0);
    sliderRows->setSpacing(10);
    visual->addWidget(labelSettings_);
    const auto percent = QStringLiteral("⁦%1%⁩");
    scale_ = rangeRow(sliderRows, text("Letter size", "اندازه‌ی حروف"), "labelScale", 80, 130,
        preferences_.labelScale, percent);
    opacity_ = rangeRow(sliderRows, text("Label background opacity", "تیرگی زمینه‌ی حروف"),
        "labelOpacity", 50, 100, preferences_.labelOpacity, percent);
    for (auto *slider : { scale_, opacity_ }) {
        connect(slider, &QSlider::sliderMoved, this, &SettingsWindow::refreshAppearance);
        connect(slider, &QSlider::valueChanged, this, [this] {
            auto draft = preferences_;
            draft.labelScale = scale_->value();
            draft.labelOpacity = opacity_->value();
            savePreferences(draft);
        });
    }
    connect(reset, &QPushButton::clicked, this, [this] {
        auto draft = preferences_;
        const pp::Preferences defaults;
        draft.theme = defaults.theme;
        draft.accent = defaults.accent;
        draft.labelOpacity = defaults.labelOpacity;
        draft.labelScale = defaults.labelScale;
        savePreferences(draft);
        themes_->button(preferences_.theme)->setChecked(true);
        swatches_->button(preferences_.accent)->setChecked(true);
        const QScopedValueRollback guard(restoring_, true);
        const auto options = preferences_;
        scale_->setValue(options.labelScale);
        opacity_->setValue(options.labelOpacity);
    });
    layout->addStretch();
}

void SettingsWindow::refreshAppearance()
{
    auto draft = preferences_;
    draft.labelScale = scale_->sliderPosition();
    draft.labelOpacity = opacity_->sliderPosition();
    sample_->setOptions(draft);
}

void SettingsWindow::buildMovement(QVBoxLayout *layout)
{
    auto *motion = panel(layout);
    restore_ = button(text("Reset", "پیش‌فرض"), "resetSpeed", Symbol::Reset);
    pairRow(motion, heading(text("Free movement", "حرکت آزاد")), restore_);
    const auto unit = text("%1 px/s", "%1 پیکسل در ثانیه");
    speed_ = rangeRow(motion, text("Normal speed", "سرعت عادی"), "speed", 160, 900, preferences_.speed, unit);
    precision_
        = rangeRow(motion, text("Precision speed  ·  Hold A", "حرکت دقیق با نگه‌داشتن ⁦A⁩"),
            "precisionSpeed", 30, 150, preferences_.precisionSpeed, unit);
    motion->addWidget(rule());
    boost_ = new Switch(text("Double-tap a direction for 2× speed", "افزایش سرعت با 2 ضربه به کلید جهت"));
    boost_->setObjectName("doubleTap");
    boost_->setChecked(preferences_.doubleTap);
    motion->addWidget(boost_);
    speedNote_ = note({});
    motion->addWidget(speedNote_);
    refreshMotion();
    const auto motionChanged = [this] {
        auto draft = preferences_;
        draft.speed = speed_->value();
        draft.precisionSpeed = precision_->value();
        draft.doubleTap = boost_->isChecked();
        savePreferences(draft);
        refreshMotion();
    };
    for (auto *slider : { speed_, precision_ }) {
        connect(slider, &QSlider::sliderMoved, this, &SettingsWindow::refreshMotion);
        connect(slider, &QSlider::valueChanged, this, motionChanged);
    }
    connect(boost_, &QCheckBox::clicked, this, motionChanged);
    connect(restore_, &QPushButton::clicked, this, [this] {
        const pp::Preferences defaults;
        auto draft = preferences_;
        draft.speed = defaults.speed;
        draft.precisionSpeed = defaults.precisionSpeed;
        draft.doubleTap = defaults.doubleTap;
        savePreferences(draft);
        const QScopedValueRollback guard(restoring_, true);
        speed_->setValue(preferences_.speed);
        precision_->setValue(preferences_.precisionSpeed);
        boost_->setChecked(preferences_.doubleTap);
        refreshMotion();
    });
    motion->addWidget(rule());
    auto *practiceLine = new QHBoxLayout;
    practiceLine->addWidget(heading(text("Test the speed", "آزمایش سرعت")), 1);
    auto *resetPad = button(text("Restart", "شروع دوباره"), "resetPad", Symbol::Reset);
    practiceLine->addWidget(resetPad);
    motion->addLayout(practiceLine);
    motion->addWidget(note(text(
        "Click the field, then use the arrows or I J K L to reach all three circles. Your desktop pointer stays put.",
        "روی کادر بزن و با فلش‌ها یا ⁦I J K L⁩ به هر 3 دایره برس. ماوس واقعی تکون نمی‌خوره.")));
    motionPad_ = new MotionPad;
    motionPad_->setOptions(preferences_);
    motion->addWidget(motionPad_);
    connect(resetPad, &QPushButton::clicked, this, [this] {
        motionPad_->reset();
        motionPad_->setFocus();
    });

    auto *system = panel(layout);
#ifndef PP_NATIVE_DESKTOP
    if (desktop_ == pp::Desktop::KDE) {
        system->addWidget(heading(text("KDE shortcuts and startup", "میانبرها و شروع در KDE")));
        const auto toggle = [this, system](const QString &title, const char *name, bool pp::Preferences::*field) {
            auto *check = new Switch(title);
            check->setObjectName(name);
            check->setChecked(preferences_.*field);
            system->addWidget(check);
            connect(check, &QCheckBox::clicked, this, [this, field](bool on) {
                auto draft = preferences_;
                draft.*field = on;
                savePreferences(draft);
            });
        };
        toggle(text("Tap Ctrl for free movement", "حرکت آزاد با یه ضربه به ⁦Ctrl⁩"), "controlTap",
            &pp::Preferences::controlTap);
        toggle(text("Tap Shift for number hints", "کلیک با شماره با یه ضربه به ⁦Shift⁩"),
            "shiftTap", &pp::Preferences::shiftTap);
        const auto state = pp::Autostart::state();
        auto *startup = new Switch(text("Start in the tray at KDE sign-in", "اجرا کنار ساعت بعد از ورود به KDE"));
        startup->setObjectName("startup");
        startup->setEnabled(state != pp::Autostart::State::Custom);
        startup->setChecked(state == pp::Autostart::State::On);
        system->addWidget(startup);
        if (!startup->isEnabled())
            system->addWidget(note(text("Manage the existing custom startup entry in KDE Settings.",
                "فایل اجرای خودکار سفارشی شده. از تنظیمات KDE تغییرش بده.")));
        connect(startup, &QCheckBox::clicked, this, [this, startup](bool on) {
            if (pp::Autostart::setEnabled(on)) {
                error_->hide();
                return;
            }
            startup->setChecked(!on);
            showFeedback(text("Could not change startup. Check KDE Settings.",
                             "اجرای خودکار تغییر نکرد. تنظیمات KDE رو بررسی کن."),
                true);
        });
        system->addWidget(note(text("A short tap takes up to 280 ms. Normal key combinations still work.",
            "برای فعال‌شدن میانبر، کلید رو تکی بزن و تا 280 میلی‌ثانیه رها کن. ترکیب کلیدها همچنان کار می‌کنه.")));
    } else if (desktop_ == pp::Desktop::Niri) {
        system->addWidget(heading(text("niri shortcut examples", "نمونه‌ی میانبرهای niri")));
        auto *example = new LayoutCombo;
        example->setObjectName("niriExample");
        example->setAccessibleName(text("Keyboard for shortcut examples", "نوع کیبورد برای نمونه‌ی میانبرها"));
        example->setMinimumHeight(40);
        example->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        example->addItem(text("ISO · extra key between left Shift and Z", "‏چپ‌زد  ·  کلید بین ⁦Shift⁩ چپ و ⁦Z⁩‏"));
        example->addItem(text("Standard · no extra key", "استاندارد  ·  بدون چپ‌زد"));
        system->addWidget(example);
        auto *rows = new QGridLayout;
        rows->setColumnStretch(1, 1);
        rows->setHorizontalSpacing(14);
        auto *gridKey = shortcut(rows, 0, text("Open or close the grid", "باز و بسته‌کردن شبکه"), {});
        auto *freeKey = shortcut(rows, 1, text("Toggle free movement", "ورود و خروج از حرکت آزاد"), {});
        system->addLayout(rows);
        auto *info = note({});
        system->addWidget(info);
        auto *copy = button(text("Copy example bindings", "کپی نمونه‌ی میانبرها"), "copyBindings", Symbol::Copy);
        system->addWidget(copy);
        const auto updateExample = [gridKey, freeKey, info](int index) {
            const bool iso = index == 0;
            gridKey->setText(iso ? "<" : "Mod + Alt + Space");
            freeKey->setText(iso ? "Ctrl + <" : "Mod + Alt + F");
            info->setText(iso
                    ? pp::text("This example reserves the ISO key (less) for the grid. Add it to binds only if not configured.",
                        "توی این نمونه چپ‌زد به شبکه اختصاص داره. فقط اگه قبلاً تنظیمش نکردی، این میانبرها رو به ⁦binds⁩ اضافه کن.")
                    : pp::text("Check for conflicts before adding these lines to your niri binds block.",
                        "قبل از اضافه‌کردن این خط‌ها به بخش ⁦binds⁩، تداخل میانبرها رو بررسی کن."));
        };
        connect(example, &QComboBox::currentIndexChanged, this, updateExample);
        updateExample(example->currentIndex());
        connect(copy, &QPushButton::clicked, this, [this, example] {
            const bool iso = example->currentIndex() == 0;
            const auto code = QStringLiteral("%1 repeat=false { spawn \"personal-pointer\" \"--grid\"; }\n"
                                             "%2 repeat=false { spawn \"personal-pointer\" \"--free\"; }")
                                  .arg(iso ? "less" : "Mod+Alt+Space", iso ? "Ctrl+less" : "Mod+Alt+F");
            QApplication::clipboard()->setText(code);
            showFeedback(text("Bindings copied. Your niri configuration is unchanged.",
                             "میانبرها کپی شدن. تنظیمات niri هنوز تغییری نکرده."),
                false);
        });
    } else
#endif
    if (pp::nativeDesktop(desktop_)) {
        const bool mac = desktop_ == pp::Desktop::MacOS;
        system->addWidget(heading(text("Global shortcuts", "میانبرهای سراسری")));
        system->addWidget(note(mac
            ? text("Control + Option + G opens the grid. Control + Option + F starts free movement.",
                   "با ⁦Control + Option + G⁩ شبکه باز میشه و با ⁦Control + Option + F⁩ حرکت آزاد شروع میشه.")
            : text("Ctrl + Alt + G opens the grid. Ctrl + Alt + F starts free movement.",
                   "با ⁦Ctrl + Alt + G⁩ شبکه باز میشه و با ⁦Ctrl + Alt + F⁩ حرکت آزاد شروع میشه.")));
        system->addWidget(note(text("Press Esc to exit. If a click changes focus, the overlay closes. Use Shift + Space for a double-click.",
            "با ⁦Esc⁩ خارج شو. اگه کلیک، پنجره‌ی دیگه‌ای رو فعال کنه، لایه بسته میشه. برای دبل‌کلیک ⁦Shift + Space⁩ رو بزن.")));
        if (mac) system->addWidget(note(text("To revoke system permission, open System Settings → Privacy & Security → Accessibility.",
            "برای لغو دسترسی توی مک به ⁦System Settings → Privacy & Security → Accessibility⁩ برو.")));
    } else {
        system->addWidget(note(text("For desktop control, start the app on KDE Wayland or niri.",
            "برای کنترل نشانگر برنامه رو توی KDE Wayland یا niri باز کن.")));
    }
    layout->addStretch();
}

void SettingsWindow::refreshMotion()
{
    speedNote_->setText(boost_->isChecked()
            ? text("Tap the same direction again within 240 ms and hold for %1 px/s.",
                  "همون جهت رو تا 240 میلی‌ثانیه بعد دوباره بزن و نگه دار تا سرعت به %1 پیکسل در ثانیه برسه.")
                  .arg(2 * speed_->sliderPosition())
            : text("Holding a direction keeps the normal speed.",
                  "تا وقتی جهت رو نگه داری، سرعت ثابت می‌مونه."));
}

void SettingsWindow::buildGuide(QVBoxLayout *layout)
{
    auto *filter = new QLineEdit;
    filter->setObjectName("filter");
    filter->setPlaceholderText(desktop_ == pp::Desktop::MacOS ? text("Find an action or key   ·   ⌘ + F", "جست‌وجوی کلید یا کارکردش   ·   ⁦⌘ + F⁩")
        : text("Find an action or key   ·   Ctrl + F",
        "جست‌وجوی کلید یا کارکردش   ·   ⁦Ctrl + F⁩"));
    filter->setAccessibleName(text("Search shortcuts", "جست‌وجوی میانبرها"));
    filter->setClearButtonEnabled(true);
    filter->setAlignment((pp::persian ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignAbsolute);
    filter->setMinimumHeight(46);
    auto *searchIcon = new QAction(filter);
    searchIcon->setObjectName("searchIcon");
    searchIcon->setEnabled(false);
    filter->addAction(searchIcon, QLineEdit::LeadingPosition);
    layout->addWidget(filter);
    struct Row {
        QString phrase;
        QWidget *action;
        QWidget *keys;
    };
    struct Group {
        QWidget *panel;
        QList<Row> rows;
    };
    QList<Group> groups;
    const auto group
        = [layout, &groups](const QString &title, const std::initializer_list<std::pair<QString, QString>> &entries) {
              auto *section = panel(layout);
              section->addWidget(heading(title));
              auto *rows = new QGridLayout;
              rows->setColumnStretch(1, 1);
              rows->setHorizontalSpacing(12);
              rows->setVerticalSpacing(7);
              section->addLayout(rows);
              Group g { section->parentWidget(), {} };
              int row = 0;
              for (const auto &[label, key] : entries) {
                  shortcut(rows, row, label, key);
                  g.rows.append({ (title + " " + label + " " + key).simplified(),
                      rows->itemAtPosition(row, 0)->widget(), rows->itemAtPosition(row, 1)->widget() });
                  ++row;
              }
              groups.append(g);
          };
    if (pp::nativeDesktop(desktop_)) {
        const bool mac = desktop_ == pp::Desktop::MacOS;
        group(text("Global shortcuts", "میانبرهای سراسری"),
            { { text("Grid", "شبکه"), mac ? "Control + Option + G" : "Ctrl + Alt + G" },
              { text("Free movement", "حرکت آزاد"), mac ? "Control + Option + F" : "Ctrl + Alt + F" } });
    }
    group(text("Six bands", "شبکه‌ی 6 نواری"),
        { { text("Choose a band, row and column", "نوار، ردیف و ستون رو انتخاب کن"), "F  G  L" },
            { text("Click at the current point", "کلیک در محل نشانگر"), "Enter / Space" },
            { text("Right-click at the current point", "راست‌کلیک در محل نشانگر"),
                "Shift + Enter" },
            { text("Upper row", "ردیف بالا"), "U I O  /  7 8 9" },
            { text("Middle row", "ردیف وسط"), "J K L  /  4 5 6" },
            { text("Lower row", "ردیف پایین"), "M , .  /  1 2 3" },
            { text("Fine-tune by 1 pixel or 8 with Shift",
                  "تنظیم دقیق، با ⁦Shift⁩ هر بار 8 پیکسل"),
                "← ↑ ↓ →" },
            { text("Right-click a point", "راست‌کلیک روی نقطه"),
                text("Shift + point", "Shift + نقطه") },
            { text("Move to point and exit without clicking", "برو به نقطه و بدون کلیک خارج شو"),
                text("Alt + point", "Alt + نقطه") },
            { text("Undo a key or exit without a click", "برگشت یا خروج بدون کلیک"), "Backspace / Esc" } });
    group(text("Other layouts", "بقیه‌ی چیدمان‌ها"),
        { { text("Classic · select two areas, then a point", "کلاسیک، 2 ناحیه و بعد یه نقطه"), "F  G  H" },
            { text("Keyboard map · select an area, then click",
                  "نقشه‌ی کیبورد، انتخاب ناحیه و کلیک"),
                "F  Enter" } });
    group(text("Free movement", "حرکت آزاد"),
        { { text("Up, left, down, right", "بالا، چپ، پایین، راست"), "I J K L / ↑ ← ↓ →" },
            { text("Hold for precision", "برای حرکت دقیق نگه دار"), "A" },
            { text("Click here without leaving free movement", "کلیک در جای فعلی ماوس"), "Enter" },
            { pp::nativeDesktop(desktop_) ? text("Double-click here", "دبل‌کلیک در جای فعلی ماوس")
                                         : text("Double-click with two quick taps", "دبل‌کلیک با 2 ضربه‌ی سریع"),
                pp::nativeDesktop(desktop_) ? "Shift + Space" : "Enter  Enter" },
            { text("Right-click here", "راست‌کلیک در جای فعلی ماوس"), "Shift + Enter" },
            { text("Click or hold to drag", "کلیک یا نگه‌داشتن برای کشیدن"), "Space" },
            { text("Exit without clicking", "خروج بدون کلیک"), "Esc" },
            { text("Right and middle click", "کلیک راست و وسط"), "R / E" },
            { text("Back and forward", "برگشت و جلو"), "Q / W" },
            { text("Scroll up, down, left, right", "اسکرول بالا، پایین، چپ، راست"), "M  ,  .  /" } });
    if (desktop_ == pp::Desktop::KDE) {
        group(text("Number hints", "کلیک با شماره"),
            { { text("Choose a control on the main row or numpad",
                    "شماره رو از ردیف بالا یا نام‌پد بزن"),
                  "00 – 99" },
                { text("Next or previous page", "صفحه‌ی بعد یا قبل"), "Tab / Shift + Tab" },
                { text("Clear the first digit", "پاک‌کردن رقم اول"), "Backspace" } });
    }
    const bool mac = desktop_ == pp::Desktop::MacOS;
    group(text("Settings", "تنظیمات"),
        { { text("Switch sections", "رفتن به هر بخش"), mac ? "⌘ + 1 … 4" : "Ctrl + 1 … 4" },
            { text("Next section", "بخش بعدی"), mac ? "Control + Tab" : "Ctrl + Tab" },
            { text("Find a shortcut", "جست‌وجوی میانبر"), mac ? "⌘ + F" : "Ctrl + F" },
            { text("Close settings", "بستن تنظیمات"), "Esc" } });
    auto *empty = note(text("No matches. Try another key or action.",
        "چیزی پیدا نشد. اسم یه کلید دیگه یا کاری رو که میخوای انجام بدی بنویس."));
    empty->setObjectName("noResults");
    empty->hide();
    layout->addWidget(empty);
    layout->addStretch();
    connect(filter, &QLineEdit::textChanged, filter, [groups, empty](const QString &input) {
        const auto query = input.simplified();
        bool found = false;
        for (const auto &g : groups) {
            bool visible = false;
            for (const auto &row : g.rows) {
                const bool match = row.phrase.contains(query, Qt::CaseInsensitive);
                row.action->setVisible(match);
                row.keys->setVisible(match);
                visible |= match;
            }
            g.panel->setVisible(visible);
            found |= visible;
        }
        empty->setVisible(!found);
    });
}

void SettingsWindow::showFeedback(const QString &message, bool error)
{
    error_->setText(message);
    error_->setProperty("error", error);
    error_->style()->unpolish(error_);
    error_->style()->polish(error_);
    error_->show();
    if (!error)
        QTimer::singleShot(3600, error_, [label = error_, message] {
            if (label->text() == message) label->hide();
        });
}

void SettingsWindow::savePreferences(pp::Preferences draft)
{
    if (restoring_) return;
    if (!draft.save()) {
        build();
        showFeedback(text("Could not save changes. Check write access to your settings.",
                         "تغییرات ذخیره نشد. دسترسی نوشتن تنظیمات رو بررسی کن."),
            true);
        return;
    }
    error_->hide();
    const bool styleChanged = preferences_.theme != draft.theme || preferences_.accent != draft.accent;
    const bool enabledChanged = preferences_.enabled != draft.enabled;
    preferences_ = draft;
    sample_->setOptions(preferences_);
    motionPad_->setOptions(preferences_);
    if (styleChanged) applyTheme();
    if (enabledChanged) setPermission(ready_, pending_, preferences_.enabled, remembered_);
    emit preferencesChanged(preferences_);
}
void SettingsWindow::setStatus(const QString &status)
{
    m_status->setText((pp::persian ? QStringLiteral("\u200f") : QStringLiteral("\u200e")) + status);
}

void SettingsWindow::setPermission(bool ready, bool pending, bool controlEnabled, bool remembered)
{
    ready_ = ready;
    pending_ = pending;
    remembered_ = remembered;
    preferences_.enabled = controlEnabled;
    const bool kde = desktop_ == pp::Desktop::KDE;
    const bool supported = desktop_ != pp::Desktop::Practice;
    const bool active = supported && controlEnabled;
    badge_->setText(!controlEnabled ? text("Paused", "متوقف")
            : pending               ? text("Connecting", "در حال اتصال")
            : ready ? (remembered ? text("Ready · saved", "فعال و ذخیره‌شده") : text("Ready", "فعال"))
                    : text("Practice", "تمرین"));
    badge_->setProperty("ready", ready && active);
    badge_->style()->unpolish(badge_);
    badge_->style()->polish(badge_);
    accessTitle_->setText(!supported ? text("Practice mode", "حالت تمرین")
            : !controlEnabled        ? text("Control paused", "کنترل متوقفه")
            : ready                  ? text("Pointer control is on", "کنترل ماوس فعاله")
            : pending                ? text("Requesting access", "درخواست دسترسی")
                                     : text("Mouse control", "کنترل ماوس"));
    pause_->setAccessibleName(
        controlEnabled ? text("Pause control", "توقف موقت") : text("Resume control", "ادامه‌ی کنترل"));
    pause_->setToolTip(pause_->accessibleName());
    pause_->setText(pause_->property("compact").toBool() ? QString {} : pause_->accessibleName());
    pause_->setProperty("symbol", int(controlEnabled ? Symbol::Pause : Symbol::Play));
    pause_->setIcon(pp::symbol(Symbol(pause_->property("symbol").toInt()), pause_->palette().buttonText().color()));
    pause_->setVisible(supported);
    m_enable->setVisible(active && !ready && !pending);
    m_stop->setVisible(remembered || ready || pending);
    m_stop->setText(pending && !remembered ? text("Cancel", "لغو")
            : remembered                   ? text("Revoke access", "لغو دسترسی")
                                           : text("Stop control", "قطع کنترل"));
    remember_->setVisible(kde && active && !ready && !pending && !remembered);
    m_activate->setVisible(active && ready && !pending);
    m_free->setVisible(active && ready && !pending);
    m_hints->setVisible(kde && active && ready && !pending);
    m_hints->setEnabled(kde && active && ready && !pending);
    preview_->setVisible(supported);
    preview_->setEnabled(!pending);
    contents_->findChild<QPushButton *>("tryGrid")->setEnabled(!pending);
    if (!supported)
        setStatus(text("This session supports the practice diagram. For desktop control, use KDE Wayland or niri.",
            "اینجا میتونی با شکل بالا تمرین کنی. برای کنترل ماوس وارد KDE Wayland یا niri شو."));
    else if (!controlEnabled)
        setStatus(text("Shortcuts and pointer control are paused. Practice is still available.",
            "میانبرها و کنترل ماوس متوقفن. میتونی تمرین کنی."));
    else if (pending)
        setStatus(text("Waiting for the desktop…", "منتظر پاسخ میزکار…"));
    else if (ready)
        setStatus(remembered ? text("KDE can restore pointer access after you sign in.",
                                   "مجوز کنترل ماوس با ورود دوباره به KDE برمیگرده.")
                             : text("Pointer access is on for this run.", "کنترل ماوس برای همین اجرا فعاله."));
    else if (desktop_ == pp::Desktop::Windows)
        setStatus(text("Enable control for this run. Elevated windows may block clicks.",
            "کنترل ماوس رو برای همین اجرا فعال کن. بعضی پنجره‌های مدیریتی ممکنه کلیک رو نپذیرن."));
    else if (desktop_ == pp::Desktop::MacOS)
        setStatus(text("Enable control for this run. Allow Accessibility in System Settings if asked.",
            "کنترل ماوس رو برای همین اجرا فعال کن. اگه مک اجازه خواست، دسترسی Accessibility رو بررسی کن."));
    else
        setStatus(kde
                ? text("KDE will ask to let this app move the pointer, scroll and click.",
                      "برای حرکت ماوس، اسکرول و کلیک، KDE ازت اجازه می‌گیره.")
                : text("niri lets this app move and click without a system prompt. Enable for this run only.",
                      "با فعال‌کردن کنترل، میتونی با کیبورد حرکت و کلیک کنی. با خروج کامل، دسترسی قطع میشه."));
}

void SettingsWindow::setShortcutStatus(const QString &status)
{
    shortcutText_ = status;
    m_shortcutStatus->setVisible(!status.isEmpty());
    m_shortcutStatus->setText((pp::persian ? QStringLiteral("\u200f") : QStringLiteral("\u200e")) + status);
}

void SettingsWindow::focusEnableControl()
{
    if (ready_ || pending_ || !preferences_.enabled || (desktop_ != pp::Desktop::Niri && !pp::nativeDesktop(desktop_))) return;
    selectPage(0);
    m_enable->setFocus(Qt::ShortcutFocusReason);
    static_cast<QScrollArea *>(tabs_->currentWidget())->ensureWidgetVisible(m_enable, 0, 12);
    setStatus(text("Press Space to enable pointer control for this run. Then use your free movement shortcut again.",
        "با ⁦Space⁩ کنترل ماوس رو برای همین اجرا فعال کن. بعد دوباره میانبر حرکت آزاد رو بزن."));
}

void SettingsWindow::focusPractice()
{
    selectPage(0);
    practice_->reset();
    practice_->setFocus(Qt::OtherFocusReason);
    static_cast<QScrollArea *>(tabs_->currentWidget())->ensureWidgetVisible(practice_, 0, 8);
}
