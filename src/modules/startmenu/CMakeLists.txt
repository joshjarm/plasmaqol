# SPDX-License-Identifier: GPL-3.0-or-later

# Shared launcher I/O has no dependency on either module's UI or controller.
add_library(plasmaqol_desktop_entries STATIC
    DesktopEntryItem.h
    DesktopEntryItem.cpp
)
target_include_directories(plasmaqol_desktop_entries PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(plasmaqol_desktop_entries PUBLIC plasmaqol_core Qt6::Core KF6::ConfigCore KF6::I18n)

qt_add_library(plasmaqol_startmenu STATIC
    StartMenuLayoutIO.h
    StartMenuLayoutIO.cpp
    StartMenuListModel.h
    StartMenuListModel.cpp
    StartMenuModule.h
    StartMenuModule.cpp
)

set_source_files_properties(qml/EditCategoryDialog.qml
    PROPERTIES QT_RESOURCE_ALIAS EditCategoryDialog.qml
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
        qml/EditCategoryDialog.qml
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
        plasmaqol_desktop_entries
        Qt6::Core
        Qt6::DBus
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::Xml
        KF6::ConfigCore
        KF6::I18n
)
