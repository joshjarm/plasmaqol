add_library(plasmaqol_helper_core STATIC
    HelperEngine.h
    HelperEngine.cpp
)

target_include_directories(plasmaqol_helper_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

# Minimal dependencies by design: Qt6::Core only (auditable privileged boundary).
target_link_libraries(plasmaqol_helper_core
    PUBLIC
        Qt6::Core
)

if(PLASMAQOL_ENABLE_FAKE_ROOT)
    target_compile_definitions(plasmaqol_helper_core PUBLIC PLASMAQOL_ENABLE_FAKE_ROOT=1)
endif()

add_executable(plasmaqol-helper
    HelperMain.cpp
)

target_link_libraries(plasmaqol-helper
    PRIVATE
        plasmaqol_helper_core
)

target_compile_definitions(plasmaqol-helper PRIVATE PLASMAQOL_VERSION="${PROJECT_VERSION}")

# The broker and polkit use <prefix>/libexec, even on multilib systems.
if(NOT PLASMAQOL_ENABLE_FAKE_ROOT)
    install(TARGETS plasmaqol-helper DESTINATION libexec/plasmaqol)
endif()
