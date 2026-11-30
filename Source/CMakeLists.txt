cmake_minimum_required(VERSION 3.25)

project(Compare VERSION 5.0.0.0 LANGUAGES CXX RC)

# CMake's AUTO decoding can misread UTF-8 Chinese /showIncludes output
# on a Windows host with a legacy console code page. Match the observed
# compiler prefix so Ninja records headers instead of silently dropping them.
if(MSVC AND CMAKE_CL_SHOWINCLUDES_PREFIX STREQUAL "娉ㄦ剰: 鍖呭惈鏂囦欢:  ")
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "注意: 包含文件:  ")
endif()

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/appversion.h" BFC_APP_VERSION_HEADER)
set(BFC_EXPECTED_VERSION_DEFINE
    "#define BINARY_FILE_COMPARER_VERSION \"V${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}\"")
set(BFC_EXPECTED_MAJOR_DEFINE
    "#define BINARY_FILE_COMPARER_VERSION_MAJOR ${PROJECT_VERSION_MAJOR}")
set(BFC_EXPECTED_MINOR_DEFINE
    "#define BINARY_FILE_COMPARER_VERSION_MINOR ${PROJECT_VERSION_MINOR}")
foreach(expected_define IN ITEMS
        "${BFC_EXPECTED_VERSION_DEFINE}"
        "${BFC_EXPECTED_MAJOR_DEFINE}"
        "${BFC_EXPECTED_MINOR_DEFINE}")
    string(FIND "${BFC_APP_VERSION_HEADER}" "${expected_define}" define_position)
    if(define_position EQUAL -1)
        message(FATAL_ERROR "CMake project version and src/appversion.h disagree: ${expected_define}")
    endif()
endforeach()

if(NOT CMAKE_GENERATOR MATCHES "^Ninja")
    message(FATAL_ERROR "V3.0 requires the Ninja generator.")
endif()

if(NOT MSVC)
    message(FATAL_ERROR "V3.0 requires MSVC 2022 x64.")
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
    Core Core5Compat Gui Qml Quick QuickControls2 QuickWidgets Test Widgets)
qt_standard_project_setup()
message(STATUS "V3 toolchain: MSVC=${MSVC_VERSION}; compiler=${CMAKE_CXX_COMPILER}; pointer=${CMAKE_SIZEOF_VOID_P} bytes")
message(STATUS "V3 framework: Qt=${Qt6_VERSION}; generator=${CMAKE_GENERATOR}; C++=${CMAKE_CXX_STANDARD}")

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

set(BFC_CORE_SOURCES
    src/comparethread.cpp
    src/binarysession.cpp
    src/commandline.cpp
    src/explorerintegration.cpp
    src/comparewindow.cpp
    src/binaryreport.cpp
    src/binaryreportdialog.cpp
    src/diagnosticreport.cpp
    src/settingsdialog.cpp
    src/comparesession.cpp
    src/compareworkspace.cpp
    src/diffoverviewwidget.cpp
    src/pairedresultview.cpp
    src/responsivecommandbar.cpp
    src/workflowux.cpp
    src/filesearcher.cpp
    src/filesearchthread.cpp
    src/filereplacer.cpp
    src/filereplacethread.cpp
    src/filecomparer.cpp
    src/foldercomparer.cpp
    src/foldercomparethread.cpp
    src/foldercomparedialog.cpp
    src/helpdialog.cpp
    src/hexviewwidget.cpp
    src/third_party/qhexedit2/chunks.cpp
    src/third_party/qhexedit2/commands.cpp
    src/folderreport.cpp
    src/foldercopy.cpp
    src/htmltableparser.cpp
    src/foldercopythread.cpp
    src/folderoperation.cpp
    src/folderoperationthread.cpp
    src/foldersync.cpp
    src/foldermerge.cpp
    src/foldermergedialog.cpp
    src/textcomparer.cpp
    src/texteditfile.cpp
    src/texteditdialog.cpp
    src/textmerger.cpp
    src/textmergethread.cpp
    src/textmergedialog.cpp
    src/textcomparethread.cpp
    src/texttask.cpp
    src/textcomparedialog.cpp
    src/textreport.cpp
    src/imagecomparer.cpp
    src/imagecomparethread.cpp
    src/imagecomparedialog.cpp
    src/archivecomparer.cpp
    src/archivereport.cpp
    src/archivecomparethread.cpp
    src/archivecomparedialog.cpp
    src/tablecomparer.cpp
    src/xlsx_table_adapter.cpp
    src/tablecomparethread.cpp
    src/tablecomparedialog.cpp
    src/tablereport.cpp
    src/executablecomparer.cpp
    src/executablecomparethread.cpp
    src/executablecomparedialog.cpp
    src/executablereport.cpp
    src/formatregistry.cpp
    src/mediacomparer.cpp
    src/mediacomparethread.cpp
    src/mediacomparedialog.cpp
    src/mediareport.cpp
    src/registrycomparer.cpp
    src/registrycomparethread.cpp
    src/registrycomparedialog.cpp
    src/registryreport.cpp
    src/taskframework.cpp
    src/appversion.h
    src/comparethread.h
    src/binarysession.h
    src/commandline.h
    src/explorerintegration.h
    src/comparewindow.h
    src/binaryreport.h
    src/binaryreportdialog.h
    src/diagnosticreport.h
    src/settingsdialog.h
    src/comparesession.h
    src/compareworkspace.h
    src/diffoverviewwidget.h
    src/pairedresultview.h
    src/responsivecommandbar.h
    src/workflowux.h
    src/filesearcher.h
    src/filesearchthread.h
    src/filereplacer.h
    src/filereplacethread.h
    src/maskedpattern.h
    src/filecomparer.h
    src/foldercomparer.h
    src/foldercomparethread.h
    src/foldercomparedialog.h
    src/helpdialog.h
    src/hexviewwidget.h
    src/third_party/qhexedit2/chunks.h
    src/third_party/qhexedit2/commands.h
    src/folderreport.h
    src/foldercopy.h
    src/htmltableparser.h
    src/foldercopythread.h
    src/folderoperation.h
    src/folderoperationthread.h
    src/foldersync.h
    src/foldermerge.h
    src/foldermergedialog.h
    src/textcomparer.h
    src/texteditfile.h
    src/texteditdialog.h
    src/textmerger.h
    src/textmergethread.h
    src/textmergedialog.h
    src/textcomparethread.h
    src/texttask.h
    src/textcomparedialog.h
    src/textreport.h
    src/imagecomparer.h
    src/imagecomparethread.h
    src/imagecomparedialog.h
    src/archivecomparer.h
    src/archivereport.h
    src/archivecomparethread.h
    src/archivecomparedialog.h
    src/tablecomparer.h
    src/xlsx_table_adapter.h
    src/tablecomparethread.h
    src/tablecomparedialog.h
    src/tablereport.h
    src/executablecomparer.h
    src/executablecomparethread.h
    src/executablecomparedialog.h
    src/executablereport.h
    src/formatregistry.h
    src/mediacomparer.h
    src/mediacomparethread.h
    src/mediacomparedialog.h
    src/mediareport.h
    src/registrycomparer.h
    src/registrycomparethread.h
    src/registrycomparedialog.h
    src/registryreport.h
    src/taskframework.h
)

add_library(bfc_core STATIC ${BFC_CORE_SOURCES})
target_include_directories(bfc_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(bfc_core PUBLIC
    Qt6::Core
    Qt6::Core5Compat
    Qt6::Gui
    Qt6::Qml
    Qt6::QuickControls2
    Qt6::QuickWidgets
    Qt6::Widgets
)
target_link_libraries(bfc_core PUBLIC bfc_qxlsx)
target_compile_options(bfc_core PRIVATE /utf-8)
target_link_libraries(bfc_core PUBLIC version)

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
target_link_libraries(Compare PRIVATE bfc_core)
target_link_libraries(Compare PRIVATE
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
    README.md
    BEYOND_COMPARE_PARITY.md
    OPEN_SOURCE_REFERENCES.md
    THIRD_PARTY_NOTICES.md
    VERSION.txt
    DESTINATION .
)
install(FILES assets/app_icon_1024.png DESTINATION . RENAME icon_preview.png)
install(DIRECTORY docs DESTINATION .
    PATTERN "references" EXCLUDE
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
target_link_libraries(performance_benchmark PRIVATE bfc_core)
target_compile_options(performance_benchmark PRIVATE /utf-8)
set_target_properties(performance_benchmark PROPERTIES
    OUTPUT_NAME CompareLargeFileValidation
)
install(TARGETS performance_benchmark RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES tools/run_large_file.ps1 DESTINATION validation)
install(FILES tools/manage_explorer_integration.ps1 DESTINATION tools)

enable_testing()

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

function(add_bfc_test directory target source_stem)
    add_executable(${target} "${directory}/test_${source_stem}.cpp")
    target_link_libraries(${target} PRIVATE bfc_core Qt6::Test)
    target_compile_options(${target} PRIVATE /utf-8)
    if(target STREQUAL "test_comparewindow_ui")
        add_test(NAME ${target}
            COMMAND pwsh -NoProfile
                -File "${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_runtime.ps1"
                -Mode UiTest
                -ScaleFactor 1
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

add_bfc_test(archive_tests test_archivecomparer archivecomparer)
add_bfc_test(archive_ui_tests test_archivecomparedialog archivecomparedialog)
add_bfc_test(binary_report_tests test_binaryreport binaryreport)
add_bfc_test(cli_process_tests test_cli_process cli_process)
add_bfc_test(commandline_tests test_commandline commandline)
add_bfc_test(compare_window_ui_tests test_comparewindow_ui comparewindow)
target_sources(test_comparewindow_ui PRIVATE compare_app/compare_resources.qrc)
set_tests_properties(test_comparewindow_ui PROPERTIES
    SKIP_REGULAR_EXPRESSION "UITEST_SKIPPED_HOST_LIMIT"
    ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_QUICK_BACKEND=software")
add_bfc_test(executable_report_tests test_executablereport executablereport)
add_bfc_test(executable_tests test_executablecomparer executablecomparer)
add_bfc_test(executable_ui_tests test_executablecomparedialog executablecomparedialog)
add_bfc_test(explorer_integration_tests test_explorerintegration explorerintegration)
target_sources(test_executablecomparer PRIVATE executable_tests/test_version.rc)
target_sources(test_executablecomparedialog PRIVATE executable_ui_tests/test_version.rc)
add_bfc_test(folder_copy_tests test_foldercopy foldercopy)
add_bfc_test(folder_operation_tests test_folderoperation folderoperation)
add_bfc_test(folder_report_tests test_folderreport folderreport)
add_bfc_test(folder_sync_tests test_foldersync foldersync)
add_bfc_test(folder_merge_tests test_foldermerge foldermerge)
add_bfc_test(folder_tests test_foldercomparer foldercomparer)
add_bfc_test(folder_ui_tests test_foldercomparedialog foldercomparedialog)
add_bfc_test(folder_merge_ui_tests test_foldermergedialog foldermergedialog)
add_bfc_test(image_tests test_imagecomparer imagecomparer)
add_bfc_test(image_ui_tests test_imagecomparedialog imagecomparedialog)
add_bfc_test(media_tests test_mediacomparer mediacomparer)
add_bfc_test(media_ui_tests test_mediacomparedialog mediacomparedialog)
add_bfc_test(registry_tests test_registrycomparer registrycomparer)
add_bfc_test(registry_ui_tests test_registrycomparedialog registrycomparedialog)
add_bfc_test(responsive_ui_tests test_responsivecommands responsivecommands)
target_sources(test_responsivecommands PRIVATE compare_app/compare_resources.qrc)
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
add_bfc_test(search_tests test_filesearcher filesearcher)
add_bfc_test(session_tests test_comparesession comparesession)
add_bfc_test(workspace_tests test_compareworkspace compareworkspace)
add_bfc_test(table_report_tests test_tablereport tablereport)
add_bfc_test(table_tests test_tablecomparer tablecomparer)
add_bfc_test(table_ui_tests test_tablecomparedialog tablecomparedialog)
add_bfc_test(xlsx_adapter_tests test_xlsx_adapter xlsx_adapter)
add_bfc_test(tests test_demscanner demscanner)
target_sources(test_demscanner PRIVATE src/demscanner.cpp src/demscanner.h)
add_bfc_test(tests test_formatregistry formatregistry)
add_bfc_test(tests test_htmltableparser htmltableparser)
add_bfc_test(text_edit_tests test_texteditfile texteditfile)
add_bfc_test(text_edit_ui_tests test_texteditdialog texteditdialog)
add_bfc_test(text_merge_tests test_textmerger textmerger)
add_bfc_test(text_merge_ui_tests test_textmergedialog textmergedialog)
add_bfc_test(text_report_tests test_textreport textreport)
add_bfc_test(text_tests test_textcomparer textcomparer)
add_bfc_test(text_ui_tests test_textcomparedialog textcomparedialog)
target_sources(test_textcomparedialog PRIVATE compare_app/compare_resources.qrc)
add_bfc_test(task_framework_tests test_taskframework taskframework)

set_target_properties(test_cli_process PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/cli_process_tests/release"
)
add_dependencies(test_cli_process Compare)
