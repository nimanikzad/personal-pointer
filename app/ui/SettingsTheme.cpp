#include "ui/Appearance.h"
#include "ui/Language.h"
#include "ui/Practice.h"
#include "ui/SettingsWindow.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QEvent>
#include <QPushButton>
#include <QScopedValueRollback>

using pp::Symbol;

void SettingsWindow::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::ApplicationPaletteChange && contents_) applyTheme();
}

void SettingsWindow::applyTheme()
{
    if (applyingTheme_ || !tabs_) return;
    QScopedValueRollback guard(applyingTheme_, true);
    const bool dark = preferences_.theme == 2
        || (preferences_.theme == 0 && qApp->palette().color(QPalette::Window).lightnessF() < .5);
    const auto color = [dark](const char *day, const char *night) { return QColor(dark ? night : day); };
    const auto accent = pp::accentColor(preferences_.accent, dark);
    const auto on = color("#ffffff", "#0a1623");
    const auto base = color("#f4f7fb", "#0e1521");
    const auto surface = color("#ffffff", "#182231");
    const auto rail = color("#ffffff", "#121c2b");
    const auto line = color("#dbe3ed", "#2c3a4d");
    const auto edge = color("#b3c3d6", "#485b72");
    const auto ink = color("#142941", "#edf4ff");
    const auto muted = color("#4b617b", "#afc2da");
    const auto alert = color("#a53248", "#ffa5b8");
    const auto soft = pp::tint(accent, surface, dark ? .16 : .10);
    auto css = QStringLiteral(R"(
      QWidget#settings, QWidget#main, QWidget#page, QScrollArea, QDialog {
          background: @base; border: none;
      }
      QFrame#rail { background: @rail; border-@side: 1px solid @line; }
      QFrame#section { background: @surface; border: 1px solid @line; border-radius: 15px; }
      QFrame#rule { background: @line; }
      QLabel, QCheckBox, QPushButton, QComboBox, QLineEdit { color: @ink; }
      QLabel { background: transparent; }
      QLabel#title { font-size: 25px; font-weight: 750; }
      QLabel#heading { font-size: 18px; font-weight: 700; }
      QLabel#brand { font-size: 17px; font-weight: 700; }
      QLabel#version { color: @muted; font-size: 13px; }
      QLabel#muted, QLabel#status, QLabel#shortcutStatus, QLabel#noResults { color: @muted; }
      QLabel#key { background: @base; color: @ink; border: 1px solid @line; border-radius: 7px; padding: 2px 9px; font-size: 14px; font-weight: 600; }
      QLabel#readout { color: @accent; font-weight: 650; }
      QLabel#badge { background: @soft; color: @accent; border-radius: 14px; padding: 4px 14px; font-weight: 600; }
      QLabel#badge[ready="true"], QLabel#feedback { background: @okbg; color: @ok; }
      QLabel#feedback { border-radius: 9px; padding: 10px; }
      QLabel#feedback[error="true"] { background: @surface; color: @alert; }
      QPushButton, QComboBox, QLineEdit {
          background: @surface; border: 1px solid @edge; border-radius: 9px; padding: 3px 13px;
          selection-background-color: @accent; selection-color: @on;
      }
      QComboBox#layout::drop-down, QComboBox#niriExample::drop-down { border: none; width: 0px; }
      QComboBox#layout::down-arrow, QComboBox#niriExample::down-arrow { image: none; }
      QComboBox QAbstractItemView::item { min-height: 36px; padding: 4px 12px; }
      QComboBox QAbstractItemView { background: @surface; color: @ink; selection-background-color: @soft; selection-color: @accent; }
      QPushButton[navigation="true"] { text-align: left; font-size: 15px; background: transparent; border: 1px solid transparent; padding: 3px 11px; }
      QPushButton[navigation="true"][compact="true"], QPushButton#replay { text-align: center; padding: 0px; }
      QPushButton#quit, QPushButton#revoke { color: @alert; }
      QPushButton:hover, QComboBox:hover, QLineEdit:hover { border-color: @accent; background: @soft; }
      QPushButton[navigation="true"]:hover { background: @base; border-color: @line; }
      QPushButton[segment="true"]:checked, QPushButton[navigation="true"]:checked {
          background: @soft; color: @accent; border-color: @soft; font-weight: 650;
      }
      QPushButton[segment="true"]:checked { border-color: @accent; }
      QPushButton[primary="true"] { background: @accent; color: @on; font-weight: 650; border-color: @accent; }
      QPushButton[primary="true"]:hover { background: @hover; border-color: @hover; }
      QPushButton:pressed, QPushButton[navigation="true"]:pressed { background: @line; }
      QPushButton:disabled { color: @muted; background: @base; border-color: @line; }
      QPushButton:focus, QPushButton[navigation="true"]:focus, QPushButton[primary="true"]:focus,
      QPushButton[segment="true"]:focus, QComboBox:focus, QLineEdit:focus { border: 2px solid @focus; }
      QScrollBar:vertical { background: transparent; width: 9px; margin: 0px; }
      QScrollBar::handle:vertical { background: @edge; min-height: 29px; border-radius: 4px; }
      QScrollBar::handle:vertical:hover { background: @accent; }
      QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }
      QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
      QSlider::groove:horizontal { height: 6px; border-radius: 3px; background: @line; }
      QSlider::sub-page:horizontal { background: @accent; border-radius: 3px; }
      QSlider::handle:horizontal { background: @accent; width: 18px; margin: -6px 0; border-radius: 9px; }
      QSlider::handle:horizontal:hover { background: @hover; }
      QSlider::handle:horizontal:focus { border: 2px solid @focus; }
    )");
    css.replace("@base", base.name())
        .replace("@surface", surface.name())
        .replace("@rail", rail.name())
        .replace("@ink", ink.name())
        .replace("@muted", muted.name())
        .replace("@alert", alert.name())
        .replace("@line", line.name())
        .replace("@edge", edge.name())
        .replace("@soft", soft.name())
        .replace("@accent", accent.name())
        .replace("@on", on.name())
        .replace("@hover", pp::tint(on, accent, .13).name())
        .replace("@okbg", color("#d4f6ea", "#113f3d").name())
        .replace("@ok", color("#00604d", "#8dedcc").name())
        .replace("@focus", color("#ad5309", "#ffcf8a").name())
        .replace("@side", pp::persian ? "left" : "right");
    setStyleSheet(css);
    for (auto *b : contents_->findChildren<QPushButton *>()) {
        if (!b->property("symbol").isValid()) continue;
        if (b->property("navigation").toBool()) b->setProperty("selectedInk", accent);
        const auto iconColor = b->property("primary").toBool() ? on : b == quit_ ? alert : muted;
        b->setIcon(pp::symbol(Symbol(b->property("symbol").toInt()), iconColor, accent));
    }
    for (auto *sw : contents_->findChildren<QCheckBox *>()) {
        auto palette = sw->palette();
        palette.setColor(QPalette::WindowText, ink);
        palette.setColor(QPalette::Highlight, accent);
        palette.setColor(QPalette::HighlightedText, on);
        palette.setColor(QPalette::Mid, color("#7087a3", "#647991"));
        sw->setPalette(palette);
    }
    for (int i = 0; i < 5; ++i) {
        auto *b = swatches_->button(i);
        const auto hue = pp::accentColor(i, dark);
        b->setStyleSheet(
            QStringLiteral("QPushButton { border-radius:18px; background:%1; padding:0; border:2px solid %2; } "
                           "QPushButton:hover,QPushButton:focus { border-color:%3; }")
                .arg(hue.name(), surface.name(), ink.name()));
        b->setIcon(pp::symbol(Symbol::Check, Qt::transparent, on));
    }
    contents_->findChild<QAction *>("searchIcon")->setIcon(pp::symbol(Symbol::Search, muted));
    practice_->setAccent(pp::accentColor(preferences_.accent, true));
}
