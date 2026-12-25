# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(plasmaqol_activities STATIC
    ActivitiesModule.h
    ActivitiesModule.cpp
    ActivityRule.h
    ActivityRule.cpp
)

set_source_files_properties(qml/ActivitiesPage.qml
    PROPERTIES QT_RESOURCE_ALIAS ActivitiesPage.qml
)
set_source_files_properties(qml/ChooseAppsDialog.qml
    PROPERTIES QT_RESOURCE_ALIAS ChooseAppsDialog.qml
)

qt_add_qml_module(plasmaqol_activities
    URI io.github.joshjarm.plasmaqol.activities
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/io/github/joshjarm/plasmaqol/activities"
    QML_FILES
        qml/ActivitiesPage.qml
        qml/ChooseAppsDialog.qml
)

target_include_directories(plasmaqol_activities
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(plasmaqol_activities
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
