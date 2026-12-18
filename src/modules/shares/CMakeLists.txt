qt_add_library(plasmaqol_shares STATIC
    SharesModule.h
    SharesModule.cpp
)

set_source_files_properties(qml/SharesOverviewPage.qml
    PROPERTIES QT_RESOURCE_ALIAS SharesOverviewPage.qml
)

qt_add_qml_module(plasmaqol_shares
    URI io.github.joshjarm.plasmaqol.shares
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/io/github/joshjarm/plasmaqol/shares"
    QML_FILES
        qml/SharesOverviewPage.qml
)

target_include_directories(plasmaqol_shares
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(plasmaqol_shares
    PUBLIC
        plasmaqol_core
        Qt6::Core
        Qt6::Qml
        Qt6::Quick
        KF6::I18n
)
