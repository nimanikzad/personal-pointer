// This test is only built on disposable CI desktops. The keyboard events
// stay in this process. macOS never receives a request for Accessibility.
#include "Controller.h"
#include "ui/Language.h"
#include "ui/Practice.h"

#include <QApplication>
#include <QCursor>
#include <QMouseEvent>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
struct Key {
    quint32 scan;
    quint32 mac;
    int symbol = Qt::Key_unknown;
};
constexpr Key address[] = {{33, 3}, {34, 5}, {38, 37}};
constexpr Key point{36, 38}, escape{1, 53, Qt::Key_Escape};
void send(QObject *receiver, Key key, QEvent::Type type, const QString &text = {},
          Qt::KeyboardModifiers mods = {})
{
    QKeyEvent event(type, key.symbol, mods, key.scan, key.mac, 0, text);
    QCoreApplication::sendEvent(receiver, &event);
}

void locate(QObject *receiver, bool persian)
{
    const QString letters = persian ? QStringLiteral("بلم") : QStringLiteral("fgl");
    for (int i = 0; i < 3; ++i) {
        send(receiver, address[i], QEvent::KeyPress, letters.mid(i, 1));
        send(receiver, address[i], QEvent::KeyRelease, letters.mid(i, 1));
    }
}

GridWindow *focusedGrid()
{
    return qobject_cast<GridWindow *>(QGuiApplication::focusWindow());
}

#ifdef Q_OS_WIN
class Receiver final : public QWidget
{
public:
    int presses = 0, releases = 0;
    Qt::MouseButton last = Qt::NoButton;
    QPoint position;
    void mousePressEvent(QMouseEvent *event) override
    {
        ++presses;
        last = event->button();
        position = event->globalPosition().toPoint();
    }
    void mouseDoubleClickEvent(QMouseEvent *event) override { mousePressEvent(event); }
    void mouseReleaseEvent(QMouseEvent *) override { ++releases; }
    bool underCursor() const
    {
        POINT p{};
        if (!GetCursorPos(&p)) return false;
        const auto hit = WindowFromPoint(p);
        return hit && GetAncestor(hit, GA_ROOT) == reinterpret_cast<HWND>(effectiveWinId());
    }
};
#endif
}

class NativeDesktopTest final : public QObject
{
    Q_OBJECT
    QTemporaryDir settings;
private slots:
    void initTestCase()
    {
        QVERIFY(qEnvironmentVariable("GITHUB_ACTIONS") == "true");
        QVERIFY(qEnvironmentVariable("PP_DISPOSABLE_DESKTOP") == "1");
        QVERIFY(settings.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, settings.path());
        QStandardPaths::setTestModeEnabled(true);
        qApp->setOrganizationName("PersonalPointerTests");
        qApp->setApplicationName("NativeDesktop");
        qApp->setQuitOnLastWindowClosed(false);
        QVERIFY(qApp->primaryScreen());
        qInfo() << QGuiApplication::platformName() << qApp->primaryScreen()->geometry();
    }

    void practiceAndOverlay()
    {
        for (bool fa : {false, true}) {
            pp::persian = fa;
            Practice board(nullptr);
            QCOMPARE(board.goal(), QStringLiteral("FGL"));
            locate(&board, fa);
            QCOMPARE(board.progress(), 3);
            QCOMPARE(board.keyCount(), 9);
            send(&board, point, QEvent::KeyPress);
            QVERIFY(!board.completed());
            send(&board, point, QEvent::KeyRelease);
            QVERIFY(board.completed());

            Controller controller(false, pp::native::platform);
            controller.ShowSettings();
            QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains("settings=1"), 2000);
            const QPoint before = QCursor::pos();
            controller.OpenGrid();
            QTRY_VERIFY_WITH_TIMEOUT(focusedGrid() && focusedGrid()->isExposed(), 3000);
            QVERIFY(controller.State().contains("pointer=closed preview=yes"));
            QCOMPARE(focusedGrid()->displayedCells().size(), 1035);
            locate(focusedGrid(), fa);
            QVERIFY(focusedGrid());
            QCOMPARE(focusedGrid()->displayedCells().size(), 9);
            // The physical keypad 4 may arrive with a Left keysym and Num Lock off.
            constexpr Key keypad{75, 86, Qt::Key_Left};
            send(focusedGrid(), keypad, QEvent::KeyPress, {}, Qt::KeypadModifier);
            QVERIFY(focusedGrid() && focusedGrid()->engaged());
            send(focusedGrid(), keypad, QEvent::KeyRelease, {}, Qt::KeypadModifier);
            QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains("mode=idle"), 1500);
            QCOMPARE(QCursor::pos(), before);
            controller.Preview();
            QTRY_VERIFY_WITH_TIMEOUT(focusedGrid() && focusedGrid()->isExposed(), 3000);
            send(focusedGrid(), escape, QEvent::KeyPress);
            QVERIFY(controller.State().contains("mode=idle pointer=closed"));
            QCOMPARE(QCursor::pos(), before);
        }
    }

#ifdef Q_OS_WIN
    void clicksReachOwnWindow()
    {
        // Only on the disposable Windows host and only over this test's
        // window. Verify the real OS hit-test again before every click.
        const auto *screen = QGuiApplication::screenAt(QCursor::pos());
        QVERIFY(screen);
        Receiver target;
        target.setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
        target.setGeometry(screen->geometry().adjusted(40, 40, -40, -40));
        target.show();
        target.raise();
        target.activateWindow();
        QTRY_VERIFY_WITH_TIMEOUT(target.isActiveWindow(), 3000);
        Controller controller(false, pp::native::platform);
        controller.requestPointerAccess();
        QVERIFY(controller.State().contains("pointer=ready"));
        pp::HomeRowGrid expected;
        expected.reset(screen->geometry());
        for (auto scan : {41u, 42u, 46u}) expected.type(scan);
        QVERIFY(expected.target());
        controller.OpenGrid();
        QTRY_VERIFY_WITH_TIMEOUT(focusedGrid() && focusedGrid()->isExposed(), 3000);
        locate(focusedGrid(), true);
        QCOMPARE(target.presses, 0);
        QVERIFY((QCursor::pos() - *expected.target()).manhattanLength() <= 2);
        QVERIFY(focusedGrid());
        send(focusedGrid(), point, QEvent::KeyPress);
        expected.type(44);
        QVERIFY(expected.target());
        QCOMPARE(target.presses, 0);
        QVERIFY(focusedGrid() && target.underCursor());
        send(focusedGrid(), point, QEvent::KeyRelease);
        QTRY_COMPARE_WITH_TIMEOUT(target.releases, 1, 2000);
        QCOMPARE(target.presses, 1);
        QCOMPARE(target.last, Qt::LeftButton);
        QVERIFY((target.position - *expected.target()).manhattanLength() <= 2);
        QVERIFY(controller.State().contains("mode=idle"));
        controller.FreeMove();
        QTRY_VERIFY_WITH_TIMEOUT(focusedGrid() && focusedGrid()->isExposed(), 3000);
        QVERIFY(target.underCursor());
        send(focusedGrid(), {28, 36, Qt::Key_Return}, QEvent::KeyPress, {}, Qt::ShiftModifier);
        QTRY_COMPARE_WITH_TIMEOUT(target.releases, 2, 2000);
        QCOMPARE(target.presses, 2);
        QCOMPARE(target.last, Qt::RightButton);
        if (focusedGrid()) send(focusedGrid(), escape, QEvent::KeyPress);
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains("mode=idle"), 1500);
        QCOMPARE(target.presses, 2);
    }
#endif
};

QTEST_MAIN(NativeDesktopTest)
#include "tst_native_desktop.moc"
