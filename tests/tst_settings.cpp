#include "config/Preferences.h"
#include "ui/Appearance.h"
#include "ui/GridWindow.h"
#include "ui/Language.h"
#include "ui/MotionPad.h"
#include "ui/Practice.h"
#include "ui/SettingsWindow.h"
#include <QPainter>
#include <QScreen>

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSignalSpy>
#include <QSlider>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTest>
#include <algorithm>

namespace
{
void key(Practice *board, quint32 scan, int symbol, bool down)
{
    QKeyEvent event(down ? QEvent::KeyPress : QEvent::KeyRelease, symbol, Qt::NoModifier, scan, 0, 0);
    QCoreApplication::sendEvent(board, &event);
}
}

class SettingsTest final : public QObject
{
    Q_OBJECT
private slots:
    void init()
    {
        pp::persian = false;
        QSettings().clear();
    }

    void guideUsesPhysicalKeys()
    {
        SettingsWindow window;
        window.show();
        QTRY_VERIFY_WITH_TIMEOUT(window.isActiveWindow(), 1000);
        window.focusPractice();
        auto *practice = window.findChild<Practice *>();
        QVERIFY(practice);
        key(practice, 24, Qt::Key_Q, true);
        QCOMPARE(practice->progress(), 0);
        for (auto code : { 41u, 42u, 46u })
            key(practice, code, Qt::Key_unknown, true);
        QCOMPARE(practice->progress(), 3);
        key(practice, 44, Qt::Key_unknown, true);
        QCOMPARE(practice->progress(), 3);
        key(practice, 44, Qt::Key_unknown, false);
        QCOMPARE(practice->progress(), 4);
        QTest::keyClick(practice, Qt::Key_Return);
        QCOMPARE(practice->progress(), 0);
        QTest::keyClick(practice, Qt::Key_Escape);
        QTRY_VERIFY_WITH_TIMEOUT(!window.isVisible(), 700);
    }

    void personalization()
    {
        SettingsWindow view(pp::Desktop::Niri);
        view.show();
        view.setPermission(false);
        auto *tabs = view.findChild<QStackedWidget *>();
        auto button = [&](const QString &name) { return view.findChild<QPushButton *>(name); };
        auto slider = [&](const QString &name) { return view.findChild<QSlider *>(name); };
        button("navigation1")->click();
        QCOMPARE(tabs->currentIndex(), 1);
        button("theme2")->click();
        button("accent2")->click();
        slider("labelOpacity")->setValue(64);
        slider("labelScale")->setValue(120);
        auto p = pp::Preferences::load();
        QCOMPARE(p.theme, 2);
        QCOMPARE(p.accent, 2);
        QCOMPARE(p.labelScale, 120);
        QCOMPARE(p.labelOpacity, 64);
        button("navigation2")->click();
        slider("precisionSpeed")->setValue(60);
        slider("speed")->setValue(540);
        view.findChild<QCheckBox *>("doubleTap")->click();
        p = pp::Preferences::load();
        QCOMPARE(p.precisionSpeed, 60);
        QCOMPARE(p.speed, 540);
        QVERIFY(!p.doubleTap);
        button("resetAppearance")->click();
        p = pp::Preferences::load();
        QCOMPARE(p.labelOpacity, 88);
        QCOMPARE(p.labelScale, 100);
        QCOMPARE(p.theme, 0);
        QCOMPARE(p.accent, 0);
        QCOMPARE(p.speed, 540);
        button("resetSpeed")->click();
        QCOMPARE(pp::Preferences::load(), pp::Preferences {});
        p.labelOpacity = -1;
        QVERIFY(!p.save());
        QSettings().setValue("accent", 777);
        QCOMPARE(pp::Preferences::load().accent, 0);
        QTRY_VERIFY(view.isActiveWindow());
        QTest::keyClick(&view, Qt::Key_F, Qt::ControlModifier);
        QCOMPARE(tabs->currentIndex(), 3);
        auto *filter = view.findChild<QLineEdit *>("filter");
        QVERIFY(filter->hasFocus());
        filter->setText("Scroll");
        QVERIFY(!view.findChild<QLabel *>("noResults")->isVisible());
        filter->setText("no-match");
        QVERIFY(view.findChild<QLabel *>("noResults")->isVisible());
        filter->clear();
        QTest::keyClick(filter, Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(tabs->currentIndex(), 0);
        auto *board = view.findChild<Practice *>();
        for (auto scan : { 41u, 42u, 46u, 44u }) {
            const auto where = board->keyRect(scan).center().toPoint();
            QVERIFY(board->rect().contains(where));
            QTest::mouseClick(board, Qt::LeftButton, {}, where);
        }
        QCOMPARE(board->progress(), 4);
        button("replay")->click();
        QCOMPARE(board->progress(), 0);
        QVERIFY(!button("grid")->isVisible());
        view.setPermission(true);
        QVERIFY(button("grid")->isVisible());
        QVERIFY(!button("hints")->isVisible());
        button("pause")->click();
        QVERIFY(!button("grid")->isVisible());
        QVERIFY(!pp::Preferences::load().enabled);
    }

    void selectedLayoutDrivesBothPreviews()
    {
        const auto destination = qEnvironmentVariable("PP_TEST_SCREENSHOTS");
        pp::persian = true;
        SettingsWindow view(pp::Desktop::Niri);
        view.resize(1245, 1056);
        view.show();
        QTRY_VERIFY(view.isActiveWindow());
        auto *board = view.findChild<Practice *>();
        auto *stack = view.findChild<QStackedWidget *>();
        auto *combo = view.findChild<QComboBox *>("layout");
        auto *sample = static_cast<pp::GridSample *>(view.findChild<QWidget *>("gridSample"));
        auto *scale = view.findChild<QSlider *>("labelScale");
        auto *toggle = view.findChild<QCheckBox *>("clickOnPoint");
        auto *tryGrid = view.findChild<QPushButton *>("tryGrid");
        QSignalSpy requests(&view, &SettingsWindow::startPreview);
        QSignalSpy layouts(&view, &SettingsWindow::gridLayoutChanged);
        stack->setCurrentIndex(1);
        view.findChild<QPushButton *>("theme2")->click();
        scale->setValue(80);
        view.findChild<QSlider *>("labelOpacity")->setValue(50);
        QImage last;
        const auto capture = [&](QString name) {
            QTest::qWait(25);
            if (!destination.isEmpty()) QVERIFY(view.grab().save(destination + "/" + name + ".png"));
        };
        for (int i : { 0, 1, 2, 0 }) {
            combo->setCurrentIndex(i);
            QCoreApplication::processEvents();
            QCOMPARE(sample->layoutPreview(), pp::GridLayout(i));
            QCOMPARE(board->keyCount(), i == 0 ? 6 : i == 1 ? 45 : 35);
            QCOMPARE(toggle->isVisible(), i == 0);
            QCOMPARE(scale->isVisible(), i == 0);
            QCOMPARE(view.findChild<QPushButton *>("calibrate")->isVisible(), i == 2);
            capture(QString("layout-%1").arg(i));
            const auto rendered = sample->grab().toImage();
            QVERIFY(rendered != last);
            last = rendered;
            tryGrid->click();
            view.focusPractice();
            capture(QString("trainer-%1").arg(i));
            if (i == 1) {
                for (auto code : { 41u, 42u })
                    key(board, code, Qt::Key_unknown, true);
                QCOMPARE(board->keyCount(), 12);
                key(board, 43, Qt::Key_unknown, true);
                key(board, 43, Qt::Key_unknown, false);
                QVERIFY(board->completed());
            } else if (i == 2) {
                key(board, 41, Qt::Key_unknown, true);
                QCOMPARE(board->progress(), 1);
                QTest::keyClick(board, Qt::Key_Return);
                QVERIFY(board->completed());
            }
            stack->setCurrentIndex(1);
        }
        QCOMPARE(requests.count(), 4);
        QCOMPARE(layouts.count(), 3);
        QCOMPARE(QSettings().value("gridLayout").toInt(), 0);
        toggle->click();
        QVERIFY(!pp::Preferences::load().clickOnPoint);
        view.focusPractice();
        QTest::qWait(15);
        QCOMPARE(board->goal(), QString("FGL"));
        const auto map = board->mapRect();
        QTest::mouseClick(board, Qt::LeftButton, {}, (map.bottomRight() - QPointF(2, 2)).toPoint());
        QCOMPARE(board->goal(), QString("L,L"));
        key(board, 46, Qt::Key_unknown, true);
        QCOMPARE(board->keyCount(), 23);
        QCOMPARE(board->mapRect(), map);
        capture("trainer-row");
        key(board, 59, Qt::Key_unknown, true);
        QCOMPARE(board->keyCount(), 8);
        QCOMPARE(board->mapRect(), map);
        capture("trainer-column");
        key(board, 46, Qt::Key_unknown, true);
        QCOMPARE(board->keyCount(), 9);
        QCOMPARE(board->mapRect(), map);
        key(board, 79, Qt::Key_Home, true);
        key(board, 79, Qt::Key_Home, false);
        QVERIFY(!board->completed());
        QTest::keyClick(board, Qt::Key_Return);
        QVERIFY(board->completed());
        board->reset();
        key(board, 40, Qt::Key_unknown, true);
        key(board, 42, Qt::Key_unknown, true);
        QCOMPARE(board->keyCount(), 7);
        QTest::keyClick(board, Qt::Key_Backspace);
        QCOMPARE(board->keyCount(), 23);
    }

    void practiceHandlesEveryBoundary()
    {
        Practice board(nullptr);
        const auto cells = [] {
            pp::HomeRowGrid model;
            model.reset({ 0, 0, 4500, 2300 });
            return model.cells();
        }();
        for (const auto size : { QSize(315, 292), QSize(925, 505) }) {
            board.resize(size);
            const auto map = board.mapRect();
            for (int row : { 0, 11, 22 }) {
                for (int col : { 0, 7, 8, 14, 15, 22, 23, 29, 30, 36, 37, 44 }) {
                    const auto pos
                        = QPointF(map.x() + map.width() * (col + .5) / 45, map.y() + map.height() * (row + .5) / 23);
                    QTest::mouseClick(&board, Qt::LeftButton, {}, pos.toPoint());
                    const auto &cell = cells.at(row * 45 + col);
                    QCOMPARE(board.goal(), cell.label);
                    const auto band = board.keyRect(std::array { 39u, 40u, 41u, 44u, 45u, 46u }[cell.band]);
                    QVERIFY(pos.x() > band.left() && pos.x() < band.right());
                }
            }
        }
    }

    void niriBindingExamples()
    {
        SettingsWindow view(pp::Desktop::Niri);
        auto *example = view.findChild<QComboBox *>("niriExample");
        auto *copy = view.findChild<QPushButton *>("copyBindings");
        QVERIFY(example && copy);
        QCOMPARE(example->currentIndex(), 0);
        copy->click();
        auto *clipboard = QApplication::clipboard();
        QVERIFY(clipboard->text().startsWith("less repeat=false"));
        QVERIFY(clipboard->text().contains("\nCtrl+less repeat=false"));
        QCOMPARE(clipboard->text().count("--free"), 1);
        example->setCurrentIndex(1);
        copy->click();
        QVERIFY(clipboard->text().startsWith("Mod+Alt+Space repeat=false"));
        QVERIFY(clipboard->text().contains("\nMod+Alt+F repeat=false"));
        clipboard->clear();
    }

    void movementPractice()
    {
        SettingsWindow window(pp::Desktop::Niri);
        window.show();
        QTRY_VERIFY(window.isActiveWindow());
        auto *tabs = window.findChild<QStackedWidget *>();
        tabs->setCurrentIndex(2);
        auto *pad = window.findChild<QWidget *>("motionPad");
        QVERIFY(pad);
        auto *motion = static_cast<MotionPad *>(pad);
        motion->setFocus();
        QTRY_VERIFY(motion->hasFocus());
        const auto send = [motion](quint32 scan, bool down) {
            QKeyEvent key(down ? QEvent::KeyPress : QEvent::KeyRelease, Qt::Key_unknown, Qt::NoModifier, scan, 0, 0);
            QCoreApplication::sendEvent(motion, &key);
        };
        const auto start = motion->position();
        send(44, true);
        QVERIFY(motion->moving());
        QVERIFY(motion->position().x() < start.x());
        send(113, true);
        send(44, false);
        QVERIFY(motion->moving());
        send(113, false);
        QVERIFY(!motion->moving());
        send(111, true);
        QVERIFY(motion->position().y() < start.y());
        tabs->setCurrentIndex(1);
        QVERIFY(!motion->moving());
        const auto end = motion->position();
        QTest::qWait(45);
        QCOMPARE(motion->position(), end);
    }

    void startupIsReversible()
    {
        using Auto = pp::Autostart;
        QCOMPARE(Auto::state(), Auto::State::Off);
        QVERIFY(Auto::setEnabled(true));
        QCOMPARE(Auto::state(), Auto::State::On);
        QVERIFY(Auto::setEnabled(false));
        QCOMPARE(Auto::state(), Auto::State::Off);
        const auto path = qEnvironmentVariable("XDG_CONFIG_HOME") + "/autostart/local.nima.PersonalPointer.desktop";
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("unrelated");
        file.close();
        QCOMPARE(Auto::state(), Auto::State::Custom);
        QVERIFY(!Auto::setEnabled(false));
        QVERIFY(!Auto::setEnabled(true));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("unrelated"));
        file.close();
        QVERIFY(file.remove());
        QVERIFY(QFile::link(path + ".elsewhere", path));
        QVERIFY(!Auto::setEnabled(true));
        QVERIFY(QFile::remove(path));
    }

    void preferencePersistence()
    {
        SettingsWindow window;
        window.setPermission(false);
        window.show();
        auto *tabs = window.findChild<QStackedWidget *>();
        QVERIFY(tabs);
        tabs->setCurrentIndex(2);
        window.findChild<QSlider *>("speed")->setValue(610);
        window.findChild<QCheckBox *>("shiftTap")->click();
        QCOMPARE(pp::Preferences::load().speed, 610);
        QVERIFY(!pp::Preferences::load().shiftTap);
        window.findChild<QPushButton *>("resetSpeed")->click();
        QCOMPARE(pp::Preferences::load().speed, 420);
        QSettings().setValue("speed", 100000);
        QCOMPARE(pp::Preferences::load().speed, 420);
        window.findChild<QPushButton *>("language")->click();
        QCOMPARE(window.layoutDirection(), Qt::RightToLeft);
        QCOMPARE(QSettings().value("language").toString(), "fa");
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(window.findChild<QStackedWidget *>()->currentIndex(), 2);
        window.findChild<QStackedWidget *>()->setCurrentIndex(1);
        auto *layout = window.findChild<QComboBox *>("layout");
        QVERIFY(layout);
        layout->setCurrentIndex(2);
        QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton *>("calibrate")->isVisible(), 700);
        layout->setCurrentIndex(0);
        QVERIFY(!window.findChild<QPushButton *>("calibrate")->isVisible());
    }

    void overlayVisuals()
    {
        // Offscreen only. Render the production window over a synthetic canvas.
        const auto destination = qEnvironmentVariable("PP_TEST_SCREENSHOTS");
        const QRect bounds(0, 0, 3072, 864);
        pp::HomeRowGrid grid;
        grid.reset(bounds);
        GridWindow overlay;
        const auto show = [&](GridWindow::Appearance appearance) {
            QVector<OverlayCell> cells, bands;
            for (const auto &c : grid.cells())
                cells.push_back({ c.rect, c.label, c.schematic, c.band });
            for (const auto &b : grid.bands())
                bands.push_back({ b.rect, b.label });
            overlay.setFrame(grid.region(), std::move(cells), grid.target(), grid.depth(),
                "Point key to click   ·   Enter clicks here   ·   Shift+Enter right-clicks", appearance,
                std::move(bands));
        };
        const auto capture = [&](QRect area, const QString &name) {
            QTest::qWait(80);
            const auto screen = overlay.screen()->grabWindow(overlay.winId());
            QCOMPARE(screen.size(), bounds.size());
            QVERIFY(!screen.isNull());
            const auto shot = screen.copy(area);
            QImage canvas(area.size(), QImage::Format_RGB32);
            canvas.fill(QColor("#17212f"));
            QPainter painter(&canvas);
            painter.drawPixmap(0, 0, shot);
            painter.end();
            const auto bright = [](QRgb pixel) { return qGray(pixel) >= 165; };
            const auto *pixels = reinterpret_cast<const QRgb *>(canvas.constBits());
            QVERIFY(std::count_if(pixels, pixels + canvas.width() * canvas.height(), bright) > 100);
            if (!destination.isEmpty()) QVERIFY(canvas.save(destination + "/" + name + ".png"));
        };
        show(GridWindow::Appearance::HomeGrid);
        overlay.present(qApp->primaryScreen(), false);
        overlay.setGeometry(bounds);
        QCOMPARE(overlay.displayedCells().size(), 1035);
        capture({ 0, 0, 3072, 150 }, "grid");
        for (auto code : { 41u, 42u, 46u })
            grid.type(code);
        show(GridWindow::Appearance::HomePoint);
        QCOMPARE(overlay.displayedCells().size(), 9);
        capture({ 1344, 376, 384, 265 }, "point");
        overlay.dismiss();
        QVERIFY(overlay.displayedCells().isEmpty());
    }

    void settingsVisuals()
    {
        const auto destination = qEnvironmentVariable("PP_TEST_SCREENSHOTS");
        const auto saved = qApp->palette();
        for (bool fa : { false, true }) {
            pp::persian = fa;
            for (bool dark : { false, true }) {
                QPalette palette = saved;
                palette.setColor(QPalette::Window, QColor(dark ? "#151922" : "#f9fafc"));
                palette.setColor(QPalette::WindowText, dark ? Qt::white : Qt::black);
                qApp->setPalette(palette);
                SettingsWindow view;
                view.resize(1245, 1056);
                view.setPermission(false);
                view.setShortcutStatus(pp::text("Grid  ISO key   ·   Free move  Ctrl   ·   Hints  Shift",
                    "شبکه چپ‌زد   ·   حرکت آزاد ⁦Ctrl⁩   ·   شماره‌ها ⁦Shift⁩"));
                view.show();
                view.focusPractice();
                auto *tabs = view.findChild<QStackedWidget *>();
                for (int i = 0; i < 4; ++i) {
                    tabs->setCurrentIndex(i);
                    QTest::qWait(15);
                    auto *area = qobject_cast<QScrollArea *>(tabs->currentWidget());
                    QVERIFY(area);
                    QCOMPARE(area->horizontalScrollBar()->maximum(), 0);
                    if (!destination.isEmpty()) {
                        const auto file = QString("%1/%2-%3-%4.png")
                                              .arg(destination, fa ? "fa" : "en", dark ? "dark" : "light")
                                              .arg(i);
                        QVERIFY(view.grab().save(file));
                        if (i == 0) {
                            auto *board = view.findChild<Practice *>();
                            QVERIFY(board);
                            for (auto code : { 41u, 42u, 46u })
                                key(board, code, Qt::Key_unknown, true);
                            const auto fine = QString("%1/%2-%3-fine.png")
                                                  .arg(destination, fa ? "fa" : "en", dark ? "dark" : "light");
                            QVERIFY(view.grab().save(fine));
                        }
                    }
                }
                view.resize(680, 708);
                for (int i = 0; i < 4; ++i) {
                    tabs->setCurrentIndex(i);
                    QTest::qWait(10);
                    if (!destination.isEmpty() && fa && dark)
                        QVERIFY(view.grab().save(destination + QString("/small-%1-%2.png").arg(view.width()).arg(i)));
                    QCOMPARE(qobject_cast<QScrollArea *>(tabs->currentWidget())->horizontalScrollBar()->maximum(), 0);
                }
                view.resize(480, 460);
                for (int i = 0; i < 4; ++i) {
                    tabs->setCurrentIndex(i);
                    QTest::qWait(10);
                    if (!destination.isEmpty() && fa && dark)
                        QVERIFY(view.grab().save(destination + QString("/small-%1-%2.png").arg(view.width()).arg(i)));
                    auto *area = qobject_cast<QScrollArea *>(tabs->currentWidget());
                    QVERIFY(area);
                    if (i == 1) {
                        auto *title = area->findChild<QLabel *>("layoutPreviewTitle");
                        QVERIFY(title && title->wordWrap());
                    }
                    const auto why = QString("Page %1, Persian %2, dark %3, viewport %4, content %5")
                                         .arg(i).arg(fa).arg(dark).arg(area->viewport()->width()).arg(area->widget()->width());
                    QVERIFY2(area->horizontalScrollBar()->maximum() == 0, qPrintable(why));
                }
            }
        }
        pp::persian = true;
        SettingsWindow view(pp::Desktop::Niri);
        view.setPermission(false);
        view.setShortcutStatus("برای تنظیم کلیدهای niri برو به «حرکت و میانبرها». کلیک با شماره مخصوص KDE است.");
        view.resize(1245, 1056);
        view.show();
        auto *tabs = view.findChild<QStackedWidget *>();
        for (int i = 0; i < 4; i++) {
            tabs->setCurrentIndex(i);
            QTest::qWait(35);
            QCOMPARE(qobject_cast<QScrollArea *>(tabs->currentWidget())->horizontalScrollBar()->maximum(), 0);
            if (!destination.isEmpty()) QVERIFY(view.grab().save(destination + QString("/niri-fa-%1.png").arg(i)));
        }
        auto *scroller = qobject_cast<QScrollArea *>(tabs->currentWidget());
        scroller->verticalScrollBar()->setValue(scroller->verticalScrollBar()->maximum());
        QTest::qWait(35);
        if (!destination.isEmpty()) QVERIFY(view.grab().save(destination + "/free-keys.png"));
        tabs->setCurrentIndex(0);
        view.focusEnableControl();
        QTest::qWait(35);
        if (!destination.isEmpty()) QVERIFY(view.grab().save(destination + "/free-consent.png"));
        view.setPermission(true);
        QTest::qWait(35);
        if (!destination.isEmpty()) QVERIFY(view.grab().save(destination + "/niri-ready.png"));
        qApp->setPalette(saved);
    }
};

int main(int argc, char **argv)
{
    QTemporaryDir temp;
    if (!temp.isValid() || qgetenv("QT_QPA_PLATFORM") != "offscreen") return 2;
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(temp.path()));
    QApplication app(argc, argv);
    app.setApplicationName("pointer-settings-test");
    app.setOrganizationName("pointer-test");
    app.setApplicationVersion(PP_VERSION);
    app.setWindowIcon(QIcon(PP_TEST_ICON));
    SettingsTest tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "tst_settings.moc"
