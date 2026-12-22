add_library(plasmaqol_core STATIC
    KWinSession.h
    KWinSession.cpp
    KeyCapture.h
    KeyCapture.cpp
    ModuleRegistry.h
    ModuleRegistry.cpp
    Notifier.h
    Notifier.cpp
    PrivilegedBroker.h
    PrivilegedBroker.cpp
    SettingsStore.h
    SettingsStore.cpp
    Transaction.h
    Transaction.cpp
)

target_include_directories(plasmaqol_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(plasmaqol_core
    PUBLIC
        Qt6::Core
        Qt6::DBus
        Qt6::Gui
        KF6::ConfigCore
        KF6::I18n
        KF6::Notifications
)
