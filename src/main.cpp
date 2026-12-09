#include "frontend_manager.h"
#include "pipewire_manager.h"
#include "tray_icon.h"
#include <KAboutData>
#include <KIconTheme>
#include <KLocalizedContext>
#include <KLocalizedString>
#include <QApplication>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QQuickWindow>
#include <KConfig>
#include <KConfigGroup>
#include <algorithm>
#include <filesystem>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QUrl>
#include <QtQml>
#include <kaboutdata.h>
#include <qapplication.h>
#include <qhashfunctions.h>
#include <qjsengine.h>
#include <qjsvalue.h>
#include <qqml.h>
#include <qqmlengine.h>
#include <qstringview.h>

//
// Single instance handling.
// The lock file is adapted from EasyEffects: https://github.com/wwmm/easyeffects/blob/master/src/util.cpp
// A local socket next to it lets a second launch ask the running instance to show its window. This matters
// on desktops without a system tray (e. g. twm, i3, bspwm), where a window that was closed to the tray
// can otherwise never be brought back.
//
static QString get_instance_dir() {
    auto sys_path = std::filesystem::exists("/.flatpak-info") ? QStandardPaths::TempLocation : QStandardPaths::RuntimeLocation;
    return QStandardPaths::writableLocation(sys_path);
}

static std::unique_ptr<QLockFile> get_lock_file() {
    auto lock_file = std::make_unique<QLockFile>(get_instance_dir() + QStringLiteral("/virtual-surround-manager.lock"));
    lock_file->setStaleLockTime(0);

    if (!lock_file->tryLock(100)) {
        switch (lock_file->error()) {
        case QLockFile::LockFailedError:
            qInfo("get_lock_file: Another instance already has the lock");
            break;
        case QLockFile::PermissionError:
            qWarning("get_lock_file: No permission to create the lock file %s", qPrintable(lock_file->fileName()));
            break;
        default:
            qWarning("get_lock_file: Could not lock the file %s", qPrintable(lock_file->fileName()));
            break;
        }
    }

    return lock_file;
}

static QString get_instance_socket_path() {
    return get_instance_dir() + QStringLiteral("/virtual-surround-manager.sock");
}

// Returns true if a running instance accepted the request
static bool ask_running_instance_to_show() {
    QLocalSocket socket;
    socket.connectToServer(get_instance_socket_path());
    if (!socket.waitForConnected(500))
        return false;
    socket.disconnectFromServer();
    return true;
}

//
// Fallbacks for systems that are not (fully) a KDE Plasma desktop.
//
static bool qml_module_available(const QQmlEngine &engine, const QString &module_dir) {
    const QStringList paths = engine.importPathList();
    return std::any_of(paths.cbegin(), paths.cend(), [&](const QString &path) {
        return QFile::exists(path + QLatin1Char('/') + module_dir + QStringLiteral("/qmldir"));
    });
}

static void apply_widget_style() {
    // Used for the tray menu. Respect an explicit user choice, and keep the platform default if Breeze is not installed.
    if (!qEnvironmentVariableIsEmpty("QT_STYLE_OVERRIDE"))
        return;
    if (QStyleFactory::keys().contains(QStringLiteral("breeze"), Qt::CaseInsensitive))
        QApplication::setStyle(QStringLiteral("breeze"));
    else
        qInfo("Breeze widget style not found, using the default style");
}

static void apply_quick_style(const QQmlEngine &engine) {
    // Must run before any QML is loaded. Respect an explicit user choice.
    if (!qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
        return;
    if (qml_module_available(engine, QStringLiteral("org/kde/desktop"))) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    } else {
        qInfo("org.kde.desktop Quick Controls style not found (install qqc2-desktop-style), falling back to Fusion");
        QQuickStyle::setStyle(QStringLiteral("Fusion"));
    }
}

int main(int argc, char *argv[]) {
    // Initialize GUI
    KIconTheme::initTheme();
    QApplication app(argc, argv);

    // App information
    KLocalizedString::setApplicationDomain("virtual-surround-manager");
    QApplication::setOrganizationDomain(QStringLiteral("berny23.de"));
    QApplication::setApplicationName(QStringLiteral("virtual-surround-manager"));
    QApplication::setDesktopFileName(QStringLiteral("de.berny23.virtual_surround_manager"));
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("de.berny23.virtual_surround_manager")));

    // Icons: fall back to Breeze if the system has no icon theme configured (common outside of a full desktop environment)
    QIcon::setFallbackThemeName(QStringLiteral("breeze"));

    // Set theme, with fallbacks if the KDE styles are not installed
    QQmlApplicationEngine engine;
    apply_widget_style();
    apply_quick_style(engine);

    // Credits
    KAboutData aboutData(QStringLiteral("virtual-surround-manager"),
                         i18nc("@title", "Virtual Surround"),
                         QStringLiteral("1.3"),
                         i18nc("@subtitle", "3D sound for headphones"),
                         KAboutLicense::MIT,
                         QStringLiteral("© 2026, Berny23"));
    aboutData.setOrganizationDomain("berny23.de");
    aboutData.setDesktopFileName(QStringLiteral("de.berny23.virtual_surround_manager"));
    aboutData.setProgramLogo(QStringLiteral("de.berny23.virtual_surround_manager"));
    aboutData.setBugAddress("https://github.com/Berny23/virtual-surround-manager/issues");
    aboutData.addComponent(KAboutComponent(
        i18nc("@component", "Contains HRIR WAV files from HeSuVi. © 2021, Matt Gore. See: hesuvi_license.txt"),
        QStringLiteral(""),
        QStringLiteral(""),
        QStringLiteral("https://hesuvi.net"),
        KAboutLicense::MIT));
    aboutData.addAuthor(
        QStringLiteral("Berny23"),
        i18nc("@info:credit", "Developer"),
        QStringLiteral(""),
        QStringLiteral("https://berny23.de"));
    KAboutData::setApplicationData(aboutData);

    // Add about page
    qmlRegisterSingletonType("de.berny23.virtual_surround_manager",
                             1,
                             1,
                             "About",
                             [](QQmlEngine *engine, QJSEngine *) -> QJSValue {
                                 return engine->toScriptValue(KAboutData::applicationData());
                             });

    // Force single instance. If another instance is running, ask it to show its window and exit.
    auto lockFile = get_lock_file();
    if (!lockFile->isLocked()) {
        if (lockFile->error() == QLockFile::LockFailedError) {
            if (!ask_running_instance_to_show())
                qWarning("Another instance is running but did not respond. Quit it first (e. g. pkill virtual-surround-manager).");
            return 0;
        }
        // The lock file is unusable (permissions, missing runtime dir): run anyway instead of silently exiting
        qWarning("Single instance check is unavailable, starting anyway");
    }

    // Create PipeWire and frontend manager
    PipeWireManager pipewire_manager;
    KConfig config(QStringLiteral("virtual-surround-manager"));
    KConfigGroup config_settings = config.group(QStringLiteral("Settings"));
    FrontendManager *frontend_manager = new FrontendManager(&pipewire_manager, &config);

    // Create TrayIcon and expose to QML
    auto tray_icon = new TrayIcon(&app);
    tray_icon->set_frontend_manager(frontend_manager);
    tray_icon->setup(QStringLiteral("de.berny23.virtual_surround_manager"));
    // Update state in case the user set up auto-enabling virtual surround sound on startup
    tray_icon->update_toggle_action_state();

    // Set tray icon visibility depending on user setting
    tray_icon->set_visibility(config_settings.readEntry("startup_ui", QString()) != QStringLiteral("hideTray"));

    // Connect some frontend manager signals for updating the tray icon ui state
    QObject::connect(frontend_manager, &FrontendManager::virtual_surround_enabled_changed, tray_icon, &TrayIcon::update_toggle_action_state);
    QObject::connect(frontend_manager, &FrontendManager::hrir_wav_file_names_changed, tray_icon, &TrayIcon::update_profile_menu);
    QObject::connect(frontend_manager, &FrontendManager::hrir_wav_file_name_index_changed, tray_icon, &TrayIcon::update_profile_menu);
    QObject::connect(frontend_manager, &FrontendManager::profile_names_changed, tray_icon, &TrayIcon::update_output_profile_menu);
    QObject::connect(frontend_manager, &FrontendManager::profile_index_changed, tray_icon, &TrayIcon::update_output_profile_menu);

    // Add main page and supply context
    engine.rootContext()->setContextObject(new KLocalizedContext(&engine));
    engine.rootContext()->setContextProperty(QStringLiteral("frontendManager"), frontend_manager);
    engine.rootContext()->setContextProperty(QStringLiteral("trayIcon"), tray_icon);
    engine.loadFromModule("de.berny23.virtual_surround_manager", "Main");

    if (engine.rootObjects().isEmpty()) {
        if (!qml_module_available(engine, QStringLiteral("org/kde/kirigami")))
            qCritical("Could not load the main window: the Kirigami QML module (org.kde.kirigami) was not found. Install Kirigami.");
        else
            qCritical("Could not load the main window. See the QML errors above.");
        return -1;
    }

    // Set the main QML window pointer to the TrayIcon
    auto *root_object = engine.rootObjects().value(0);
    if (auto *main_window = qobject_cast<QQuickWindow *>(root_object)) {
        tray_icon->set_main_window(main_window);
    }

    // Let a second launch bring the window back
    QLocalServer instance_server;
    if (lockFile->isLocked()) {
        QLocalServer::removeServer(get_instance_socket_path()); // Remove a leftover socket from a crashed instance
        instance_server.setSocketOptions(QLocalServer::UserAccessOption);
        if (instance_server.listen(get_instance_socket_path())) {
            QObject::connect(&instance_server, &QLocalServer::newConnection, tray_icon, [&instance_server, tray_icon]() {
                while (QLocalSocket *client = instance_server.nextPendingConnection())
                    client->deleteLater();
                tray_icon->show_main_window();
            });
        } else {
            qWarning("Could not listen on %s: %s", qPrintable(get_instance_socket_path()), qPrintable(instance_server.errorString()));
        }
    }

    // Only start hidden if there is a tray icon to bring the window back. Otherwise the app would be unreachable.
    if (config_settings.readEntry("startup_ui", QString()) == QStringLiteral("showTrayHideWindow")) {
        if (tray_icon->is_available())
            tray_icon->hide_main_window();
        else
            qInfo("No system tray found, showing the window on startup");
    }

    // Show GUI
    return app.exec();
}
