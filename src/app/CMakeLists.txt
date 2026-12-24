add_library(plasmaqol_suite_bundle STATIC
    KRunnerProvider.h
    KRunnerProvider.cpp
    ReadinessDoctor.h
    ReadinessDoctor.cpp
    SuiteBundleManager.h
    SuiteBundleManager.cpp
)

target_include_directories(plasmaqol_suite_bundle
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(plasmaqol_suite_bundle
    PUBLIC
        plasmaqol_shares
        plasmaqol_desktopgrid
        plasmaqol_shortcuts
        plasmaqol_startmenu
        plasmaqol_titlebars
        plasmaqol_terminalkeys
        plasmaqol_widgets
        plasmaqol_remotedesktop
        Qt6::Core
        Qt6::DBus
        Qt6::Network
        KF6::I18n
)

qt_add_executable(plasmaqol
    AutostartManager.h
    AutostartManager.cpp
    TrayManager.h
    TrayManager.cpp
    main.cpp
)

set_source_files_properties(
    qml/Main.qml
    qml/Sidebar.qml
    qml/CommandPaletteDialog.qml
    qml/ComingSoonPage.qml
    qml/SettingsPage.qml
    qml/AboutPage.qml
    PROPERTIES QT_RESOURCE_ALIAS ""
)

set_source_files_properties(qml/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
set_source_files_properties(qml/Sidebar.qml PROPERTIES QT_RESOURCE_ALIAS Sidebar.qml)
set_source_files_properties(qml/CommandPaletteDialog.qml PROPERTIES QT_RESOURCE_ALIAS CommandPaletteDialog.qml)
set_source_files_properties(qml/ComingSoonPage.qml PROPERTIES QT_RESOURCE_ALIAS ComingSoonPage.qml)
set_source_files_properties(qml/SettingsPage.qml PROPERTIES QT_RESOURCE_ALIAS SettingsPage.qml)
set_source_files_properties(qml/AboutPage.qml PROPERTIES QT_RESOURCE_ALIAS AboutPage.qml)
set_source_files_properties(${CMAKE_SOURCE_DIR}/data/icons/io.github.joshjarm.plasmaqol.svg
    PROPERTIES QT_RESOURCE_ALIAS icons/io.github.joshjarm.plasmaqol.svg
)

qt_add_qml_module(plasmaqol
    URI io.github.joshjarm.plasmaqol
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    IMPORT_PATH "${CMAKE_BINARY_DIR}/qml"
    QML_FILES
        qml/Main.qml
        qml/Sidebar.qml
        qml/CommandPaletteDialog.qml
        qml/ComingSoonPage.qml
        qml/SettingsPage.qml
        qml/AboutPage.qml
    RESOURCES
        ${CMAKE_SOURCE_DIR}/data/icons/io.github.joshjarm.plasmaqol.svg
)

target_link_libraries(plasmaqol
    PRIVATE
        plasmaqol_core
        plasmaqol_suite_bundle
        plasmaqol_shares
        plasmaqol_sharesplugin
        plasmaqol_desktopgrid
        plasmaqol_desktopgridplugin
        plasmaqol_shortcuts
        plasmaqol_shortcutsplugin
        plasmaqol_startmenu
        plasmaqol_startmenuplugin
        plasmaqol_titlebars
        plasmaqol_titlebarsplugin
        plasmaqol_terminalkeys
        plasmaqol_terminalkeysplugin
        plasmaqol_widgets
        plasmaqol_widgetsplugin
        plasmaqol_remotedesktop
        plasmaqol_remotedesktopplugin
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Widgets
        KF6::CoreAddons
        KF6::DBusAddons
        KF6::I18n
        KF6::I18nQml
        KF6::IconThemes
        KF6::Kirigami
        KF6::StatusNotifierItem
)

target_compile_definitions(plasmaqol PRIVATE PLASMAQOL_VERSION="${PROJECT_VERSION}")

if(PLASMAQOL_ENABLE_FAKE_ROOT)
    target_compile_definitions(plasmaqol PRIVATE PLASMAQOL_ENABLE_FAKE_ROOT=1)
endif()

install(TARGETS plasmaqol ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
