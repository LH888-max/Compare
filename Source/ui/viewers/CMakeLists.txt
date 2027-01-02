# Four horizontally-isolated viewer micro-libraries (A6 enforced)

add_library(bfc_ui_archive STATIC
    archive_factory.cpp
    archivecomparepage.cpp
    archivecomparepage_extract.cpp
    archivecomparepage_run.cpp
    archivecomparepage_tree.cpp
    archivecomparepage.h
    archiveresultmodel.cpp
    archiveresultmodel.h
    archivetreemodel.cpp
    archivetreemodel.h
    archivepassworddialog.cpp
    archivepassworddialog.h
    archivesessionstate.cpp
    archivesessionstate.h
    archivewriteactions.cpp
    archivewriteactions.h
)
target_include_directories(bfc_ui_archive PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(bfc_ui_archive PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_archive PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_archive PUBLIC bfc_ui_kit)

add_library(bfc_ui_executable STATIC
    executable_factory.cpp
    executablecomparepage.cpp
    executablecomparepage.h
    executablecomparepage_model.cpp
    executablecomparepage_model.h
)
target_include_directories(bfc_ui_executable PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(bfc_ui_executable PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_executable PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_executable PUBLIC bfc_ui_kit)

add_library(bfc_ui_media STATIC
    media_factory.cpp
    mediacomparepage.cpp
    mediacomparepage.h
    mediacomparepage_model.cpp
    mediacomparepage_model.h
    mediacoverpanel.cpp
    mediacoverpanel.h
)
target_include_directories(bfc_ui_media PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(bfc_ui_media PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_media PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_media PUBLIC bfc_ui_kit)

add_library(bfc_ui_registry STATIC
    registry_factory.cpp
    registrycomparepage.cpp
    registrycomparepage.h
    registrycomparepage_model.cpp
    registrycomparepage_model.h
    registrycomparepage_tree.cpp
    registrytreemodel.cpp
    registrytreemodel.h
)
target_include_directories(bfc_ui_registry PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(bfc_ui_registry PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_registry PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_registry PUBLIC bfc_ui_kit)
