#include "Controller.h"
#include "kde/PointerSession.h"
#include <QCheckBox>
#include <QPushButton>

#include <QApplication>
#include <QMouseEvent>
#include <QTest>
#include <QWidget>
#include <QWindow>
#include <QScreen>

class Target final : public QWidget
{
public:
    QPointF point;
    Qt::MouseButton lastButton = Qt::NoButton;
    int down = 0;
    int up = 0;
    int wheel = 0;
    int doubles = 0;
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        ++doubles;
        mousePressEvent(e);
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        ++down;
        lastButton = e->button();
        point = e->position();
    }
    void mouseReleaseEvent(QMouseEvent *e) override { ++up; point = e->position(); }
    void mouseMoveEvent(QMouseEvent *e) override { point = e->position(); }
    void wheelEvent(QWheelEvent *e) override { wheel += e->angleDelta().y(); }
};

class NativeTest final : public QObject
{
    Q_OBJECT
private slots:
    void gridToRealTarget()
    {
        Target target;
        target.showFullScreen();
        Controller controller(false, pp::Desktop::Niri);
        SettingsWindow *settings = nullptr;
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *window = qobject_cast<SettingsWindow *>(widget)) settings = window;
        QVERIFY(settings);
        QTRY_VERIFY_WITH_TIMEOUT(target.isActiveWindow(), 2000);
        QTest::qWait(300);
        controller.restorePointerAccess();
        QVERIFY(controller.State().contains("pointer=closed"));
        controller.OpenGrid();
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains("focused=1"), 1500);
        const auto key = [](int type, quint32 scan, int symbol = Qt::Key_unknown) {
            QKeyEvent event(QEvent::Type(type), symbol, {}, scan, 0, 0);
            auto *window = QGuiApplication::focusWindow();
            QVERIFY(qobject_cast<GridWindow *>(window));
            QCoreApplication::sendEvent(window, &event);
        };
        const auto navigate = [&] {
            for (auto code : {41u, 42u, 46u}) {
                key(QEvent::KeyPress, code);
                key(QEvent::KeyRelease, code);
            }
            key(QEvent::KeyPress, 44);
            QCOMPARE(target.down, 0);
            key(QEvent::KeyRelease, 44);
        };
        navigate();
        QTRY_VERIFY_WITH_TIMEOUT(target.isActiveWindow(), 1500);
        QCOMPARE(target.down, 0);
        settings->requestPermission();
        QVERIFY(controller.State().contains("pointer=ready"));
        controller.OpenGrid();
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains("focused=1"), 1500);
        navigate();
        QTRY_COMPARE_WITH_TIMEOUT(target.up, 1, 1500);
        QCOMPARE(target.down, 1);
        pp::HomeRowGrid expected;
        expected.reset(target.screen()->geometry());
        for (auto code : {41u, 42u, 46u, 44u}) expected.type(code);
        QVERIFY((target.point - *expected.target()).manhattanLength() < 2);
        QTRY_VERIFY_WITH_TIMEOUT(target.isActiveWindow(), 1500);
        controller.FreeMove();
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains("focused=1"), 1500);
        key(QEvent::KeyPress, 65, Qt::Key_Space);
        QTRY_COMPARE_WITH_TIMEOUT(target.down, 2, 1500);
        key(QEvent::KeyPress, 9, Qt::Key_Escape);
        QTRY_COMPARE_WITH_TIMEOUT(target.up, 2, 1500);
        settings->stopPermission();
        QVERIFY(controller.State().contains("pointer=closed"));
        QVERIFY(controller.State().contains("pointer_saved=0"));
    }

    void stagedGridActions()
    {
        Target target;
        target.setMouseTracking(true);
        target.showFullScreen();
        Controller controller(false, pp::Desktop::Niri);
        SettingsWindow *settings = nullptr;
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *window = qobject_cast<SettingsWindow *>(widget)) settings = window;
        QVERIFY(settings);
        auto *automatic = settings->findChild<QCheckBox *>("clickOnPoint");
        QVERIFY(automatic && automatic->isChecked());
        QTRY_VERIFY_WITH_TIMEOUT(target.isActiveWindow(), 2000);
        QTest::qWait(300);
        settings->requestPermission();
        QVERIFY(controller.State().contains("pointer=ready"));

        const auto key
            = [](QEvent::Type type, quint32 scan, int symbol = Qt::Key_unknown, Qt::KeyboardModifiers flags = {}) {
                  QKeyEvent event(type, symbol, flags, scan, 0, 0);
                  auto *window = QGuiApplication::focusWindow();
                  QVERIFY(qobject_cast<GridWindow *>(window));
                  QCoreApplication::sendEvent(window, &event);
              };
        const auto tap = [&](quint32 scan, int symbol = Qt::Key_unknown, Qt::KeyboardModifiers flags = {}) {
            key(QEvent::KeyPress, scan, symbol, flags);
            if (symbol != Qt::Key_Escape) key(QEvent::KeyRelease, scan, symbol, flags);
        };
        pp::HomeRowGrid model;
        const auto located = [&] {
            const int clicks = target.down;
            controller.OpenGrid();
            QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains("focused=1"), 1500);
            model.reset(target.screen()->geometry());
            for (auto scan : { 41u, 42u, 46u }) {
                model.type(scan);
                tap(scan);
            }
            QTRY_VERIFY_WITH_TIMEOUT((target.point - *model.target()).manhattanLength() < 2, 1500);
            QCOMPARE(target.down, clicks);
        };
        const auto finished = [&](int count, Qt::MouseButton button) {
            QTRY_VERIFY_WITH_TIMEOUT(target.isActiveWindow(), 1500);
            QTRY_COMPARE_WITH_TIMEOUT(target.up, count, 1500);
            QCOMPARE(target.down, count);
            QCOMPARE(target.lastButton, button);
            QVERIFY((target.point - *model.target()).manhattanLength() < 2);
        };
        located();
        tap(9, Qt::Key_Escape);
        finished(0, Qt::NoButton);
        located();
        tap(36, Qt::Key_Return);
        finished(1, Qt::LeftButton);
        located();
        tap(36, Qt::Key_Return, Qt::ShiftModifier);
        finished(2, Qt::RightButton);

        located();
        key(QEvent::KeyPress, 83, Qt::Key_Left); // Num Lock off, physical 4
        model.type(44);
        QTRY_VERIFY_WITH_TIMEOUT((target.point - *model.target()).manhattanLength() < 2, 1500);
        QCOMPARE(target.down, 2);
        key(QEvent::KeyRelease, 83, Qt::Key_Left);
        finished(3, Qt::LeftButton);

        located();
        key(QEvent::KeyPress, 44);
        model.type(44);
        tap(37, Qt::Key_Control, Qt::ControlModifier);
        key(QEvent::KeyRelease, 44);
        QTest::qWait(60);
        QVERIFY(controller.State().contains("focused=1"));
        tap(9, Qt::Key_Escape);
        finished(3, Qt::LeftButton);

        automatic->click();
        QVERIFY(!automatic->isChecked());
        located();
        tap(81, Qt::Key_PageUp, Qt::KeypadModifier);
        model.type(32);
        QTRY_VERIFY_WITH_TIMEOUT((target.point - *model.target()).manhattanLength() < 2, 1500);
        QCOMPARE(target.down, 3);
        QCOMPARE(target.wheel, 0);
        tap(113, Qt::Key_Left);
        model.nudge({ -1, 0 });
        tap(104, Qt::Key_Enter, Qt::KeypadModifier);
        finished(4, Qt::LeftButton);
        automatic->click();
        settings->stopPermission();
    }

    void freeMoveClicksAtCurrentPosition()
    {
        Target target;
        target.setMouseTracking(true);
        target.showFullScreen();
        Controller controller(false, pp::Desktop::Niri);
        SettingsWindow *settings = nullptr;
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *window = qobject_cast<SettingsWindow *>(widget)) settings = window;
        QVERIFY(settings);
        QTRY_VERIFY_WITH_TIMEOUT(target.isActiveWindow(), 2000);
        QTest::qWait(300);
        // Without access, the shortcut must only focus the explicit consent button.
        controller.FreeMove();
        auto *enable = settings->findChild<QPushButton *>("enable");
        QVERIFY(enable);
        QTRY_VERIFY_WITH_TIMEOUT(enable->hasFocus(), 1500);
        QVERIFY(controller.State().contains("pointer=closed"));
        settings->hide();
        QTRY_VERIFY_WITH_TIMEOUT(target.isActiveWindow(), 1500);
        // Establish a known pointer position independently of the overlay.
        const auto bounds = target.screen()->geometry();
        const auto start = bounds.center() + QPoint(83, -47);
        {
            PointerSession fixture(nullptr, pp::Desktop::Niri);
            // Give the private Wayland registry time to publish its output and manager.
            QTRY_VERIFY_WITH_TIMEOUT((fixture.request(), fixture.ready()), 1200);
            QVERIFY(fixture.perform(PointerSession::Action::Move, start, bounds));
            QTRY_VERIFY_WITH_TIMEOUT((target.point - start).manhattanLength() < 2, 1500);
            fixture.stop();
        }
        settings->requestPermission();
        QVERIFY(controller.State().contains("pointer=ready"));
        controller.FreeMove();
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains("focused=1"), 1500);
        const auto key = [](QEvent::Type type, quint32 scan, int symbol, Qt::KeyboardModifiers flags = {}, bool repeat = false) {
            QKeyEvent event(type, symbol, flags, scan, 0, 0, {}, repeat);
            auto *overlay = qobject_cast<GridWindow *>(QGuiApplication::focusWindow());
            QVERIFY(overlay);
            QCoreApplication::sendEvent(overlay, &event);
        };
        const auto tap = [&](quint32 scan, int symbol, Qt::KeyboardModifiers flags = {}) {
            key(QEvent::KeyPress, scan, symbol, flags);
            key(QEvent::KeyRelease, scan, symbol, flags);
        };

        // The first click is immediate. The target itself must recognize a double-click.
        tap(36, Qt::Key_Return);
        QTRY_COMPARE_WITH_TIMEOUT(target.up, 1, 1000);
        QCOMPARE(target.down, 1);
        QCOMPARE(target.lastButton, Qt::LeftButton);
        QVERIFY((target.point - start).manhattanLength() < 2);
        tap(36, Qt::Key_Return);
        QTRY_COMPARE_WITH_TIMEOUT(target.up, 2, 1000);
        QCOMPARE(target.doubles, 1);
        QCOMPARE(target.down, 2);
        QVERIFY(controller.State().startsWith("mode=free"));

        key(QEvent::KeyPress, 50, Qt::Key_Shift, Qt::ShiftModifier);
        tap(36, Qt::Key_Return, Qt::ShiftModifier);
        key(QEvent::KeyRelease, 50, Qt::Key_Shift);
        QTRY_COMPARE_WITH_TIMEOUT(target.up, 3, 1000);
        QCOMPARE(target.lastButton, Qt::RightButton);
        QVERIFY((target.point - start).manhattanLength() < 2);

        key(QEvent::KeyPress, 104, Qt::Key_Enter, Qt::KeypadModifier);
        for (int i = 0; i < 5; ++i) {
            key(QEvent::KeyRelease, 104, Qt::Key_Enter, Qt::KeypadModifier, true);
            key(QEvent::KeyPress, 104, Qt::Key_Enter, Qt::KeypadModifier, true);
        }
        key(QEvent::KeyRelease, 104, Qt::Key_Enter, Qt::KeypadModifier);
        QTRY_COMPARE_WITH_TIMEOUT(target.up, 4, 1000);
        QCOMPARE(target.lastButton, Qt::LeftButton);
        tap(104, Qt::Key_Enter, Qt::ShiftModifier | Qt::KeypadModifier);
        QTRY_COMPARE_WITH_TIMEOUT(target.up, 5, 1000);
        QCOMPARE(target.lastButton, Qt::RightButton);
        for (const auto mod : {Qt::ControlModifier, Qt::AltModifier, Qt::MetaModifier}) tap(36, Qt::Key_Return, mod);
        QTest::qWait(60);
        QCOMPARE(target.down, 5);
        QCOMPARE(target.up, 5);

        // Both direction sets, using physical positions with non-Latin key labels.
        const auto move = [&](quint32 scan, int symbol, QPoint direction) {
            const auto from = target.point;
            tap(scan, symbol);
            QTRY_VERIFY_WITH_TIMEOUT(QPointF::dotProduct(target.point - from, direction) > 0, 1000);
        };
        move(31, 0x0647, { 0, -1 });
        move(44, 0x062a, { -1, 0 });
        move(45, 0x0646, { 0, 1 });
        move(46, 0x0645, { 1, 0 });
        move(111, Qt::Key_Up, { 0, -1 });
        move(113, Qt::Key_Left, { -1, 0 });
        move(116, Qt::Key_Down, { 0, 1 });
        move(114, Qt::Key_Right, { 1, 0 });
        QCOMPARE(target.down, 5);
        const auto stopped = target.point;
        QTest::qWait(65);
        QCOMPARE(target.point, stopped);
        key(QEvent::KeyPress, 65, Qt::Key_Space);
        QTRY_COMPARE_WITH_TIMEOUT(target.down, 6, 1000);
        tap(36, Qt::Key_Return);
        key(QEvent::KeyRelease, 65, Qt::Key_Space);
        QTRY_COMPARE_WITH_TIMEOUT(target.up, 6, 1000);
        QCOMPARE(target.down, 6);
        QVERIFY(controller.State().startsWith("mode=free"));
        key(QEvent::KeyPress, 9, Qt::Key_Escape);
        QTRY_VERIFY_WITH_TIMEOUT(target.isActiveWindow(), 1500);
        QCOMPARE(target.up, 6);

        // niri consumes the ISO key but can still deliver Ctrl up to the
        // overlay before or after its command-line client arrives.
        controller.OpenGrid();
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains("focused=1"), 1500);
        const auto ctrl = [&] {
            key(QEvent::KeyPress, 37, Qt::Key_Control, Qt::ControlModifier);
            key(QEvent::KeyRelease, 37, Qt::Key_Control);
        };
        ctrl();
        QVERIFY(controller.State().startsWith("mode=free"));
        controller.FreeMove();
        QVERIFY(controller.State().startsWith("mode=free"));
        ctrl();
        controller.FreeMove();
        QVERIFY(controller.State().startsWith("mode=idle"));
        controller.FreeMove(); // A distinct shortcut must still work immediately.
        QTRY_VERIFY_WITH_TIMEOUT(controller.State().contains("focused=1"), 1500);
        key(QEvent::KeyPress, 37, Qt::Key_Control, Qt::ControlModifier);
        controller.FreeMove();
        QVERIFY(controller.State().startsWith("mode=idle"));
        QCOMPARE(target.up, 6);
        settings->stopPermission();
    }

    void pointerLifecycle()
    {
        Target target;
        target.setMouseTracking(true);
        target.showFullScreen();
        PointerSession session(nullptr, pp::Desktop::Niri);
        QTRY_VERIFY_WITH_TIMEOUT(target.windowHandle()->isExposed(), 2200);
        QTest::qWait(400);
        const auto bounds = target.screen()->geometry();
        QTRY_COMPARE(target.size(), bounds.size());
        session.restore();
        QVERIFY(!session.ready() && !session.remembered());
        session.request();
        QTRY_VERIFY(session.ready());
        using Action = PointerSession::Action;
        QVERIFY(!session.perform(Action::Left, QPoint(-1, -1), bounds));
        QVERIFY(!session.perform(Action::Left, bounds.center(), bounds.translated(10, 10)));
        for (const auto &p : {QPoint(98, 76), bounds.center(), bounds.bottomRight() - QPoint(24, 35)}) {
            const int before = target.up;
            QVERIFY(session.perform(Action::Left, p, bounds));
            QTRY_COMPARE_WITH_TIMEOUT(target.up, before + 1, 2500);
            QCOMPARE(target.down, target.up);
            QVERIFY2((target.point - p).manhattanLength() < 2,
                     qPrintable(QString("Expected %1,%2 got %3,%4").arg(p.x()).arg(p.y()).arg(target.point.x()).arg(target.point.y())));
        }
        QVERIFY(session.performHere(Action::ScrollUp));
        QTRY_VERIFY(target.wheel > 0);
        const QPointF old = target.point;
        QVERIFY(session.moveRelative({-35, -5}));
        QTRY_VERIFY(target.point.x() < old.x() - 20);
        QVERIFY(session.pressButton(Action::Left));
        QTRY_COMPARE(target.down, 4);
        session.stop();
        QTRY_COMPARE(target.up, 4);
        QVERIFY(!session.ready());
        QVERIFY(!session.performHere(Action::Left));
    }
};

int main(int argc, char **argv)
{
    // Do not allow this executable to send test input to a normal desktop.
    if (qgetenv("PP_PRIVATE_NIRI_TEST") != "1" || qgetenv("WAYLAND_DISPLAY") != "wayland-1"
        || !qgetenv("XDG_RUNTIME_DIR").startsWith("/tmp/pp-niri-") || qEnvironmentVariableIsSet("WAYLAND_SOCKET"))
        return 2;
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("pointer-test"));
    app.setQuitOnLastWindowClosed(false);
    NativeTest tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "tst_niri.moc"
