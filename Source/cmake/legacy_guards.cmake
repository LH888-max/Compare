# --- Build-time Architecture & Legacy Ratchet Guards (AGENTS.md §1 & §5.2) ---
# Ownership notice: This file is governed by CI SHA-256 integrity verification.
# Implementing agents may RUN builds against it, but MUST NOT weaken or alter it.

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
"Architecture boundary violation: target '${target}' transitively links forbidden dependency '${bad}'.
  Next action: remove '${bad}' from '${target}' link libraries and route cross-module interactions through bfc_ui_kit/IWorkflowPage or bfc_shell signals.")
        endif()
    endforeach()
endfunction()

# Ratchet guard (AGENTS.md §5.2). MODE controls which direction trips the build:
#   EXACT (default): > QUOTA fails (regression) and < QUOTA fails (forces the quota down, never up)
#   MAX:             only > QUOTA fails. Use for ceilings.
#   MIN:             only < QUOTA fails. Use for floors such as test assertion strength.
# DELETE_IN is mandatory whenever MODE is EXACT and QUOTA > 0 (prevents permanent exemptions).
# HINT must be written as the next concrete coding action, not as a vague complaint.
function(bfc_assert_guard_ratchet)
    cmake_parse_arguments(PARSE_ARGV 0 ARG "" "NAME;REGEX;QUOTA;COUNT_MODE;MODE;HINT;DELETE_IN" "FILES;EXCLUDE")
    if(NOT ARG_COUNT_MODE)
        set(ARG_COUNT_MODE "MATCHES")
    endif()
    if(NOT ARG_MODE)
        set(ARG_MODE "EXACT")
    endif()
    if(NOT ARG_HINT)
        message(FATAL_ERROR
"Guard definition error for '${ARG_NAME}': missing HINT parameter.
  Next action: add HINT with the exact corrective action for the implementing agent.")
    endif()
    if(ARG_MODE STREQUAL "EXACT" AND ARG_QUOTA GREATER 0)
        if(NOT ARG_DELETE_IN OR NOT ARG_DELETE_IN MATCHES "^(v[0-9]+\\.[0-9]+\\.[0-9]+-[0-9]+|Arch-[0-9]+)$")
            message(FATAL_ERROR
"Guard definition error for '${ARG_NAME}': QUOTA is ${ARG_QUOTA} (> 0) without a valid DELETE_IN milestone batch (got '${ARG_DELETE_IN}').
  Next action: specify DELETE_IN (e.g., v6.2.0-1 or Arch-7) so non-zero debt cannot become permanent.")
        endif()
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

    set(fail_reason "")
    if(ARG_MODE STREQUAL "MAX")
        if(total_count GREATER ARG_QUOTA)
            set(fail_reason "EXCEEDED")
        endif()
    elseif(ARG_MODE STREQUAL "MIN")
        if(total_count LESS ARG_QUOTA)
            set(fail_reason "WEAKENED")
        endif()
    else()
        if(total_count GREATER ARG_QUOTA)
            set(fail_reason "EXCEEDED")
        elseif(total_count LESS ARG_QUOTA)
            set(fail_reason "UNDERSHOT")
        endif()
    endif()

    if(fail_reason STREQUAL "EXCEEDED")
        message(FATAL_ERROR
"Legacy guard ratchet EXCEEDED for '${ARG_NAME}': found ${total_count}, quota is ${ARG_QUOTA}.
  Offenders: ${offending_details}
  Next action: ${ARG_HINT}")
    elseif(fail_reason STREQUAL "UNDERSHOT")
        message(FATAL_ERROR
"Legacy guard ratchet UNDERSHOT for '${ARG_NAME}': found ${total_count}, quota is ${ARG_QUOTA}.
  Next action: lower QUOTA for '${ARG_NAME}' to ${total_count} in Source/cmake/legacy_guards.cmake now (and update CI SHA-256 with reviewer approval) so the ratchet never loosens.")
    elseif(fail_reason STREQUAL "WEAKENED")
        message(FATAL_ERROR
"Legacy guard floor WEAKENED for '${ARG_NAME}': found ${total_count}, floor is ${ARG_QUOTA}.
  Next action: ${ARG_HINT}")
    endif()

    if(ARG_MODE STREQUAL "MIN")
        message(STATUS "Guard floor OK: ${ARG_NAME} = ${total_count} >= ${ARG_QUOTA}")
    elseif(ARG_DELETE_IN)
        message(STATUS "Guard ratchet OK: ${ARG_NAME} = ${total_count}/${ARG_QUOTA} (delete_in=${ARG_DELETE_IN})")
    else()
        message(STATUS "Guard ratchet OK: ${ARG_NAME} = ${total_count}/${ARG_QUOTA}")
    endif()
endfunction()

# Self-test (AGENTS.md §5.2): a guard that cannot match its own known-bad fixture reports 0
# forever and is therefore vacuous. Every guard regex must pass its fixture through its REGEX.
function(bfc_assert_guard_selftest NAME REGEX FIXTURE)
    if(NOT EXISTS "${FIXTURE}")
        message(FATAL_ERROR
"Guard self-test fixture missing for '${NAME}': ${FIXTURE}
  Next action: add the fixture containing one known-bad sample of '${NAME}'.")
    endif()
    file(READ "${FIXTURE}" self_content)
    string(REGEX MATCH "${REGEX}" self_hit "${self_content}")
    if(self_hit STREQUAL "")
        message(FATAL_ERROR
"Guard self-test FAILED for '${NAME}': its REGEX does not match its own fixture ${FIXTURE}.
  This guard would report 0 forever and is therefore vacuous.
  Next action: widen the REGEX so it matches the sample, then re-run configure.")
    endif()
    message(STATUS "Guard self-test OK: ${NAME}")
endfunction()

set(BFC_GUARD_SELFTEST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/cmake/guard_selftest")

set(BFC_UI_FEATURE_MODULES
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
set(BFC_UI_AND_QML_DEPS
    Qt6::Widgets Qt6::PrintSupport Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::QuickWidgets Qt6::Svg
    bfc_ui_kit ${BFC_UI_FEATURE_MODULES} bfc_shell bfc_qhexedit2
)
set(BFC_HEAVY_TABLE_DEPS bfc_table_adapters bfc_qxlsx bfc_libxls bfc_sqlite bfc_lexbor)

# 1. A5 vertical & heavy-algorithm-domain link guard:
#    bfc_domain -> bfc_io -> {bfc_algo_archive, bfc_algo_table, bfc_algo_media}
#    -> bfc_algo_core / bfc_algo_platform -> bfc_execution -> bfc_infrastructure -> bfc_application
#    plus isolated bfc_table_adapters (heavy QXlsx/libxls/SQLite/Lexbor format adapters)
bfc_assert_no_forbidden_deps(bfc_domain FORBIDDEN
    Qt6::Gui Qt6::GuiPrivate ${BFC_UI_AND_QML_DEPS}
    ${BFC_HEAVY_TABLE_DEPS} bfc_taglib archive_static
    bfc_io bfc_algo_archive bfc_algo_table bfc_algo_core bfc_algo_media bfc_algo_platform bfc_algorithms bfc_execution bfc_infrastructure bfc_application)
bfc_assert_no_forbidden_deps(bfc_io FORBIDDEN
    Qt6::Gui Qt6::GuiPrivate ${BFC_UI_AND_QML_DEPS}
    ${BFC_HEAVY_TABLE_DEPS} bfc_taglib archive_static
    bfc_algo_archive bfc_algo_table bfc_algo_core bfc_algo_media bfc_algo_platform bfc_algorithms bfc_execution bfc_infrastructure bfc_application)
bfc_assert_no_forbidden_deps(bfc_algo_archive FORBIDDEN
    Qt6::Gui Qt6::GuiPrivate ${BFC_UI_AND_QML_DEPS}
    ${BFC_HEAVY_TABLE_DEPS} bfc_taglib
    bfc_algo_table bfc_algo_core bfc_algo_media bfc_algo_platform bfc_execution bfc_infrastructure bfc_application)
bfc_assert_no_forbidden_deps(bfc_algo_table FORBIDDEN
    Qt6::Gui Qt6::GuiPrivate ${BFC_UI_AND_QML_DEPS}
    ${BFC_HEAVY_TABLE_DEPS} bfc_taglib archive_static
    bfc_algo_archive bfc_algo_core bfc_algo_media bfc_algo_platform bfc_execution bfc_infrastructure bfc_application)
bfc_assert_no_forbidden_deps(bfc_table_adapters FORBIDDEN
    ${BFC_UI_AND_QML_DEPS}
    bfc_taglib archive_static
    bfc_algo_archive bfc_algo_core bfc_algo_media bfc_algo_platform bfc_execution bfc_infrastructure bfc_application)
bfc_assert_no_forbidden_deps(bfc_algo_core FORBIDDEN
    Qt6::Gui Qt6::GuiPrivate ${BFC_UI_AND_QML_DEPS}
    ${BFC_HEAVY_TABLE_DEPS} bfc_taglib
    bfc_algo_table bfc_algo_media bfc_algo_platform bfc_execution bfc_infrastructure bfc_application)
bfc_assert_no_forbidden_deps(bfc_algo_media FORBIDDEN
    ${BFC_UI_AND_QML_DEPS}
    ${BFC_HEAVY_TABLE_DEPS} archive_static
    bfc_algo_archive bfc_algo_table bfc_algo_core bfc_algo_platform bfc_execution bfc_infrastructure bfc_application)
bfc_assert_no_forbidden_deps(bfc_algo_platform FORBIDDEN
    Qt6::Gui Qt6::GuiPrivate ${BFC_UI_AND_QML_DEPS}
    ${BFC_HEAVY_TABLE_DEPS} bfc_taglib archive_static
    bfc_algo_archive bfc_algo_core bfc_algo_media bfc_execution bfc_infrastructure bfc_application)
bfc_assert_no_forbidden_deps(bfc_execution FORBIDDEN
    Qt6::Gui Qt6::GuiPrivate ${BFC_UI_AND_QML_DEPS}
    ${BFC_HEAVY_TABLE_DEPS} bfc_taglib
    bfc_algo_table bfc_algo_media bfc_algo_platform bfc_infrastructure bfc_application)
bfc_assert_no_forbidden_deps(bfc_infrastructure FORBIDDEN
    ${BFC_UI_AND_QML_DEPS}
    ${BFC_HEAVY_TABLE_DEPS} bfc_application)
bfc_assert_no_forbidden_deps(bfc_application FORBIDDEN
    ${BFC_UI_AND_QML_DEPS})

# 2. A6 horizontal link guard: kit and all 9 feature UI modules must remain mutually isolated
#    and must never depend on bfc_application (CLI/script layer); non-table UI modules never pull heavy table adapters.
bfc_assert_no_forbidden_deps(bfc_ui_kit FORBIDDEN
    ${BFC_UI_FEATURE_MODULES} bfc_shell bfc_application ${BFC_HEAVY_TABLE_DEPS})
foreach(ui_mod IN LISTS BFC_UI_FEATURE_MODULES)
    set(other_ui_mods ${BFC_UI_FEATURE_MODULES})
    list(REMOVE_ITEM other_ui_mods "${ui_mod}")
    if(ui_mod STREQUAL "bfc_ui_table")
        bfc_assert_no_forbidden_deps(${ui_mod} FORBIDDEN ${other_ui_mods} bfc_shell bfc_application)
    else()
        bfc_assert_no_forbidden_deps(${ui_mod} FORBIDDEN ${other_ui_mods} bfc_shell bfc_application ${BFC_HEAVY_TABLE_DEPS})
    endif()
endforeach()

# 2b. A6 viewer micro-library header-visibility isolation (prevents cross-includes inside shared ui/viewers/ directory)
set(BFC_VIEWER_MICRO_LIBS bfc_ui_archive bfc_ui_executable bfc_ui_media bfc_ui_registry)
foreach(vlib IN LISTS BFC_VIEWER_MICRO_LIBS)
    get_target_property(v_srcs "${vlib}" SOURCES)
    get_target_property(v_dir "${vlib}" SOURCE_DIR)
    set(BFC_VIEWER_HEADERS_${vlib})
    set(BFC_VIEWER_FILES_${vlib})
    foreach(src_path IN LISTS v_srcs)
        if(IS_ABSOLUTE "${src_path}")
            set(abs_path "${src_path}")
        else()
            set(abs_path "${v_dir}/${src_path}")
        endif()
        list(APPEND BFC_VIEWER_FILES_${vlib} "${abs_path}")
        if(src_path MATCHES "\\.h$")
            get_filename_component(hname "${src_path}" NAME)
            list(APPEND BFC_VIEWER_HEADERS_${vlib} "${hname}")
        endif()
    endforeach()
endforeach()
foreach(vlib IN LISTS BFC_VIEWER_MICRO_LIBS)
    set(other_v_headers)
    foreach(other_vlib IN LISTS BFC_VIEWER_MICRO_LIBS)
        if(NOT other_vlib STREQUAL vlib)
            list(APPEND other_v_headers ${BFC_VIEWER_HEADERS_${other_vlib}})
        endif()
    endforeach()
    foreach(src_file IN LISTS BFC_VIEWER_FILES_${vlib})
        file(READ "${src_file}" src_content)
        foreach(bad_hdr IN LISTS other_v_headers)
            if(src_content MATCHES "#include[ \t]*\"${bad_hdr}\"")
                message(FATAL_ERROR
"A6 viewer micro-library header-visibility violation: '${src_file}' (in ${vlib}) includes header '\"${bad_hdr}\"' from another viewer micro-library.
  Next action: remove '\"${bad_hdr}\"' from '${src_file}' and keep archive/executable/media/registry strictly isolated.")
            endif()
        endforeach()
    endforeach()
endforeach()

# 3. Tightened RECURSIVE A5 source-level whitelist guard (only src/third_party/ excluded)
file(GLOB_RECURSE BFC_HEADLESS_CORE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
list(FILTER BFC_HEADLESS_CORE_FILES EXCLUDE REGEX "/src/third_party/")

set(BFC_ALLOWED_CORE_QT_HEADERS
    QBuffer QByteArray QCommandLineOption QCommandLineParser QCoreApplication
    QCryptographicHash QDataStream QDate QDateTime QDir QDirIterator
    QElapsedTimer QFile QFileInfo QGuiApplication QHash QImage QImageReader
    QIODevice QJsonArray QJsonDocument QJsonObject QJsonParseError QJsonValue
    QLocale QMap QMetaObject QMetaType QObject QPair QPointer QProcess QRandomGenerator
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
"A5 Qt header whitelist violation: '${core_file}' includes disallowed Qt header '<${hdr}>' (not in headless QtCore/QtGui whitelist).
  Next action: remove '<${hdr}>' from '${core_file}' or move UI-dependent code into Source/ui/<module>/ (never create subdirectories under Source/src/ to bypass A5).")
        endif()
    endforeach()
endforeach()

# 3b. v7.7.1 Source/src subdirectory organization & zero precompiled third_party binary guard
file(GLOB BFC_FLAT_SRC_ROOT_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
if(BFC_FLAT_SRC_ROOT_FILES)
    message(FATAL_ERROR
"Source/src/ flat-file violation: found files directly under Source/src/: ${BFC_FLAT_SRC_ROOT_FILES}
  Next action: place all headless core sources inside one of the 9 business subdirectories under Source/src/ (core/binary/text/folder/table/archive/media/platform/cli).")
endif()

file(GLOB_RECURSE BFC_THIRD_PARTY_PRECOMPILED CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/*.dll"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/*.lib"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/*.exe"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/*.obj"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/*.a"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/*.so"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/*.dylib")
if(BFC_THIRD_PARTY_PRECOMPILED)
    message(FATAL_ERROR
"Third-party precompiled binary violation: found binary artifacts in Source/src/third_party/: ${BFC_THIRD_PARTY_PRECOMPILED}
  Next action: compile third-party dependencies strictly from C/C++ source code with zero precompiled binaries (AGENTS.md §3.3).")
endif()

# 4. Core layer header visibility guard: lower core layers must never #include headers belonging to higher core layers
set(BFC_CORE_LAYER_ORDER
    bfc_domain
    bfc_io
    bfc_algo_archive
    bfc_algo_table
    bfc_algo_media
    bfc_algo_core
    bfc_algo_platform
    bfc_execution
    bfc_infrastructure
    bfc_table_adapters
    bfc_application
)
foreach(layer IN LISTS BFC_CORE_LAYER_ORDER)
    get_target_property(layer_srcs "${layer}" SOURCES)
    get_target_property(layer_dir "${layer}" SOURCE_DIR)
    set(BFC_HEADERS_${layer})
    set(BFC_FILES_${layer})
    foreach(src_path IN LISTS layer_srcs)
        if(IS_ABSOLUTE "${src_path}")
            set(abs_path "${src_path}")
        else()
            set(abs_path "${layer_dir}/${src_path}")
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
"Core layer header-visibility violation: '${src_file}' (in ${low_layer}) includes higher-layer header '\"${bad_hdr}\"'.
  Next action: remove '\"${bad_hdr}\"' from '${src_file}', invert the dependency via callback/struct in '${low_layer}', or place '${src_file}' in the appropriate higher core layer.")
                endif()
            endforeach()
        endforeach()
    endif()
endforeach()

# Also enforce sibling heavy-domain isolation across algorithm libraries
function(bfc_assert_no_included_headers consumer_layer forbidden_layer reason)
    foreach(src_file IN LISTS BFC_FILES_${consumer_layer})
        file(READ "${src_file}" src_content)
        foreach(bad_hdr IN LISTS BFC_HEADERS_${forbidden_layer})
            if(src_content MATCHES "#include[ \t]*\"${bad_hdr}\"")
                message(FATAL_ERROR
"Core algorithm decoupling violation: '${src_file}' (in ${consumer_layer}) includes ${reason} header '\"${bad_hdr}\"' (from ${forbidden_layer}).
  Next action: keep ${forbidden_layer} headers strictly isolated from ${consumer_layer}.")
            endif()
        endforeach()
    endforeach()
endfunction()

bfc_assert_no_included_headers(bfc_algo_table bfc_algo_archive "archive domain")
bfc_assert_no_included_headers(bfc_algo_media bfc_algo_archive "archive domain")
bfc_assert_no_included_headers(bfc_algo_media bfc_algo_table "table domain")
bfc_assert_no_included_headers(bfc_algo_core bfc_algo_table "table domain")
bfc_assert_no_included_headers(bfc_algo_core bfc_algo_media "media/GUI domain")
bfc_assert_no_included_headers(bfc_algo_platform bfc_algo_archive "archive domain")
bfc_assert_no_included_headers(bfc_algo_platform bfc_algo_core "core domain")
bfc_assert_no_included_headers(bfc_algo_platform bfc_algo_media "media/GUI domain")
bfc_assert_no_included_headers(bfc_execution bfc_algo_table "table domain")
bfc_assert_no_included_headers(bfc_execution bfc_algo_media "media/GUI domain")
bfc_assert_no_included_headers(bfc_table_adapters bfc_algo_archive "archive domain")
bfc_assert_no_included_headers(bfc_table_adapters bfc_algo_core "core domain")
bfc_assert_no_included_headers(bfc_table_adapters bfc_algo_media "media/GUI domain")
bfc_assert_no_included_headers(bfc_table_adapters bfc_algo_platform "platform domain")
bfc_assert_no_included_headers(bfc_table_adapters bfc_execution "execution layer")
bfc_assert_no_included_headers(bfc_table_adapters bfc_infrastructure "infrastructure layer")

# 5. Legacy ratchet guards + mandatory self-tests (AGENTS.md §5.2)
file(GLOB_RECURSE BFC_SHELL_SOURCE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/shell/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/shell/*.cpp")
file(GLOB_RECURSE BFC_ALL_UI_SOURCE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/*.cpp")
file(GLOB_RECURSE BFC_COMPARE_APP_CPP_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/compare_app/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/compare_app/*.cpp")
file(GLOB_RECURSE BFC_COMPARE_APP_QML_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/compare_app/*.qml")
file(GLOB_RECURSE BFC_SHELL_EXT_SOURCE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/shell_ext/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/shell_ext/*.cpp")
file(GLOB_RECURSE BFC_ALL_TEST_CPP_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")

set(BFC_REGEX_CANCEL_BUTTON "CancelButton")
bfc_assert_guard_selftest("Shell_CancelButton_Scan" "${BFC_REGEX_CANCEL_BUTTON}" "${BFC_GUARD_SELFTEST_DIR}/shell_cancel_button.txt")
bfc_assert_guard_ratchet(
    NAME "Shell_CancelButton_Scan"
    FILES ${BFC_SHELL_SOURCE_FILES}
    REGEX "${BFC_REGEX_CANCEL_BUTTON}"
    QUOTA 0
    HINT "Replace findChild(*CancelButton) with IWorkflowPage* c = workflowContract(page); c->isBusy() / c->requestCancel()."
)

# Type-name ratchet (cannot be bypassed by switching static_cast -> qobject_cast / C-style cast)
set(BFC_REGEX_SHELL_CONCRETE_TYPES "(FolderCompare(Page|Dialog)|TextCompare(Page|Dialog)|BinaryComparePage|ImageCompare(Page|Dialog)|TableCompare(Page|Dialog)|ArchiveCompare(Page|Dialog)|ExecutableCompare(Page|Dialog)|MediaCompare(Page|Dialog)|RegistryCompare(Page|Dialog)|FolderMerge(Page|Dialog)|TextMerge(Page|Dialog))")
bfc_assert_guard_selftest("Shell_ConcretePageTypeRefs" "${BFC_REGEX_SHELL_CONCRETE_TYPES}" "${BFC_GUARD_SELFTEST_DIR}/shell_concrete_cast.txt")
bfc_assert_guard_ratchet(
    NAME "Shell_ConcretePageTypeRefs"
    FILES ${BFC_SHELL_SOURCE_FILES}
    REGEX "${BFC_REGEX_SHELL_CONCRETE_TYPES}"
    QUOTA 0
    HINT "Use IWorkflowPage* c = workflowContract(page) and workflowfactory instead of referencing concrete page types in Source/ui/shell/. Do NOT switch cast syntax to bypass this guard."
)

set(BFC_REGEX_SHELL_CONCRETE_INCLUDES "#include[ \t]*\"(foldercompare(page|dialog)|textcompare(page|dialog)|binarycomparepage|imagecompare(page|dialog)|tablecompare(page|dialog)|archivecompare(page|dialog)|executablecompare(page|dialog)|mediacompare(page|dialog)|registrycompare(page|dialog)|foldermerge(page|dialog)|textmerge(page|dialog))\\.h\"")
bfc_assert_guard_selftest("Shell_ConcretePageIncludes" "${BFC_REGEX_SHELL_CONCRETE_INCLUDES}" "${BFC_GUARD_SELFTEST_DIR}/shell_concrete_include.txt")
bfc_assert_guard_ratchet(
    NAME "Shell_ConcretePageIncludes"
    FILES ${BFC_SHELL_SOURCE_FILES}
    REGEX "${BFC_REGEX_SHELL_CONCRETE_INCLUDES}"
    QUOTA 0
    HINT "Do not include concrete page headers in Source/ui/shell/. Route creation through workflowfactory.h and capabilities through IWorkflowPage."
)

set(BFC_REGEX_TEXT_PAGE_CONTRACT "TextPageContract")
bfc_assert_guard_selftest("Shell_TextPageContract" "${BFC_REGEX_TEXT_PAGE_CONTRACT}" "${BFC_GUARD_SELFTEST_DIR}/text_page_contract.txt")
bfc_assert_guard_ratchet(
    NAME "Shell_TextPageContract"
    FILES ${BFC_SHELL_SOURCE_FILES}
    REGEX "${BFC_REGEX_TEXT_PAGE_CONTRACT}"
    QUOTA 0
    HINT "TextPageContract is removed; put all page contract methods directly on IWorkflowPage."
)

set(BFC_REGEX_SHELL_FINDCHILD_PATH "findChild[ \t]*<[ \t]*(QLineEdit|QComboBox)[ \t]*\\*>")
bfc_assert_guard_selftest("Shell_FindChildPath_Forbidden" "${BFC_REGEX_SHELL_FINDCHILD_PATH}" "${BFC_GUARD_SELFTEST_DIR}/shell_findchild_path.txt")
bfc_assert_guard_ratchet(
    NAME "Shell_FindChildPath_Forbidden"
    FILES ${BFC_SHELL_SOURCE_FILES}
    REGEX "${BFC_REGEX_SHELL_FINDCHILD_PATH}"
    QUOTA 0
    HINT "Do not look up page path widgets via findChild<QLineEdit*/QComboBox*> in Source/ui/shell/. Use IWorkflowPage::openWorkflowPair / handleDropPaths."
)

set(BFC_REGEX_UI_QSAVEFILE "QSaveFile")
bfc_assert_guard_selftest("UI_Direct_QSaveFile" "${BFC_REGEX_UI_QSAVEFILE}" "${BFC_GUARD_SELFTEST_DIR}/ui_qsavefile.txt")
bfc_assert_guard_ratchet(
    NAME "UI_Direct_QSaveFile"
    FILES ${BFC_ALL_UI_SOURCE_FILES} ${BFC_COMPARE_APP_CPP_FILES} ${BFC_SHELL_EXT_SOURCE_FILES}
    REGEX "${BFC_REGEX_UI_QSAVEFILE}"
    QUOTA 0
    HINT "Route UI file writes through atomicwriter::writeBytes / writeStream / writeTextDocument in Source/src/atomicdocumentwriter.h."
)

set(BFC_REGEX_UI_THREAD "(QThread|CompareThread|MergeThread|OperationThread|SearchThread|ReplaceThread)")
bfc_assert_guard_selftest("UI_Raw_QThread_Or_LegacyThread" "${BFC_REGEX_UI_THREAD}" "${BFC_GUARD_SELFTEST_DIR}/ui_thread.txt")
bfc_assert_guard_ratchet(
    NAME "UI_Raw_QThread_Or_LegacyThread"
    FILES ${BFC_ALL_UI_SOURCE_FILES} ${BFC_COMPARE_APP_CPP_FILES} ${BFC_SHELL_EXT_SOURCE_FILES}
    REGEX "${BFC_REGEX_UI_THREAD}"
    QUOTA 0
    HINT "Run background work through AsyncTaskHost (Source/src/asynctaskhost.h). Never introduce raw QThread subclasses in UI modules."
)

set(BFC_REGEX_SRC_THREAD_SUBCLASS ":[ \t]*(public|private|protected)[ \t]+QThread")
bfc_assert_guard_selftest("Src_Raw_QThread_Subclass" "${BFC_REGEX_SRC_THREAD_SUBCLASS}" "${BFC_GUARD_SELFTEST_DIR}/src_thread_subclass.txt")
bfc_assert_guard_ratchet(
    NAME "Src_Raw_QThread_Subclass"
    FILES ${BFC_HEADLESS_CORE_FILES}
    EXCLUDE "asynctaskhost.cpp"
    REGEX "${BFC_REGEX_SRC_THREAD_SUBCLASS}"
    QUOTA 0
    HINT "AsyncTaskHost::WorkerThread is the only permitted QThread subclass. Express background tasks as callables launched by AsyncTaskHost."
)

set(BFC_REGEX_APP_WIN_HEADER "(#include[ \t]*<windows\\.h>|SetConsoleCtrlHandler)")
bfc_assert_guard_selftest("Application_WindowsHeader" "${BFC_REGEX_APP_WIN_HEADER}" "${BFC_GUARD_SELFTEST_DIR}/windows_header.txt")
bfc_assert_guard_ratchet(
    NAME "Application_WindowsHeader"
    FILES ${BFC_FILES_bfc_application}
    REGEX "${BFC_REGEX_APP_WIN_HEADER}"
    QUOTA 0
    HINT "Use consolecancel::ScopedCancelGuard (Source/src/platform/consolecancel.h) in bfc_infrastructure; keep OS API headers out of bfc_application."
)

set(BFC_REGEX_UI_SETTINGS "(QSettings[ \t]*\\([ \t]*QSettings::defaultFormat|QSettings[ \t]+[A-Za-z_][A-Za-z0-9_]*[ \t]*\\;)")
bfc_assert_guard_selftest("UI_Direct_QSettings_OrgApp" "${BFC_REGEX_UI_SETTINGS}" "${BFC_GUARD_SELFTEST_DIR}/ui_settings.txt")
bfc_assert_guard_ratchet(
    NAME "UI_Direct_QSettings_OrgApp"
    FILES ${BFC_ALL_UI_SOURCE_FILES} ${BFC_COMPARE_APP_CPP_FILES}
    EXCLUDE "settingsstore.h"
    REGEX "${BFC_REGEX_UI_SETTINGS}"
    QUOTA 0
    HINT "Open user settings via settingsstore::open() (Source/ui/kit/settingsstore.h) instead of constructing QSettings directly."
)

set(BFC_REGEX_SHELLEXT_QT "#include[ \t]*<(Q[A-Za-z0-9_]+|Qt[A-Za-z0-9_/]+)>")
bfc_assert_guard_selftest("ShellExt_QtHeader_Forbidden" "${BFC_REGEX_SHELLEXT_QT}" "${BFC_GUARD_SELFTEST_DIR}/shell_ext_qt_header.txt")
bfc_assert_guard_ratchet(
    NAME "ShellExt_QtHeader_Forbidden"
    FILES ${BFC_SHELL_EXT_SOURCE_FILES}
    REGEX "${BFC_REGEX_SHELLEXT_QT}"
    QUOTA 0
    HINT "CompareShellExt.dll must remain pure Win32/COM with zero Qt dependencies."
)

set(BFC_REGEX_COMPAREAPP_RAW_MUTEX "HANDLE[ \t]+[A-Za-z_][A-Za-z0-9_]*[ \t]*=[ \t]*CreateMutexW")
bfc_assert_guard_selftest("CompareApp_Raw_CreateMutex" "${BFC_REGEX_COMPAREAPP_RAW_MUTEX}" "${BFC_GUARD_SELFTEST_DIR}/compare_app_raw_mutex.txt")
bfc_assert_guard_ratchet(
    NAME "CompareApp_Raw_CreateMutex"
    FILES ${BFC_COMPARE_APP_CPP_FILES}
    REGEX "${BFC_REGEX_COMPAREAPP_RAW_MUTEX}"
    QUOTA 0
    HINT "Wrap Win32 mutex handles in RAII (e.g. ScopedNamedMutex) so early returns cannot leak handles."
)

set(BFC_NON_KIT_UI_SOURCE_FILES ${BFC_ALL_UI_SOURCE_FILES})
list(FILTER BFC_NON_KIT_UI_SOURCE_FILES EXCLUDE REGEX "/ui/kit/")

set(BFC_REGEX_UI_FEATURE_QSETTINGS "QSettings")
bfc_assert_guard_selftest("UI_Feature_Direct_QSettings" "${BFC_REGEX_UI_FEATURE_QSETTINGS}" "${BFC_GUARD_SELFTEST_DIR}/ui_feature_qsettings.txt")
bfc_assert_guard_ratchet(
    NAME "UI_Feature_Direct_QSettings"
    FILES ${BFC_NON_KIT_UI_SOURCE_FILES}
    REGEX "${BFC_REGEX_UI_FEATURE_QSETTINGS}"
    QUOTA 0
    HINT "Route UI/Shell preference reads and writes through typed APIs in Source/ui/kit/settingsstore.{h,cpp} instead of referencing QSettings directly."
)

set(BFC_REGEX_LEGACY_TASKFRAMEWORK "(taskframework\\.h|CompareTaskController|TaskMemoryBudget|TaskScheduler|MemorySink|FileSink|CompareAdapter)")
bfc_assert_guard_selftest("Src_Legacy_TaskFramework_Forbidden" "${BFC_REGEX_LEGACY_TASKFRAMEWORK}" "${BFC_GUARD_SELFTEST_DIR}/legacy_taskframework.txt")
bfc_assert_guard_ratchet(
    NAME "Src_Legacy_TaskFramework_Forbidden"
    FILES ${BFC_HEADLESS_CORE_FILES} ${BFC_ALL_UI_SOURCE_FILES}
    REGEX "${BFC_REGEX_LEGACY_TASKFRAMEWORK}"
    QUOTA 0
    HINT "Legacy taskframework has been retired. Use comparetask::AsyncTaskHost (Source/src/asynctaskhost.h) for all background execution."
)

file(GLOB_RECURSE BFC_UI_TEST_CPP_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/t2_ui/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/t3_shell/*.cpp")
set(BFC_REGEX_RAW_QTEST_MAIN "QTEST_MAIN[ \t]*\\(")
bfc_assert_guard_selftest("Tests_UI_Raw_QTestMain_Forbidden" "${BFC_REGEX_RAW_QTEST_MAIN}" "${BFC_GUARD_SELFTEST_DIR}/test_raw_qtestmain.txt")
bfc_assert_guard_ratchet(
    NAME "Tests_UI_Raw_QTestMain_Forbidden"
    FILES ${BFC_UI_TEST_CPP_FILES}
    REGEX "${BFC_REGEX_RAW_QTEST_MAIN}"
    QUOTA 0
    HINT "All T2/T3 UI tests must bootstrap via bfctest::BfcUiTestApp (Source/test_support/bfc_ui_test_support.h) instead of QTEST_MAIN."
)

file(GLOB_RECURSE BFC_ALL_TEST_SOURCE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
set(BFC_REGEX_EXTERNAL_TAR_WINSQLITE "(tar\\.exe|winsqlite3)")
bfc_assert_guard_selftest("V771_NO_EXTERNAL_TAR_OR_WINSQLITE" "${BFC_REGEX_EXTERNAL_TAR_WINSQLITE}" "${BFC_GUARD_SELFTEST_DIR}/v771_external_tar_winsqlite.txt")
bfc_assert_guard_ratchet(
    NAME "V771_NO_EXTERNAL_TAR_OR_WINSQLITE"
    FILES ${BFC_HEADLESS_CORE_FILES} ${BFC_ALL_UI_SOURCE_FILES} ${BFC_COMPARE_APP_CPP_FILES} ${BFC_SHELL_EXT_SOURCE_FILES} ${BFC_ALL_TEST_SOURCE_FILES}
    REGEX "${BFC_REGEX_EXTERNAL_TAR_WINSQLITE}"
    QUOTA 0
    HINT "Never invoke host tar.exe or winsqlite3.dll (including tests); use embedded static libarchive and static SQLite (AGENTS.md §3.3)."
)

file(GLOB_RECURSE BFC_PROD_CMAKE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/CMakeLists.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*/CMakeLists.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/*/CMakeLists.txt")
list(FILTER BFC_PROD_CMAKE_FILES EXCLUDE REGEX "/src/third_party/")

set(BFC_REGEX_OPS_FAKE_SPLIT "_ops\\.(cpp|h)")
bfc_assert_guard_selftest("V771_NO_OPS_FAKE_SPLIT" "${BFC_REGEX_OPS_FAKE_SPLIT}" "${BFC_GUARD_SELFTEST_DIR}/v771_ops_fake_split.txt")
bfc_assert_guard_ratchet(
    NAME "V771_NO_OPS_FAKE_SPLIT"
    FILES ${BFC_PROD_CMAKE_FILES} ${BFC_HEADLESS_CORE_FILES} ${BFC_ALL_UI_SOURCE_FILES} ${BFC_COMPARE_APP_CPP_FILES} ${BFC_SHELL_EXT_SOURCE_FILES}
    REGEX "${BFC_REGEX_OPS_FAKE_SPLIT}"
    QUOTA 0
    HINT "Extract cohesive sub-modules/controllers with domain-meaningful names instead of *_ops.cpp fake splits (AGENTS.md §2.5)."
)
file(GLOB_RECURSE BFC_OPS_FAKE_SPLIT_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*_ops.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*_ops.h")
list(FILTER BFC_OPS_FAKE_SPLIT_FILES EXCLUDE REGEX "/src/third_party/")
if(BFC_OPS_FAKE_SPLIT_FILES)
    message(FATAL_ERROR
"Fake-split file violation (V771_NO_OPS_FAKE_SPLIT): found *_ops.cpp/*_ops.h on disk: ${BFC_OPS_FAKE_SPLIT_FILES}
  Next action: replace *_ops.cpp with a cohesive, domain-named sub-module.")
endif()

set(BFC_REGEX_RAW_WIN32_HANDLE "(RegOpenKeyEx[AW]?|RegCreateKeyEx[AW]?|RegCloseKey|LoadLibraryEx[AW]?|LoadLibrary[AW]?|FreeLibrary|CertCloseStore|CryptMsgClose|CertFreeCertificateContext)[ \t]*\\(")
bfc_assert_guard_selftest("V771_NO_RAW_WIN32_HANDLE" "${BFC_REGEX_RAW_WIN32_HANDLE}" "${BFC_GUARD_SELFTEST_DIR}/v771_raw_win32_handle.txt")
bfc_assert_guard_ratchet(
    NAME "V771_NO_RAW_WIN32_HANDLE"
    FILES ${BFC_HEADLESS_CORE_FILES} ${BFC_ALL_UI_SOURCE_FILES} ${BFC_COMPARE_APP_CPP_FILES} ${BFC_SHELL_EXT_SOURCE_FILES}
    EXCLUDE "winhandle.h"
    REGEX "${BFC_REGEX_RAW_WIN32_HANDLE}"
    QUOTA 0
    HINT "Wrap all Win32 registry, library, and kernel handles in winraii::* RAII types from Source/src/core/winhandle.h (AGENTS.md §3.5)."
)

set(BFC_REGEX_SRC_QSETTINGS "QSettings")
bfc_assert_guard_selftest("V771_Src_Direct_QSettings" "${BFC_REGEX_SRC_QSETTINGS}" "${BFC_GUARD_SELFTEST_DIR}/v771_src_qsettings.txt")
bfc_assert_guard_ratchet(
    NAME "V771_Src_Direct_QSettings"
    FILES ${BFC_HEADLESS_CORE_FILES}
    EXCLUDE "settingsstore.h" "settingsstore.cpp"
    REGEX "${BFC_REGEX_SRC_QSETTINGS}"
    QUOTA 0
    HINT "Headless core files outside Source/src/core/settingsstore.{h,cpp} must never reference QSettings directly (AGENTS.md §2)."
)

bfc_assert_guard_ratchet(
    NAME "Src_Direct_QSaveFile_Files"
    FILES ${BFC_HEADLESS_CORE_FILES}
    EXCLUDE "atomicdocumentwriter.cpp"
    REGEX "QSaveFile"
    COUNT_MODE FILE_COUNT
    QUOTA 0
    HINT "Migrate new/modified core writers to atomicwriter::writeStream / writeBytes instead of using QSaveFile directly."
)

# 6. Core QSaveFile debt table WITH mandatory DELETE_IN milestone batch (AGENTS.md §5.3)
# Format: "<filename>|<delete_in_batch>"
set(BFC_QSAVEFILE_SRC_DEBT_TABLE)
set(BFC_QSAVEFILE_ALLOWED_NAMES "atomicdocumentwriter.cpp")
foreach(entry IN LISTS BFC_QSAVEFILE_SRC_DEBT_TABLE)
    string(REPLACE "|" ";" parts "${entry}")
    list(LENGTH parts plen)
    if(NOT plen EQUAL 2)
        message(FATAL_ERROR
"Invalid BFC_QSAVEFILE_SRC_DEBT_TABLE entry '${entry}': expected '<filename>|<delete_in_batch>'.")
    endif()
    list(GET parts 0 dfile)
    list(GET parts 1 dbatch)
    if(NOT dbatch MATCHES "^(v[0-9]+\\.[0-9]+\\.[0-9]+-[0-9]+|Arch-[0-9]+)$")
        message(FATAL_ERROR
"QSaveFile debt entry '${dfile}' is missing a valid DELETE_IN batch (got '${dbatch}').
  Next action: assign a concrete deletion milestone (e.g. v6.2.0-1) in BFC_QSAVEFILE_SRC_DEBT_TABLE.")
    endif()
    list(APPEND BFC_QSAVEFILE_ALLOWED_NAMES "${dfile}")
    # Ensure stale debt entries are removed once migrated
    set(debt_full "${CMAKE_CURRENT_SOURCE_DIR}/src/${dfile}")
    if(NOT EXISTS "${debt_full}")
        message(FATAL_ERROR
"Stale QSaveFile debt entry '${dfile}': file no longer exists.
  Next action: remove '${dfile}' from BFC_QSAVEFILE_SRC_DEBT_TABLE and lower Src_Direct_QSaveFile_Files QUOTA.")
    endif()
    file(READ "${debt_full}" debt_content)
    if(NOT debt_content MATCHES "QSaveFile")
        message(FATAL_ERROR
"Migrated QSaveFile debt entry '${dfile}' no longer uses QSaveFile!
  Next action: remove '${dfile}' from BFC_QSAVEFILE_SRC_DEBT_TABLE and lower Src_Direct_QSaveFile_Files QUOTA.")
    endif()
endforeach()

foreach(core_file IN LISTS BFC_HEADLESS_CORE_FILES)
    get_filename_component(core_name "${core_file}" NAME)
    list(FIND BFC_QSAVEFILE_ALLOWED_NAMES "${core_name}" wl_idx)
    if(wl_idx EQUAL -1)
        file(READ "${core_file}" core_content)
        if(core_content MATCHES "QSaveFile")
            message(FATAL_ERROR
"Atomic write violation: '${core_file}' uses QSaveFile directly outside approved debt table.
  Next action: use atomicwriter::writeBytes / writeStream / writeTextDocument (Source/src/atomicdocumentwriter.h) instead of QSaveFile.")
        endif()
    endif()
endforeach()

# 7. Single-file line-count ratchet (AGENTS.md §1.2.5):
#    - Soft guidance is 800-1000 lines; hard ceiling for any file not in BFC_LEGACY_LINE_CEILINGS
#      (including ALL new files) is <= 1200 lines.
#    - Existing legacy files > 1200 lines may NEVER grow above their registered ceiling, and once shrunk
#      by > 30 lines (or <= 1200) must lower/remove their ceiling so the monolith never regrows.
set(BFC_NEW_FILE_MAX_LINES 1200)
set(BFC_LEGACY_LINE_CEILINGS)
foreach(entry IN LISTS BFC_LEGACY_LINE_CEILINGS)
    string(REPLACE "|" ";" parts "${entry}")
    list(GET parts 0 rel_path)
    list(GET parts 1 ceiling)
    list(GET parts 2 target_batch)
    if(NOT target_batch MATCHES "^(v[0-9]+\\.[0-9]+\\.[0-9]+-[0-9]+|Arch-[0-9]+)$")
        message(FATAL_ERROR "Line ceiling entry '${rel_path}' missing valid target batch.")
    endif()
    set(BFC_LINE_CEILING_${rel_path} "${ceiling}")
endforeach()

set(BFC_ALL_PROD_FILES ${BFC_HEADLESS_CORE_FILES} ${BFC_ALL_UI_SOURCE_FILES} ${BFC_COMPARE_APP_CPP_FILES} ${BFC_COMPARE_APP_QML_FILES} ${BFC_SHELL_EXT_SOURCE_FILES})

# 6b. Cross-module *_internal.h isolation guard: private *_internal.h headers may only be included from the same directory
foreach(prod_file IN LISTS BFC_ALL_PROD_FILES)
    file(READ "${prod_file}" prod_content)
    string(REGEX MATCHALL "#include[ \t]*\"([^\"]*_internal\\.h)\"" internal_incs "${prod_content}")
    if(internal_incs)
        get_filename_component(prod_dir "${prod_file}" DIRECTORY)
        foreach(inc_stmt IN LISTS internal_incs)
            string(REGEX REPLACE "^#include[ \t]*\"([^\"]+)\"$" "\\1" internal_hdr "${inc_stmt}")
            if(internal_hdr MATCHES "[/\\\\]" OR NOT EXISTS "${prod_dir}/${internal_hdr}")
                message(FATAL_ERROR
"Cross-module private header violation: '${prod_file}' includes '${internal_hdr}' from another directory.
  Next action: expose a clean public contract in a non-internal header instead of sharing *_internal.h across modules (AGENTS.md §2).")
            endif()
        endforeach()
    endif()
endforeach()
set(BFC_LINE_CEILING_CHECKED 0)
foreach(prod_file IN LISTS BFC_ALL_PROD_FILES)
    file(RELATIVE_PATH rel_prod "${CMAKE_CURRENT_SOURCE_DIR}" "${prod_file}")
    file(READ "${prod_file}" prod_raw)
    string(REGEX MATCHALL "\n" prod_newlines "${prod_raw}")
    list(LENGTH prod_newlines nl_count)
    if(prod_raw STREQUAL "")
        set(line_count 0)
    elseif(prod_raw MATCHES "\n$")
        set(line_count "${nl_count}")
    else()
        math(EXPR line_count "${nl_count} + 1")
    endif()
    math(EXPR BFC_LINE_CEILING_CHECKED "${BFC_LINE_CEILING_CHECKED} + 1")
    if(DEFINED BFC_LINE_CEILING_${rel_prod})
        set(max_allowed "${BFC_LINE_CEILING_${rel_prod}}")
        if(line_count GREATER max_allowed)
            message(FATAL_ERROR
"Single-file line-count ratchet EXCEEDED: '${rel_prod}' has ${line_count} lines (ceiling is ${max_allowed}).
  Next action: extract a cohesive helper/sub-component into a new <= ${BFC_NEW_FILE_MAX_LINES}-line file instead of growing '${rel_prod}'.")
        endif()
        if(line_count LESS_EQUAL BFC_NEW_FILE_MAX_LINES)
            message(FATAL_ERROR
"Single-file line-count ratchet UNDERSHOT: '${rel_prod}' is now ${line_count} lines (<= ${BFC_NEW_FILE_MAX_LINES}).
  Next action: remove '${rel_prod}' from BFC_LEGACY_LINE_CEILINGS in Source/cmake/legacy_guards.cmake.")
        endif()
    else()
        if(line_count GREATER BFC_NEW_FILE_MAX_LINES)
            message(FATAL_ERROR
"Single-file line-count limit EXCEEDED: '${rel_prod}' has ${line_count} lines (max for new/standard files is ${BFC_NEW_FILE_MAX_LINES}).
  Next action: split '${rel_prod}' into cohesive files each <= ${BFC_NEW_FILE_MAX_LINES} lines (AGENTS.md §1.2.5).")
        endif()
    endif()
endforeach()
list(LENGTH BFC_LEGACY_LINE_CEILINGS BFC_LEGACY_LINE_CEILING_COUNT)
message(STATUS "Guard ceiling OK: Prod_File_Line_Limits = ${BFC_LINE_CEILING_CHECKED} files checked (new<=${BFC_NEW_FILE_MAX_LINES}, ${BFC_LEGACY_LINE_CEILING_COUNT} legacy ceilings locked)")

# 7b. Header line-count ratchet (AGENTS.md §1.2.5: headers <= 300 lines; 0 legacy exemptions)
set(BFC_HEADER_MAX_LINES 300)
set(BFC_LEGACY_HEADER_CEILINGS)
foreach(entry IN LISTS BFC_LEGACY_HEADER_CEILINGS)
    string(REPLACE "|" ";" parts "${entry}")
    list(GET parts 0 rel_path)
    list(GET parts 1 ceiling)
    list(GET parts 2 target_batch)
    if(NOT target_batch MATCHES "^(v[0-9]+\\.[0-9]+\\.[0-9]+-[0-9]+|Arch-[0-9]+)$")
        message(FATAL_ERROR "Header line ceiling entry '${rel_path}' missing valid target batch.")
    endif()
    set(BFC_HDR_CEILING_${rel_path} "${ceiling}")
    set(BFC_HDR_BATCH_${rel_path} "${target_batch}")
endforeach()

set(BFC_ALL_PROD_HEADERS ${BFC_ALL_PROD_FILES})
list(FILTER BFC_ALL_PROD_HEADERS INCLUDE REGEX "\\.h$")
set(BFC_HEADER_CEILING_CHECKED 0)
foreach(hdr_file IN LISTS BFC_ALL_PROD_HEADERS)
    file(RELATIVE_PATH rel_hdr "${CMAKE_CURRENT_SOURCE_DIR}" "${hdr_file}")
    file(READ "${hdr_file}" hdr_raw)
    string(REGEX MATCHALL "\n" hdr_newlines "${hdr_raw}")
    list(LENGTH hdr_newlines nl_count)
    if(hdr_raw STREQUAL "")
        set(line_count 0)
    elseif(hdr_raw MATCHES "\n$")
        set(line_count "${nl_count}")
    else()
        math(EXPR line_count "${nl_count} + 1")
    endif()
    math(EXPR BFC_HEADER_CEILING_CHECKED "${BFC_HEADER_CEILING_CHECKED} + 1")
    if(DEFINED BFC_HDR_CEILING_${rel_hdr})
        set(max_allowed "${BFC_HDR_CEILING_${rel_hdr}}")
        if(line_count GREATER max_allowed)
            message(FATAL_ERROR
"Header line-count ratchet EXCEEDED: '${rel_hdr}' has ${line_count} lines (ceiling is ${max_allowed}, delete_in=${BFC_HDR_BATCH_${rel_hdr}}).
  Next action: move implementation into .cpp or extract a cohesive sub-component header.")
        endif()
        if(line_count LESS_EQUAL BFC_HEADER_MAX_LINES)
            message(FATAL_ERROR
"Header line-count ratchet UNDERSHOT: '${rel_hdr}' is now ${line_count} lines (<= ${BFC_HEADER_MAX_LINES}).
  Next action: remove '${rel_hdr}' from BFC_LEGACY_HEADER_CEILINGS in Source/cmake/legacy_guards.cmake.")
        endif()
    else()
        if(line_count GREATER BFC_HEADER_MAX_LINES)
            message(FATAL_ERROR
"Header line-count limit EXCEEDED: '${rel_hdr}' has ${line_count} lines (max for headers is ${BFC_HEADER_MAX_LINES}).
  Next action: move non-template implementations to .cpp or split cohesive types into separate headers (AGENTS.md §1.2.5).")
        endif()
    endif()
endforeach()
list(LENGTH BFC_LEGACY_HEADER_CEILINGS BFC_LEGACY_HEADER_CEILING_COUNT)
message(STATUS "Guard ceiling OK: Prod_Header_Line_Limits = ${BFC_HEADER_CEILING_CHECKED} headers checked (new<=${BFC_HEADER_MAX_LINES}, ${BFC_LEGACY_HEADER_CEILING_COUNT} legacy ceilings locked)")

# 7c. Class aggregate hard-lock (AGENTS.md §1.2.5: <= 2500 lines; 0 legacy exemptions)
set(BFC_CLASS_AGGREGATE_MAX_LINES 2500)
set(BFC_CLASS_AGGREGATE_RATCHETS)
set(BFC_HARD_LOCKED_CLASSES
    "TextComparePage|ui/text/textcomparepage*"
    "FolderComparePage|ui/folder/foldercomparepage*"
    "CompareWindow|ui/shell/comparewindow*"
    "BinaryComparePage|ui/binary/binarycomparepage*"
    "HexViewWidget|ui/binary/hexviewwidget*"
    "TextMergePage|ui/text/textmergepage*"
    "FolderMergePage|ui/folder/foldermergepage*"
    "TableComparePage|ui/table/tablecomparepage*"
    "ImageComparePage|ui/image/imagecomparepage*"
    "ArchiveComparePage|ui/viewers/archivecomparepage*"
    "ExecutableComparePage|ui/viewers/executablecomparepage*"
    "MediaComparePage|ui/viewers/mediacomparepage*"
    "RegistryComparePage|ui/viewers/registrycomparepage*"
)
foreach(entry IN LISTS BFC_HARD_LOCKED_CLASSES)
    string(REPLACE "|" ";" parts "${entry}")
    list(GET parts 0 cls_name)
    list(GET parts 1 cls_glob)
    file(GLOB cls_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${cls_glob}")
    list(FILTER cls_files INCLUDE REGEX "\\.(h|cpp)$")
    set(cls_total 0)
    foreach(cf IN LISTS cls_files)
        file(READ "${cf}" cf_raw)
        string(REGEX MATCHALL "\n" cf_newlines "${cf_raw}")
        list(LENGTH cf_newlines nl_count)
        if(cf_raw STREQUAL "")
            set(cf_lines 0)
        elseif(cf_raw MATCHES "\n$")
            set(cf_lines "${nl_count}")
        else()
            math(EXPR cf_lines "${nl_count} + 1")
        endif()
        math(EXPR cls_total "${cls_total} + ${cf_lines}")
    endforeach()
    if(cls_total GREATER BFC_CLASS_AGGREGATE_MAX_LINES)
        message(FATAL_ERROR
"Class aggregate hard limit EXCEEDED for '${cls_name}': ${cls_total} lines > ${BFC_CLASS_AGGREGATE_MAX_LINES}.
  Next action: extract an independent stateful sub-widget/sub-controller (.h + .cpp) instead of growing '${cls_name}' (AGENTS.md §1.2.5).")
    endif()
    message(STATUS "Guard ceiling OK: Class_Aggregate_${cls_name} = ${cls_total}/${BFC_CLASS_AGGREGATE_MAX_LINES}")
endforeach()

# 7c2. Embedded workflow pages must inherit QWidget, never QDialog (AGENTS.md §1.2.3)
set(BFC_REGEX_WORKFLOW_QDIALOG "class[ \t]+[A-Za-z0-9_]+[ \t]*:[ \t]*public[ \t]+QDialog[^{]*IWorkflowPage")
bfc_assert_guard_selftest("UI_WorkflowPage_QDialog_Forbidden" "${BFC_REGEX_WORKFLOW_QDIALOG}" "${BFC_GUARD_SELFTEST_DIR}/ui_workflow_qdialog.txt")
bfc_assert_guard_ratchet(
    NAME "UI_WorkflowPage_QDialog_Forbidden"
    FILES ${BFC_ALL_UI_SOURCE_FILES}
    REGEX "${BFC_REGEX_WORKFLOW_QDIALOG}"
    QUOTA 0
    HINT "Embedded workflow pages implementing IWorkflowPage must inherit QWidget, never QDialog (only standalone popups use QDialog)."
)
foreach(entry IN LISTS BFC_CLASS_AGGREGATE_RATCHETS)
    string(REPLACE "|" ";" parts "${entry}")
    list(GET parts 0 cls_name)
    list(GET parts 1 cls_glob)
    list(GET parts 2 cls_ceiling)
    list(GET parts 3 cls_batch)
    if(NOT cls_batch MATCHES "^(v[0-9]+\\.[0-9]+\\.[0-9]+-[0-9]+|Arch-[0-9]+)$")
        message(FATAL_ERROR "Class aggregate ratchet '${cls_name}' missing valid DELETE_IN batch.")
    endif()
    file(GLOB cls_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${cls_glob}")
    list(FILTER cls_files INCLUDE REGEX "\\.(h|cpp)$")
    set(cls_total 0)
    foreach(cf IN LISTS cls_files)
        file(READ "${cf}" cf_raw)
        string(REGEX MATCHALL "\n" cf_newlines "${cf_raw}")
        list(LENGTH cf_newlines nl_count)
        if(cf_raw STREQUAL "")
            set(cf_lines 0)
        elseif(cf_raw MATCHES "\n$")
            set(cf_lines "${nl_count}")
        else()
            math(EXPR cf_lines "${nl_count} + 1")
        endif()
        math(EXPR cls_total "${cls_total} + ${cf_lines}")
    endforeach()
    if(cls_total GREATER cls_ceiling)
        message(FATAL_ERROR
"Class aggregate ratchet EXCEEDED for '${cls_name}': ${cls_total} lines > ceiling ${cls_ceiling} (delete_in=${cls_batch}).
  Next action: extract an independent stateful sub-widget/sub-controller (.h + .cpp) instead of adding slices to '${cls_name}' (AGENTS.md §1.2.5).")
    endif()
    if(cls_total LESS_EQUAL BFC_CLASS_AGGREGATE_MAX_LINES)
        message(FATAL_ERROR
"Class aggregate ratchet UNDERSHOT for '${cls_name}': ${cls_total} lines <= ${BFC_CLASS_AGGREGATE_MAX_LINES}.
  Next action: remove '${cls_name}' from BFC_CLASS_AGGREGATE_RATCHETS in Source/cmake/legacy_guards.cmake.")
    endif()
    message(STATUS "Guard ceiling OK: Class_Aggregate_${cls_name} = ${cls_total}/${cls_ceiling} (target<=${BFC_CLASS_AGGREGATE_MAX_LINES}, delete_in=${cls_batch})")
endforeach()

# 7d. Ensure every production header is registered in its module or root CMakeLists.txt
set(BFC_UNREGISTERED_HEADERS)
foreach(cmf IN LISTS BFC_PROD_CMAKE_FILES)
    file(READ "${cmf}" BFC_CMAKE_TEXT_${cmf})
endforeach()
foreach(hdr_file IN LISTS BFC_ALL_PROD_HEADERS)
    file(RELATIVE_PATH rel_hdr "${CMAKE_CURRENT_SOURCE_DIR}" "${hdr_file}")
    set(_hdr_registered FALSE)
    foreach(cmf IN LISTS BFC_PROD_CMAKE_FILES)
        get_filename_component(cmf_dir "${cmf}" DIRECTORY)
        file(RELATIVE_PATH rel_from_cmf "${cmf_dir}" "${hdr_file}")
        if(NOT rel_from_cmf MATCHES "^\\.\\.")
            string(FIND "${BFC_CMAKE_TEXT_${cmf}}" "${rel_from_cmf}" reg_pos)
            if(NOT reg_pos EQUAL -1)
                set(_hdr_registered TRUE)
                break()
            endif()
        endif()
    endforeach()
    if(NOT _hdr_registered)
        list(APPEND BFC_UNREGISTERED_HEADERS "${rel_hdr}")
    endif()
endforeach()
if(BFC_UNREGISTERED_HEADERS)
    message(FATAL_ERROR
"Unregistered production header(s) missing from Source/**/CMakeLists.txt: ${BFC_UNREGISTERED_HEADERS}
  Next action: explicitly list these headers in their target SOURCES in the owning module CMakeLists.txt (AGENTS.md §1.2.5).")
endif()
list(LENGTH BFC_PROD_CMAKE_FILES BFC_PROD_CMAKE_COUNT)
message(STATUS "Guard ceiling OK: Prod_Headers_Registered = ${BFC_HEADER_CEILING_CHECKED}/${BFC_HEADER_CEILING_CHECKED} (across ${BFC_PROD_CMAKE_COUNT} CMakeLists.txt)")

# 8. Test strength floor & zero-QSKIP ratchet (AGENTS.md §5.3)
set(BFC_REGEX_TEST_QSKIP "QSKIP")
bfc_assert_guard_selftest("Tests_QSkip_Forbidden" "${BFC_REGEX_TEST_QSKIP}" "${BFC_GUARD_SELFTEST_DIR}/test_qskip.txt")
bfc_assert_guard_ratchet(
    NAME "Tests_QSkip_Forbidden"
    FILES ${BFC_ALL_TEST_CPP_FILES}
    REGEX "${BFC_REGEX_TEST_QSKIP}"
    QUOTA 0
    HINT "Remove QSKIP from tests; fix the underlying cause or test fixture instead of skipping assertions (AGENTS.md §5.3)."
)

bfc_assert_guard_ratchet(
    NAME "Tests_QtAssertion_Floor"
    FILES ${BFC_ALL_TEST_CPP_FILES}
    REGEX "(QVERIFY2|QVERIFY|QCOMPARE|QTRY_VERIFY_WITH_TIMEOUT|QTRY_COMPARE_WITH_TIMEOUT|QTRY_VERIFY|QTRY_COMPARE)[ \t]*\\("
    MODE MIN
    QUOTA 2847
    HINT "Restore removed QVERIFY/QCOMPARE assertions. Test assertion coverage may only grow, never shrink."
)

bfc_assert_guard_ratchet(
    NAME "Tests_RequireAssertion_Floor"
    FILES ${BFC_ALL_TEST_CPP_FILES}
    REGEX "[^A-Za-z0-9_]require[ \t]*\\("
    MODE MIN
    QUOTA 1674
    HINT "Restore removed require(...) assertions in T1 tests. Test assertion coverage may only grow, never shrink."
)

set(BFC_REGEX_UI_INLINE_STYLESHEET "setStyleSheet[ \t]*\\(")
bfc_assert_guard_selftest("UI_Inline_SetStyleSheet" "${BFC_REGEX_UI_INLINE_STYLESHEET}" "${BFC_GUARD_SELFTEST_DIR}/ui_inline_stylesheet.txt")
bfc_assert_guard_ratchet(
    NAME "UI_Inline_SetStyleSheet"
    FILES ${BFC_ALL_UI_SOURCE_FILES}
    EXCLUDE apptheme.cpp comparewindow_events.cpp
    REGEX "${BFC_REGEX_UI_INLINE_STYLESHEET}"
    QUOTA 0
    HINT "Migrate inline setStyleSheet(...) to global semantic roles in Source/ui/kit/apptheme_qss.cpp or L3 primitives (e.g. ColorSwatchWidget)."
)

set(BFC_REGEX_UI_RAW_BDIAG "Qt::BDiagPattern")
bfc_assert_guard_selftest("UI_Raw_BDiagPattern" "${BFC_REGEX_UI_RAW_BDIAG}" "${BFC_GUARD_SELFTEST_DIR}/ui_bdiag_hatch.txt")
bfc_assert_guard_ratchet(
    NAME "UI_Raw_BDiagPattern"
    FILES ${BFC_ALL_UI_SOURCE_FILES}
    EXCLUDE apptheme.cpp
    REGEX "${BFC_REGEX_UI_RAW_BDIAG}"
    QUOTA 0
    HINT "Replace raw Qt::BDiagPattern hatch brush with apptheme::missingHatchBrush(dark)."
)

list(LENGTH BFC_HARD_LOCKED_CLASSES BFC_HARD_LOCKED_CLASS_COUNT)
message(STATUS "A5(Recursive+Whitelist+LayerHeaders+AlgoSplit+Subdirs+InternalHeaders)+A6+SelfTest(23/23)+Ratchet(26/26)+LineCeilings(0)+HeaderCeilings(0)+ClassAggregates(0 exemptions, ${BFC_HARD_LOCKED_CLASS_COUNT} locked) architecture guards verified.")
