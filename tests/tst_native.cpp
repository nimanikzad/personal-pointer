#include "native/Desktop.h"
#include "ui/PhysicalKey.h"
#include "ui/SettingsWindow.h"
#include "ui/Language.h"
#include "policy/HomeRowGrid.h"
#include "policy/Interaction.h"
#include "policy/HintKeys.h"
#include <QApplication>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class NativeTest : public QObject
{
    Q_OBJECT
    QTemporaryDir settings;
private slots:
    void initTestCase()
    {
        QVERIFY(settings.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
        QCoreApplication::setOrganizationName("PersonalPointerTests");
        QCoreApplication::setApplicationName("NativeTest");
    }
    void physicalPositions()
    {
        using namespace pp;
        constexpr quint32 mac[] = {12,13,14,15,17,16,32,34,31,35,33,30,0,1,2,3,5,4,38,40,37,41,39,42,10,6,7,8,9,11,45,46,43,47,44};
        const auto profile = KeyProfile::defaults();
        QCOMPARE(std::size(mac),profile.scans.size());
        for (size_t i=0; i<std::size(mac); ++i) {
            QCOMPARE(macPosition(mac[i]), profile.scans[i]);
            QCOMPARE(windowsPosition(profile.scans[i]-8), profile.scans[i]);
        }
        QCOMPARE(windowsPosition(0),0u);
        QCOMPARE(macPosition(999),0u);
        QCOMPARE(windowsPosition(0x14b),113u);
        QCOMPARE(windowsPosition(0xe04d),114u);
        QCOMPARE(windowsPosition(0x11c),104u);
        QCOMPARE(macPosition(76),104u);
        for (unsigned i=0; i<4; ++i)
            QCOMPARE(movementForScan(macPosition(123+i)),movementForScan(windowsPosition(
                std::array{0x14b,0x14d,0x150,0x148}[i])));
        for (int i=0; i<=9; ++i) {
            QCOMPARE(hintDigit(macPosition(std::array{82,83,84,85,86,87,88,89,91,92}[i])),std::optional{i});
            QCOMPARE(hintDigit(windowsPosition(std::array{82,79,80,81,75,76,77,71,72,73}[i])),std::optional{i});
        }
    }
    void bothLayouts()
    {
        for (auto ch : {QStringLiteral("f"), QStringLiteral("ب")}) {
            QKeyEvent e(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier, 33, 3, 0, ch);
            QCOMPARE(pp::physicalKey(e),41u);
        }
    }
    void disabledByDefault()
    {
        PointerSession pointer(nullptr,pp::native::platform);
        QVERIFY(!pointer.ready());
        QVERIFY(!pointer.remembered());
        pointer.restore();
        QVERIFY(!pointer.ready());
        QVERIFY(!pointer.performHere(PointerSession::Action::Left));
        QVERIFY(!pointer.moveRelative(QPointF(10,0)));
        QVERIFY(!pointer.pressButton(PointerSession::Action::Left));
        pointer.stop();
    }
    void safePractice()
    {
        for (bool fa : {false,true}) {
            pp::persian = fa;
            SettingsWindow window(pp::native::platform);
            window.setPermission(false);
            window.show();
            window.focusEnableControl();
            QCoreApplication::processEvents();
            auto *hints = window.findChild<QPushButton *>("hints");
            QVERIFY(hints && !hints->isVisible());
            QVERIFY(!window.grab().isNull());
            QSignalSpy requested(&window, &SettingsWindow::requestPermission);
            QVERIFY(requested.isEmpty());
            auto *button = qobject_cast<QPushButton *>(window.focusWidget());
            QVERIFY(button);
            QTest::keyClick(button, Qt::Key_Space);
            QCOMPARE(requested.size(),1);
        }
    }
};

QTEST_MAIN(NativeTest)
#include "tst_native.moc"
