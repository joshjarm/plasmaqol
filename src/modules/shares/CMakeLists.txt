qt_add_library(plasmaqol_shares STATIC
    ErrorDecoder.h
    ErrorDecoder.cpp
    FstabParser.h
    FstabParser.cpp
    JournalReader.h
    JournalReader.cpp
    MountInfoReader.h
    MountInfoReader.cpp
    MountMonitor.h
    MountMonitor.cpp
    NetworkDiscovery.h
    NetworkDiscovery.cpp
    NetworkWatcher.h
    NetworkWatcher.cpp
    PlacesManager.h
    PlacesManager.cpp
    Share.h
    Share.cpp
    ShareProfileIO.h
    ShareProfileIO.cpp
    SharesListModel.h
    SharesListModel.cpp
    SharesModule.h
    SharesModule.cpp
    SmbClientProbe.h
    SmbClientProbe.cpp
    SystemdEscape.h
    SystemdEscape.cpp
    UnitGenerator.h
    UnitGenerator.cpp
    WakeOnLan.h
    WakeOnLan.cpp
)

set_source_files_properties(qml/AddShareWizard.qml
    PROPERTIES QT_RESOURCE_ALIAS AddShareWizard.qml
)
set_source_files_properties(qml/ImportExportDialog.qml
    PROPERTIES QT_RESOURCE_ALIAS ImportExportDialog.qml
)
set_source_files_properties(qml/OptionHelpRow.qml
    PROPERTIES QT_RESOURCE_ALIAS OptionHelpRow.qml
)
set_source_files_properties(qml/ShareCard.qml
    PROPERTIES QT_RESOURCE_ALIAS ShareCard.qml
)
set_source_files_properties(qml/ShareDetailsPage.qml
    PROPERTIES QT_RESOURCE_ALIAS ShareDetailsPage.qml
)
set_source_files_properties(qml/SharesOverviewPage.qml
    PROPERTIES QT_RESOURCE_ALIAS SharesOverviewPage.qml
)
set_source_files_properties(qml/TakeOverDialog.qml
    PROPERTIES QT_RESOURCE_ALIAS TakeOverDialog.qml
)

qt_add_qml_module(plasmaqol_shares
    URI io.github.joshjarm.plasmaqol.shares
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/io/github/joshjarm/plasmaqol/shares"
    QML_FILES
        qml/AddShareWizard.qml
        qml/ImportExportDialog.qml
        qml/OptionHelpRow.qml
        qml/ShareCard.qml
        qml/ShareDetailsPage.qml
        qml/SharesOverviewPage.qml
        qml/TakeOverDialog.qml
)

target_include_directories(plasmaqol_shares
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(plasmaqol_shares
    PUBLIC
        plasmaqol_core
        Qt6::Core
        Qt6::DBus
        Qt6::Gui
        Qt6::Network
        Qt6::Qml
        Qt6::Quick
        KF6::DNSSD
        KF6::I18n
        KF6::KIOCore
        KF6::KIOFileWidgets
        KF6::KIOGui
        KDSoap::WSDiscoveryClient
)
