cmake_minimum_required(VERSION 3.25)

project(Compare VERSION 9.4.0.0 LANGUAGES C CXX RC)

# CMake's AUTO decoding can misread UTF-8 Chinese /showIncludes output
# on a Windows host with a legacy console code page. Match the observed
# compiler prefix so Ninja records headers instead of silently dropping them.
if(MSVC AND CMAKE_CL_SHOWINCLUDES_PREFIX STREQUAL "娉ㄦ剰: 鍖呭惈鏂囦欢:  ")
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "注意: 包含文件:  ")
endif()

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/core/appversion.h" BFC_APP_VERSION_HEADER)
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
        message(FATAL_ERROR "CMake project version and src/core/appversion.h disagree: ${expected_define}")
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

option(BFC_ENABLE_PCH "Enable Qt Widgets/Core precompiled headers for faster local builds" ON)
option(BFC_ENABLE_ASAN "Enable MSVC AddressSanitizer (/fsanitize=address) for memory safety verification" OFF)
option(BFC_ENABLE_SCCACHE "Auto-enable sccache when compatible with MSVC /showIncludes encoding" ON)
option(BFC_ENABLE_THIRD_PARTY_UNITY "Enable UNITY_BUILD for stable static third-party libraries only" ON)
option(BFC_USE_LLD "Use lld-link when available for faster local dev linking" OFF)
option(BFC_EMIT_RELEASE_PDB "Emit stripped Release .pdb symbol files alongside shipping binaries for crashdump analysis" OFF)
set(BFC_LINK_JOBS "4" CACHE STRING "Max concurrent link jobs in Ninja JOB_POOLS (0 = unlimited)")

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
            if(NOT CMAKE_C_COMPILER_LAUNCHER)
                set(CMAKE_C_COMPILER_LAUNCHER "${BFC_SCCACHE_PROGRAM}")
            endif()
            set(BFC_ENABLE_PCH OFF CACHE BOOL "" FORCE)
            message(STATUS "Compiler cache enabled: ${BFC_SCCACHE_PROGRAM} (C/C++; PCH auto-disabled for max cache hit)")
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

if(BFC_LINK_JOBS AND BFC_LINK_JOBS GREATER 0)
    set_property(GLOBAL PROPERTY JOB_POOLS "link_pool=${BFC_LINK_JOBS}")
    set(CMAKE_JOB_POOL_LINK link_pool)
endif()

if(BFC_USE_LLD)
    find_program(BFC_LLD_LINK_PROGRAM lld-link)
    if(BFC_LLD_LINK_PROGRAM)
        set(CMAKE_LINKER "${BFC_LLD_LINK_PROGRAM}" CACHE FILEPATH "" FORCE)
        message(STATUS "Fast linker enabled: ${BFC_LLD_LINK_PROGRAM}")
    else()
        message(STATUS "BFC_USE_LLD=ON requested, but lld-link was not found; falling back to MSVC link.exe")
    endif()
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

cmake_path(GET CMAKE_CURRENT_SOURCE_DIR PARENT_PATH BFC_REPO_ROOT)
cmake_path(NATIVE_PATH BFC_REPO_ROOT BFC_REPO_ROOT_NATIVE)
cmake_path(NATIVE_PATH CMAKE_BINARY_DIR BFC_BINARY_DIR_NATIVE)

# Reproducible, hardened MSVC binaries with zero local source-path leakage (AGENTS.md §3)
add_compile_options(
    $<$<COMPILE_LANGUAGE:C,CXX>:/Brepro>
    $<$<COMPILE_LANGUAGE:C,CXX>:/experimental:deterministic>
    $<$<COMPILE_LANGUAGE:C,CXX>:/pathmap:${BFC_BINARY_DIR_NATIVE}=build>
    $<$<COMPILE_LANGUAGE:C,CXX>:/pathmap:${BFC_REPO_ROOT_NATIVE}=Compare>
    $<$<COMPILE_LANGUAGE:C,CXX>:/wd5048>
)
if(NOT BFC_ENABLE_ASAN)
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/guard:cf>)
    add_link_options("LINKER:/GUARD:CF")
endif()
add_link_options(
    "LINKER:/CETCOMPAT"
    "LINKER:/Brepro"
    "LINKER:/PDBALTPATH:%_PDB%"
)
if(BFC_EMIT_RELEASE_PDB AND NOT BFC_ENABLE_ASAN)
    add_compile_options($<$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:C,CXX>>:/Z7>)
    add_link_options(
        $<$<CONFIG:Release>:LINKER:/DEBUG>
        $<$<CONFIG:Release>:LINKER:/OPT:REF>
        $<$<CONFIG:Release>:LINKER:/OPT:ICF>
    )
    message(STATUS "Release PDB symbol emission enabled (/Z7 + /DEBUG /OPT:REF /OPT:ICF, zero absolute PDB path)")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(CMAKE_INSTALL_BINDIR ".")
set(QT_DEPLOY_BIN_DIR ".")
find_package(Qt6 6.8...<7.0 REQUIRED COMPONENTS
    Core Core5Compat Gui PrintSupport Svg Test Widgets ZlibPrivate)
find_package(Qt6 6.8...<7.0 QUIET COMPONENTS LinguistTools)
if(TARGET Qt6::lrelease)
    set(BFC_LRELEASE_EXECUTABLE "$<TARGET_FILE:Qt6::lrelease>")
else()
    get_filename_component(_bfc_qt_prefix "${Qt6_DIR}/../../.." ABSOLUTE)
    find_program(BFC_LRELEASE_EXECUTABLE NAMES lrelease lrelease-qt6
        HINTS "${_bfc_qt_prefix}/bin")
    if(NOT BFC_LRELEASE_EXECUTABLE)
        message(FATAL_ERROR "Qt lrelease tool not found; required to compile Source/translations/compare_en_US.ts")
    endif()
endif()
qt_standard_project_setup()
message(STATUS "V3 toolchain: MSVC=${MSVC_VERSION}; compiler=${CMAKE_CXX_COMPILER}; pointer=${CMAKE_SIZEOF_VOID_P} bytes")
message(STATUS "V3 framework: Qt=${Qt6_VERSION}; generator=${CMAKE_GENERATOR}; C++=${CMAKE_CXX_STANDARD}")

# --- Modular libraries: third-party, headless core, and horizontally-isolated UI modules ---
add_subdirectory(src/third_party)
add_subdirectory(src)
add_subdirectory(ui/kit)
add_subdirectory(ui/binary)
add_subdirectory(ui/text)
add_subdirectory(ui/folder)
add_subdirectory(ui/table)
add_subdirectory(ui/image)
add_subdirectory(ui/viewers)
add_subdirectory(ui/shell)

# --- Build-time Architecture & Legacy Ratchet Guards (AGENTS.md §1 & §5.2) ---
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/legacy_guards.cmake")

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/app_version.rc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/app_version.rc"
    @ONLY
)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/compare_app/Compare.manifest.in"
    "${CMAKE_CURRENT_BINARY_DIR}/Compare.manifest"
    @ONLY
)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/compare_com_version.rc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/compare_com_version.rc"
    @ONLY
)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/compare_app/compare_com.manifest.in"
    "${CMAKE_CURRENT_BINARY_DIR}/compare_com.manifest"
    @ONLY
)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/shell_ext_version.rc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/shell_ext_version.rc"
    @ONLY
)

qt_add_executable(Compare WIN32
    compare_app/main.cpp
    compare_app/compare_resources.qrc
    "${CMAKE_CURRENT_BINARY_DIR}/Compare.manifest"
    "${CMAKE_CURRENT_BINARY_DIR}/app_version.rc"
)
target_link_libraries(Compare PRIVATE
    bfc_shell
)
target_compile_options(Compare PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(Compare PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)

include(GNUInstallDirs)
set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
set(CMAKE_INSTALL_UCRT_LIBRARIES TRUE)
include(InstallRequiredSystemLibraries)
install(TARGETS Compare RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(WIN32)
    add_executable(CompareCli
        compare_app/compare_com_main.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/compare_com.manifest"
        "${CMAKE_CURRENT_BINARY_DIR}/compare_com_version.rc"
    )
    target_include_directories(CompareCli PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/core")
    target_compile_definitions(CompareCli PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(CompareCli PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
    set_target_properties(CompareCli PROPERTIES
        OUTPUT_NAME "Compare"
        SUFFIX ".com"
        PDB_NAME "CompareCli"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    install(TARGETS CompareCli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

if(WIN32)
    add_library(CompareShellExt SHARED
        shell_ext/shell_ext_guids.h
        shell_ext/shell_ext_logic.h
        shell_ext/shell_ext_logic.cpp
        shell_ext/explorer_command.h
        shell_ext/explorer_command.cpp
        shell_ext/dllmain.cpp
        shell_ext/CompareShellExt.def
        "${CMAKE_CURRENT_BINARY_DIR}/shell_ext_version.rc"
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
    install(FILES
        shell_ext/assets/StoreLogo.png
        shell_ext/assets/Square150x150Logo.png
        shell_ext/assets/Square44x44Logo.png
        DESTINATION shell_ext/assets
    )
endif()
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE")
    message(FATAL_ERROR "Missing root GPLv3 LICENSE file at ${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE")
endif()
install(FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE"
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
install(FILES src/third_party/xxhash/LICENSE
    DESTINATION licenses
    RENAME xxHash-BSD-2-Clause.txt
)
install(FILES src/third_party/xdiff/LICENSE
    DESTINATION licenses
    RENAME xdiff-LGPL-2.1.txt
)
install(FILES src/third_party/sqlite/LICENSE
    DESTINATION licenses
    RENAME SQLite-Public-Domain.txt
)
install(FILES src/third_party/tomlplusplus/LICENSE
    DESTINATION licenses
    RENAME tomlplusplus-MIT.txt
)
install(FILES src/third_party/ryml/LICENSE
    DESTINATION licenses
    RENAME ryml-MIT.txt
)
install(FILES src/third_party/yyjson/LICENSE
    DESTINATION licenses
    RENAME yyjson-MIT.txt
)
install(FILES src/third_party/lexbor/LICENSE
    DESTINATION licenses
    RENAME Lexbor-Apache-2.0.txt
)
install(FILES src/third_party/taglib/LICENSE
    DESTINATION licenses
    RENAME TagLib-LICENSE.txt
)
install(FILES src/third_party/taglib/COPYING.LGPL
    DESTINATION licenses
    RENAME TagLib-LGPL-2.1.txt
)
install(FILES src/third_party/taglib/COPYING.MPL
    DESTINATION licenses
    RENAME TagLib-MPL-1.1.txt
)
install(FILES src/third_party/taglib/3rdparty/utfcpp/LICENSE
    DESTINATION licenses
    RENAME utfcpp-BSL-1.0.txt
)
install(FILES src/third_party/libarchive/LICENSE
    DESTINATION licenses
    RENAME libarchive-BSD-2-Clause.txt
)
install(FILES src/third_party/libarchive/deps/bzip2/LICENSE
    DESTINATION licenses
    RENAME bzip2-LICENSE.txt
)
install(FILES src/third_party/libarchive/deps/xz/COPYING.0BSD
    DESTINATION licenses
    RENAME xz-0BSD.txt
)
install(FILES src/third_party/libarchive/deps/zstd/LICENSE
    DESTINATION licenses
    RENAME zstd-BSD-3-Clause.txt
)
install(FILES src/third_party/libarchive/deps/lz4/LICENSE
    DESTINATION licenses
    RENAME lz4-BSD-2-Clause.txt
)
install(FILES licenses/libxls-BSD-2-Clause.txt
    DESTINATION licenses
)
qt_generate_deploy_app_script(
    TARGET Compare
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
    DEPLOY_TOOL_OPTIONS
        --no-patchqt
        --no-compiler-runtime
        --no-opengl-sw
        --no-system-d3d-compiler
        --no-system-dxc-compiler
        --translations zh_CN
)
install(SCRIPT ${deploy_script})

add_executable(performance_benchmark performance_benchmark/main.cpp)
target_link_libraries(performance_benchmark PRIVATE bfc_algo_core)
target_compile_options(performance_benchmark PRIVATE /utf-8)
set_target_properties(performance_benchmark PROPERTIES
    OUTPUT_NAME CompareLargeFileValidation
)
bfc_assert_no_forbidden_deps(performance_benchmark FORBIDDEN Qt6::Gui Qt6::GuiPrivate bfc_algo_table bfc_table_adapters bfc_algo_media bfc_algo_platform ${BFC_UI_AND_QML_DEPS} bfc_qxlsx)
install(TARGETS performance_benchmark
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    COMPONENT benchmark
    EXCLUDE_FROM_ALL
)
install(FILES tools/run_large_file.ps1
    DESTINATION validation
    COMPONENT benchmark
    EXCLUDE_FROM_ALL
)
install(FILES tools/manage_explorer_integration.ps1 DESTINATION tools)

if(BFC_ENABLE_PCH)
    foreach(bfc_core_pch_target IN ITEMS
            bfc_algo_core bfc_algo_archive bfc_algo_table bfc_infrastructure bfc_application)
        target_precompile_headers(${bfc_core_pch_target} PRIVATE
            <QByteArray>
            <QDir>
            <QFile>
            <QFileInfo>
            <QHash>
            <QJsonArray>
            <QJsonDocument>
            <QJsonObject>
            <QList>
            <QString>
            <QStringList>
            <algorithm>
            <cstdint>
            <memory>
            <string>
            <vector>
        )
    endforeach()
    target_precompile_headers(bfc_ui_kit PRIVATE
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
    target_precompile_headers(bfc_ui_text PRIVATE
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
    foreach(bfc_pch_target IN ITEMS
            bfc_ui_binary bfc_ui_folder bfc_ui_table bfc_ui_image
            bfc_ui_archive bfc_ui_executable bfc_ui_media bfc_ui_registry
            bfc_shell)
        target_precompile_headers(${bfc_pch_target} REUSE_FROM bfc_ui_text)
    endforeach()
endif()

enable_testing()
add_subdirectory(tests)
