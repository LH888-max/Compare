# --- Automated Test Suite (T1 Core, T2 Isolated UI, T3 Shell) ---

option(BFC_OFFSCREEN_TESTS "Run all UI tests with Qt offscreen platform (for CI / headless environments)" OFF)

add_library(bfc_ui_test_support STATIC
    "${PROJECT_SOURCE_DIR}/test_support/bfc_ui_test_support.cpp"
    "${PROJECT_SOURCE_DIR}/test_support/bfc_ui_test_support.h"
)
target_include_directories(bfc_ui_test_support PUBLIC "${PROJECT_SOURCE_DIR}/test_support")
target_compile_options(bfc_ui_test_support PRIVATE /utf-8)
target_link_libraries(bfc_ui_test_support PUBLIC bfc_ui_kit Qt6::Test)

add_test(NAME test_large_file_validation_tool
    COMMAND pwsh -NoProfile
        -File "${PROJECT_SOURCE_DIR}/tools/test_large_file.ps1"
        -Tool $<TARGET_FILE:performance_benchmark>
)

add_test(NAME test_explorer_integration_script
    COMMAND pwsh -NoProfile
        -File "${PROJECT_SOURCE_DIR}/tools/test_explorer_integration.ps1"
        -ManagerScript "${PROJECT_SOURCE_DIR}/tools/manage_explorer_integration.ps1"
        -TestExecutable $<TARGET_FILE:Compare>
        -ShellExtensionDll $<TARGET_FILE:CompareShellExt>
)
set_tests_properties(test_explorer_integration_script PROPERTIES TIMEOUT 300)
set_tests_properties(test_large_file_validation_tool PROPERTIES
    ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:${QT6_INSTALL_PREFIX}/bin"
    TIMEOUT 300
)

set(BFC_ALL_UI_FEATURE_LIBS
    bfc_ui_binary
    bfc_ui_text
    bfc_ui_folder
    bfc_ui_table
    bfc_ui_image
    bfc_ui_archive
    bfc_ui_executable
    bfc_ui_media
    bfc_ui_registry
)
set(BFC_ALL_UI_FEATURE_INCLUDES
    "${PROJECT_SOURCE_DIR}/ui/binary"
    "${PROJECT_SOURCE_DIR}/ui/text"
    "${PROJECT_SOURCE_DIR}/ui/folder"
    "${PROJECT_SOURCE_DIR}/ui/table"
    "${PROJECT_SOURCE_DIR}/ui/image"
    "${PROJECT_SOURCE_DIR}/ui/viewers"
)

function(add_bfc_test directory target source_stem layer)
    add_executable(${target} "${directory}/test_${source_stem}.cpp")
    set(is_ui_layer FALSE)
    if(layer MATCHES "^bfc_ui_" OR layer STREQUAL "bfc_shell")
        set(is_ui_layer TRUE)
    endif()
    if(is_ui_layer)
        target_link_libraries(${target} PRIVATE ${layer} bfc_ui_test_support Qt6::Test)
        if(layer MATCHES "^bfc_ui_(.+)$")
            set(ui_mod_dir "${CMAKE_MATCH_1}")
            if(ui_mod_dir MATCHES "^(archive|executable|media|registry)$")
                target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/ui/viewers")
            elseif(NOT ui_mod_dir STREQUAL "kit")
                target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/ui/${ui_mod_dir}")
            endif()
        endif()
    else()
        target_link_libraries(${target} PRIVATE ${layer} Qt6::Test)
        if(layer MATCHES "^(bfc_domain|bfc_io|bfc_algo_archive|bfc_algo_table|bfc_algo_core|bfc_algo_platform|bfc_execution)$")
            bfc_assert_no_forbidden_deps(${target} FORBIDDEN Qt6::Gui Qt6::GuiPrivate ${BFC_UI_AND_QML_DEPS})
        else()
            bfc_assert_no_forbidden_deps(${target} FORBIDDEN ${BFC_UI_AND_QML_DEPS})
        endif()
    endif()
    target_compile_options(${target} PRIVATE /utf-8)
    if(target STREQUAL "test_comparewindow_ui" AND BFC_OFFSCREEN_TESTS)
        foreach(shard_idx RANGE 0 3)
            add_test(NAME ${target}_shard${shard_idx} COMMAND ${target} --bfc-shard ${shard_idx}/4)
            set_tests_properties(${target}_shard${shard_idx} PROPERTIES
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_ASSUME_STDERR_HAS_CONSOLE=1"
                ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT6_INSTALL_PREFIX}/bin"
                LABELS "t3_shell;shell"
                COST 100
                TIMEOUT 300
            )
        endforeach()
        return()
    elseif(target STREQUAL "test_shell_e2e")
        foreach(shard_idx RANGE 0 3)
            add_test(NAME ${target}_shard${shard_idx} COMMAND ${target} --bfc-shard ${shard_idx}/4)
            set_tests_properties(${target}_shard${shard_idx} PROPERTIES
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_ASSUME_STDERR_HAS_CONSOLE=1"
                ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT6_INSTALL_PREFIX}/bin"
                LABELS "t3_shell;shell"
                COST 90
                TIMEOUT 300
            )
        endforeach()
        return()
    elseif(target STREQUAL "test_comparewindow_ui" AND NOT BFC_OFFSCREEN_TESTS)
        add_test(NAME ${target}
            COMMAND pwsh -NoProfile
                -File "${PROJECT_SOURCE_DIR}/tools/verify_runtime.ps1"
                -Mode UiTest
                -ScaleFactor 1
                -QtBin "${QT6_INSTALL_PREFIX}/bin"
                -TestExecutable "$<TARGET_FILE:${target}>")
    else()
        add_test(NAME ${target} COMMAND ${target})
    endif()
    set_tests_properties(${target} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_ASSUME_STDERR_HAS_CONSOLE=1"
        ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:${QT6_INSTALL_PREFIX}/bin"
        TIMEOUT 300
    )
    set(bfc_test_labels "")
    if(layer STREQUAL "bfc_shell")
        list(APPEND bfc_test_labels "t3_shell" "shell")
    elseif(layer MATCHES "^bfc_ui_(.+)$")
        list(APPEND bfc_test_labels "t2_ui" "ui_${CMAKE_MATCH_1}")
    elseif(layer MATCHES "^bfc_algo_(.+)$")
        list(APPEND bfc_test_labels "t1_core" "core_algorithms" "core_algo_${CMAKE_MATCH_1}")
    elseif(layer MATCHES "^bfc_(.+)$")
        list(APPEND bfc_test_labels "t1_core" "core_${CMAKE_MATCH_1}")
    endif()
    if(bfc_test_labels)
        set_tests_properties(${target} PROPERTIES LABELS "${bfc_test_labels}")
    endif()
endfunction()

# T1 Domain, I/O & Algorithm tests (verified zero Widgets/QML/QXlsx linkage)
add_bfc_test(t1_core/formatregistry_tests test_formatregistry formatregistry bfc_infrastructure)
add_bfc_test(t1_core/atomic_writer_tests test_atomicdocumentwriter atomicdocumentwriter bfc_io)

add_bfc_test(t1_core/text_edit_tests test_texteditfile texteditfile bfc_algo_core)
add_bfc_test(t1_core/binary_patch_tests test_binarypatch binarypatch bfc_algo_core)
add_bfc_test(t1_core/document_extractor_tests test_document_extractor document_extractor bfc_algo_core)
target_link_libraries(test_document_extractor PRIVATE Qt6::ZlibPrivate)
add_bfc_test(t1_core/structured_diff_tests test_structured_diff structured_diff bfc_algo_core)

add_bfc_test(t1_core/executable_tests test_executablecomparer executablecomparer bfc_algo_platform)
target_sources(test_executablecomparer PRIVATE t1_core/executable_tests/test_version.rc)
add_bfc_test(t1_core/folder_copy_tests test_foldercopy foldercopy bfc_algo_core)
add_bfc_test(t1_core/folder_merge_tests test_foldermerge foldermerge bfc_algo_core)
add_bfc_test(t1_core/folder_operation_tests test_folderrename folderrename bfc_algo_core)
add_bfc_test(t1_core/folder_sync_tests test_foldersync foldersync bfc_algo_core)
add_bfc_test(t1_core/folder_tests test_foldercomparer foldercomparer bfc_algo_core)
add_bfc_test(t1_core/image_tests test_imagecomparer imagecomparer bfc_algo_media)
add_bfc_test(t1_core/search_tests test_filesearcher filesearcher bfc_algo_core)
add_bfc_test(t1_core/table_tests test_tablecomparer tablecomparer bfc_algo_table)
add_bfc_test(t1_core/text_merge_tests test_textmerger textmerger bfc_algo_core)
add_bfc_test(t1_core/text_align_tests test_textalignmap textalignmap bfc_algo_core)
add_bfc_test(t1_core/text_patch_tests test_textpatch textpatch bfc_algo_core)
add_bfc_test(t1_core/text_tests test_textcomparer textcomparer bfc_algo_core)
add_bfc_test(t1_core/text_tests test_textincrementaldiff textincrementaldiff bfc_algo_core)
add_bfc_test(t1_core/devil_boundary_tests test_devil_boundaries_core devil_boundaries_core bfc_algo_core)
target_link_libraries(test_devil_boundaries_core PRIVATE bfc_algo_table)
if(WIN32)
    target_link_libraries(test_devil_boundaries_core PRIVATE advapi32)
endif()

# T1 Execution tests (verified zero Widgets/QML/QXlsx linkage)
add_bfc_test(t1_core/folder_operation_tests test_folderoperation folderoperation bfc_execution)
add_bfc_test(t1_core/foundation_tests test_foundation foundation bfc_execution)

# T1 Infrastructure & heavy adapter tests (verified zero Widgets/QML linkage)
add_bfc_test(t1_core/archive_tests test_archivecomparer archivecomparer bfc_infrastructure)
target_link_libraries(test_archivecomparer PRIVATE archive_static)
add_bfc_test(t1_core/archive_tests test_archivewriter archivewriter bfc_algo_archive)
add_bfc_test(t1_core/binary_report_tests test_binaryreport binaryreport bfc_infrastructure)
add_bfc_test(t1_core/executable_report_tests test_executablereport executablereport bfc_infrastructure)
add_bfc_test(t1_core/explorer_integration_tests test_explorerintegration explorerintegration bfc_infrastructure)
add_bfc_test(t1_core/folder_report_tests test_folderreport folderreport bfc_infrastructure)
add_bfc_test(t1_core/folder_incremental_tests test_folderincremental folderincremental bfc_infrastructure)
add_bfc_test(t1_core/media_tests test_mediacomparer mediacomparer bfc_infrastructure)
add_bfc_test(t1_core/registry_tests test_registrycomparer registrycomparer bfc_infrastructure)
add_bfc_test(t1_core/session_tests test_comparesession comparesession bfc_infrastructure)
add_bfc_test(t1_core/session_tests test_config_migration config_migration bfc_infrastructure)
target_compile_definitions(test_config_migration PRIVATE
    BFC_MIGRATION_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/t1_core/session_tests/fixtures/migration")
add_bfc_test(t1_core/workspace_tests test_compareworkspace compareworkspace bfc_infrastructure)
add_bfc_test(t1_core/table_report_tests test_tablereport tablereport bfc_infrastructure)
add_bfc_test(t1_core/htmltableparser_tests test_htmltableparser htmltableparser bfc_table_adapters)
# Intentional test-only link: test fixture encodes GB18030 HTML via QTextCodec (Qt6::Core5Compat)
target_link_libraries(test_htmltableparser PRIVATE Qt6::Core5Compat)
add_bfc_test(t1_core/text_report_tests test_textreport textreport bfc_infrastructure)
add_bfc_test(t1_core/async_task_host_tests test_asynctaskhost asynctaskhost bfc_infrastructure)
target_link_libraries(test_asynctaskhost PRIVATE bfc_table_adapters)
add_bfc_test(t1_core/xlsx_adapter_tests test_xlsx_adapter xlsx_adapter bfc_table_adapters)
# Intentional test-only link: test constructs real .xlsx workbooks using QXlsx::Document and SQLite fixtures via bfc_sqlite
target_link_libraries(test_xlsx_adapter PRIVATE bfc_qxlsx bfc_sqlite)
add_bfc_test(t1_core/sqlite_adapter_tests test_sqlite_table_adapter sqlite_table_adapter bfc_table_adapters)
target_link_libraries(test_sqlite_table_adapter PRIVATE bfc_sqlite)

# T1 Application / CLI tests (verified zero Widgets/QML linkage)
add_bfc_test(t1_core/commandline_tests test_commandline commandline bfc_application)
add_dependencies(test_commandline Compare CompareCli)
add_bfc_test(t1_core/cli_process_tests test_cli_process cli_process bfc_application)
add_bfc_test(t1_core/script_engine_tests test_scriptengine scriptengine bfc_application)
add_dependencies(test_scriptengine Compare)

# T2 Isolated Module UI tests (each links ONLY its own module + bfc_ui_test_support)
add_bfc_test(t2_ui/binary_ui_tests test_binarycomparepage binarycomparepage bfc_ui_binary)
add_bfc_test(t2_ui/archive_ui_tests test_archivecomparepage archivecomparepage bfc_ui_archive)
target_link_libraries(test_archivecomparepage PRIVATE archive_static)
add_bfc_test(t2_ui/executable_ui_tests test_executablecomparepage executablecomparepage bfc_ui_executable)
target_sources(test_executablecomparepage PRIVATE t2_ui/executable_ui_tests/test_version.rc)
add_bfc_test(t2_ui/media_ui_tests test_mediacomparepage mediacomparepage bfc_ui_media)
add_bfc_test(t2_ui/registry_ui_tests test_registrycomparepage registrycomparepage bfc_ui_registry)
add_bfc_test(t2_ui/folder_ui_tests test_foldercomparepage foldercomparepage bfc_ui_folder)
add_bfc_test(t2_ui/folder_merge_ui_tests test_foldermergepage foldermergepage bfc_ui_folder)
add_bfc_test(t2_ui/image_ui_tests test_imagecomparepage imagecomparepage bfc_ui_image)
add_bfc_test(t2_ui/table_ui_tests test_tablecomparepage tablecomparepage bfc_ui_table)
# Intentional test-only link: E2E verifies real multi-sheet .xlsx atomic writeback
target_link_libraries(test_tablecomparepage PRIVATE bfc_qxlsx)
add_bfc_test(t2_ui/text_live_edit_ui_tests test_textliveedit textliveedit bfc_ui_text)
add_bfc_test(t2_ui/text_merge_ui_tests test_textmergepage textmergepage bfc_ui_text)
add_bfc_test(t2_ui/text_ui_tests test_textcomparepage textcomparepage bfc_ui_text)
target_sources(test_textcomparepage PRIVATE
    t2_ui/text_ui_tests/test_textcomparepage.h
    t2_ui/text_ui_tests/test_textcomparepage_common.cpp
    t2_ui/text_ui_tests/test_textcomparepage_nav.cpp
    t2_ui/text_ui_tests/test_textcomparepage_editing.cpp
    t2_ui/text_ui_tests/test_textcomparepage_advanced.cpp
    "${PROJECT_SOURCE_DIR}/compare_app/compare_resources.qrc")
add_bfc_test(t2_ui/kit_ui_tests test_apptheme_kit apptheme_kit bfc_ui_kit)
add_bfc_test(t2_ui/perf_ux_tests test_perf_budgets perf_budgets bfc_shell)
target_sources(test_perf_budgets PRIVATE
    t2_ui/perf_ux_tests/test_perf_budgets_theme.h
    t2_ui/perf_ux_tests/test_perf_budgets_theme.cpp
    "${PROJECT_SOURCE_DIR}/compare_app/compare_resources.qrc")
target_link_libraries(test_perf_budgets PRIVATE ${BFC_ALL_UI_FEATURE_LIBS})
add_dependencies(test_perf_budgets Compare)
target_include_directories(test_perf_budgets PRIVATE
    "${PROJECT_SOURCE_DIR}/src/third_party/qhexedit2"
    ${BFC_ALL_UI_FEATURE_INCLUDES})
set_tests_properties(test_perf_budgets PROPERTIES RUN_SERIAL TRUE COST 120)
set_tests_properties(test_textcomparepage PROPERTIES COST 80)
set_tests_properties(test_foldercomparepage PROPERTIES COST 75)
set_tests_properties(test_tablecomparepage PROPERTIES COST 65)
set_tests_properties(test_imagecomparepage PROPERTIES COST 60)
set_tests_properties(test_foldermergepage PROPERTIES COST 55)
set_tests_properties(test_textmergepage PROPERTIES COST 55)

add_bfc_test(t2_ui/perf_ux_tests test_ux_contracts ux_contracts bfc_shell)
set_tests_properties(test_ux_contracts PROPERTIES RUN_SERIAL TRUE COST 70)
target_sources(test_ux_contracts PRIVATE "${PROJECT_SOURCE_DIR}/compare_app/compare_resources.qrc")
target_link_libraries(test_ux_contracts PRIVATE ${BFC_ALL_UI_FEATURE_LIBS})
target_include_directories(test_ux_contracts PRIVATE ${BFC_ALL_UI_FEATURE_INCLUDES})

add_bfc_test(t2_ui/perf_ux_tests test_v801_ux_security v801_ux_security bfc_shell)
set_tests_properties(test_v801_ux_security PROPERTIES COST 65)
target_sources(test_v801_ux_security PRIVATE "${PROJECT_SOURCE_DIR}/compare_app/compare_resources.qrc")
target_link_libraries(test_v801_ux_security PRIVATE ${BFC_ALL_UI_FEATURE_LIBS})
target_include_directories(test_v801_ux_security PRIVATE ${BFC_ALL_UI_FEATURE_INCLUDES})

add_bfc_test(t2_ui/printbus_ui_tests test_printbus printbus bfc_ui_kit)
# Intentional test-only link: verifies PrintBus PDF export against real Binary/Image widgets
target_link_libraries(test_printbus PRIVATE bfc_ui_binary bfc_ui_image Qt6::PrintSupport)
target_include_directories(test_printbus PRIVATE
    "${PROJECT_SOURCE_DIR}/ui/binary"
    "${PROJECT_SOURCE_DIR}/ui/image")

# T3 Shell integration tests (bfc_shell + bfc_ui_test_support)
add_bfc_test(t3_shell/compare_window_ui_tests test_comparewindow_ui comparewindow bfc_shell)
target_sources(test_comparewindow_ui PRIVATE
    t3_shell/compare_window_ui_tests/test_comparewindow.h
    t3_shell/compare_window_ui_tests/test_comparewindow_drops.cpp
    t3_shell/compare_window_ui_tests/test_comparewindow_workflows.cpp
    t3_shell/compare_window_ui_tests/test_comparewindow_surface_audit.cpp
    "${PROJECT_SOURCE_DIR}/compare_app/compare_resources.qrc")
target_link_libraries(test_comparewindow_ui PRIVATE ${BFC_ALL_UI_FEATURE_LIBS} Qt6::PrintSupport)
target_include_directories(test_comparewindow_ui PRIVATE ${BFC_ALL_UI_FEATURE_INCLUDES})
if(NOT BFC_OFFSCREEN_TESTS)
    set_tests_properties(test_comparewindow_ui PROPERTIES
        SKIP_REGULAR_EXPRESSION "UITEST_SKIPPED_HOST_LIMIT"
        RESOURCE_LOCK "real_desktop_window"
        ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_QUICK_BACKEND=software")
endif()

add_bfc_test(t3_shell/compare_window_ui_tests test_shell_e2e shell_e2e bfc_shell)
target_sources(test_shell_e2e PRIVATE "${PROJECT_SOURCE_DIR}/compare_app/compare_resources.qrc")
target_link_libraries(test_shell_e2e PRIVATE ${BFC_ALL_UI_FEATURE_LIBS} bfc_qxlsx)
target_include_directories(test_shell_e2e PRIVATE ${BFC_ALL_UI_FEATURE_INCLUDES})

add_bfc_test(t3_shell/workflow_maturity_tests test_workflow_maturity_contracts workflow_maturity_contracts bfc_shell)
target_sources(test_workflow_maturity_contracts PRIVATE "${PROJECT_SOURCE_DIR}/compare_app/compare_resources.qrc")
target_link_libraries(test_workflow_maturity_contracts PRIVATE ${BFC_ALL_UI_FEATURE_LIBS})
target_include_directories(test_workflow_maturity_contracts PRIVATE ${BFC_ALL_UI_FEATURE_INCLUDES})
target_compile_definitions(test_workflow_maturity_contracts PRIVATE
    BFC_MIGRATION_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/t1_core/session_tests/fixtures/migration")

add_bfc_test(t3_shell/devil_boundary_tests test_devil_boundaries_shell devil_boundaries_shell bfc_shell)
target_sources(test_devil_boundaries_shell PRIVATE "${PROJECT_SOURCE_DIR}/compare_app/compare_resources.qrc")
target_link_libraries(test_devil_boundaries_shell PRIVATE ${BFC_ALL_UI_FEATURE_LIBS})
if(WIN32)
    target_link_libraries(test_devil_boundaries_shell PRIVATE psapi user32)
endif()
target_include_directories(test_devil_boundaries_shell PRIVATE ${BFC_ALL_UI_FEATURE_INCLUDES})
target_compile_definitions(test_devil_boundaries_shell PRIVATE
    BFC_REPO_ROOT_DIR="${BFC_REPO_ROOT}")
set_tests_properties(test_devil_boundaries_shell PROPERTIES RUN_SERIAL TRUE COST 140)

add_bfc_test(t3_shell/responsive_ui_tests test_responsivecommands responsivecommands bfc_shell)
target_sources(test_responsivecommands PRIVATE "${PROJECT_SOURCE_DIR}/compare_app/compare_resources.qrc")
target_link_libraries(test_responsivecommands PRIVATE ${BFC_ALL_UI_FEATURE_LIBS})
target_include_directories(test_responsivecommands PRIVATE ${BFC_ALL_UI_FEATURE_INCLUDES})
set_tests_properties(test_responsivecommands PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_SCALE_FACTOR=1"
)
foreach(scale IN ITEMS 150 200)
    add_test(NAME test_responsivecommands_${scale}
        COMMAND test_responsivecommands)
    math(EXPR scale_whole "${scale} / 100")
    math(EXPR scale_fraction "${scale} % 100")
    set_tests_properties(test_responsivecommands_${scale} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_SCALE_FACTOR=${scale_whole}.${scale_fraction}"
        ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:${QT6_INSTALL_PREFIX}/bin"
        LABELS "t3_shell;shell"
        COST 40
        TIMEOUT 300
    )
endforeach()

set_target_properties(test_cli_process PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/cli_process_tests/release"
)
add_dependencies(test_cli_process Compare)

if(WIN32)
    add_executable(test_shellext
        t1_core/shell_ext_tests/test_shellext.cpp
        "${PROJECT_SOURCE_DIR}/shell_ext/shell_ext_logic.cpp"
    )
    target_include_directories(test_shellext PRIVATE "${PROJECT_SOURCE_DIR}/shell_ext")
    target_compile_definitions(test_shellext PRIVATE
        UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
    )
    target_compile_options(test_shellext PRIVATE /utf-8)
    target_link_libraries(test_shellext PRIVATE
        ole32 shell32 shlwapi advapi32 uuid
    )
    add_dependencies(test_shellext CompareShellExt)
    add_test(NAME test_shellext
        COMMAND test_shellext $<TARGET_FILE:CompareShellExt>
    )
    set_tests_properties(test_shellext PROPERTIES LABELS "t1_core;core_shellext" TIMEOUT 120)
endif()
