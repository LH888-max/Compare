# --- Build-time Architecture & Legacy Ratchet Guards (AGENTS.md §1 & §5.2) ---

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

# Ratchet guard (AGENTS.md §5.2): count > QUOTA fails (regression), count < QUOTA also fails (forces lowering quota)
function(bfc_assert_guard_ratchet)
    cmake_parse_arguments(PARSE_ARGV 0 ARG "" "NAME;REGEX;QUOTA;COUNT_MODE" "FILES;EXCLUDE")
    if(NOT ARG_COUNT_MODE)
        set(ARG_COUNT_MODE "MATCHES")
    endif()
    set(total_count 0)
    set(offending_details)
    foreach(f IN LISTS ARG_FILES)
        get_filename_component(fname "${f}" NAME)
        if(ARG_EXCLUDE)
            list(FIND ARG_EXCLUDE "${fname}" ex_idx)
            if(NOT ex_idx EQUAL -1)
                continue()
            endif()
        endif()
        file(READ "${f}" content)
        string(REGEX MATCHALL "${ARG_REGEX}" matches "${content}")
        list(LENGTH matches mcount)
        if(mcount GREATER 0)
            if(ARG_COUNT_MODE STREQUAL "FILE_COUNT")
                math(EXPR total_count "${total_count} + 1")
                list(APPEND offending_details "${fname}")
            else()
                math(EXPR total_count "${total_count} + ${mcount}")
                list(APPEND offending_details "${fname}(${mcount})")
            endif()
        endif()
    endforeach()
    if(total_count GREATER ARG_QUOTA)
        message(FATAL_ERROR
            "Legacy guard ratchet EXCEEDED for '${ARG_NAME}': found ${total_count}, quota is ${ARG_QUOTA}. Offenders: ${offending_details}")
    elseif(total_count LESS ARG_QUOTA)
        message(FATAL_ERROR
            "Legacy guard ratchet UNDERSHOT for '${ARG_NAME}': found ${total_count}, quota is ${ARG_QUOTA}. Lower QUOTA in Source/cmake/legacy_guards.cmake to ${total_count} so the ratchet never loosens.")
    endif()
    message(STATUS "Guard ratchet OK: ${ARG_NAME} = ${total_count}/${ARG_QUOTA}")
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

# 1. A5 vertical link guard: headless core chain (bfc_domain -> bfc_io -> bfc_algorithms -> bfc_execution -> bfc_infrastructure -> bfc_application)
bfc_assert_no_forbidden_deps(bfc_domain FORBIDDEN
    Qt6::Gui Qt6::GuiPrivate ${BFC_UI_AND_QML_DEPS}
    bfc_qxlsx bfc_io bfc_algorithms bfc_execution bfc_infrastructure bfc_application)
bfc_assert_no_forbidden_deps(bfc_io FORBIDDEN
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

# 2. A6 horizontal link guard: kit and feature UI modules must remain mutually isolated
bfc_assert_no_forbidden_deps(bfc_ui_kit FORBIDDEN ${BFC_UI_FEATURE_MODULES} bfc_shell)
foreach(ui_mod IN LISTS BFC_UI_FEATURE_MODULES)
    set(other_ui_mods ${BFC_UI_FEATURE_MODULES})
    list(REMOVE_ITEM other_ui_mods "${ui_mod}")
    bfc_assert_no_forbidden_deps(${ui_mod} FORBIDDEN ${other_ui_mods} bfc_shell)
endforeach()

# 3. Tightened A5 source-level whitelist guard: every Qt header included in Source/src/ must be pure QtCore/QtGui/QtCore5Compat
file(GLOB BFC_HEADLESS_CORE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")

set(BFC_ALLOWED_CORE_QT_HEADERS
    QBuffer QByteArray QCommandLineOption QCommandLineParser QCoreApplication
    QCryptographicHash QDataStream QDate QDateTime QDir QDirIterator
    QElapsedTimer QFile QFileInfo QGuiApplication QHash QImage QImageReader
    QIODevice QJsonArray QJsonDocument QJsonObject QJsonParseError QJsonValue
    QLocale QMap QMetaObject QMetaType QObject QPair QProcess QRandomGenerator
    QRect QRegularExpression QSaveFile QScreen QSet QSettings QStandardPaths
    QString QStringConverter QStringDecoder QStringList QSysInfo QTemporaryDir
    QTemporaryFile QTextCodec QTextCursor QTextDocument QTextStream QTextTable
    QtGlobal QThread QTime QTimeZone QtMath QVector QXmlStreamReader
    QXmlStreamWriter
)
foreach(core_file IN LISTS BFC_HEADLESS_CORE_FILES)
    file(READ "${core_file}" core_content)
    string(REGEX MATCHALL "#include[ \t]*<(Q[A-Za-z0-9_]+|Qt[A-Za-z0-9_/]+)>" qt_includes "${core_content}")
    foreach(inc IN LISTS qt_includes)
        string(REGEX REPLACE "^#include[ \t]*<([^>]+)>$" "\\1" hdr "${inc}")
        list(FIND BFC_ALLOWED_CORE_QT_HEADERS "${hdr}" allow_idx)
        if(allow_idx EQUAL -1)
            message(FATAL_ERROR
                "A5 Qt header whitelist violation: '${core_file}' includes disallowed Qt header '<${hdr}>' (not in headless QtCore/QtGui whitelist).")
        endif()
    endforeach()
endforeach()

# 4. Core layer header visibility guard: lower core layers must never #include headers belonging to higher core layers
set(BFC_CORE_LAYER_ORDER
    bfc_domain
    bfc_io
    bfc_algorithms
    bfc_execution
    bfc_infrastructure
    bfc_application
)
foreach(layer IN LISTS BFC_CORE_LAYER_ORDER)
    get_target_property(layer_srcs "${layer}" SOURCES)
    set(BFC_HEADERS_${layer})
    set(BFC_FILES_${layer})
    foreach(src_path IN LISTS layer_srcs)
        if(IS_ABSOLUTE "${src_path}")
            set(abs_path "${src_path}")
        else()
            set(abs_path "${CMAKE_CURRENT_SOURCE_DIR}/${src_path}")
        endif()
        list(APPEND BFC_FILES_${layer} "${abs_path}")
        if(src_path MATCHES "\\.h$")
            get_filename_component(hname "${src_path}" NAME)
            list(APPEND BFC_HEADERS_${layer} "${hname}")
        endif()
    endforeach()
endforeach()

list(LENGTH BFC_CORE_LAYER_ORDER BFC_CORE_LAYER_COUNT)
math(EXPR BFC_CORE_LAYER_LAST "${BFC_CORE_LAYER_COUNT} - 1")
foreach(i RANGE 0 ${BFC_CORE_LAYER_LAST})
    list(GET BFC_CORE_LAYER_ORDER ${i} low_layer)
    math(EXPR next_i "${i} + 1")
    if(next_i LESS_EQUAL BFC_CORE_LAYER_LAST)
        set(forbidden_headers)
        foreach(j RANGE ${next_i} ${BFC_CORE_LAYER_LAST})
            list(GET BFC_CORE_LAYER_ORDER ${j} high_layer)
            list(APPEND forbidden_headers ${BFC_HEADERS_${high_layer}})
        endforeach()
        foreach(src_file IN LISTS BFC_FILES_${low_layer})
            file(READ "${src_file}" src_content)
            foreach(bad_hdr IN LISTS forbidden_headers)
                if(src_content MATCHES "#include[ \t]*\"${bad_hdr}\"")
                    message(FATAL_ERROR
                        "Core layer header-visibility violation: '${src_file}' (in ${low_layer}) includes higher-layer header '\"${bad_hdr}\"'.")
                endif()
            endforeach()
        endforeach()
    endif()
endforeach()

# 5. Legacy ratchet guards (AGENTS.md §5.2)
file(GLOB BFC_SHELL_SOURCE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/shell/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/shell/*.cpp")
file(GLOB_RECURSE BFC_ALL_UI_SOURCE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/*.cpp")

bfc_assert_guard_ratchet(
    NAME "Shell_CancelButton_Scan"
    FILES ${BFC_SHELL_SOURCE_FILES}
    REGEX "CancelButton"
    QUOTA 0
)
bfc_assert_guard_ratchet(
    NAME "Shell_ConcretePage_StaticCast"
    FILES ${BFC_SHELL_SOURCE_FILES}
    REGEX "static_cast[ \t]*<[^>]*(Dialog|Page)[ \t]*\\*>"
    QUOTA 0
)
bfc_assert_guard_ratchet(
    NAME "Shell_TextPageContract"
    FILES ${BFC_SHELL_SOURCE_FILES}
    REGEX "TextPageContract"
    QUOTA 0
)
bfc_assert_guard_ratchet(
    NAME "UI_Direct_QSaveFile"
    FILES ${BFC_ALL_UI_SOURCE_FILES}
    REGEX "QSaveFile"
    QUOTA 0
)
bfc_assert_guard_ratchet(
    NAME "UI_Raw_QThread_Or_LegacyThread"
    FILES ${BFC_ALL_UI_SOURCE_FILES}
    REGEX "(QThread|CompareThread|MergeThread|OperationThread|SearchThread|ReplaceThread)"
    QUOTA 0
)
bfc_assert_guard_ratchet(
    NAME "Src_Raw_QThread_Subclass"
    FILES ${BFC_HEADLESS_CORE_FILES}
    EXCLUDE "asynctaskhost.cpp"
    REGEX ":[ \t]*(public|private|protected)[ \t]+QThread"
    QUOTA 0
)
bfc_assert_guard_ratchet(
    NAME "Application_WindowsHeader"
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/src/commandline.cpp"
    REGEX "(#include[ \t]*<windows\\.h>|SetConsoleCtrlHandler)"
    QUOTA 0
)
bfc_assert_guard_ratchet(
    NAME "UI_Direct_QSettings_OrgApp"
    FILES ${BFC_ALL_UI_SOURCE_FILES}
    EXCLUDE "settingsstore.h"
    REGEX "(QSettings[ \t]*\\([ \t]*QSettings::defaultFormat|QSettings[ \t]+[A-Za-z_][A-Za-z0-9_]*[ \t]*\\;)"
    QUOTA 0
)
bfc_assert_guard_ratchet(
    NAME "Src_Direct_QSaveFile_Files"
    FILES ${BFC_HEADLESS_CORE_FILES}
    EXCLUDE "atomicdocumentwriter.cpp"
    REGEX "QSaveFile"
    COUNT_MODE FILE_COUNT
    QUOTA 18
)

# Also enforce exact whitelist membership for the 18 remaining core files using QSaveFile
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
                "Atomic write violation: '${core_file}' uses QSaveFile directly outside approved whitelist.")
        endif()
    endif()
endforeach()

message(STATUS "A5(Whitelist+LayerHeaders)+A6+Ratchet(9/9) architecture guards verified.")
