add_executable(virtual-surround-manager)

# Kirigami libraries, settings and links
ecm_add_qml_module(virtual-surround-manager
    URI de.berny23.virtual_surround_manager
)

# Only compile QML to bytecode, not to C++ (AOT). The AOT output links against
# versioned Qt_<ver>_PRIVATE_API symbols (QQmlPrivate::AOTCompiledContext), so
# the binary breaks on every Qt update and must be rebuilt. Bytecode is
# version-checked at runtime and falls back to normal loading instead.
set_target_properties(virtual-surround-manager PROPERTIES
    QT_QMLCACHEGEN_ARGUMENTS "--only-bytecode"
)

target_sources(virtual-surround-manager
    PRIVATE
    frontend_manager.h
    frontend_manager.cpp
    main.cpp
    pipewire_manager.h
    pipewire_manager.cpp
    profile.h
    profile.cpp
    profile_loader.h
    profile_loader.cpp
    eq_import.h
    eq_import.cpp
    graph_builder.h
    graph_builder.cpp
    tray_icon.h
    tray_icon.cpp
)

target_link_libraries(virtual-surround-manager
    PRIVATE
    Qt6::Quick
    Qt6::Qml
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::QuickControls2
    KF6::I18n
    KF6::I18nQml
    KF6::CoreAddons
    KF6::IconThemes
    KF6::ConfigCore
)

# PipeWire libraries
target_include_directories(virtual-surround-manager PRIVATE ${PIPEWIRE_INCLUDE_DIRS})
target_compile_options(virtual-surround-manager PRIVATE ${PIPEWIRE_CFLAGS_OTHER})
target_link_libraries(virtual-surround-manager PRIVATE ${PIPEWIRE_LIBRARIES})

# Flatpak stuff
if(IS_FLATPAK)
    message(STATUS "Flatpak build")
    target_compile_definitions(virtual-surround-manager PRIVATE IS_FLATPAK=1)
    target_link_libraries(virtual-surround-manager
        PRIVATE
        PkgConfig::LIBPORTAL
        PkgConfig::LIBPORTALQT
    )
endif(IS_FLATPAK)

# AppImage stuff
if(IS_APPIMAGE)
    message(STATUS "AppImage build")
    target_compile_definitions(virtual-surround-manager PRIVATE IS_APPIMAGE=1)
endif(IS_APPIMAGE)

# Install default wav files
install(
    DIRECTORY assets/hrir_wav/
    DESTINATION ${KDE_INSTALL_DATADIR}/virtual-surround-manager/hrir_wav
    FILES_MATCHING
    PATTERN "*.wav"
    PATTERN "*.txt" # The license text for HeSuVi
)

# Install icon
install(
    FILES assets/icons/${APPLICATION_ID}.svg
    DESTINATION ${KDE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
)

# QML sources must be added in the same directory scope as the target (required by the Makefiles generator)
ecm_target_qml_sources(virtual-surround-manager
    SOURCES
    qml/Main.qml
    qml/Settings.qml
    qml/ProfileTile.qml
    qml/SignalPath.qml
    qml/StatusBanner.qml
)

# Install binary to default system path
install(TARGETS virtual-surround-manager ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
