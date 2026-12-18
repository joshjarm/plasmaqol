add_library(plasmaqol_core STATIC
    ModuleRegistry.h
    ModuleRegistry.cpp
    SettingsStore.h
    SettingsStore.cpp
)

target_include_directories(plasmaqol_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(plasmaqol_core
    PUBLIC
        Qt6::Core
        KF6::ConfigCore
        KF6::I18n
)
