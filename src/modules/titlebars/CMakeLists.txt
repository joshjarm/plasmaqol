# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(plasmaqol_titlebars STATIC
    TitleBarRule.h
    TitleBarRule.cpp
    TitleBarsListModel.h
    TitleBarsListModel.cpp
    TitleBarsModule.h
    TitleBarsModule.cpp
)

set_source_files_properties(qml/EditTitleBarRuleDialog.qml
    PROPERTIES QT_RESOURCE_ALIAS EditTitleBarRuleDialog.qml
)
set_source_files_properties(qml/TitleBarsPage.qml
    PROPERTIES QT_RESOURCE_ALIAS TitleBarsPage.qml
)

qt_add_qml_module(plasmaqol_titlebars
    URI io.github.joshjarm.plasmaqol.titlebars
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/io/github/joshjarm/plasmaqol/titlebars"
    QML_FILES
        qml/EditTitleBarRuleDialog.qml
        qml/TitleBarsPage.qml
)

target_include_directories(plasmaqol_titlebars
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(plasmaqol_titlebars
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
