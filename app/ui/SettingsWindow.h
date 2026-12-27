#pragma once

#include "config/Desktop.h"
#include "config/Preferences.h"
#include "policy/Selection.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QStackedWidget;
class QButtonGroup;
class QBoxLayout;
class QHBoxLayout;
class QSlider;
class QFrame;
namespace pp
{
class GridSample;
}
class QVBoxLayout;
class Practice;
class MotionPad;

class SettingsWindow final : public QWidget
{
    Q_OBJECT
public:
    explicit SettingsWindow(pp::Desktop desktop = pp::Desktop::KDE);
    void setStatus(const QString &status);
    void setPermission(bool ready, bool pending = false, bool controlEnabled = true, bool remembered = false);
    void setShortcutStatus(const QString &status);
    void setKeyProfile(const pp::KeyProfile &profile);
    void setGridLayout(pp::GridLayout layout);
    bool calibrationActive() const;
    void focusPractice();
    void focusEnableControl();

signals:
    void requestPermission();
    void stopPermission();
    void startGrid();
    void startFree();
    void startHints();
    void startPreview();
    void quitRequested();
    void languageChanged();
    void preferencesChanged(const pp::Preferences &preferences);
    void keyProfileChanged(const pp::KeyProfile &profile);
    void gridLayoutChanged(pp::GridLayout layout);

private:
    void calibrateKeys();
    void build();
    void applyTheme();
    void buildControl(QVBoxLayout *);
    void buildPreferences(QVBoxLayout *);
    void buildMovement(QVBoxLayout *);
    void buildGuide(QVBoxLayout *);
    void savePreferences(pp::Preferences draft);
    void changeEvent(QEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void adjustLayout();
    void selectPage(int index);
    void refreshMotion();
    void showFeedback(const QString &message, bool error);
    void refreshAppearance();
    void syncGridUi();
    pp::KeyProfile m_keyProfile = pp::KeyProfile::defaults();
    pp::GridLayout layout_ = pp::GridLayout::HomeRow;
    pp::Preferences preferences_ = pp::Preferences::load();
    const pp::Desktop desktop_;
    bool m_calibrationActive = false;
    bool ready_ = false, pending_ = false, remembered_ = false;
    QWidget *contents_ = nullptr;
    QStackedWidget *tabs_ = nullptr;
    QWidget *rail_ = nullptr;
    QWidget *brand_ = nullptr;
    QLabel *logo_ = nullptr;
    QLabel *title_ = nullptr;
    QLabel *intro_ = nullptr;
    QLabel *layoutHelp_ = nullptr;
    QLabel *previewTitle_ = nullptr;
    QWidget *labelSettings_ = nullptr;
    QCheckBox *clickOnPoint_ = nullptr;
    QLabel *accessTitle_ = nullptr;
    QLabel *speedNote_ = nullptr;
    QHBoxLayout *accessLine_ = nullptr;
    QBoxLayout *modes_ = nullptr;
    QVBoxLayout *body_ = nullptr;
    QButtonGroup *nav_ = nullptr;
    QButtonGroup *themes_ = nullptr;
    QButtonGroup *swatches_ = nullptr;
    QSlider *speed_ = nullptr;
    QSlider *precision_ = nullptr;
    QSlider *scale_ = nullptr;
    QSlider *opacity_ = nullptr;
    QCheckBox *boost_ = nullptr;
    pp::GridSample *sample_ = nullptr;
    QPushButton *language_ = nullptr;
    QPushButton *close_ = nullptr;
    QPushButton *quit_ = nullptr;
    QPushButton *restore_ = nullptr;
    QString shortcutText_;
    bool applyingTheme_ = false;
    bool restoring_ = false;
    Practice *practice_ = nullptr;
    MotionPad *motionPad_ = nullptr;
    QLabel *badge_ = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_shortcutStatus = nullptr;
    QLabel *error_ = nullptr;
    QPushButton *m_enable = nullptr;
    QPushButton *m_stop = nullptr;
    QPushButton *m_activate = nullptr;
    QPushButton *m_free = nullptr;
    QPushButton *m_hints = nullptr;
    QPushButton *pause_ = nullptr;
    QPushButton *preview_ = nullptr;
    QCheckBox *remember_ = nullptr;
    QComboBox *m_gridType = nullptr;
    QPushButton *m_calibration = nullptr;
};
