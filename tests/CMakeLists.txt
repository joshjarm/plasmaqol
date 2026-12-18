function(plasmaqol_add_test name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE Qt6::Test ${ARGN})
    add_test(NAME ${name} COMMAND ${name})
endfunction()

plasmaqol_add_test(TestModuleRegistry TestModuleRegistry.cpp plasmaqol_core)
plasmaqol_add_test(TestSettingsStore TestSettingsStore.cpp plasmaqol_core)
plasmaqol_add_test(TestHelperSmoke TestHelperSmoke.cpp plasmaqol_helper_core)

target_compile_definitions(TestHelperSmoke
    PRIVATE
        PLASMAQOL_HELPER_BIN="$<TARGET_FILE:plasmaqol-helper>"
)
add_dependencies(TestHelperSmoke plasmaqol-helper)
