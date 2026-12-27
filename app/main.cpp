#include "Controller.h"
#include "ui/Language.h"
#include <QSettings>

#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QIcon>
#include <QTextStream>
#include <QTimer>

#include <memory>
#include <string_view>

namespace {
const QString service = QStringLiteral("local.nima.PersonalPointer");
const QString object = QStringLiteral("/PersonalPointer");
}

int main(int argc, char **argv)
{
    // Text commands work in a terminal even without a Wayland socket, a
    // platform theme or a running desktop. Never initialize GUI plugins here.
    const std::string_view arg = argc == 2 ? argv[1] : "";
    const bool textOnly = arg == "--status" || arg == "--quit" || arg == "--version"
        || arg == "-v" || arg == "--help" || arg == "--help-all" || arg == "-h";
    std::unique_ptr<QCoreApplication> runtime;
    if (textOnly) runtime = std::make_unique<QCoreApplication>(argc, argv);
    else runtime = std::make_unique<QApplication>(argc, argv);
    auto &app = *runtime;
    app.setApplicationName(QStringLiteral("personal-pointer"));
    app.setApplicationVersion(QStringLiteral(PP_VERSION));
    app.setOrganizationName(QStringLiteral("local.nima"));

    QCommandLineParser options;
    options.setApplicationDescription(QStringLiteral("Personal Pointer · keyboard pointer for KDE Wayland and niri"));
    options.addHelpOption();
    options.addVersionOption();
    const QCommandLineOption preview(QStringLiteral("preview"), QStringLiteral("Open the inert grid preview."));
    const QCommandLineOption previewHints(QStringLiteral("preview-hints"), QStringLiteral("Open numbered targets without clicking."));
    const QCommandLineOption background(QStringLiteral("background"), QStringLiteral("Start in the system tray without opening Settings."));
    const QCommandLineOption requestAccess(QStringLiteral("request-pointer-access"), QStringLiteral("Request pointer permission on a fresh launch."));
    const QCommandLineOption stop(QStringLiteral("quit"), QStringLiteral("Quit this user's running instance."));
    const QCommandLineOption state(QStringLiteral("status"), QStringLiteral("Print state without exposing input."));
    const QCommandLineOption noShortcuts(QStringLiteral("no-shortcuts"), QStringLiteral("Skip global shortcut registration."));
    const QCommandLineOption grid("grid", "Toggle the selected grid. Without access this opens practice.");
    const QCommandLineOption freeMove("free", "Toggle free movement or open Settings if access is off.");
    options.addOptions({preview, previewHints, background, requestAccess, stop, state, noShortcuts, grid, freeMove});
    options.process(app);

    const int actions = int(options.isSet(stop)) + options.isSet(state) + options.isSet(grid)
        + options.isSet(freeMove) + options.isSet(preview) + options.isSet(previewHints) + options.isSet(requestAccess);
    if (actions > 1 || (options.isSet(background) && actions > 0 && !options.isSet(requestAccess))) {
        QTextStream(stderr) << "Choose a single startup action.\n";
        return 2;
    }
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        QTextStream(stderr) << "No session bus. Start inside a Wayland desktop session.\n";
        return 2;
    }
    const bool clientOnly = options.isSet(stop) || options.isSet(state);
    if (clientOnly && !bus.interface()->isServiceRegistered(service).value()) {
        QTextStream(stdout) << "not running\n";
        return options.isSet(state) ? 1 : 0;
    }
    if (clientOnly || !bus.registerService(service)) {
        if (!clientOnly && options.isSet(background) && !options.isSet(preview) && !options.isSet(previewHints)
            && !options.isSet(requestAccess) && bus.interface()->isServiceRegistered(service).value()) return 0;
        QDBusInterface existing(service, object, service, bus);
        existing.setTimeout(2000);
        const QString method = options.isSet(stop) ? QStringLiteral("Quit")
            : options.isSet(state) ? QStringLiteral("State")
            : options.isSet(grid) ? QStringLiteral("OpenGrid")
            : options.isSet(freeMove) ? QStringLiteral("FreeMove")
            : options.isSet(previewHints) ? QStringLiteral("PreviewHints")
            : options.isSet(preview) ? QStringLiteral("Preview") : QStringLiteral("ShowSettings");
        const auto reply = existing.call(method);
        if (reply.type() == QDBusMessage::ErrorMessage) {
            QTextStream(stderr) << reply.errorMessage() << '\n';
            return 2;
        }
        if (options.isSet(state) && !reply.arguments().isEmpty()) {
            QTextStream(stdout) << reply.arguments().constFirst().toString() << '\n';
        }
        return 0;
    }
    if (textOnly || !QGuiApplication::platformName().startsWith(QStringLiteral("wayland"))) {
        QTextStream(stderr) << "This build requires the Wayland Qt backend.\n";
        return 2;
    }

    QGuiApplication::setDesktopFileName(service);
    QGuiApplication::setWindowIcon(QIcon::fromTheme(service, QIcon(QStringLiteral(":/brand/personal-pointer.png"))));
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QSettings config;
    // Upgrades of the original Persian-only application retain its language.
    const auto fallback = config.contains("gridLayout") || pp::persian ? "fa" : "en";
    pp::persian = config.value("language", fallback).toString() == "fa";
    const auto session = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower().split(':');
    const auto desktop = session.contains("niri") ? pp::Desktop::Niri
        : session.contains("kde") || bus.interface()->isServiceRegistered("org.kde.KWin").value()
            ? pp::Desktop::KDE : pp::Desktop::Practice;
    // Record the migration once, before a new user can save a grid layout.
    if (!config.contains("language")) config.setValue("language", pp::persian ? "fa" : "en");
    Controller controller(!options.isSet(noShortcuts), desktop);
    if (!bus.registerObject(object, &controller, QDBusConnection::ExportScriptableSlots)) {
        QTextStream(stderr) << bus.lastError().message() << '\n';
        return 2;
    }
    QTimer::singleShot(0, &controller, [&] {
        if (options.isSet(grid)) controller.OpenGrid();
        else if (options.isSet(freeMove)) controller.FreeMove();
        else if (options.isSet(previewHints)) controller.PreviewHints();
        else if (options.isSet(preview)) controller.Preview();
        else {
            if (!options.isSet(background)) controller.ShowSettings();
            if (options.isSet(requestAccess) && desktop == pp::Desktop::KDE) controller.requestPointerAccess();
            else controller.restorePointerAccess();
        }
    });
    return app.exec();
}
