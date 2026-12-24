# SPDX-License-Identifier: GPL-3.0-or-later

add_library(plasmaqol_rdp STATIC
    RdpRelay.h
    RdpRelay.cpp
    RdpSetup.h
    RdpSetup.cpp
    RdpSwitch.h
    RdpSwitch.cpp
)

target_include_directories(plasmaqol_rdp
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(plasmaqol_rdp
    PUBLIC
        Qt6::Core
        Qt6::Network
        KF6::ConfigCore
)

# Runs in place of Plasma's RDP server and starts one server per monitor. Without QML it keeps working when an update
# brings a new Qt version, which the main program does not.
add_executable(plasmaqol-rdp
    RdpSwitchMain.cpp
)

target_link_libraries(plasmaqol-rdp
    PRIVATE
        plasmaqol_rdp
        Qt6::DBus
        Qt6::Gui
        KF6::CoreAddons
        KF6::GlobalAccel
        KF6::I18n
)

target_compile_definitions(plasmaqol-rdp PRIVATE PLASMAQOL_VERSION="${PROJECT_VERSION}")

install(TARGETS plasmaqol-rdp ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})

qt_add_library(plasmaqol_remotedesktop STATIC
    RemoteDesktopModule.h
    RemoteDesktopModule.cpp
)

set_source_files_properties(qml/RemoteDesktopPage.qml
    PROPERTIES QT_RESOURCE_ALIAS RemoteDesktopPage.qml
)

qt_add_qml_module(plasmaqol_remotedesktop
    URI io.github.joshjarm.plasmaqol.remotedesktop
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/io/github/joshjarm/plasmaqol/remotedesktop"
    QML_FILES
        qml/RemoteDesktopPage.qml
)

target_include_directories(plasmaqol_remotedesktop
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(plasmaqol_remotedesktop
    PUBLIC
        plasmaqol_core
        plasmaqol_rdp
        Qt6::Core
        Qt6::DBus
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        KF6::I18n
)
