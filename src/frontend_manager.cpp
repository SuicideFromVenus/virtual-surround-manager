#include "frontend_manager.h"
#include "graph_builder.h"
#include "profile_loader.h"
#include <KLocalizedString>
#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <qhashfunctions.h>

FrontendManager::FrontendManager(PipeWireManager *pipewire_manager, KConfig *config, QObject *parent) : QObject(parent) {
    m_pipewire_manager = pipewire_manager;
    m_config = config;
    m_config_settings = m_config->group(QStringLiteral("Settings"));
    connect(m_pipewire_manager, &PipeWireManager::error_occured, this, &FrontendManager::set_error_message);

    // Initialize UI values

    load_hrir_wav_files();
    read_profiles();

    m_channels = m_config_settings.readEntry("channels", QString());
    // Fallback for malformed config value
    QStringList allowed_channels_values = {QStringLiteral("5.1"), QStringLiteral("7.1")};
    if (!allowed_channels_values.contains(m_channels)) {
        m_channels = QStringLiteral("7.1");
        m_config_settings.writeEntry("channels", m_channels);
        m_config->sync();
    }

    m_startup_ui = m_config_settings.readEntry("startup_ui", QString());
    // Fallback for malformed config value
    QStringList allowed_startup_ui_values = {QStringLiteral("showTray"), QStringLiteral("showTrayHideWindow"), QStringLiteral("hideTray")};
    if (!allowed_startup_ui_values.contains(m_startup_ui)) {
        m_startup_ui = QStringLiteral("showTray"); // Closing the window keeps virtual surround running in the tray
        m_config_settings.writeEntry("startup_ui", m_startup_ui);
        m_config->sync();
    }

    m_autostart_enabled = m_config_settings.readEntry("autostart_enabled", bool());

    m_virtual_surround_auto_enabled = m_config_settings.readEntry("virtual_surround_auto_enabled", bool());
    if (m_virtual_surround_auto_enabled) {
        // This line gets intentionally skipped if auto-enabling is disabled
        set_virtual_surround_enabled(true);
    }
}

bool FrontendManager::does_hrir_wav_file_exist(const QString &file_path) {
    if (!QFile(file_path).exists()) {
        qWarning("does_hrir_wav_file_exist: HRIR file does not exist: %s", file_path.toStdString().c_str());
        set_error_message(QStringLiteral("Selected HRIR file does not exist in your filesystem."));
        return false;
    }
    return true;
}

QString FrontendManager::get_channels() const {
    return m_channels;
}

void FrontendManager::set_channels(const QString &value) {
    if (m_channels == value)
        return;
    m_channels = value;

    // Write to config file
    m_config_settings.writeEntry("channels", m_channels);
    m_config->sync();

    apply_module();

    Q_EMIT channels_changed();
    Q_EMIT signal_path_changed();
}

bool FrontendManager::get_virtual_surround_enabled() {
    return m_virtual_surround_enabled;
}

void FrontendManager::set_virtual_surround_enabled(bool value) {
    if (m_virtual_surround_enabled == value)
        return;
    m_virtual_surround_enabled = value;

    if (m_virtual_surround_enabled) {
        if (create_module())
            m_pipewire_manager->enable_routing();
        else
            m_virtual_surround_enabled = false; // Keep the UI toggle in sync if the module could not be created
    } else {
        m_pipewire_manager->disable_routing();
    }

    Q_EMIT virtual_surround_enabled_changed();
}

QString FrontendManager::get_error_message() const {
    return m_error_message;
}

void FrontendManager::set_error_message(const QString &message) {
    m_error_message = message;
    Q_EMIT error_message_changed();
}

QStringList FrontendManager::get_hrir_wav_file_names() const {
    return m_hrir_wav_file_names;
}

int FrontendManager::get_hrir_wav_file_name_index() const {
    return m_hrir_wav_file_name_index;
}

void FrontendManager::set_hrir_wav_file_name_index(int index) {
    qDebug("set_hrir_wav_file_name_index: %u", index);

    // Check if the index is valid
    if (index < 0 || index >= m_hrir_wav_file_names.size())
        return;
    if (m_hrir_wav_file_name_index == index)
        return;

    m_hrir_wav_file_name_index = index;

    // Write to config file
    m_config_settings.writeEntry("hrir_wav_file_path", m_hrir_wav_file_paths.value(m_hrir_wav_file_name_index));
    m_config->sync();

    // Only rebuild if the active profile actually uses the selected HRIR file
    const Profile &profile = current_profile();
    if (profile.chain == "hrir" && profile.hrir.empty())
        apply_module();

    Q_EMIT hrir_wav_file_name_index_changed();
    Q_EMIT signal_path_changed();
}

void FrontendManager::load_hrir_wav_files() {
    // Check first if a path has already been selected by the user
    QString old_path = m_hrir_wav_file_paths.value(m_hrir_wav_file_name_index);

    // Read from config file if nothing has been selected in current session
    if (old_path.isEmpty()) {
        old_path = m_config_settings.readEntry("hrir_wav_file_path", QString());
    }

    // Get all data directories, ordered by priority, first "~/.local/share/virtual-surround-manager", then "/usr/share/virtual-surround-manager"
    // In Flatpak: "~/.var/app/de.berny23.virtual_surround_manager/data/virtual-surround-manager", then (the PipeWire-unusable) "/app/share/virtual-surround-manager"
    QStringList data_dirs = QStandardPaths::standardLocations(QStandardPaths::AppDataLocation);

#ifdef IS_FLATPAK
    QDir internal_path(QStringLiteral("/app/share/virtual-surround-manager") + hrir_wav_subpath);
#endif

#ifdef IS_APPIMAGE
    // Read path from data_dirs variable because files are in a random folder inside /tmp
    QDir internal_path(data_dirs.value(1) + hrir_wav_subpath);
#endif

#if defined(IS_FLATPAK) || defined(IS_APPIMAGE)
    // PipeWire requires an absolut path on the host for loading filter chains!
    // The user-writable path is OK, since Qt already returns the full path, e. g. "/home/berny23/.var/app/de.berny23.virtual_surround_manager/data/virtual-surround-manager"
    // However, internal AppImage or Flatpak data folders like "/app/share/virtual-surround-manager" either cannot be used here at all or are temporary.
    // Because a Flatpak can be installed either in system or user mode, we don't know the exact host path. AppImages generally use temporary folders.
    // So we copy the files to the user-writable folder instead, without overwriting.
    if (internal_path.exists()) {
        QString writable_path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + hrir_wav_subpath;

        QDir dir(writable_path);
        if (!dir.exists())
            dir.mkpath(QStringLiteral("."));

        internal_path.setNameFilters(QStringList({QStringLiteral("*.wav")}));
        for (const QFileInfo &file : internal_path.entryInfoList(QDir::Files)) {
            if (QFile(writable_path + QStringLiteral("/") + file.fileName()).exists())
                continue;

            QFile::copy(file.absoluteFilePath(), writable_path + QStringLiteral("/") + file.fileName());
        }
        qDebug("load_hrir_wav_files: Copied files from '%s' to '%s'", internal_path.absolutePath().toStdString().c_str(), writable_path.toStdString().c_str());
    }
#endif

    QStringList names;
    QStringList paths;

    for (const QString &path : data_dirs) {
        QDir dir(path + hrir_wav_subpath);
        if (!dir.exists())
            continue;

        // Get all .wav files in the directory, skip duplicates because the priority is user-first
        dir.setNameFilters(QStringList({QStringLiteral("*.wav")}));
        for (const QFileInfo &file : dir.entryInfoList(QDir::Files)) {
            if (names.contains(file.fileName()))
                continue;

            names.append(file.fileName());
            paths.append(file.absoluteFilePath());
        }
    }

    m_hrir_wav_file_names = names;
    m_hrir_wav_file_paths = paths;

    Q_EMIT hrir_wav_file_names_changed();

    // Try to restore the old file selection if it still exists
    if (!old_path.isEmpty()) {
        const int new_index = m_hrir_wav_file_paths.indexOf(old_path);
        if (new_index >= 0 && new_index != m_hrir_wav_file_name_index) {
            m_hrir_wav_file_name_index = new_index;
            Q_EMIT hrir_wav_file_name_index_changed();
            qDebug("Restored previous file selection");
        }
    } else {
        // Set to first entry if no selection has been made
        m_hrir_wav_file_name_index = 0;
    }
}

void FrontendManager::open_hrir_wav_folder() {
    QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + hrir_wav_subpath;

    // Create user data path if not exists
    QDir dir(path);
    if (!dir.exists())
        dir.mkpath(QStringLiteral("."));

    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

const Profile &FrontendManager::current_profile() const {
    // m_profiles always contains the built-in profiles, so it is never empty
    return m_profiles[std::clamp(m_profile_index, 0, int(m_profiles.size()) - 1)];
}

QString FrontendManager::resolve_hrir_path(const Profile &profile) const {
    if (profile.hrir.empty())
        return m_hrir_wav_file_paths.value(m_hrir_wav_file_name_index);

    const int index = m_hrir_wav_file_names.indexOf(QString::fromStdString(profile.hrir));
    return index >= 0 ? m_hrir_wav_file_paths.value(index) : QString();
}

bool FrontendManager::create_module() {
    const Profile &profile = current_profile();
    const QString channels = profile.channels.empty() ? m_channels : QString::fromStdString(profile.channels);

    QString hrir_path;
    if (profile.chain == "hrir") {
        hrir_path = resolve_hrir_path(profile);
        if (!profile.hrir.empty() && hrir_path.isEmpty()) {
            set_error_message(QStringLiteral("Profile \"%1\" needs the HRIR file \"%2\", which was not found.").arg(QString::fromStdString(profile.name), QString::fromStdString(profile.hrir)));
            return false;
        }
        if (!does_hrir_wav_file_exist(hrir_path))
            return false;
    }

    const graph_builder::Result result = graph_builder::build(profile,
                                                              hrir_path.toStdString(),
                                                              channels.toStdString(),
                                                              m_pipewire_manager->get_capture_node_name(),
                                                              m_pipewire_manager->get_playback_node_name(),
                                                              QString(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/generated")).toStdString());
    if (!result.ok) {
        qWarning("create_module: %s", result.error.c_str());
        set_error_message(QStringLiteral("Error creating virtual surround device: %1").arg(QString::fromStdString(result.error)));
        return false;
    }

    return m_pipewire_manager->create_virtual_surround_module(result.module_args);
}

void FrontendManager::apply_module() {
    // First, disable routing to prevent disruption of playing audio if the virtual surround sound is enabled
    if (m_virtual_surround_enabled)
        m_pipewire_manager->disable_routing();

    // We need to wait a little bit or the audio just stops completely when destroying the module too fast
    QThread::msleep(100);
    m_pipewire_manager->remove_virtual_surround_module();

    // The module is created again when virtual surround gets enabled
    if (!m_virtual_surround_enabled)
        return;

    if (create_module()) {
        // At last, enable routing again
        m_pipewire_manager->enable_routing();
    } else {
        m_virtual_surround_enabled = false;
        Q_EMIT virtual_surround_enabled_changed();
    }
}

void FrontendManager::read_profiles() {
    // Remember the selection across reloads, otherwise restore it from the config file
    QString old_id;
    if (m_profiles.empty())
        old_id = m_config_settings.readEntry("profile_id", QString());
    else
        old_id = QString::fromStdString(current_profile().id);

    std::vector<Profile> profiles = builtin_profiles();
    QStringList warnings;

    // Data directories are ordered by priority, so go through them in reverse and let higher priority profiles replace lower ones
    const QStringList data_dirs = QStandardPaths::standardLocations(QStandardPaths::AppDataLocation);
    for (auto it = data_dirs.crbegin(); it != data_dirs.crend(); ++it) {
        for (const Profile &user_profile : load_user_profiles(*it + profiles_subpath, warnings)) {
            auto existing = std::ranges::find(profiles, user_profile.id, &Profile::id);
            if (existing != profiles.end())
                *existing = user_profile;
            else
                profiles.push_back(user_profile);
        }
    }

    m_profiles = profiles;

    m_profile_index = 0;
    for (size_t i = 0; i < m_profiles.size(); ++i) {
        if (QString::fromStdString(m_profiles[i].id) == old_id) {
            m_profile_index = int(i);
            break;
        }
    }

    if (!warnings.isEmpty())
        set_error_message(warnings.join(QLatin1Char(' ')));

    Q_EMIT profile_names_changed();
    Q_EMIT profile_index_changed();
    Q_EMIT signal_path_changed();
}

void FrontendManager::load_profiles() {
    read_profiles();
    if (m_virtual_surround_enabled)
        apply_module();
}

QStringList FrontendManager::get_profile_names() const {
    QStringList names;
    for (const Profile &p : m_profiles)
        names << QString::fromStdString(p.name);
    return names;
}

int FrontendManager::get_profile_index() const {
    return m_profile_index;
}

void FrontendManager::set_profile_index(int index) {
    if (index < 0 || index >= int(m_profiles.size()))
        return;
    if (m_profile_index == index)
        return;

    m_profile_index = index;

    // Write to config file
    m_config_settings.writeEntry("profile_id", QString::fromStdString(current_profile().id));
    m_config->sync();

    apply_module();

    Q_EMIT profile_index_changed();
    Q_EMIT signal_path_changed();
}

QStringList FrontendManager::get_profile_device_classes() const {
    QStringList classes;
    for (const Profile &p : m_profiles)
        classes << QString::fromStdString(p.device_class);
    return classes;
}

QStringList FrontendManager::get_profile_signal_path() const {
    // Mirrors the stages graph_builder creates, in the same order
    const Profile &p = current_profile();
    const QString channels = p.channels.empty() ? m_channels : QString::fromStdString(p.channels);

    QStringList path;
    path << i18nc("@item signal path stage: the app's audio", "%1 audio", channels);

    if (p.chain == "hrir") {
        const QString file = p.hrir.empty() ? m_hrir_wav_file_names.value(m_hrir_wav_file_name_index) : QString::fromStdString(p.hrir);
        path << i18nc("@item signal path stage", "Virtual surround (%1)", QFileInfo(file).completeBaseName());
    } else {
        path << i18nc("@item signal path stage", "Stereo downmix");
        if (std::abs(p.widening - 1.0) > 0.01)
            path << i18nc("@item signal path stage", "Widen %1×", QString::number(p.widening, 'g', 3));
        if (p.highpass_hz > 0.0)
            path << i18nc("@item signal path stage", "Cut below %1 Hz", QString::number(p.highpass_hz, 'g', 4));
    }

    if (!p.eq.empty())
        path << i18ncp("@item signal path stage", "EQ (%1 band)", "EQ (%1 bands)", int(p.eq.size()));

    path << i18nc("@item signal path stage: the device output", "Your output");
    return path;
}

QString FrontendManager::get_profile_description() const {
    return QString::fromStdString(current_profile().description);
}

bool FrontendManager::get_profile_uses_hrir() const {
    const Profile &profile = current_profile();
    return profile.chain == "hrir" && profile.hrir.empty();
}

void FrontendManager::open_profiles_folder() {
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + profiles_subpath;

    // Create user data path if not exists
    QDir dir(path);
    if (!dir.exists())
        dir.mkpath(QStringLiteral("."));

    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

QString FrontendManager::get_startup_ui() const {
    return m_startup_ui;
}

void FrontendManager::set_startup_ui(const QString &value) {
    m_startup_ui = value;

    // Write to config file
    m_config_settings.writeEntry("startup_ui", m_startup_ui);
    m_config->sync();

    Q_EMIT startup_ui_changed();
}

bool FrontendManager::get_autostart_enabled() {
    return m_autostart_enabled;
}

void FrontendManager::set_autostart_enabled(bool value) {
    if (m_autostart_enabled == value)
        return;
    m_autostart_enabled = value;

#ifdef IS_FLATPAK
    // Use libportal to request Flatpak autostart
    g_autoptr(GPtrArray) cmd = nullptr;
    XdpBackgroundFlags flags = value ? XDP_BACKGROUND_FLAG_AUTOSTART : XDP_BACKGROUND_FLAG_NONE;
    xdp_portal_request_background(XdpQt::globalPortalObject(), nullptr, const_cast<char *>("Autostart"), cmd, flags, nullptr, nullptr, this);
#endif

#if !defined(IS_FLATPAK)
    // Get destination path for desktop file (only used for native installation and AppImage)
    const QString destination = QStandardPaths::standardLocations(QStandardPaths::ConfigLocation).value(0) + QStringLiteral("/autostart/de.berny23.virtual_surround_manager.desktop");
#endif

    if (m_autostart_enabled) {
        // Get source path for desktop file (only used for native installation and AppImage)
        // Source can either be /usr/share/applications or ~/.local/share/applications, when installed natively
        QString source = QStringLiteral("/usr/share/applications/de.berny23.virtual_surround_manager.desktop");
        if (!QFile::exists(source))
            source = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation).value(0) + QStringLiteral("/de.berny23.virtual_surround_manager.desktop");

#ifdef IS_APPIMAGE
        // Copy desktop file from extraced AppImage folder that is automatically created under /tmp and randomly named. The APPDIR variable contains the path.
        source = qEnvironmentVariable("APPDIR") + QStringLiteral("/de.berny23.virtual_surround_manager.desktop");
#endif

#if !defined(IS_FLATPAK)
        // Native or AppImage: Just copy the desktop file to the user's autostart folder (e. g. ~/.config/autostart)
        // Creates directory with all parents, mkpath skips existing folders
        QDir().mkpath(QFileInfo(destination).path());
        QFile::copy(source, destination);
        qDebug("set_autostart_enabled: Copied desktop file from '%s' to '%s'", source.toStdString().c_str(), destination.toStdString().c_str());
#endif
#ifdef IS_APPIMAGE
        // Replace "Exec=virtual-surround-manager" with full path to AppImage
        QFile file(destination);
        if (file.open(QIODevice::ReadWrite | QIODevice::Text)) {
            QString content = QTextStream(&file).readAll();
            content.replace(QStringLiteral("Exec=virtual-surround-manager"), QStringLiteral("Exec=") + qEnvironmentVariable("APPIMAGE"));
            file.seek(0);
            file.resize(0);
            QTextStream(&file) << content;
        }
#endif
    } else {
#if !defined(IS_FLATPAK)
        // Native or AppImage: Remove the desktop file from the user's autostart folder (e. g. ~/.config/autostart)
        QFile::remove(destination);
        qDebug("set_autostart_enabled: Removed desktop file from '%s'", destination.toStdString().c_str());
#endif
    }

    // Write to config file
    m_config_settings.writeEntry("autostart_enabled", m_autostart_enabled);
    m_config->sync();

    Q_EMIT autostart_enabled_changed();
}

bool FrontendManager::get_virtual_surround_auto_enabled() {
    return m_virtual_surround_auto_enabled;
}

void FrontendManager::set_virtual_surround_auto_enabled(bool value) {
    if (m_virtual_surround_auto_enabled == value)
        return;
    m_virtual_surround_auto_enabled = value;

    // Write to config file
    m_config_settings.writeEntry("virtual_surround_auto_enabled", m_virtual_surround_auto_enabled);
    m_config->sync();

    Q_EMIT virtual_surround_auto_enabled_changed();
}
