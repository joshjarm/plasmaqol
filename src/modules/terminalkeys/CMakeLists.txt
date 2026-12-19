# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(plasmaqol_terminalkeys STATIC
    TerminalConfig.h
    TerminalConfig.cpp
    TerminalKeysModule.h
    TerminalKeysModule.cpp
)

set_source_files_properties(qml/EditKonsoleProfileDialog.qml
    PROPERTIES QT_RESOURCE_ALIAS EditKonsoleProfileDialog.qml
)
set_source_files_properties(qml/TerminalKeysPage.qml
    PROPERTIES QT_RESOURCE_ALIAS TerminalKeysPage.qml
)

qt_add_qml_module(plasmaqol_terminalkeys
    URI io.github.joshjarm.plasmaqol.terminalkeys
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/io/github/joshjarm/plasmaqol/terminalkeys"
    QML_FILES
        qml/EditKonsoleProfileDialog.qml
        qml/TerminalKeysPage.qml
)

target_include_directories(plasmaqol_terminalkeys
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(plasmaqol_terminalkeys
    PUBLIC
        plasmaqol_core
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        KF6::ConfigCore
        KF6::I18n
)
