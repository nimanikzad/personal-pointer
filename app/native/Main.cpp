#include "Controller.h"
#include "native/Desktop.h"
#include "ui/Language.h"

#include <QApplication>
#include <QDir>
#include <QFileSystemWatcher>
#include <QIcon>
#include <QLockFile>
#include <QFileInfo>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <memory>
#endif
#include <cstdio>

namespace {
int smokeTest()
{
    // Exercise the deployed widgets and resources without registering hotkeys,
    // requesting Accessibility, moving the cursor or changing preferences.
    QTemporaryDir sandbox;
    if (!sandbox.isValid()) return 2;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, sandbox.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, sandbox.path());
    QStandardPaths::setTestModeEnabled(true);
    if (qApp->windowIcon().pixmap(32).isNull()) return 3;
    for (bool fa : { false, true }) {
        pp::persian = fa;
        SettingsWindow window(pp::native::platform);
        window.setPermission(false);
        window.resize(1100, 840);
        if (window.grab().isNull()) return 4;
    }
    pp::HomeRowGrid grid;
    grid.reset({-1920, 0, 1920, 1080});
    if (grid.cells().size() != 1035) return 5;
    for (const auto scan : {41, 42, 46}) grid.type(scan);
    if (!grid.target() || grid.cells().size() != 9) return 6;
    PointerSession disabled(nullptr, pp::native::platform);
    if (disabled.ready()) return 7;
    return 0;
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setOrganizationName("local.nima");
    app.setApplicationName("personal-pointer");
    app.setApplicationDisplayName("Personal Pointer");
    app.setApplicationVersion(PP_DESKTOP_VERSION);
    app.setWindowIcon(QIcon(":/brand/personal-pointer.png"));
    app.setQuitOnLastWindowClosed(false);
    const auto args = app.arguments().mid(1);
    if (args == QStringList{"--self-test"}) return smokeTest();
    if (args == QStringList{"--version"}) {
        std::puts("personal-pointer " PP_DESKTOP_VERSION);
        return 0;
    }
    const bool background = args == QStringList{"--background"};
    if (!args.isEmpty() && !background) return 2;

    // The second launch can only show Settings. No executable commands or
    // pointer data cross this per-user boundary.
    const auto home = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (home.isEmpty() || !QDir().mkpath(home)) return 8;
    const QString wake = home + "/show-settings";
#ifdef Q_OS_WIN
    // A session-scoped kernel object is released even after a crash.
    // PIDs in a lock file can otherwise refer to a new process after reboot.
    HANDLE raw = CreateMutexW(nullptr, FALSE, L"Local\\com.nimanikzad.personalpointer.instance");
    const DWORD error = GetLastError();
    if (!raw) return 9;
    std::unique_ptr<void, decltype(&CloseHandle)> owner(raw, &CloseHandle);
    const bool first = error != ERROR_ALREADY_EXISTS;
#else
    QLockFile owner(home + "/instance.lock");
    const bool first = owner.tryLock(0);
    if (!first && owner.error() != QLockFile::LockFailedError) return 9;
#endif
    if (!first) {
        if (background) return 0;
        QFile request(wake);
        if (!QFileInfo(wake).isFile() || QFileInfo(wake).isSymLink() || QFileInfo(wake).size() > 1
            || !request.open(QIODevice::ReadWrite | QIODevice::ExistingOnly)) return 10;
        return request.resize(request.size() ? 0 : 1) && request.flush() ? 0 : 11;
    }
    QFile marker(wake);
    if (QFileInfo(wake).isSymLink() || QFileInfo(wake).size() > 1 || !marker.open(QIODevice::ReadWrite)) return 12;
    marker.close();
    QFileSystemWatcher watcher;
    if (!watcher.addPath(wake)) return 13;
    pp::persian = QSettings().value("language", pp::persian ? "fa" : "en").toString() == "fa";
    Controller controller(true, pp::native::platform);
    QObject::connect(&watcher, &QFileSystemWatcher::fileChanged, &controller, &Controller::ShowSettings);
    if (!background || !QSystemTrayIcon::isSystemTrayAvailable()) controller.ShowSettings();
    return app.exec();
}
