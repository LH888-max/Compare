cmake_minimum_required(VERSION 3.25)

project(Compare VERSION 6.1.0.0 LANGUAGES CXX RC)

# CMake's AUTO decoding can misread UTF-8 Chinese /showIncludes output
# on a Windows host with a legacy console code page. Match the observed
# compiler prefix so Ninja records headers instead of silently dropping them.
if(MSVC AND CMAKE_CL_SHOWINCLUDES_PREFIX STREQUAL "娉ㄦ剰: 鍖呭惈鏂囦欢:  ")
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "注意: 包含文件:  ")
endif()

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/appversion.h" BFC_APP_VERSION_HEADER)
set(BFC_EXPECTED_VERSION_DEFINE
    "#define BINARY_FILE_COMPARER_VERSION \"v${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}\"")
set(BFC_EXPECTED_MAJOR_DEFINE
    "#define BINARY_FILE_COMPARER_VERSION_MAJOR ${PROJECT_VERSION_MAJOR}")
set(BFC_EXPECTED_MINOR_DEFINE
    "#define BINARY_FILE_COMPARER_VERSION_MINOR ${PROJECT_VERSION_MINOR}")
set(BFC_EXPECTED_PATCH_DEFINE
    "#define BINARY_FILE_COMPARER_VERSION_PATCH ${PROJECT_VERSION_PATCH}")
foreach(expected_define IN ITEMS
        "${BFC_EXPECTED_VERSION_DEFINE}"
        "${BFC_EXPECTED_MAJOR_DEFINE}"
        "${BFC_EXPECTED_MINOR_DEFINE}"
        "${BFC_EXPECTED_PATCH_DEFINE}")
    string(FIND "${BFC_APP_VERSION_HEADER}" "${expected_define}" define_position)
    if(define_position EQUAL -1)
        message(FATAL_ERROR "CMake project version and src/appversion.h disagree: ${expected_define}")
    endif()
endforeach()

if(NOT CMAKE_GENERATOR MATCHES "^Ninja")
    message(FATAL_ERROR "Compare requires the Ninja generator.")
endif()

if(NOT MSVC)
    message(FATAL_ERROR "Compare requires MSVC 2022 x64.")
endif()

if(MSVC_VERSION LESS 1930)
    message(FATAL_ERROR "V3.0 requires MSVC 2022 (MSVC_VERSION >= 1930).")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "V3.0 supports only 64-bit builds.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(CMAKE_INSTALL_BINDIR ".")
set(QT_DEPLOY_BIN_DIR ".")
find_package(Qt6 6.8...<6.9 REQUIRED COMPONENTS
    Core Core5Compat Gui PrintSupport Qml Quick QuickControls2 QuickWidgets Svg Test Widgets ZlibPrivate)
qt_standard_project_setup()
message(STATUS "V3 toolchain: MSVC=${MSVC_VERSION}; compiler=${CMAKE_CXX_COMPILER}; pointer=${CMAKE_SIZEOF_VOID_P} bytes")
message(STATUS "V3 framework: Qt=${Qt6_VERSION}; generator=${CMAKE_GENERATOR}; C++=${CMAKE_CXX_STANDARD}")

# --- Third-party adapter libraries (strictly isolated to specific layers) ---

file(GLOB BFC_QXLSX_SOURCES CONFIGURE_DEPENDS
    src/third_party/qxlsx/source/*.cpp
    src/third_party/qxlsx/header/*.h)
add_library(bfc_qxlsx STATIC ${BFC_QXLSX_SOURCES})
target_include_directories(bfc_qxlsx PUBLIC src/third_party/qxlsx/header)
target_compile_definitions(bfc_qxlsx PRIVATE
    QT_NO_KEYWORDS
    QT_NO_CAST_TO_ASCII
    QT_NO_CAST_FROM_ASCII
    QT_NO_URL_CAST_FROM_STRING
    QT_NO_CAST_FROM_BYTEARRAY
    QT_USE_QSTRINGBUILDER
    QT_NO_SIGNALS_SLOTS_KEYWORDS
    QT_USE_FAST_OPERATOR_PLUS
    QT_DISABLE_DEPRECATED_BEFORE=0x060600)
if(MSVC)
    target_compile_options(bfc_qxlsx PRIVATE "SHELL:/permissive")
endif()
target_link_libraries(bfc_qxlsx PUBLIC Qt6::Core Qt6::Gui Qt6::GuiPrivate)

add_library(bfc_qhexedit2 STATIC
    src/third_party/qhexedit2/chunks.cpp
    src/third_party/qhexedit2/chunks.h
    src/third_party/qhexedit2/commands.cpp
    src/third_party/qhexedit2/commands.h
)
target_include_directories(bfc_qhexedit2 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(bfc_qhexedit2 PUBLIC Qt6::Core Qt6::Gui)

# --- Layer 1: bfc_domain (contracts, codecs, format registry, drop decisions) ---

add_library(bfc_domain STATIC
    src/appversion.h
    src/maskedpattern.h
    src/binarysession.cpp
    src/binarysession.h
    src/formatregistry.cpp
    src/formatregistry.h
    src/textcodec.cpp
    src/textcodec.h
)
target_include_directories(bfc_domain PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_options(bfc_domain PRIVATE /utf-8)
target_link_libraries(bfc_domain
    PUBLIC Qt6::Core
    PRIVATE Qt6::Core5Compat
)

# --- Layer 2: bfc_algorithms (comparison, merge, sync, search, file ops) ---

add_library(bfc_algorithms STATIC
    src/archivecomparer.cpp
    src/archivecomparer.h
    src/atomicdocumentwriter.cpp
    src/atomicdocumentwriter.h
    src/executablecomparer.cpp
    src/executablecomparer.h
    src/filecomparer.cpp
    src/filecomparer.h
    src/filereplacer.cpp
    src/filereplacer.h
    src/filesearcher.cpp
    src/filesearcher.h
    src/foldercomparer.cpp
    src/foldercomparer.h
    src/foldercopy.cpp
    src/foldercopy.h
    src/foldermerge.cpp
    src/foldermerge.h
    src/folderoperation.cpp
    src/folderoperation.h
    src/folderrename.cpp
    src/folderrename.h
    src/foldersync.cpp
    src/foldersync.h
    src/imagecomparer.cpp
    src/imagecomparer.h
    src/mediacomparer.cpp
    src/mediacomparer.h
    src/registrycomparer.cpp
    src/registrycomparer.h
    src/tablecomparer.cpp
    src/tablecomparer.h
    src/textcomparer.cpp
    src/textcomparer.h
    src/texteditfile.cpp
    src/texteditfile.h
    src/textlexer.cpp
    src/textlexer.h
    src/textmerger.cpp
    src/textmerger.h
)
target_compile_options(bfc_algorithms PRIVATE /utf-8)
target_link_libraries(bfc_algorithms
    PUBLIC bfc_domain Qt6::Gui
    PRIVATE Qt6::Core5Compat Qt6::GuiPrivate Qt6::ZlibPrivate version
)

# --- Layer 3: bfc_execution (task lifecycle, cancellation, workers, sinks) ---

add_library(bfc_execution STATIC
    src/asynctaskhost.cpp
    src/asynctaskhost.h
    src/comparethread.cpp
    src/comparethread.h
    src/filereplacethread.cpp
    src/filereplacethread.h
    src/filesearchthread.cpp
    src/filesearchthread.h
    src/foldercomparethread.cpp
    src/foldercomparethread.h
    src/folderoperationthread.cpp
    src/folderoperationthread.h
    src/taskframework.cpp
    src/taskframework.h
    src/textcomparethread.cpp
    src/textcomparethread.h
    src/texttask.cpp
    src/texttask.h
)
target_compile_options(bfc_execution PRIVATE /utf-8)
target_link_libraries(bfc_execution PUBLIC bfc_algorithms)

# --- Layer 4: bfc_infrastructure (persistence, reports, format & OS adapters) ---

add_library(bfc_infrastructure STATIC
    src/archivereport.cpp
    src/archivereport.h
    src/binaryreport.cpp
    src/binaryreport.h
    src/comparesession.cpp
    src/comparesession.h
    src/compareworkspace.cpp
    src/compareworkspace.h
    src/diagnosticreport.cpp
    src/diagnosticreport.h
    src/executablereport.cpp
    src/executablereport.h
    src/explorerintegration.cpp
    src/explorerintegration.h
    src/folderreport.cpp
    src/folderreport.h
    src/htmltableparser.cpp
    src/htmltableparser.h
    src/mediareport.cpp
    src/mediareport.h
    src/registryreport.cpp
    src/registryreport.h
    src/tableadapter.cpp
    src/tableadapter.h
    src/tablereport.cpp
    src/tablereport.h
    src/textreport.cpp
    src/textreport.h
    src/xlsx_table_adapter.cpp
    src/xlsx_table_adapter.h
)
target_compile_options(bfc_infrastructure PRIVATE /utf-8)
target_link_libraries(bfc_infrastructure
    PUBLIC bfc_execution
    PRIVATE bfc_qxlsx Qt6::Core5Compat
)

# --- Layer 5: bfc_application (headless CLI & workflow orchestration) ---

add_library(bfc_application STATIC
    src/commandline.cpp
    src/commandline.h
)
target_compile_options(bfc_application PRIVATE /utf-8)
target_link_libraries(bfc_application PUBLIC bfc_infrastructure)

# --- Layer 6: Modular UI layer (bfc_ui_kit + 6 isolated feature modules + bfc_shell) ---

add_library(bfc_ui_kit STATIC
    ui/kit/apptheme.cpp
    ui/kit/apptheme.h
    ui/kit/diffoverviewwidget.cpp
    ui/kit/diffoverviewwidget.h
    ui/kit/iworkflowpage.h
    ui/kit/pairedresultview.cpp
    ui/kit/pairedresultview.h
    ui/kit/preferencesbus.cpp
    ui/kit/preferencesbus.h
    ui/kit/printbus.cpp
    ui/kit/printbus.h
    ui/kit/responsivecommandbar.cpp
    ui/kit/responsivecommandbar.h
    ui/kit/titlebar.cpp
    ui/kit/titlebar.h
    ui/kit/workflowux.cpp
    ui/kit/workflowux.h
)
target_include_directories(bfc_ui_kit PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ui/kit")
target_compile_options(bfc_ui_kit PRIVATE /utf-8)
target_link_libraries(bfc_ui_kit
    PUBLIC bfc_application Qt6::Widgets
    PRIVATE Qt6::PrintSupport Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Svg
)

add_library(bfc_ui_binary STATIC
    ui/binary/binarycomparepage.cpp
    ui/binary/binarycomparepage.h
    ui/binary/binarycomparepage_ops.cpp
    ui/binary/binaryreportdialog.cpp
    ui/binary/binaryreportdialog.h
    ui/binary/hexinspectorbar.cpp
    ui/binary/hexinspectorbar.h
    ui/binary/hexsearchbar.cpp
    ui/binary/hexsearchbar.h
    ui/binary/hexviewwidget.cpp
    ui/binary/hexviewwidget.h
)
target_include_directories(bfc_ui_binary PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ui/binary")
target_compile_options(bfc_ui_binary PRIVATE /utf-8)
target_link_libraries(bfc_ui_binary
    PUBLIC bfc_ui_kit
    PRIVATE bfc_qhexedit2
)

add_library(bfc_ui_text STATIC
    ui/text/textcomparedialog.cpp
    ui/text/textcomparedialog.h
    ui/text/texteditdialog.cpp
    ui/text/texteditdialog.h
    ui/text/textfindbar.cpp
    ui/text/textfindbar.h
    ui/text/textmergedialog.cpp
    ui/text/textmergedialog.h
    ui/text/textsyntax.cpp
    ui/text/textsyntax.h
)
target_include_directories(bfc_ui_text PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ui/text")
target_compile_options(bfc_ui_text PRIVATE /utf-8)
target_link_libraries(bfc_ui_text PUBLIC bfc_ui_kit)

add_library(bfc_ui_folder STATIC
    ui/folder/foldercomparedialog.cpp
    ui/folder/foldercomparedialog.h
    ui/folder/folderfilterbar.cpp
    ui/folder/folderfilterbar.h
    ui/folder/foldermergedialog.cpp
    ui/folder/foldermergedialog.h
)
target_include_directories(bfc_ui_folder PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ui/folder")
target_compile_options(bfc_ui_folder PRIVATE /utf-8)
target_link_libraries(bfc_ui_folder PUBLIC bfc_ui_kit)

add_library(bfc_ui_table STATIC
    ui/table/tablecomparedialog.cpp
    ui/table/tablecomparedialog.h
)
target_include_directories(bfc_ui_table PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ui/table")
target_compile_options(bfc_ui_table PRIVATE /utf-8)
target_link_libraries(bfc_ui_table PUBLIC bfc_ui_kit)

add_library(bfc_ui_image STATIC
    ui/image/imagecomparedialog.cpp
    ui/image/imagecomparedialog.h
)
target_include_directories(bfc_ui_image PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ui/image")
target_compile_options(bfc_ui_image PRIVATE /utf-8)
target_link_libraries(bfc_ui_image PUBLIC bfc_ui_kit)

add_library(bfc_ui_viewers STATIC
    ui/viewers/archivecomparedialog.cpp
    ui/viewers/archivecomparedialog.h
    ui/viewers/executablecomparedialog.cpp
    ui/viewers/executablecomparedialog.h
    ui/viewers/mediacomparedialog.cpp
    ui/viewers/mediacomparedialog.h
    ui/viewers/registrycomparedialog.cpp
    ui/viewers/registrycomparedialog.h
)
target_include_directories(bfc_ui_viewers PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ui/viewers")
target_compile_options(bfc_ui_viewers PRIVATE /utf-8)
target_link_libraries(bfc_ui_viewers PUBLIC bfc_ui_kit)

add_library(bfc_shell STATIC
    ui/shell/cmdpalette.cpp
    ui/shell/cmdpalette.h
    ui/shell/comparewindow.cpp
    ui/shell/comparewindow.h
    ui/shell/comparewindow_home.cpp
    ui/shell/comparewindow_internal.h
    ui/shell/comparewindow_navigation.cpp
    ui/shell/comparewindow_sessions.cpp
    ui/shell/comparewindow_tabs.cpp
    ui/shell/helpdialog.cpp
    ui/shell/helpdialog.h
    ui/shell/settingsdialog.cpp
    ui/shell/settingsdialog.h
)
target_include_directories(bfc_shell PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ui/shell")
target_compile_options(bfc_shell PRIVATE /utf-8)
target_link_libraries(bfc_shell
    PUBLIC bfc_ui_kit
    PRIVATE
        bfc_ui_binary
        bfc_ui_text
        bfc_ui_folder
        bfc_ui_table
        bfc_ui_image
        bfc_ui_viewers
        Qt6::PrintSupport
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::QuickWidgets
        Qt6::Svg
)

# --- Build-time dependency boundary guard (A5 vertical + A6 horizontal) ---

function(bfc_collect_deps target out_var visited_var)
    set(visited "${${visited_var}}")
    list(FIND visited "${target}" seen_idx)
    if(NOT seen_idx EQUAL -1)
        return()
    endif()
    list(APPEND visited "${target}")
    set(collected "${${out_var}}")
    if(TARGET "${target}")
        get_target_property(direct_libs "${target}" LINK_LIBRARIES)
        get_target_property(iface_libs "${target}" INTERFACE_LINK_LIBRARIES)
        set(all_libs)
        if(direct_libs)
            list(APPEND all_libs ${direct_libs})
        endif()
        if(iface_libs)
            list(APPEND all_libs ${iface_libs})
        endif()
        foreach(item IN LISTS all_libs)
            string(REGEX REPLACE "^\\$<LINK_ONLY:(.+)>$" "\\1" clean_item "${item}")
            if(clean_item MATCHES "^\\$<")
                continue()
            endif()
            list(APPEND collected "${clean_item}")
            if(TARGET "${clean_item}" AND clean_item MATCHES "^bfc_")
                bfc_collect_deps("${clean_item}" collected visited)
            endif()
        endforeach()
    endif()
    list(REMOVE_DUPLICATES collected)
    set(${out_var} "${collected}" PARENT_SCOPE)
    set(${visited_var} "${visited}" PARENT_SCOPE)
endfunction()

function(bfc_assert_no_forbidden_deps target)
    cmake_parse_arguments(ARG "" "" "FORBIDDEN" ${ARGN})
    set(deps)
    set(visited)
    bfc_collect_deps("${target}" deps visited)
    foreach(bad IN LISTS ARG_FORBIDDEN)
        list(FIND deps "${bad}" found_idx)
        if(NOT found_idx EQUAL -1)
            message(FATAL_ERROR
                "Architecture boundary violation: target '${target}' transitively links forbidden dependency '${bad}'.")
        endif()
    endforeach()
endfunction()

set(BFC_UI_FEATURE_MODULES
    bfc_ui_binary
    bfc_ui_text
    bfc_ui_folder
    bfc_ui_table
    bfc_ui_image
    bfc_ui_viewers
)
set(BFC_UI_AND_QML_DEPS
    Qt6::Widgets Qt6::PrintSupport Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::QuickWidgets Qt6::Svg
    bfc_ui_kit ${BFC_UI_FEATURE_MODULES} bfc_shell bfc_qhexedit2
)

# A5 vertical guard: headless core layers must never link Widgets/QML or any UI library
bfc_assert_no_forbidden_deps(bfc_domain FORBIDDEN
    Qt6::Gui Qt6::GuiPrivate ${BFC_UI_AND_QML_DEPS}
    bfc_qxlsx bfc_algorithms bfc_execution bfc_infrastructure bfc_application)
bfc_assert_no_forbidden_deps(bfc_algorithms FORBIDDEN
    ${BFC_UI_AND_QML_DEPS}
    bfc_qxlsx bfc_execution bfc_infrastructure bfc_application)
bfc_assert_no_forbidden_deps(bfc_execution FORBIDDEN
    ${BFC_UI_AND_QML_DEPS}
    bfc_qxlsx bfc_infrastructure bfc_application)
bfc_assert_no_forbidden_deps(bfc_infrastructure FORBIDDEN
    ${BFC_UI_AND_QML_DEPS}
    bfc_application)
bfc_assert_no_forbidden_deps(bfc_application FORBIDDEN
    ${BFC_UI_AND_QML_DEPS})

# A5 source-level physical isolation guard: Source/src/ must contain zero QWidget/QML includes
file(GLOB BFC_HEADLESS_CORE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
foreach(core_file IN LISTS BFC_HEADLESS_CORE_FILES)
    file(READ "${core_file}" core_content)
    if(core_content MATCHES "#include[ \t]*<(QWidget|QDialog|QMainWindow|QtWidgets|QApplication|QQuick|QQml|QPlainTextEdit|QTableView|QTreeView)")
        message(FATAL_ERROR
            "A5 physical isolation violation: headless core file '${core_file}' includes a Qt Widgets/QML header.")
    endif()
endforeach()

# A6 horizontal guard: kit and feature UI modules must remain mutually isolated
bfc_assert_no_forbidden_deps(bfc_ui_kit FORBIDDEN ${BFC_UI_FEATURE_MODULES} bfc_shell)
foreach(ui_mod IN LISTS BFC_UI_FEATURE_MODULES)
    set(other_ui_mods ${BFC_UI_FEATURE_MODULES})
    list(REMOVE_ITEM other_ui_mods "${ui_mod}")
    bfc_assert_no_forbidden_deps(${ui_mod} FORBIDDEN ${other_ui_mods} bfc_shell)
endforeach()

# Shell contract guard: forbid legacy *CancelButton scanning, string-based static_cast to pages, and TextPageContract
file(GLOB BFC_SHELL_SOURCE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/shell/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/shell/*.cpp")
foreach(shell_file IN LISTS BFC_SHELL_SOURCE_FILES)
    file(READ "${shell_file}" shell_content)
    if(shell_content MATCHES "CancelButton")
        message(FATAL_ERROR
            "Shell contract violation: '${shell_file}' scans *CancelButton instead of calling IWorkflowPage::isBusy()/requestCancel().")
    endif()
    if(shell_content MATCHES "static_cast[ \t]*<[^>]*(Dialog|Page)[ \t]*\\*>")
        message(FATAL_ERROR
            "Shell contract violation: '${shell_file}' uses unsafe static_cast to concrete page/dialog type.")
    endif()
    if(shell_content MATCHES "TextPageContract")
        message(FATAL_ERROR
            "Shell contract violation: '${shell_file}' references removed TextPageContract parallel interface.")
    endif()
endforeach()

# Atomic write guard: forbid direct QSaveFile anywhere in Source/ui/ and enforce strict whitelist in Source/src/
file(GLOB_RECURSE BFC_ALL_UI_SOURCE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/*.cpp")
foreach(ui_file IN LISTS BFC_ALL_UI_SOURCE_FILES)
    file(READ "${ui_file}" ui_content)
    if(ui_content MATCHES "QSaveFile")
        message(FATAL_ERROR
            "Atomic write violation: UI file '${ui_file}' uses QSaveFile directly instead of atomicwriter.")
    endif()
endforeach()

set(BFC_QSAVEFILE_SRC_WHITELIST
    "atomicdocumentwriter.cpp"
    "archivecomparer.cpp"
    "binaryreport.cpp"
    "commandline.cpp"
    "executablereport.cpp"
    "filereplacer.cpp"
    "foldercomparer.cpp"
    "foldercopy.cpp"
    "folderoperation.cpp"
    "folderreport.cpp"
    "htmltableparser.cpp"
    "imagecomparer.cpp"
    "mediareport.cpp"
    "registrycomparer.cpp"
    "registryreport.cpp"
    "tablecomparer.cpp"
    "tablereport.cpp"
    "textreport.cpp"
    "xlsx_table_adapter.cpp"
)
foreach(core_file IN LISTS BFC_HEADLESS_CORE_FILES)
    get_filename_component(core_name "${core_file}" NAME)
    list(FIND BFC_QSAVEFILE_SRC_WHITELIST "${core_name}" wl_idx)
    if(wl_idx EQUAL -1)
        file(READ "${core_file}" core_content)
        if(core_content MATCHES "QSaveFile")
            message(FATAL_ERROR
                "Atomic write violation: '${core_file}' uses QSaveFile directly instead of atomicwriter.")
        endif()
    endif()
endforeach()

# AsyncTaskHost guard for migrated UI modules (will cover 100% of Source/ui/ after Arch-5)
file(GLOB BFC_MIGRATED_ASYNC_UI_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/viewers/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/viewers/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/image/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/image/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/table/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/table/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/text/textmergedialog.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/text/textmergedialog.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/folder/foldermergedialog.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/folder/foldermergedialog.cpp")
foreach(async_ui_file IN LISTS BFC_MIGRATED_ASYNC_UI_FILES)
    file(READ "${async_ui_file}" async_ui_content)
    if(async_ui_content MATCHES "(QThread|CompareThread|MergeThread)")
        message(FATAL_ERROR
            "AsyncTaskHost violation: migrated UI file '${async_ui_file}' references raw QThread/legacy thread class.")
    endif()
endforeach()

message(STATUS "A5+A6+Shell+AtomicWrite+AsyncTaskHost architecture guards verified.")

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/app_version.rc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/app_version.rc"
    @ONLY
)

qt_add_executable(Compare WIN32
    compare_app/main.cpp
    compare_app/compare_resources.qrc
    "${CMAKE_CURRENT_BINARY_DIR}/app_version.rc"
)
target_link_libraries(Compare PRIVATE
    bfc_shell
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::QuickWidgets
)
target_compile_options(Compare PRIVATE /utf-8)

set_source_files_properties(compare_app/ModernNavigation.qml PROPERTIES
    QT_RESOURCE_ALIAS ModernNavigation.qml
)
qt_add_qml_module(Compare
    URI Compare.Modern
    VERSION 1.0
    QML_FILES compare_app/ModernNavigation.qml
    RESOURCE_PREFIX /qt/qml
)

include(GNUInstallDirs)
set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
set(CMAKE_INSTALL_UCRT_LIBRARIES TRUE)
include(InstallRequiredSystemLibraries)
install(TARGETS Compare RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES
    THIRD_PARTY_NOTICES.md
    VERSION.txt
    DESTINATION .
)
install(FILES src/third_party/qhexedit2/LICENSE.txt
    DESTINATION licenses
    RENAME QHexEdit2-LGPL-2.1.txt
)
install(FILES
    licenses/Qt-LGPLv3.txt
    licenses/Apache-2.0.txt
    DESTINATION licenses
)
install(FILES src/third_party/qxlsx/LICENSE
    DESTINATION licenses
    RENAME QXlsx-MIT.txt
)
qt_generate_deploy_qml_app_script(
    TARGET Compare
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
    DEPLOY_TOOL_OPTIONS --no-patchqt
)
install(SCRIPT ${deploy_script})

add_executable(performance_benchmark performance_benchmark/main.cpp)
target_link_libraries(performance_benchmark PRIVATE bfc_algorithms)
target_compile_options(performance_benchmark PRIVATE /utf-8)
set_target_properties(performance_benchmark PROPERTIES
    OUTPUT_NAME CompareLargeFileValidation
)
bfc_assert_no_forbidden_deps(performance_benchmark FORBIDDEN ${BFC_UI_AND_QML_DEPS} bfc_qxlsx)
install(TARGETS performance_benchmark RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES tools/run_large_file.ps1 DESTINATION validation)
install(FILES tools/manage_explorer_integration.ps1 DESTINATION tools)

enable_testing()

option(BFC_OFFSCREEN_TESTS "Run all UI tests with Qt offscreen platform (for CI / headless environments)" OFF)

add_library(bfc_ui_test_support STATIC
    test_support/bfc_ui_test_support.cpp
    test_support/bfc_ui_test_support.h
)
target_include_directories(bfc_ui_test_support PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/test_support")
target_compile_options(bfc_ui_test_support PRIVATE /utf-8)
target_link_libraries(bfc_ui_test_support PUBLIC bfc_ui_kit Qt6::Test)

add_test(NAME test_large_file_validation_tool
    COMMAND pwsh -NoProfile
        -File "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_large_file.ps1"
        -Tool $<TARGET_FILE:performance_benchmark>
)

add_test(NAME test_explorer_integration_script
    COMMAND pwsh -NoProfile
        -File "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_explorer_integration.ps1"
        -ManagerScript "${CMAKE_CURRENT_SOURCE_DIR}/tools/manage_explorer_integration.ps1"
        -TestExecutable $<TARGET_FILE:Compare>
)
set_tests_properties(test_explorer_integration_script PROPERTIES TIMEOUT 300)
set_tests_properties(test_large_file_validation_tool PROPERTIES
    ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:${QT6_INSTALL_PREFIX}/bin"
    TIMEOUT 300
)

function(add_bfc_test directory target source_stem layer)
    add_executable(${target} "${directory}/test_${source_stem}.cpp")
    set(is_ui_layer FALSE)
    if(layer MATCHES "^bfc_ui_" OR layer STREQUAL "bfc_shell")
        set(is_ui_layer TRUE)
    endif()
    if(is_ui_layer)
        target_link_libraries(${target} PRIVATE ${layer} bfc_ui_test_support Qt6::Test)
    else()
        target_link_libraries(${target} PRIVATE ${layer} Qt6::Test)
        bfc_assert_no_forbidden_deps(${target} FORBIDDEN ${BFC_UI_AND_QML_DEPS})
    endif()
    target_compile_options(${target} PRIVATE /utf-8)
    if(target STREQUAL "test_comparewindow_ui" AND NOT BFC_OFFSCREEN_TESTS)
        add_test(NAME ${target}
            COMMAND pwsh -NoProfile
                -File "${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_runtime.ps1"
                -Mode UiTest
                -ScaleFactor 1
                -QtBin "${QT6_INSTALL_PREFIX}/bin"
                -TestExecutable "$<TARGET_FILE:${target}>")
    else()
        add_test(NAME ${target} COMMAND ${target})
    endif()
    set_tests_properties(${target} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
        ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:${QT6_INSTALL_PREFIX}/bin"
        TIMEOUT 300
    )
endfunction()

# Domain & Algorithm tests (verified zero Widgets/QML/QXlsx linkage)
add_bfc_test(tests test_formatregistry formatregistry bfc_domain)

add_bfc_test(executable_tests test_executablecomparer executablecomparer bfc_algorithms)
target_sources(test_executablecomparer PRIVATE executable_tests/test_version.rc)
add_bfc_test(folder_copy_tests test_foldercopy foldercopy bfc_algorithms)
add_bfc_test(folder_merge_tests test_foldermerge foldermerge bfc_algorithms)
add_bfc_test(folder_operation_tests test_folderrename folderrename bfc_algorithms)
add_bfc_test(folder_sync_tests test_foldersync foldersync bfc_algorithms)
add_bfc_test(folder_tests test_foldercomparer foldercomparer bfc_algorithms)
add_bfc_test(image_tests test_imagecomparer imagecomparer bfc_algorithms)
add_bfc_test(search_tests test_filesearcher filesearcher bfc_algorithms)
add_bfc_test(table_tests test_tablecomparer tablecomparer bfc_algorithms)
add_bfc_test(text_edit_tests test_texteditfile texteditfile bfc_algorithms)
add_bfc_test(text_merge_tests test_textmerger textmerger bfc_algorithms)
add_bfc_test(text_tests test_textcomparer textcomparer bfc_algorithms)

# Execution tests (verified zero Widgets/QML/QXlsx linkage)
add_bfc_test(folder_operation_tests test_folderoperation folderoperation bfc_execution)
add_bfc_test(tests test_foundation foundation bfc_execution)

# Infrastructure tests (verified zero Widgets/QML linkage)
add_bfc_test(archive_tests test_archivecomparer archivecomparer bfc_infrastructure)
add_bfc_test(binary_report_tests test_binaryreport binaryreport bfc_infrastructure)
add_bfc_test(executable_report_tests test_executablereport executablereport bfc_infrastructure)
add_bfc_test(explorer_integration_tests test_explorerintegration explorerintegration bfc_infrastructure)
add_bfc_test(folder_report_tests test_folderreport folderreport bfc_infrastructure)
add_bfc_test(media_tests test_mediacomparer mediacomparer bfc_infrastructure)
add_bfc_test(registry_tests test_registrycomparer registrycomparer bfc_infrastructure)
add_bfc_test(session_tests test_comparesession comparesession bfc_infrastructure)
add_bfc_test(workspace_tests test_compareworkspace compareworkspace bfc_infrastructure)
add_bfc_test(table_report_tests test_tablereport tablereport bfc_infrastructure)
add_bfc_test(tests test_htmltableparser htmltableparser bfc_infrastructure)
target_link_libraries(test_htmltableparser PRIVATE Qt6::Core5Compat)
add_bfc_test(text_report_tests test_textreport textreport bfc_infrastructure)
add_bfc_test(task_framework_tests test_taskframework taskframework bfc_infrastructure)
add_bfc_test(xlsx_adapter_tests test_xlsx_adapter xlsx_adapter bfc_infrastructure)
target_link_libraries(test_xlsx_adapter PRIVATE bfc_qxlsx)

# Application / CLI tests (verified zero Widgets/QML linkage)
add_bfc_test(commandline_tests test_commandline commandline bfc_application)
add_bfc_test(cli_process_tests test_cli_process cli_process bfc_application)

# T2 Isolated Module UI tests (each links ONLY its own module + bfc_ui_test_support)
add_bfc_test(tests test_binarycomparepage binarycomparepage bfc_ui_binary)
add_bfc_test(archive_ui_tests test_archivecomparedialog archivecomparedialog bfc_ui_viewers)
add_bfc_test(executable_ui_tests test_executablecomparedialog executablecomparedialog bfc_ui_viewers)
target_sources(test_executablecomparedialog PRIVATE executable_ui_tests/test_version.rc)
add_bfc_test(media_ui_tests test_mediacomparedialog mediacomparedialog bfc_ui_viewers)
add_bfc_test(registry_ui_tests test_registrycomparedialog registrycomparedialog bfc_ui_viewers)
add_bfc_test(folder_ui_tests test_foldercomparedialog foldercomparedialog bfc_ui_folder)
add_bfc_test(folder_merge_ui_tests test_foldermergedialog foldermergedialog bfc_ui_folder)
add_bfc_test(image_ui_tests test_imagecomparedialog imagecomparedialog bfc_ui_image)
add_bfc_test(table_ui_tests test_tablecomparedialog tablecomparedialog bfc_ui_table)
add_bfc_test(text_edit_ui_tests test_texteditdialog texteditdialog bfc_ui_text)
add_bfc_test(text_merge_ui_tests test_textmergedialog textmergedialog bfc_ui_text)
add_bfc_test(text_ui_tests test_textcomparedialog textcomparedialog bfc_ui_text)
target_sources(test_textcomparedialog PRIVATE compare_app/compare_resources.qrc)
add_bfc_test(tests test_printbus printbus bfc_ui_kit)
target_link_libraries(test_printbus PRIVATE bfc_ui_binary bfc_ui_image)

# T3 Shell integration tests (bfc_shell + bfc_ui_test_support)
add_bfc_test(compare_window_ui_tests test_comparewindow_ui comparewindow bfc_shell)
target_sources(test_comparewindow_ui PRIVATE
    compare_window_ui_tests/test_comparewindow.h
    compare_window_ui_tests/test_comparewindow_drops.cpp
    compare_window_ui_tests/test_comparewindow_workflows.cpp
    compare_app/compare_resources.qrc)
target_link_libraries(test_comparewindow_ui PRIVATE
    bfc_ui_binary bfc_ui_text bfc_ui_folder bfc_ui_table bfc_ui_image bfc_ui_viewers
    Qt6::QuickWidgets Qt6::Quick Qt6::Qml)
if(NOT BFC_OFFSCREEN_TESTS)
    set_tests_properties(test_comparewindow_ui PROPERTIES
        SKIP_REGULAR_EXPRESSION "UITEST_SKIPPED_HOST_LIMIT"
        ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_QUICK_BACKEND=software")
endif()

add_bfc_test(compare_window_ui_tests test_shell_e2e shell_e2e bfc_shell)
target_sources(test_shell_e2e PRIVATE compare_app/compare_resources.qrc)
target_link_libraries(test_shell_e2e PRIVATE
    bfc_ui_binary bfc_ui_text bfc_ui_folder bfc_ui_table bfc_ui_image bfc_ui_viewers
    Qt6::QuickWidgets Qt6::Quick Qt6::Qml)

add_bfc_test(responsive_ui_tests test_responsivecommands responsivecommands bfc_shell)
target_sources(test_responsivecommands PRIVATE compare_app/compare_resources.qrc)
target_link_libraries(test_responsivecommands PRIVATE
    bfc_ui_binary bfc_ui_text bfc_ui_folder bfc_ui_table bfc_ui_image bfc_ui_viewers)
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
        TIMEOUT 300
    )
endforeach()

set_target_properties(test_cli_process PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/cli_process_tests/release"
)
add_dependencies(test_cli_process Compare)
