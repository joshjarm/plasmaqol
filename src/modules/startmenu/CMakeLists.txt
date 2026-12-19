# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(plasmaqol_startmenu STATIC
    DesktopEntryItem.h
    DesktopEntryItem.cpp
    StartMenuListModel.h
    StartMenuListModel.cpp
    StartMenuModule.h
    StartMenuModule.cpp
)

set_source_files_properties(qml/EditDesktopEntryDialog.qml
    PROPERTIES QT_RESOURCE_ALIAS EditDesktopEntryDialog.qml
)
set_source_files_properties(qml/StartMenuPage.qml
    PROPERTIES QT_RESOURCE_ALIAS StartMenuPage.qml
)

qt_add_qml_module(plasmaqol_startmenu
    URI io.github.joshjarm.plasmaqol.startmenu
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/io/github/joshjarm/plasmaqol/startmenu"
    QML_FILES
        qml/EditDesktopEntryDialog.qml
        qml/StartMenuPage.qml
)

target_include_directories(plasmaqol_startmenu
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(plasmaqol_startmenu
    PUBLIC
        plasmaqol_core
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        KF6::ConfigCore
        KF6::I18n
)
