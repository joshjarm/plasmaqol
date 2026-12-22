# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(plasmaqol_shortcuts STATIC
    LocalShortcutsIO.h
    LocalShortcutsIO.cpp
    ShortcutEntry.h
    ShortcutEntry.cpp
    ShortcutsListModel.h
    ShortcutsListModel.cpp
    ShortcutsModule.h
    ShortcutsModule.cpp
)

set_source_files_properties(qml/KeyCaptureDialog.qml
    PROPERTIES QT_RESOURCE_ALIAS KeyCaptureDialog.qml
)
set_source_files_properties(qml/NewShortcutDialog.qml
    PROPERTIES QT_RESOURCE_ALIAS NewShortcutDialog.qml
)
set_source_files_properties(qml/ShortcutsPage.qml
    PROPERTIES QT_RESOURCE_ALIAS ShortcutsPage.qml
)

qt_add_qml_module(plasmaqol_shortcuts
    URI io.github.joshjarm.plasmaqol.shortcuts
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/io/github/joshjarm/plasmaqol/shortcuts"
    QML_FILES
        qml/KeyCaptureDialog.qml
        qml/NewShortcutDialog.qml
        qml/ShortcutsPage.qml
)

target_include_directories(plasmaqol_shortcuts
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(plasmaqol_shortcuts
    PUBLIC
        plasmaqol_core
        plasmaqol_desktop_entries
        Qt6::Core
        Qt6::DBus
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        KF6::ConfigCore
        KF6::I18n
)
