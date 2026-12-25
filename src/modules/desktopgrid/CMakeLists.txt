# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(plasmaqol_desktopgrid STATIC
    DesktopGridConfig.h
    DesktopGridConfig.cpp
    DesktopGridModule.h
    DesktopGridModule.cpp
    OverviewEffect.h
    OverviewEffect.cpp
)

foreach(page AltTabPage DesktopExtras DesktopOverviewPage OverviewPreview)
    set_source_files_properties(qml/${page}.qml PROPERTIES QT_RESOURCE_ALIAS ${page}.qml)
endforeach()
set_source_files_properties(qml/QuickTilingPage.qml
    PROPERTIES QT_RESOURCE_ALIAS QuickTilingPage.qml
)
set_source_files_properties(qml/EasyResizePage.qml
    PROPERTIES QT_RESOURCE_ALIAS EasyResizePage.qml
)

qt_add_qml_module(plasmaqol_desktopgrid
    URI io.github.joshjarm.plasmaqol.desktopgrid
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/io/github/joshjarm/plasmaqol/desktopgrid"
    QML_FILES
        qml/AltTabPage.qml
        qml/DesktopExtras.qml
        qml/DesktopOverviewPage.qml
        qml/OverviewPreview.qml
        qml/QuickTilingPage.qml
        qml/EasyResizePage.qml
        overview/contents/code/layout.js # Shared with the KWin effect, so the preview places windows the same way
)

# Installed into the user's KWin effects folder when they choose the PlasmaQoL overview
qt_add_resources(plasmaqol_desktopgrid "overview_effect"
    PREFIX "/plasmaqol"
    FILES
        overview/metadata.json
        overview/contents/code/layout.js
        overview/contents/config/main.xml
        overview/contents/ui/DesktopBar.qml
        overview/contents/ui/MonitorBadge.qml
        overview/contents/ui/ScreenView.qml
        overview/contents/ui/WindowTile.qml
        overview/contents/ui/main.qml
)

# The Alt+Tab switcher, installed the same way
qt_add_resources(plasmaqol_desktopgrid "window_switcher"
    PREFIX "/plasmaqol"
    FILES
        switcher/metadata.json
        switcher/contents/ui/main.qml
)

target_include_directories(plasmaqol_desktopgrid
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(plasmaqol_desktopgrid
    PUBLIC
        plasmaqol_core
        Qt6::Core
        Qt6::DBus
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        KF6::ConfigCore
        KF6::I18n
)
