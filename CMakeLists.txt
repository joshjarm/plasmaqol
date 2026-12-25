cmake_minimum_required(VERSION 3.24)

project(plasmaqol
    VERSION 1.3.0
    DESCRIPTION "Quality-of-life suite for KDE Plasma 6"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

option(PLASMAQOL_ENABLE_FAKE_ROOT
    "Allow PLASMAQOL_ROOT override in plasmaqol-helper (test/dev builds ONLY)"
    OFF
)

find_package(ECM 6.0.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

# ECM's default metadata test reads host paths from install_manifest.txt,
# which misses both uninstalled and DESTDIR builds. Test our source directly.
option(BUILD_TESTING "Build the test suite" ON)
set(KDE_SKIP_TEST_SETTINGS TRUE)
include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(FeatureSummary)

set(QT_MIN_VERSION "6.6.0")
set(KF6_MIN_VERSION "6.0.0")

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS
    Core
    DBus
    Gui
    Network
    Qml
    Quick
    QuickControls2
    Widgets
    Xml
)

find_package(KF6 ${KF6_MIN_VERSION} REQUIRED COMPONENTS
    CoreAddons
    Config
    DBusAddons
    DNSSD
    GlobalAccel
    I18n
    IconThemes
    KIO
    Kirigami
    Notifications
    StatusNotifierItem
)

find_package(KDSoapWSDiscoveryClient REQUIRED)

if(BUILD_TESTING)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
    enable_testing()
    find_program(APPSTREAMCLI appstreamcli)
    if(APPSTREAMCLI)
        add_test(NAME appstreamtest COMMAND "${APPSTREAMCLI}" validate --no-net
            "${CMAKE_CURRENT_SOURCE_DIR}/data/io.github.joshjarm.plasmaqol.metainfo.xml")
    endif()
endif()

add_subdirectory(src/core)
add_subdirectory(src/modules/shares)
add_subdirectory(src/modules/desktopgrid)
add_subdirectory(src/modules/startmenu)
add_subdirectory(src/modules/shortcuts)
add_subdirectory(src/modules/titlebars)
add_subdirectory(src/modules/terminalkeys)
add_subdirectory(src/modules/widgets)
add_subdirectory(src/modules/remotedesktop)
add_subdirectory(src/modules/activities)
add_subdirectory(src/app)
add_subdirectory(src/helper)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

install(FILES data/io.github.joshjarm.plasmaqol.desktop
    DESTINATION ${KDE_INSTALL_APPDIR}
)
install(FILES data/icons/io.github.joshjarm.plasmaqol.svg
    DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps
)
install(FILES data/plasma-runner-plasmaqol.desktop
    DESTINATION ${KDE_INSTALL_DATADIR}/krunner/dbusplugins
)
install(FILES data/io.github.joshjarm.plasmaqol.metainfo.xml
    DESTINATION ${KDE_INSTALL_METAINFODIR}
)
install(FILES data/plasmaqol.notifyrc
    DESTINATION ${KDE_INSTALL_KNOTIFYRCDIR}
)

feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
