# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(plasmaqol_widgets STATIC
    WidgetsCatalog.h
    WidgetsCatalog.cpp
    WidgetsModule.h
    WidgetsModule.cpp
)

set_source_files_properties(qml/WidgetsPage.qml
    PROPERTIES QT_RESOURCE_ALIAS WidgetsPage.qml
)

qt_add_qml_module(plasmaqol_widgets
    URI io.github.joshjarm.plasmaqol.widgets
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/io/github/joshjarm/plasmaqol/widgets"
    QML_FILES
        qml/WidgetsPage.qml
)

# The panel widgets, copied to ~/.local/share/plasma/plasmoids/ when they are installed
qt_add_resources(plasmaqol_widgets "plasmoids"
    PREFIX "/plasmaqol"
    FILES
        plasmoids/grid/contents/ui/main.qml
        plasmoids/hub/contents/ui/main.qml
        plasmoids/shares/contents/ui/main.qml
)

target_include_directories(plasmaqol_widgets
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_definitions(plasmaqol_widgets PRIVATE PLASMAQOL_VERSION="${PROJECT_VERSION}")

target_link_libraries(plasmaqol_widgets
    PUBLIC
        plasmaqol_core
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        KF6::I18n
)
