function(plasmaqol_add_test name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE Qt6::Test ${ARGN})
    add_test(NAME ${name} COMMAND ${name})
endfunction()

plasmaqol_add_test(TestModuleRegistry TestModuleRegistry.cpp plasmaqol_core)
plasmaqol_add_test(TestSettingsStore TestSettingsStore.cpp plasmaqol_core)
plasmaqol_add_test(TestHelperSmoke TestHelperSmoke.cpp plasmaqol_helper_core)
plasmaqol_add_test(TestHelperTransactions TestHelperTransactions.cpp plasmaqol_core plasmaqol_helper_core)
plasmaqol_add_test(TestSystemdEscape TestSystemdEscape.cpp plasmaqol_shares)
plasmaqol_add_test(TestFstabParser TestFstabParser.cpp plasmaqol_shares)
plasmaqol_add_test(TestMountInfoReader TestMountInfoReader.cpp plasmaqol_shares)
plasmaqol_add_test(TestMountMonitor TestMountMonitor.cpp plasmaqol_shares)
plasmaqol_add_test(TestUnitGenerator TestUnitGenerator.cpp plasmaqol_shares)
plasmaqol_add_test(TestDiscoveryAndProbe TestDiscoveryAndProbe.cpp plasmaqol_shares)
plasmaqol_add_test(TestErrorDecoder TestErrorDecoder.cpp plasmaqol_shares)
plasmaqol_add_test(TestPowerFeatures TestPowerFeatures.cpp plasmaqol_shares)
plasmaqol_add_test(TestShortcuts TestShortcuts.cpp plasmaqol_shortcuts)
plasmaqol_add_test(TestStartMenu TestStartMenu.cpp plasmaqol_startmenu)
plasmaqol_add_test(TestTitleBars TestTitleBars.cpp plasmaqol_titlebars)
plasmaqol_add_test(TestDesktopGrid TestDesktopGrid.cpp plasmaqol_desktopgrid)
plasmaqol_add_test(TestTerminalKeys TestTerminalKeys.cpp plasmaqol_terminalkeys)
plasmaqol_add_test(TestWidgets TestWidgets.cpp plasmaqol_widgets)
plasmaqol_add_test(TestRemoteDesktop TestRemoteDesktop.cpp
    plasmaqol_remotedesktop plasmaqol_remotedesktopplugin KF6::I18nQml KF6::Kirigami)
plasmaqol_add_test(TestSuiteBundle TestSuiteBundle.cpp plasmaqol_suite_bundle)

target_compile_definitions(TestHelperSmoke
    PRIVATE
        PLASMAQOL_HELPER_BIN="$<TARGET_FILE:plasmaqol-helper>"
)
add_dependencies(TestHelperSmoke plasmaqol-helper)
