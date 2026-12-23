cmake_minimum_required(VERSION 3.25)

project(Compare VERSION 7.7.0.0 LANGUAGES CXX RC)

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

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt" BFC_VERSION_TXT)
string(FIND "${BFC_VERSION_TXT}" "Software-Version: v${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}" BFC_VTXT_POS)
if(BFC_VTXT_POS EQUAL -1)
    message(FATAL_ERROR "CMake project version and VERSION.txt disagree: expected v${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}")
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/shell_ext/AppxManifest.xml")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/shell_ext/AppxManifest.xml" BFC_APPX_XML)
    string(FIND "${BFC_APPX_XML}" "Version=\"${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}.0\"" BFC_APPX_POS)
    if(BFC_APPX_POS EQUAL -1)
        message(FATAL_ERROR "CMake project version and shell_ext/AppxManifest.xml disagree: expected ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}.0")
    endif()
endif()

option(BFC_ENABLE_PCH "Enable Qt Widgets precompiled headers for faster local builds" ON)
option(BFC_ENABLE_ASAN "Enable MSVC AddressSanitizer (/fsanitize=address) for memory safety verification" OFF)
option(BFC_ENABLE_SCCACHE "Auto-enable sccache when compatible with MSVC /showIncludes encoding" ON)

if(BFC_ENABLE_SCCACHE AND NOT CMAKE_CXX_COMPILER_LAUNCHER AND NOT BFC_ENABLE_ASAN)
    set(_bfc_sccache_showincludes_safe TRUE)
    if(MSVC AND NOT CMAKE_CL_SHOWINCLUDES_PREFIX MATCHES "^[ -~]*$")
        set(_bfc_sccache_showincludes_safe FALSE)
    endif()
    if(_bfc_sccache_showincludes_safe)
        file(GLOB BFC_WINGET_SCCACHE_DIRS "$ENV{LOCALAPPDATA}/Microsoft/WinGet/Packages/Mozilla.sccache*/sccache*")
        find_program(BFC_SCCACHE_PROGRAM sccache
            HINTS "$ENV{LOCALAPPDATA}/Microsoft/WinGet/Links" ${BFC_WINGET_SCCACHE_DIRS})
        if(BFC_SCCACHE_PROGRAM)
            set(CMAKE_CXX_COMPILER_LAUNCHER "${BFC_SCCACHE_PROGRAM}")
            set(BFC_ENABLE_PCH OFF CACHE BOOL "" FORCE)
            message(STATUS "Compiler cache enabled: ${BFC_SCCACHE_PROGRAM} (PCH auto-disabled for max cache hit)")
        endif()
    else()
        message(STATUS "Compiler cache auto-disabled: non-ASCII MSVC /showIncludes prefix breaks Ninja header deps under sccache (PCH remains enabled)")
    endif()
endif()

if(BFC_ENABLE_ASAN)
    add_compile_options(/fsanitize=address /Z7)
    set(BFC_ENABLE_PCH OFF CACHE BOOL "" FORCE)
    message(STATUS "MSVC AddressSanitizer enabled (/fsanitize=address)")
endif()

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
    src/winhandle.h
    src/binarysession.cpp
    src/binarysession.h
    src/formatregistry.cpp
    src/formatregistry.h
    src/textcodec.cpp
    src/textcodec.h
)
target_include_directories(bfc_domain PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_options(bfc_domain PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_link_libraries(bfc_domain
    PUBLIC Qt6::Core
    PRIVATE Qt6::Core5Compat
)

# --- Layer 1.5: bfc_io (atomic document writing & file snapshot base) ---

add_library(bfc_io STATIC
    src/atomicdocumentwriter.cpp
    src/atomicdocumentwriter.h
)
target_compile_options(bfc_io PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_link_libraries(bfc_io PUBLIC bfc_domain)

# --- Layer 2: bfc_algorithms (comparison, merge, sync, search, file ops) ---

add_library(bfc_algorithms STATIC
    src/archivecomparer.cpp
    src/archivecomparer.h
    src/archivecomparer_internal.h
    src/archivecomparer_tar.cpp
    src/archiveextract.cpp
    src/archiveextract.h
    src/archivewriter.cpp
    src/archivewriter_tar.cpp
    src/archivewriter.h
    src/binarypatch.cpp
    src/binarypatch.h
    src/executablecomparer.cpp
    src/executablecomparer.h
    src/externalconverter.cpp
    src/externalconverter.h
    src/filecomparer.cpp
    src/filecomparer.h
    src/filereplacer.cpp
    src/filereplacer.h
    src/filesearcher.cpp
    src/filesearcher.h
    src/folderalignoverride.cpp
    src/folderalignoverride.h
    src/foldercomparer.cpp
    src/foldercomparer.h
    src/foldercomparer_internal.h
    src/foldercomparer_parallel.cpp
    src/foldersnapshot.cpp
    src/foldercopy.cpp
    src/foldercopy.h
    src/folderincremental.cpp
    src/folderincremental.h
    src/foldermerge.cpp
    src/foldermerge.h
    src/folderoperation.cpp
    src/folderoperation.h
    src/folderrename.cpp
    src/folderrename.h
    src/foldersync.cpp
    src/foldersync.h
    src/imagealign.cpp
    src/imagealign.h
    src/imagecomparer.cpp
    src/imagecomparer.h
    src/imagemetadata.cpp
    src/imagemetadata.h
    src/linediff.cpp
    src/linediff.h
    src/mediacomparer.cpp
    src/mediacomparer.h
    src/mediacomparer_internal.h
    src/mediacomparer_mp4.cpp
    src/mediacover.cpp
    src/mediacover.h
    src/peauthenticode.cpp
    src/peauthenticode.h
    src/registrycomparer.cpp
    src/registrycomparer.h
    src/tablecomparer.cpp
    src/tablecomparer_sort.cpp
    src/tablecomparer.h
    src/tablecomparer_internal.h
    src/tablecomparer_reader.cpp
    src/tablecomparer_value.cpp
    src/tableedit.cpp
    src/tablefixedwidth.cpp
    src/tablefixedwidth.h
    src/textalignmap.cpp
    src/textalignmap.h
    src/textcomparer.cpp
    src/textcomparer.h
    src/textcomparer_internal.h
    src/textcomparer_reader.cpp
    src/textmovedetect.cpp
    src/textmovedetect.h
    src/textincrementaldiff.cpp
    src/textincrementaldiff.h
    src/document_extractor.cpp
    src/document_extractor.h
    src/structuredsemantic.h
    src/structured_formats.cpp
    src/structured_yaml.cpp
    src/structured_toml.cpp
    src/structured_diff.cpp
    src/structured_history.cpp
    src/structured_patch.cpp
    src/textcomparer_structured.cpp
    src/texteditfile.cpp
    src/texteditfile.h
    src/textlexer.cpp
    src/textlexer.h
    src/textlexer_extra.cpp
    src/textlexer_internal.h
    src/textlexer_tables.cpp
    src/textmerger.cpp
    src/textmerger.h
    src/textmerger_resolve.cpp
    src/textmerger_resolve.h
    src/textpatch.cpp
    src/textpatch.h
    src/textrulepresets.cpp
    src/textrulepresets.h
    src/textwindowreader.cpp
    src/textwindowreader.h
)
target_compile_options(bfc_algorithms PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_link_libraries(bfc_algorithms
    PUBLIC bfc_io Qt6::Gui
    PRIVATE Qt6::ZlibPrivate version crypt32
)

# --- Layer 3: bfc_execution (task lifecycle, cancellation, workers, sinks) ---

add_library(bfc_execution STATIC
    src/asynctaskhost.cpp
    src/asynctaskhost.h
    src/texttask.cpp
    src/texttask.h
)
target_compile_options(bfc_execution PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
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
    src/consolecancel.cpp
    src/consolecancel.h
    src/crashdump.cpp
    src/crashdump.h
    src/diagnosticreport.cpp
    src/diagnosticreport.h
    src/executablereport.cpp
    src/executablereport.h
    src/explorerintegration.cpp
    src/explorerintegration.h
    src/externaltoolconfig.cpp
    src/externaltoolconfig.h
    src/folderreport.cpp
    src/folderreport.h
    src/folderpatch.cpp
    src/folderpatch.h
    src/htmlreport2.cpp
    src/htmlreport2.h
    src/htmltableparser.cpp
    src/htmltableparser.h
    src/jsonl_table_adapter.cpp
    src/jsonl_table_adapter.h
    src/sqlite_table_adapter.cpp
    src/sqlite_table_adapter.h
    src/mediareport.cpp
    src/mediareport.h
    src/registryreport.cpp
    src/registryreport.h
    src/regsnapshot.cpp
    src/regsnapshot.h
    src/tableadapter.cpp
    src/tableadapter.h
    src/tablereport.cpp
    src/tablereport.h
    src/textreport.cpp
    src/textreport.h
    src/xlsx_stream_reader.cpp
    src/xlsx_stream_reader.h
    src/xlsx_number_format.cpp
    src/xlsx_number_format.h
    src/xlsx_table_adapter.cpp
    src/xlsx_table_adapter.h
    src/ods_table_adapter.cpp
    src/ods_table_adapter.h
)
target_compile_options(bfc_infrastructure PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_link_libraries(bfc_infrastructure
    PUBLIC bfc_execution
    PRIVATE bfc_qxlsx advapi32
)

# --- Layer 5: bfc_application (headless CLI & workflow orchestration) ---

add_library(bfc_application STATIC
    src/cliautomation.cpp
    src/cliautomation.h
    src/commandline.cpp
    src/commandline.h
    src/commandline_internal.h
    src/commandline_modes.cpp
    src/scriptengine.cpp
    src/scriptengine.h
    src/scriptengine_reports.cpp
    src/scriptengine_reports.h
    src/workflowrouter.cpp
    src/workflowrouter.h
)
target_compile_options(bfc_application PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_link_libraries(bfc_application PUBLIC bfc_infrastructure)

# --- Layer 6: Modular UI layer (bfc_ui_kit + 6 isolated feature modules + bfc_shell) ---

add_library(bfc_ui_kit STATIC
    ui/kit/apptheme.cpp
    ui/kit/apptheme.h
    ui/kit/apptheme_icons.cpp
    ui/kit/apptheme_internal.h
    ui/kit/appleproxystyle.cpp
    ui/kit/appleproxystyle.h
    ui/kit/apptheme_qss.cpp
    ui/kit/apptheme_win.cpp
    ui/kit/colorswatchwidget.cpp
    ui/kit/colorswatchwidget.h
    ui/kit/configbundle.cpp
    ui/kit/qss_icons.qrc
    ui/kit/configbundle.h
    ui/kit/diffoverviewwidget.cpp
    ui/kit/diffoverviewwidget.h
    ui/kit/dropoverlay.cpp
    ui/kit/dropoverlay.h
    ui/kit/emptystateoverlay.cpp
    ui/kit/emptystateoverlay.h
    ui/kit/iworkflowpage.h
    ui/kit/pairedresultview.cpp
    ui/kit/pairedresultview.h
    ui/kit/pairedresultview_overview.h
    ui/kit/pathhistory.cpp
    ui/kit/pathhistory.h
    ui/kit/preferencesbus.cpp
    ui/kit/preferencesbus.h
    ui/kit/printbus.cpp
    ui/kit/printbus.h
    ui/kit/responsivecommandbar.cpp
    ui/kit/responsivecommandbar.h
    ui/kit/segmentedgroup.cpp
    ui/kit/segmentedgroup.h
    ui/kit/sessiondefaults.cpp
    ui/kit/sessiondefaults.h
    ui/kit/settingsstore.cpp
    ui/kit/settingsstore.h
    ui/kit/smoothscroll.cpp
    ui/kit/smoothscroll.h
    ui/kit/titlebar.cpp
    ui/kit/titlebar.h
    ui/kit/toastwidget.cpp
    ui/kit/toastwidget.h
    ui/kit/toggleswitch.cpp
    ui/kit/toggleswitch.h
    ui/kit/workflowfactory.cpp
    ui/kit/workflowfactory.h
    ui/kit/workflowux.cpp
    ui/kit/workflowux.h
)
target_include_directories(bfc_ui_kit PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ui/kit")
target_compile_options(bfc_ui_kit PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_kit PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_kit
    PUBLIC bfc_application Qt6::Widgets
    PRIVATE Qt6::PrintSupport Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Svg
)

add_library(bfc_ui_binary STATIC
    ui/binary/binary_factory.cpp
    ui/binary/binarycomparepage.cpp
    ui/binary/binarycomparepage.h
    ui/binary/binarycomparerunner.cpp
    ui/binary/binarycomparerunner.h
    ui/binary/binarypatchcontroller.cpp
    ui/binary/binarypatchcontroller.h
    ui/binary/binaryreportdialog.cpp
    ui/binary/binaryreportdialog.h
    ui/binary/binarywidgets.cpp
    ui/binary/binarywidgets.h
    ui/binary/hexinspectorbar.cpp
    ui/binary/hexinspectorbar.h
    ui/binary/hexsearchbar.cpp
    ui/binary/hexsearchbar.h
    ui/binary/hexviewwidget.cpp
    ui/binary/hexviewwidget.h
    ui/binary/hexviewwidget_edit.cpp
    ui/binary/hexviewwidget_internal.h
)
target_include_directories(bfc_ui_binary PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ui/binary")
target_compile_options(bfc_ui_binary PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_binary PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_binary
    PUBLIC bfc_ui_kit
    PRIVATE bfc_qhexedit2
)

add_library(bfc_ui_text STATIC
    ui/text/externalconverterdialog.cpp
    ui/text/externalconverterdialog.h
    ui/text/semanticdiffmodel.cpp
    ui/text/semanticdiffmodel.h
    ui/text/structuredtreepanel.cpp
    ui/text/structuredtreepanel.h
    ui/text/text_factory.cpp
    ui/text/textaligncontroller.cpp
    ui/text/textaligncontroller.h
    ui/text/textcomparedialog.cpp
    ui/text/textcomparedialog.h
    ui/text/textcomparemenubar.cpp
    ui/text/textcomparemenubar.h
    ui/text/textcomparetaskrunner.cpp
    ui/text/textcomparetaskrunner.h
    ui/text/textcomparewidgets.cpp
    ui/text/textcomparewidgets.h
    ui/text/texteditcontroller.cpp
    ui/text/texteditcontroller.h
    ui/text/textfindbar.cpp
    ui/text/textfindbar.h
    ui/text/textpreviewedit.cpp
    ui/text/textpreviewedit.h
    ui/text/textsessioncodec.cpp
    ui/text/textsessioncodec.h
    ui/text/textstructuredbridge.cpp
    ui/text/textstructuredbridge.h
    ui/text/textvisualhighlighter.cpp
    ui/text/textvisualhighlighter.h
    ui/text/textwraplayout.h
    ui/text/textmergedialog.cpp
    ui/text/textmergedialog.h
    ui/text/textmergestatecontroller.cpp
    ui/text/textmergestatecontroller.h
    ui/text/textmergevisualcontroller.cpp
    ui/text/textmergevisualcontroller.h
    ui/text/textmergewidgets.cpp
    ui/text/textmergewidgets.h
    ui/text/textpatchdialog.cpp
    ui/text/textpatchdialog.h
    ui/text/textrulepresetsdialog.cpp
    ui/text/textrulepresetsdialog.h
    ui/text/textsyntax.cpp
    ui/text/textsyntax.h
)
target_include_directories(bfc_ui_text PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ui/text")
target_compile_options(bfc_ui_text PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_text PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_text PUBLIC bfc_ui_kit)

add_library(bfc_ui_folder STATIC
    ui/folder/folder_factory.cpp
    ui/folder/folderactionexecutor.cpp
    ui/folder/folderactionexecutor.h
    ui/folder/folderalignoverridedialog.cpp
    ui/folder/folderalignoverridedialog.h
    ui/folder/folderarchiveops.cpp
    ui/folder/folderarchiveops.h
    ui/folder/folderbatchrenamedialog.cpp
    ui/folder/folderbatchrenamedialog.h
    ui/folder/foldercomparedialog.cpp
    ui/folder/foldercomparedialog.h
    ui/folder/foldercontextmenubuilder.cpp
    ui/folder/foldercontextmenubuilder.h
    ui/folder/folderfilterbar.cpp
    ui/folder/folderfilterbar.h
    ui/folder/folderresultmodel.cpp
    ui/folder/folderresultmodel.h
    ui/folder/foldersessioncodec.cpp
    ui/folder/foldersessioncodec.h
    ui/folder/foldersyncpanel.cpp
    ui/folder/foldersyncpanel.h
    ui/folder/foldertouchdialog.cpp
    ui/folder/foldertouchdialog.h
    ui/folder/foldertreecontroller.cpp
    ui/folder/foldertreecontroller.h
    ui/folder/folderwidgets.cpp
    ui/folder/folderwidgets.h
    ui/folder/foldermergedialog.cpp
    ui/folder/foldermergedialog.h
    ui/folder/foldermergedialog_ops.cpp
)
target_include_directories(bfc_ui_folder PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ui/folder")
target_compile_options(bfc_ui_folder PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_folder PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_folder PUBLIC bfc_ui_kit)

add_library(bfc_ui_table STATIC
    ui/table/table_factory.cpp
    ui/table/tablecelldelegate.cpp
    ui/table/tablecelldelegate.h
    ui/table/tablecomparedialog.cpp
    ui/table/tablecomparedialog.h
    ui/table/tableeditcontroller.cpp
    ui/table/tableeditcontroller.h
    ui/table/tablegridmodel.cpp
    ui/table/tablegridmodel.h
    ui/table/tablegridview.cpp
    ui/table/tablegridview.h
    ui/table/tablehelpers.cpp
    ui/table/tablehelpers.h
    ui/table/tableoverviewbar.cpp
    ui/table/tableoverviewbar.h
    ui/table/tableresultmodel.cpp
    ui/table/tableresultmodel.h
    ui/table/tablesheetcoordinator.cpp
    ui/table/tablesheetcoordinator.h
)
target_include_directories(bfc_ui_table PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ui/table")
target_compile_options(bfc_ui_table PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_table PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_table PUBLIC bfc_ui_kit)

add_library(bfc_ui_image STATIC
    ui/image/image_factory.cpp
    ui/image/imageblendcanvas.cpp
    ui/image/imageblendcanvas.h
    ui/image/imagecomparedialog.cpp
    ui/image/imagecomparedialog.h
    ui/image/imagecomparerunner.cpp
    ui/image/imagecomparerunner.h
    ui/image/imageflickercontroller.cpp
    ui/image/imageflickercontroller.h
    ui/image/imagemetadatapanel.cpp
    ui/image/imagemetadatapanel.h
    ui/image/imageviewportcontroller.cpp
    ui/image/imageviewportcontroller.h
    ui/image/imageworkbenchlayout.cpp
    ui/image/imageworkbenchlayout.h
)
target_include_directories(bfc_ui_image PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ui/image")
target_compile_options(bfc_ui_image PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_image PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_image PUBLIC bfc_ui_kit)

add_library(bfc_ui_viewers STATIC
    ui/viewers/viewers_factory.cpp
    ui/viewers/archivecomparedialog.cpp
    ui/viewers/archivecomparedialog_tree.cpp
    ui/viewers/archivecomparedialog.h
    ui/viewers/archivecomparedialog_model.cpp
    ui/viewers/archivecomparedialog_model.h
    ui/viewers/archivewriteactions.cpp
    ui/viewers/archivewriteactions.h
    ui/viewers/executablecomparedialog.cpp
    ui/viewers/executablecomparedialog.h
    ui/viewers/executablecomparedialog_model.cpp
    ui/viewers/executablecomparedialog_model.h
    ui/viewers/mediacomparedialog.cpp
    ui/viewers/mediacomparedialog.h
    ui/viewers/mediacomparedialog_model.h
    ui/viewers/mediacoverpanel.cpp
    ui/viewers/mediacoverpanel.h
    ui/viewers/registrycomparedialog.cpp
    ui/viewers/registrycomparedialog.h
    ui/viewers/registrycomparedialog_model.cpp
    ui/viewers/registrycomparedialog_model.h
)
target_include_directories(bfc_ui_viewers PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ui/viewers")
target_compile_options(bfc_ui_viewers PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_viewers PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_viewers PUBLIC bfc_ui_kit)

add_library(bfc_shell STATIC
    ui/shell/cmdpalette.cpp
    ui/shell/cmdpalette.h
    ui/shell/comparewindow.cpp
    ui/shell/comparewindow.h
    ui/shell/comparewindow_events.cpp
    ui/shell/folderchildnavigator.cpp
    ui/shell/folderchildnavigator.h
    ui/shell/tabsessionstore.cpp
    ui/shell/tabsessionstore.h
    ui/shell/windowdroprouter.cpp
    ui/shell/windowdroprouter.h
    ui/shell/windowmenuactionbinder.cpp
    ui/shell/windowmenuactionbinder.h
    ui/shell/helpdialog.cpp
    ui/shell/helpdialog.h
    ui/shell/settingsdialog.cpp
    ui/shell/settingsdialog.h
    ui/shell/settingsintegrationpage.cpp
    ui/shell/settingsintegrationpage.h
)
target_include_directories(bfc_shell PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ui/shell")
target_compile_options(bfc_shell PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_shell PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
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

# --- Build-time Architecture & Legacy Ratchet Guards (AGENTS.md §1 & §5.2) ---
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/legacy_guards.cmake")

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
target_compile_options(Compare PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(Compare PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)

set_source_files_properties(compare_app/ModernNavigation.qml PROPERTIES
    QT_RESOURCE_ALIAS ModernNavigation.qml
)
set_source_files_properties(compare_app/HomeSessionRail.qml PROPERTIES
    QT_RESOURCE_ALIAS HomeSessionRail.qml
)
set_source_files_properties(compare_app/HomeSessionDetailCard.qml PROPERTIES
    QT_RESOURCE_ALIAS HomeSessionDetailCard.qml
)
set_source_files_properties(compare_app/HomeDropZone.qml PROPERTIES
    QT_RESOURCE_ALIAS HomeDropZone.qml
)
qt_add_qml_module(Compare
    URI Compare.Modern
    VERSION 1.0
    QML_FILES
        compare_app/ModernNavigation.qml
        compare_app/HomeSessionRail.qml
        compare_app/HomeSessionDetailCard.qml
        compare_app/HomeDropZone.qml
    RESOURCE_PREFIX /qt/qml
)

include(GNUInstallDirs)
set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
set(CMAKE_INSTALL_UCRT_LIBRARIES TRUE)
include(InstallRequiredSystemLibraries)
install(TARGETS Compare RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(WIN32)
    add_library(CompareShellExt SHARED
        shell_ext/shell_ext_guids.h
        shell_ext/shell_ext_logic.h
        shell_ext/shell_ext_logic.cpp
        shell_ext/explorer_command.h
        shell_ext/explorer_command.cpp
        shell_ext/dllmain.cpp
        shell_ext/CompareShellExt.def
    )
    target_compile_definitions(CompareShellExt PRIVATE
        UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
    )
    target_compile_options(CompareShellExt PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
    target_link_libraries(CompareShellExt PRIVATE
        ole32 shell32 shlwapi advapi32 uuid
    )
    set_target_properties(CompareShellExt PROPERTIES
        PREFIX ""
        OUTPUT_NAME "CompareShellExt"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    install(TARGETS CompareShellExt RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES shell_ext/AppxManifest.xml DESTINATION shell_ext)
endif()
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

if(BFC_ENABLE_PCH)
    foreach(bfc_pch_target IN ITEMS
            bfc_ui_kit bfc_ui_binary bfc_ui_text bfc_ui_folder
            bfc_ui_table bfc_ui_image bfc_ui_viewers bfc_shell)
        target_precompile_headers(${bfc_pch_target} PRIVATE
            <QColor>
            <QEvent>
            <QFont>
            <QJsonObject>
            <QLayout>
            <QList>
            <QObject>
            <QPainter>
            <QString>
            <QWidget>
        )
    endforeach()
endif()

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
        -ShellExtensionDll $<TARGET_FILE:CompareShellExt>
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
        if(layer MATCHES "^bfc_ui_(.+)$")
            set(ui_mod_dir "${CMAKE_MATCH_1}")
            if(NOT ui_mod_dir STREQUAL "kit")
                target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ui/${ui_mod_dir}")
            endif()
        endif()
    else()
        target_link_libraries(${target} PRIVATE ${layer} Qt6::Test)
        bfc_assert_no_forbidden_deps(${target} FORBIDDEN ${BFC_UI_AND_QML_DEPS})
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
                -File "${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_runtime.ps1"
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
    elseif(layer MATCHES "^bfc_(.+)$")
        list(APPEND bfc_test_labels "t1_core" "core_${CMAKE_MATCH_1}")
    endif()
    if(bfc_test_labels)
        set_tests_properties(${target} PROPERTIES LABELS "${bfc_test_labels}")
    endif()
endfunction()

# T1 Domain, I/O & Algorithm tests (verified zero Widgets/QML/QXlsx linkage)
add_bfc_test(tests/t1_core/formatregistry_tests test_formatregistry formatregistry bfc_domain)
add_bfc_test(tests/t1_core/atomic_writer_tests test_atomicdocumentwriter atomicdocumentwriter bfc_io)

add_bfc_test(tests/t1_core/text_edit_tests test_texteditfile texteditfile bfc_algorithms)
add_bfc_test(tests/t1_core/binary_patch_tests test_binarypatch binarypatch bfc_algorithms)
add_bfc_test(tests/t1_core/document_extractor_tests test_document_extractor document_extractor bfc_algorithms)
target_link_libraries(test_document_extractor PRIVATE Qt6::ZlibPrivate)
add_bfc_test(tests/t1_core/structured_diff_tests test_structured_diff structured_diff bfc_algorithms)

add_bfc_test(tests/t1_core/executable_tests test_executablecomparer executablecomparer bfc_algorithms)
target_sources(test_executablecomparer PRIVATE tests/t1_core/executable_tests/test_version.rc)
add_bfc_test(tests/t1_core/folder_copy_tests test_foldercopy foldercopy bfc_algorithms)
add_bfc_test(tests/t1_core/folder_merge_tests test_foldermerge foldermerge bfc_algorithms)
add_bfc_test(tests/t1_core/folder_operation_tests test_folderrename folderrename bfc_algorithms)
add_bfc_test(tests/t1_core/folder_sync_tests test_foldersync foldersync bfc_algorithms)
add_bfc_test(tests/t1_core/folder_tests test_foldercomparer foldercomparer bfc_algorithms)
add_bfc_test(tests/t1_core/image_tests test_imagecomparer imagecomparer bfc_algorithms)
add_bfc_test(tests/t1_core/search_tests test_filesearcher filesearcher bfc_algorithms)
add_bfc_test(tests/t1_core/table_tests test_tablecomparer tablecomparer bfc_algorithms)
add_bfc_test(tests/t1_core/text_merge_tests test_textmerger textmerger bfc_algorithms)
add_bfc_test(tests/t1_core/text_align_tests test_textalignmap textalignmap bfc_algorithms)
add_bfc_test(tests/t1_core/text_patch_tests test_textpatch textpatch bfc_algorithms)
add_bfc_test(tests/t1_core/text_tests test_textcomparer textcomparer bfc_algorithms)
add_bfc_test(tests/t1_core/text_tests test_textincrementaldiff textincrementaldiff bfc_algorithms)

# T1 Execution tests (verified zero Widgets/QML/QXlsx linkage)
add_bfc_test(tests/t1_core/folder_operation_tests test_folderoperation folderoperation bfc_execution)
add_bfc_test(tests/t1_core/foundation_tests test_foundation foundation bfc_execution)

# T1 Infrastructure tests (verified zero Widgets/QML linkage)
add_bfc_test(tests/t1_core/archive_tests test_archivecomparer archivecomparer bfc_infrastructure)
add_bfc_test(tests/t1_core/archive_tests test_archivewriter archivewriter bfc_algorithms)
add_bfc_test(tests/t1_core/binary_report_tests test_binaryreport binaryreport bfc_infrastructure)
add_bfc_test(tests/t1_core/executable_report_tests test_executablereport executablereport bfc_infrastructure)
add_bfc_test(tests/t1_core/explorer_integration_tests test_explorerintegration explorerintegration bfc_infrastructure)
add_bfc_test(tests/t1_core/folder_report_tests test_folderreport folderreport bfc_infrastructure)
add_bfc_test(tests/t1_core/folder_incremental_tests test_folderincremental folderincremental bfc_infrastructure)
add_bfc_test(tests/t1_core/media_tests test_mediacomparer mediacomparer bfc_infrastructure)
add_bfc_test(tests/t1_core/registry_tests test_registrycomparer registrycomparer bfc_infrastructure)
add_bfc_test(tests/t1_core/session_tests test_comparesession comparesession bfc_infrastructure)
add_bfc_test(tests/t1_core/workspace_tests test_compareworkspace compareworkspace bfc_infrastructure)
add_bfc_test(tests/t1_core/table_report_tests test_tablereport tablereport bfc_infrastructure)
add_bfc_test(tests/t1_core/htmltableparser_tests test_htmltableparser htmltableparser bfc_infrastructure)
# Intentional test-only link: test fixture encodes GB18030 HTML via QTextCodec (Qt6::Core5Compat)
target_link_libraries(test_htmltableparser PRIVATE Qt6::Core5Compat)
add_bfc_test(tests/t1_core/text_report_tests test_textreport textreport bfc_infrastructure)
add_bfc_test(tests/t1_core/async_task_host_tests test_asynctaskhost asynctaskhost bfc_infrastructure)
add_bfc_test(tests/t1_core/xlsx_adapter_tests test_xlsx_adapter xlsx_adapter bfc_infrastructure)
# Intentional test-only link: test constructs real .xlsx workbooks using QXlsx::Document
target_link_libraries(test_xlsx_adapter PRIVATE bfc_qxlsx)
add_bfc_test(tests/t1_core/sqlite_adapter_tests test_sqlite_table_adapter sqlite_table_adapter bfc_infrastructure)

# T1 Application / CLI tests (verified zero Widgets/QML linkage)
add_bfc_test(tests/t1_core/commandline_tests test_commandline commandline bfc_application)
add_bfc_test(tests/t1_core/cli_process_tests test_cli_process cli_process bfc_application)
add_bfc_test(tests/t1_core/script_engine_tests test_scriptengine scriptengine bfc_application)
add_dependencies(test_scriptengine Compare)

# T2 Isolated Module UI tests (each links ONLY its own module + bfc_ui_test_support)
add_bfc_test(tests/t2_ui/binary_ui_tests test_binarycomparepage binarycomparepage bfc_ui_binary)
add_bfc_test(tests/t2_ui/archive_ui_tests test_archivecomparedialog archivecomparedialog bfc_ui_viewers)
add_bfc_test(tests/t2_ui/executable_ui_tests test_executablecomparedialog executablecomparedialog bfc_ui_viewers)
target_sources(test_executablecomparedialog PRIVATE tests/t2_ui/executable_ui_tests/test_version.rc)
add_bfc_test(tests/t2_ui/media_ui_tests test_mediacomparedialog mediacomparedialog bfc_ui_viewers)
add_bfc_test(tests/t2_ui/registry_ui_tests test_registrycomparedialog registrycomparedialog bfc_ui_viewers)
add_bfc_test(tests/t2_ui/folder_ui_tests test_foldercomparedialog foldercomparedialog bfc_ui_folder)
add_bfc_test(tests/t2_ui/folder_merge_ui_tests test_foldermergedialog foldermergedialog bfc_ui_folder)
add_bfc_test(tests/t2_ui/image_ui_tests test_imagecomparedialog imagecomparedialog bfc_ui_image)
add_bfc_test(tests/t2_ui/table_ui_tests test_tablecomparedialog tablecomparedialog bfc_ui_table)
# Intentional test-only link: E2E verifies real multi-sheet .xlsx atomic writeback
target_link_libraries(test_tablecomparedialog PRIVATE bfc_qxlsx)
add_bfc_test(tests/t2_ui/text_live_edit_ui_tests test_textliveedit textliveedit bfc_ui_text)
add_bfc_test(tests/t2_ui/text_merge_ui_tests test_textmergedialog textmergedialog bfc_ui_text)
add_bfc_test(tests/t2_ui/text_ui_tests test_textcomparedialog textcomparedialog bfc_ui_text)
target_sources(test_textcomparedialog PRIVATE
    tests/t2_ui/text_ui_tests/test_textcomparedialog.h
    tests/t2_ui/text_ui_tests/test_textcomparedialog_common.cpp
    tests/t2_ui/text_ui_tests/test_textcomparedialog_nav.cpp
    tests/t2_ui/text_ui_tests/test_textcomparedialog_editing.cpp
    tests/t2_ui/text_ui_tests/test_textcomparedialog_advanced.cpp
    compare_app/compare_resources.qrc)
add_bfc_test(tests/t2_ui/kit_ui_tests test_apptheme_kit apptheme_kit bfc_ui_kit)
add_bfc_test(tests/t2_ui/printbus_ui_tests test_printbus printbus bfc_ui_kit)
# Intentional test-only link: verifies PrintBus PDF export against real Binary/Image widgets
target_link_libraries(test_printbus PRIVATE bfc_ui_binary bfc_ui_image)
target_include_directories(test_printbus PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/binary"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/image")

# T3 Shell integration tests (bfc_shell + bfc_ui_test_support)
add_bfc_test(tests/t3_shell/compare_window_ui_tests test_comparewindow_ui comparewindow bfc_shell)
target_sources(test_comparewindow_ui PRIVATE
    tests/t3_shell/compare_window_ui_tests/test_comparewindow.h
    tests/t3_shell/compare_window_ui_tests/test_comparewindow_drops.cpp
    tests/t3_shell/compare_window_ui_tests/test_comparewindow_workflows.cpp
    compare_app/compare_resources.qrc)
target_link_libraries(test_comparewindow_ui PRIVATE
    bfc_ui_binary bfc_ui_text bfc_ui_folder bfc_ui_table bfc_ui_image bfc_ui_viewers
    Qt6::QuickWidgets Qt6::Quick Qt6::Qml)
target_include_directories(test_comparewindow_ui PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/binary"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/text"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/folder"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/table"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/image"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/viewers")
if(NOT BFC_OFFSCREEN_TESTS)
    set_tests_properties(test_comparewindow_ui PROPERTIES
        SKIP_REGULAR_EXPRESSION "UITEST_SKIPPED_HOST_LIMIT"
        RESOURCE_LOCK "real_desktop_window"
        ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_QUICK_BACKEND=software")
endif()

add_bfc_test(tests/t3_shell/compare_window_ui_tests test_shell_e2e shell_e2e bfc_shell)
target_sources(test_shell_e2e PRIVATE compare_app/compare_resources.qrc)
target_link_libraries(test_shell_e2e PRIVATE
    bfc_ui_binary bfc_ui_text bfc_ui_folder bfc_ui_table bfc_ui_image bfc_ui_viewers
    bfc_qxlsx Qt6::QuickWidgets Qt6::Quick Qt6::Qml)
target_include_directories(test_shell_e2e PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/binary"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/text"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/folder"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/table"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/image"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/viewers")

add_bfc_test(tests/t3_shell/responsive_ui_tests test_responsivecommands responsivecommands bfc_shell)
target_sources(test_responsivecommands PRIVATE compare_app/compare_resources.qrc)
target_link_libraries(test_responsivecommands PRIVATE
    bfc_ui_binary bfc_ui_text bfc_ui_folder bfc_ui_table bfc_ui_image bfc_ui_viewers)
target_include_directories(test_responsivecommands PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/binary"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/text"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/folder"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/table"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/image"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/viewers")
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
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/cli_process_tests/release"
)
add_dependencies(test_cli_process Compare)

if(WIN32)
    add_executable(test_shellext
        tests/t1_core/shell_ext_tests/test_shellext.cpp
        shell_ext/shell_ext_logic.cpp
    )
    target_include_directories(test_shellext PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/shell_ext")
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
