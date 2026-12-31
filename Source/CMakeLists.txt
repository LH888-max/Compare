cmake_minimum_required(VERSION 3.25)

project(Compare VERSION 9.0.0.0 LANGUAGES C CXX RC)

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
target_link_libraries(bfc_qxlsx PUBLIC Qt6::Core Qt6::Gui Qt6::GuiPrivate PRIVATE Qt6::ZlibPrivate)

add_library(bfc_qhexedit2 STATIC
    src/third_party/qhexedit2/chunks.cpp
    src/third_party/qhexedit2/chunks.h
    src/third_party/qhexedit2/commands.cpp
    src/third_party/qhexedit2/commands.h
)
target_include_directories(bfc_qhexedit2 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(bfc_qhexedit2 PUBLIC Qt6::Core Qt6::Gui)

add_library(bfc_xxhash STATIC
    src/third_party/xxhash/xxhash.c
    src/third_party/xxhash/xxhash.h
    src/third_party/xxhash/xxh3.h
)
set_target_properties(bfc_xxhash PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_xxhash PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/xxhash")
target_compile_options(bfc_xxhash PRIVATE /W0 /utf-8)

add_library(bfc_xdiff STATIC
    src/third_party/xdiff/git-xdiff.h
    src/third_party/xdiff/xdiff.h
    src/third_party/xdiff/xdiffi.c
    src/third_party/xdiff/xdiffi.h
    src/third_party/xdiff/xemit.c
    src/third_party/xdiff/xemit.h
    src/third_party/xdiff/xhistogram.c
    src/third_party/xdiff/xinclude.h
    src/third_party/xdiff/xmacros.h
    src/third_party/xdiff/xmerge.c
    src/third_party/xdiff/xpatience.c
    src/third_party/xdiff/xprepare.c
    src/third_party/xdiff/xprepare.h
    src/third_party/xdiff/xtypes.h
    src/third_party/xdiff/xutils.c
    src/third_party/xdiff/xutils.h
)
set_target_properties(bfc_xdiff PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_xdiff PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/xdiff")
target_compile_options(bfc_xdiff PRIVATE /W0 /utf-8)

add_library(bfc_sqlite STATIC
    src/third_party/sqlite/sqlite3.c
    src/third_party/sqlite/sqlite3.h
)
set_target_properties(bfc_sqlite PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_sqlite PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/sqlite")
target_compile_definitions(bfc_sqlite PRIVATE
    SQLITE_THREADSAFE=1
    SQLITE_OMIT_LOAD_EXTENSION
    SQLITE_DQS=0
    SQLITE_OMIT_DEPRECATED
    SQLITE_DEFAULT_MEMSTATUS=0
    SQLITE_OMIT_PROGRESS_CALLBACK
    SQLITE_USE_URI=1
)
target_compile_options(bfc_sqlite PRIVATE /W0 /utf-8)

add_library(bfc_yyjson STATIC
    src/third_party/yyjson/yyjson.c
    src/third_party/yyjson/yyjson.h
)
set_target_properties(bfc_yyjson PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_yyjson PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/yyjson")
target_compile_options(bfc_yyjson PRIVATE /W0 /utf-8)

add_library(bfc_tomlplusplus INTERFACE)
target_include_directories(bfc_tomlplusplus INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/tomlplusplus")
target_compile_definitions(bfc_tomlplusplus INTERFACE TOML_EXCEPTIONS=0)

add_library(bfc_ryml STATIC
    src/third_party/ryml/ryml.cpp
    src/third_party/ryml/ryml.hpp
)
set_target_properties(bfc_ryml PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_ryml PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/ryml")
target_compile_definitions(bfc_ryml PUBLIC
    C4_ERROR_THROWS_EXCEPTION
    RYML_DEFAULT_CALLBACK_USES_EXCEPTIONS
)
target_compile_options(bfc_ryml PRIVATE /W0 /utf-8 /bigobj)

file(GLOB_RECURSE BFC_LEXBOR_SOURCES CONFIGURE_DEPENDS
    src/third_party/lexbor/lexbor/*.c
)
add_library(bfc_lexbor STATIC ${BFC_LEXBOR_SOURCES})
set_target_properties(bfc_lexbor PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_lexbor PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/lexbor")
target_compile_definitions(bfc_lexbor PUBLIC LEXBOR_STATIC)
target_compile_options(bfc_lexbor PRIVATE /W0 /utf-8)

add_library(bfc_libxls STATIC
    src/third_party/libxls/config.h
    src/third_party/libxls/include/xls.h
    src/third_party/libxls/include/libxls/brdb.c.h
    src/third_party/libxls/include/libxls/brdb.h
    src/third_party/libxls/include/libxls/endian.h
    src/third_party/libxls/include/libxls/locale.h
    src/third_party/libxls/include/libxls/ole.h
    src/third_party/libxls/include/libxls/xlsstruct.h
    src/third_party/libxls/include/libxls/xlstool.h
    src/third_party/libxls/include/libxls/xlstypes.h
    src/third_party/libxls/src/endian.c
    src/third_party/libxls/src/locale.c
    src/third_party/libxls/src/ole.c
    src/third_party/libxls/src/win_codepage.c
    src/third_party/libxls/src/xls.c
    src/third_party/libxls/src/xlstool.c
)
set_target_properties(bfc_libxls PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    AUTOMOC OFF
    AUTORCC OFF
)
target_include_directories(bfc_libxls
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/libxls/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/libxls"
)
target_compile_definitions(bfc_libxls PRIVATE
    _CRT_SECURE_NO_WARNINGS
    _CRT_NONSTDC_NO_DEPRECATE
    BFC_LIBXLS_MAX_CELLS=1000000ULL
)
target_compile_options(bfc_libxls PRIVATE /W0 /utf-8)

file(GLOB_RECURSE BFC_TAGLIB_SOURCES CONFIGURE_DEPENDS
    src/third_party/taglib/taglib/*.cpp
)
add_library(bfc_taglib STATIC ${BFC_TAGLIB_SOURCES})
set_target_properties(bfc_taglib PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_taglib PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/ape"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/asf"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/flac"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/matroska"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/matroska/ebml"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/mp4"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/mpc"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/mpeg"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/mpeg/id3v1"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/mpeg/id3v2"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/mpeg/id3v2/frames"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/ogg"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/ogg/flac"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/ogg/opus"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/ogg/speex"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/ogg/vorbis"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/riff"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/riff/aiff"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/riff/wav"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/toolkit"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/taglib/wavpack"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/taglib/3rdparty/utfcpp"
)
target_compile_definitions(bfc_taglib
    PUBLIC TAGLIB_STATIC
    PRIVATE HAVE_CONFIG_H
)
target_compile_options(bfc_taglib PRIVATE /W0 /utf-8 /bigobj)
target_link_libraries(bfc_taglib PRIVATE Qt6::Core Qt6::ZlibPrivate)

# Embedded bzip2 + lz4 + zstd + xz(liblzma) + libarchive (100% static source build, zero external tar.exe)
add_library(bfc_bzip2 STATIC
    src/third_party/libarchive/deps/bzip2/blocksort.c
    src/third_party/libarchive/deps/bzip2/bzlib.c
    src/third_party/libarchive/deps/bzip2/bzlib.h
    src/third_party/libarchive/deps/bzip2/bzlib_private.h
    src/third_party/libarchive/deps/bzip2/compress.c
    src/third_party/libarchive/deps/bzip2/crctable.c
    src/third_party/libarchive/deps/bzip2/decompress.c
    src/third_party/libarchive/deps/bzip2/huffman.c
    src/third_party/libarchive/deps/bzip2/randtable.c
)
set_target_properties(bfc_bzip2 PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_bzip2 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/libarchive/deps/bzip2")
target_compile_definitions(bfc_bzip2 PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_options(bfc_bzip2 PRIVATE /W0 /utf-8)

add_library(bfc_lz4 STATIC
    src/third_party/libarchive/deps/lz4/lz4.c
    src/third_party/libarchive/deps/lz4/lz4.h
    src/third_party/libarchive/deps/lz4/lz4hc.c
    src/third_party/libarchive/deps/lz4/lz4hc.h
)
set_target_properties(bfc_lz4 PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_lz4 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/libarchive/deps/lz4")
target_compile_definitions(bfc_lz4 PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_options(bfc_lz4 PRIVATE /W0 /utf-8)

file(GLOB BFC_ZSTD_SOURCES CONFIGURE_DEPENDS
    src/third_party/libarchive/deps/zstd/common/*.c
    src/third_party/libarchive/deps/zstd/compress/*.c
    src/third_party/libarchive/deps/zstd/decompress/*.c
)
add_library(bfc_zstd STATIC ${BFC_ZSTD_SOURCES})
set_target_properties(bfc_zstd PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_zstd
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/libarchive/deps/zstd"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/libarchive/deps/zstd/common"
)
target_compile_definitions(bfc_zstd PRIVATE
    _CRT_SECURE_NO_WARNINGS
    ZSTD_DISABLE_ASM
    XXH_NAMESPACE=ZSTD_
)
target_compile_options(bfc_zstd PRIVATE /W0 /utf-8)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(XZ_NLS OFF CACHE BOOL "" FORCE)
set(XZ_DOC OFF CACHE BOOL "" FORCE)
set(XZ_TOOL_XZ OFF CACHE BOOL "" FORCE)
set(XZ_TOOL_XZDEC OFF CACHE BOOL "" FORCE)
set(XZ_TOOL_LZMADEC OFF CACHE BOOL "" FORCE)
set(XZ_TOOL_LZMAINFO OFF CACHE BOOL "" FORCE)
set(XZ_TOOL_SCRIPTS OFF CACHE BOOL "" FORCE)
set(XZ_TOOL_SYMLINKS OFF CACHE BOOL "" FORCE)
set(XZ_TOOL_SYMLINKS_LZMA OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(CMAKE_SKIP_INSTALL_RULES TRUE)
add_subdirectory(src/third_party/libarchive/deps/xz EXCLUDE_FROM_ALL)
unset(CMAKE_SKIP_INSTALL_RULES)
set_target_properties(liblzma PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_compile_options(liblzma PRIVATE /W0 /utf-8)

set(BFC_EMBEDDED_LIBARCHIVE ON CACHE BOOL "" FORCE)
set(BFC_LIBARCHIVE_ZLIB_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/libarchive/deps/zlib_qt_compat" CACHE PATH "" FORCE)
set(BFC_LIBARCHIVE_BZIP2_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/libarchive/deps/bzip2" CACHE PATH "" FORCE)
set(BFC_LIBARCHIVE_LZ4_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/libarchive/deps/lz4" CACHE PATH "" FORCE)
set(BFC_LIBARCHIVE_ZSTD_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/libarchive/deps/zstd" CACHE PATH "" FORCE)
set(BFC_LIBARCHIVE_LZMA_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/libarchive/deps/xz/src/liblzma/api" CACHE PATH "" FORCE)
set(ENABLE_TEST OFF CACHE BOOL "" FORCE)
set(ENABLE_TAR OFF CACHE BOOL "" FORCE)
set(ENABLE_CPIO OFF CACHE BOOL "" FORCE)
set(ENABLE_CAT OFF CACHE BOOL "" FORCE)
set(ENABLE_UNZIP OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(ENABLE_WERROR OFF CACHE BOOL "" FORCE)
set(ENABLE_OPENSSL OFF CACHE BOOL "" FORCE)
set(ENABLE_ICONV OFF CACHE BOOL "" FORCE)
set(ENABLE_LIBXML2 OFF CACHE BOOL "" FORCE)
set(ENABLE_EXPAT OFF CACHE BOOL "" FORCE)
set(ENABLE_ZSTD ON CACHE BOOL "" FORCE)
set(ENABLE_LZ4 ON CACHE BOOL "" FORCE)
set(ENABLE_LZO OFF CACHE BOOL "" FORCE)
set(ENABLE_LIBB2 OFF CACHE BOOL "" FORCE)
set(ENABLE_PCREPOSIX OFF CACHE BOOL "" FORCE)
set(ENABLE_PCRE2POSIX OFF CACHE BOOL "" FORCE)
set(ENABLE_ACL OFF CACHE BOOL "" FORCE)
set(ENABLE_XATTR OFF CACHE BOOL "" FORCE)
set(ENABLE_CNG ON CACHE BOOL "" FORCE)
add_subdirectory(src/third_party/libarchive EXCLUDE_FROM_ALL)

# --- Layer 1: bfc_domain (contracts, codecs, format registry, drop decisions) ---

add_library(bfc_domain STATIC
    src/core/appidentity.h
    src/core/apppaths.cpp
    src/core/apppaths.h
    src/core/appversion.h
    src/core/formatutils.cpp
    src/core/formatutils.h
    src/core/i18n.cpp
    src/core/i18n.h
    src/core/maskedpattern.cpp
    src/core/maskedpattern.h
    src/core/winhandle.h
    src/core/workflowid.h
    src/binary/binarysession.cpp
    src/binary/binarysession.h
    src/core/textcodec.cpp
    src/core/textcodec.h
)
target_include_directories(bfc_domain PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/binary"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/text"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/folder"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/table"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/archive"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/media"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/platform"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/cli"
)
target_compile_options(bfc_domain PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_domain PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_domain
    PUBLIC Qt6::Core
    PRIVATE Qt6::Core5Compat
)

# Compile and embed English translation catalog (:/i18n/compare_en_US.qm) via dedicated resource library
set(BFC_EN_TS "${CMAKE_CURRENT_SOURCE_DIR}/translations/compare_en_US.ts")
set(BFC_EN_QM_DIR "${CMAKE_CURRENT_BINARY_DIR}/translations")
set(BFC_EN_QM "${BFC_EN_QM_DIR}/compare_en_US.qm")
add_custom_command(
    OUTPUT "${BFC_EN_QM}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${BFC_EN_QM_DIR}"
    COMMAND "${BFC_LRELEASE_EXECUTABLE}" -silent "${BFC_EN_TS}" -qm "${BFC_EN_QM}"
    DEPENDS "${BFC_EN_TS}"
    COMMENT "Compiling compare_en_US.ts -> compare_en_US.qm"
    VERBATIM
)
add_library(bfc_translations STATIC)
target_link_libraries(bfc_translations PRIVATE Qt6::Core)
qt_add_resources(bfc_translations "compare_translations"
    PREFIX "/i18n"
    BASE "${BFC_EN_QM_DIR}"
    FILES "${BFC_EN_QM}"
)
target_link_libraries(bfc_domain PUBLIC bfc_translations)

# --- Layer 1.5: bfc_io (atomic document writing & file snapshot base) ---

add_library(bfc_io STATIC
    src/core/atomicdocumentwriter.cpp
    src/core/atomicdocumentwriter.h
    src/platform/sharedreadfile_win.cpp
    src/platform/sharedreadfile_win.h
)
target_compile_options(bfc_io PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_io PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_io PUBLIC bfc_domain)

# --- Layer 2: Split algorithm libraries (bfc_algo_core / bfc_algo_media / bfc_algo_platform) ---

add_library(bfc_algo_core STATIC
    src/archive/archivecomparer.cpp
    src/archive/archivecomparer.h
    src/archive/archivecomparer_internal.h
    src/archive/archivecomparer_tar.cpp
    src/archive/archiveextract.cpp
    src/archive/archiveextract.h
    src/archive/archivewriter.cpp
    src/archive/archivewriter.h
    src/archive/archivewriter_internal.h
    src/archive/archivewriter_tar.cpp
    src/archive/archivewriter_zip64.cpp
    src/binary/binarypatch.cpp
    src/binary/binarypatch.h
    src/binary/binarypatch_build.cpp
    src/binary/binarypatch_internal.h
    src/binary/filecomparer.cpp
    src/binary/filecomparer.h
    src/binary/filecomparer_internal.h
    src/binary/filecomparer_resync.cpp
    src/binary/filereplacer.cpp
    src/binary/filereplacer.h
    src/binary/filesearcher.cpp
    src/binary/filesearcher.h
    src/folder/folderalignoverride.cpp
    src/folder/folderalignoverride.h
    src/folder/foldercomparer.cpp
    src/folder/foldercomparer.h
    src/folder/foldercomparer_internal.h
    src/folder/foldercomparer_pairing.cpp
    src/folder/foldercomparer_parallel.cpp
    src/folder/foldercomparer_stream.cpp
    src/folder/foldercopy.cpp
    src/folder/foldercopy.h
    src/folder/folderincremental.cpp
    src/folder/folderincremental.h
    src/folder/foldermerge.cpp
    src/folder/foldermerge.h
    src/folder/folderoperation.cpp
    src/folder/folderoperation.h
    src/folder/folderoperation_journal.cpp
    src/folder/folderpaireval.cpp
    src/folder/folderpaireval.h
    src/folder/folderpathfilter.cpp
    src/folder/folderpathfilter.h
    src/folder/folderrename.cpp
    src/folder/folderrename.h
    src/folder/folderscancache.cpp
    src/folder/folderscancache.h
    src/folder/foldersnapshot.cpp
    src/folder/foldersync.cpp
    src/folder/foldersync.h
    src/folder/folderwinfs.cpp
    src/folder/folderwinfs.h
    src/table/tablecomparer.cpp
    src/table/tablecomparer.h
    src/table/tablecomparer_detect.cpp
    src/table/tablecomparer_internal.h
    src/table/tablecomparer_reader.cpp
    src/table/tablecomparer_sort.cpp
    src/table/tablecomparer_unsorted.cpp
    src/table/tablecomparer_value.cpp
    src/table/tableedit.cpp
    src/table/tablefixedwidth.cpp
    src/table/tablefixedwidth.h
    src/table/tabletextarena.cpp
    src/table/tabletextarena.h
    src/text/document_extractor.cpp
    src/text/document_extractor.h
    src/text/document_extractor_pdf.cpp
    src/text/document_extractor_pdf_layout.cpp
    src/text/document_extractor_pdf_layout.h
    src/text/document_extractor_pdf_stream.cpp
    src/text/document_extractor_rtf.cpp
    src/text/externalconverter.cpp
    src/text/externalconverter.h
    src/text/filecontentpipeline.cpp
    src/text/filecontentpipeline.h
    src/text/linediff.cpp
    src/text/linediff.h
    src/text/pagedtextindex.cpp
    src/text/pagedtextindex.h
    src/text/pagedtextpatch.cpp
    src/text/pagedtextpatch.h
    src/text/structured_diff.cpp
    src/text/structured_formats.cpp
    src/text/structured_history.cpp
    src/text/structured_merge.cpp
    src/text/structured_merge.h
    src/text/structured_merge_array.cpp
    src/text/structured_merge_internal.h
    src/text/structured_merge_output.cpp
    src/text/structured_patch.cpp
    src/text/structured_patch_internal.h
    src/text/structured_patch_json.cpp
    src/text/structured_toml.cpp
    src/text/structured_yaml.cpp
    src/text/structuredsemantic.cpp
    src/text/structuredsemantic.h
    src/text/textalignmap.cpp
    src/text/textalignmap.h
    src/text/textcomparer.cpp
    src/text/textcomparer.h
    src/text/textcomparer_align.cpp
    src/text/textcomparer_inline.cpp
    src/text/textcomparer_internal.h
    src/text/textcomparer_reader.cpp
    src/text/textcomparer_structured.cpp
    src/text/textcomparer_unsorted.cpp
    src/text/texteditfile.cpp
    src/text/texteditfile.h
    src/text/textincrementaldiff.cpp
    src/text/textincrementaldiff.h
    src/text/textlexer.cpp
    src/text/textlexer.h
    src/text/textlexer_extra.cpp
    src/text/textlexer_grammar.cpp
    src/text/textlexer_internal.h
    src/text/textlexer_tables.cpp
    src/text/textmerger.cpp
    src/text/textmerger.h
    src/text/textmerger_changes.cpp
    src/text/textmerger_internal.h
    src/text/textmerger_resolve.cpp
    src/text/textmerger_resolve.h
    src/text/textmovedetect.cpp
    src/text/textmovedetect.h
    src/text/textpatch.cpp
    src/text/textpatch.h
    src/text/textrulepresets.cpp
    src/text/textrulepresets.h
    src/text/textwindowreader.cpp
    src/text/textwindowreader.h
)
target_compile_options(bfc_algo_core PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_algo_core PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_algo_core
    PUBLIC bfc_io
    PRIVATE bfc_xxhash bfc_xdiff bfc_yyjson bfc_tomlplusplus bfc_ryml archive_static Qt6::ZlibPrivate
)

add_library(bfc_algo_media STATIC
    src/media/imagealign.cpp
    src/media/imagealign.h
    src/media/imagecolordiff.cpp
    src/media/imagecolordiff.h
    src/media/imagecomparer.cpp
    src/media/imagecomparer.h
    src/media/imagecomparer_internal.h
    src/media/imagecomparer_page.cpp
    src/media/imagemetadata.cpp
    src/media/imagemetadata.h
    src/media/mediacomparer.cpp
    src/media/mediacomparer.h
    src/media/mediacomparer_internal.h
    src/media/mediacomparer_mkv.cpp
    src/media/mediacomparer_mp4.cpp
    src/media/mediacomparer_riff_ogg.cpp
    src/media/mediacover.cpp
    src/media/mediacover.h
    src/platform/imagestream_win.cpp
    src/platform/imagestream_win.h
)
target_compile_options(bfc_algo_media PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_algo_media PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_algo_media
    PUBLIC bfc_io Qt6::Gui
    PRIVATE bfc_taglib windowscodecs ole32
)

add_library(bfc_algo_platform STATIC
    src/platform/executablecomparer.cpp
    src/platform/executablecomparer.h
    src/platform/executablecomparer_internal.h
    src/platform/executablecomparer_tables.cpp
    src/platform/peauthenticode.cpp
    src/platform/peauthenticode.h
    src/platform/registrycomparer.cpp
    src/platform/registrycomparer.h
)
target_compile_options(bfc_algo_platform PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_algo_platform PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_algo_platform
    PUBLIC bfc_io
    PRIVATE bfc_algo_core version crypt32
)

add_library(bfc_algorithms INTERFACE)
target_compile_definitions(bfc_algorithms INTERFACE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_algorithms INTERFACE bfc_algo_core bfc_algo_media bfc_algo_platform)

# --- Layer 3: bfc_execution (task lifecycle, cancellation, workers, sinks) ---

add_library(bfc_execution STATIC
    src/core/asynctaskhost.cpp
    src/core/asynctaskhost.h
    src/text/texttask.cpp
    src/text/texttask.h
)
target_compile_options(bfc_execution PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_execution PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_execution PUBLIC bfc_algo_core)

# --- Layer 4: bfc_infrastructure (persistence, reports, format & OS adapters) ---

add_library(bfc_infrastructure STATIC
    src/archive/archivereport.cpp
    src/archive/archivereport.h
    src/binary/binaryreport.cpp
    src/binary/binaryreport.h
    src/core/comparesession.cpp
    src/core/comparesession.h
    src/core/compareworkspace.cpp
    src/core/compareworkspace.h
    src/platform/consolecancel.cpp
    src/platform/consolecancel.h
    src/platform/crashdump.cpp
    src/platform/crashdump.h
    src/core/diagnosticreport.cpp
    src/core/diagnosticreport.h
    src/platform/executablereport.cpp
    src/platform/executablereport.h
    src/platform/explorerintegration.cpp
    src/platform/explorerintegration.h
    src/core/externaltoolconfig.cpp
    src/core/externaltoolconfig.h
    src/core/formatregistry.cpp
    src/core/formatregistry.h
    src/core/settingsstore.cpp
    src/core/settingsstore.h
    src/folder/folderreport.cpp
    src/folder/folderreport.h
    src/folder/folderpatch.cpp
    src/folder/folderpatch.h
    src/core/htmlreport2.cpp
    src/core/htmlreport2.h
    src/table/htmltableparser.cpp
    src/table/htmltableparser.h
    src/table/jsonl_table_adapter.cpp
    src/table/jsonl_table_adapter.h
    src/table/sqlite_table_adapter.cpp
    src/table/sqlite_table_adapter.h
    src/media/mediareport.cpp
    src/media/mediareport.h
    src/platform/registryreport.cpp
    src/platform/registryreport.h
    src/platform/regsnapshot.cpp
    src/platform/regsnapshot.h
    src/table/tableadapter.cpp
    src/table/tableadapter.h
    src/table/tablereport.cpp
    src/table/tablereport.h
    src/text/textreport.cpp
    src/text/textreport.h
    src/table/xlsx_stream_reader.cpp
    src/table/xlsx_stream_reader.h
    src/table/xlsx_number_format.cpp
    src/table/xlsx_number_format.h
    src/table/xlsx_table_adapter.cpp
    src/table/xlsx_table_adapter.h
    src/table/xls_table_adapter.cpp
    src/table/xls_table_adapter.h
    src/table/ods_table_adapter.cpp
    src/table/ods_table_adapter.h
)
target_compile_options(bfc_infrastructure PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_infrastructure PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_infrastructure
    PUBLIC bfc_execution bfc_algo_media bfc_algo_platform
    PRIVATE bfc_qxlsx bfc_libxls bfc_sqlite bfc_yyjson bfc_lexbor advapi32
)

# --- Layer 5: bfc_application (headless CLI & workflow orchestration) ---

add_library(bfc_application STATIC
    src/cli/cliautomation.cpp
    src/cli/cliautomation.h
    src/cli/commandline.cpp
    src/cli/commandline.h
    src/cli/commandline_internal.h
    src/cli/commandline_modes.cpp
    src/cli/commandline_patch.cpp
    src/cli/commandline_reports.cpp
    src/cli/commandline_specialized_modes.cpp
    src/cli/commandline_table.cpp
    src/cli/scriptengine.cpp
    src/cli/scriptengine.h
    src/cli/scriptengine_reports.cpp
    src/cli/scriptengine_reports.h
    src/cli/workflowrouter.cpp
    src/cli/workflowrouter.h
)
target_compile_options(bfc_application PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_application PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_application PUBLIC bfc_infrastructure)

# --- Layer 6: Modular UI layer (bfc_ui_kit + 6 isolated feature modules + bfc_shell) ---

add_library(bfc_ui_kit STATIC
    ui/kit/apptheme.cpp
    ui/kit/apptheme.h
    ui/kit/apptheme_dialogs.cpp
    ui/kit/apptheme_icons.cpp
    ui/kit/apptheme_internal.h
    ui/kit/apptheme_palette.cpp
    ui/kit/applecolordialog.cpp
    ui/kit/applecolordialog.h
    ui/kit/appleprintpreviewdialog.cpp
    ui/kit/appleprintpreviewdialog.h
    ui/kit/appleproxystyle.cpp
    ui/kit/appleproxystyle.h
    ui/kit/apptheme_qss.cpp
    ui/kit/apptheme_win.cpp
    ui/kit/cachedoverviewlane.cpp
    ui/kit/cachedoverviewlane.h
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
    ui/kit/iworkflowpage.cpp
    ui/kit/iworkflowpage.h
    ui/kit/pairedresultview.cpp
    ui/kit/pairedresultview.h
    ui/kit/pairedresultview_overview.cpp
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
    ui/kit/externalchangebanner.cpp
    ui/kit/externalchangebanner.h
    ui/kit/sessionrulesdialog.cpp
    ui/kit/sessionrulesdialog.h
    ui/kit/textimportancerulespanel.cpp
    ui/kit/textimportancerulespanel.h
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
    ui/kit/workflowux_helpers.cpp
    ui/kit/workflowux_shell.cpp
)
target_include_directories(bfc_ui_kit PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ui/kit")
target_compile_options(bfc_ui_kit PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_kit PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_kit
    PUBLIC bfc_application Qt6::Widgets
    PRIVATE Qt6::PrintSupport Qt6::Svg
)

add_library(bfc_ui_binary STATIC
    ui/binary/binary_factory.cpp
    ui/binary/binarycomparepage.cpp
    ui/binary/binarycomparepage.h
    ui/binary/binarycomparepage_actions.cpp
    ui/binary/binarycomparepage_session.cpp
    ui/binary/binarycomparerunner.cpp
    ui/binary/binarycomparerunner.h
    ui/binary/binarypatchcontroller.cpp
    ui/binary/binarypatchcontroller.h
    ui/binary/binarypatchcontroller_report.cpp
    ui/binary/binaryreportdialog.cpp
    ui/binary/binaryreportdialog.h
    ui/binary/binarysessionstate.cpp
    ui/binary/binarysessionstate.h
    ui/binary/binarywidgets.cpp
    ui/binary/binarywidgets.h
    ui/binary/binarywidgets_state.cpp
    ui/binary/hexinspectorbar.cpp
    ui/binary/hexinspectorbar.h
    ui/binary/hexsearchbar.cpp
    ui/binary/hexsearchbar.h
    ui/binary/hexviewinteraction.cpp
    ui/binary/hexviewinteraction.h
    ui/binary/hexviewpainter.cpp
    ui/binary/hexviewpainter.h
    ui/binary/hexviewpainter_cache.cpp
    ui/binary/hexviewpainter_internal.h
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
    ui/text/structuredmergemodel.cpp
    ui/text/structuredmergemodel.h
    ui/text/structuredmergepanel.cpp
    ui/text/structuredmergepanel.h
    ui/text/structuredtreepanel.cpp
    ui/text/structuredtreepanel.h
    ui/text/structuredtreepanel_actions.cpp
    ui/text/text_factory.cpp
    ui/text/textaligncontroller.cpp
    ui/text/textaligncontroller.h
    ui/text/textaligncontroller_hunk.cpp
    ui/text/textcomparepage.cpp
    ui/text/textcomparepage.h
    ui/text/textcomparepage_editing.cpp
    ui/text/textcomparepage_run.cpp
    ui/text/textcomparepage_ui.h
    ui/text/textcomparemenubar.cpp
    ui/text/textcomparemenubar.h
    ui/text/textcomparetaskrunner.cpp
    ui/text/textcomparetaskrunner.h
    ui/text/textcomparewidgets.cpp
    ui/text/textcomparewidgets.h
    ui/text/textcomparewidgets_builders.cpp
    ui/text/textdetailbar.cpp
    ui/text/textdetailbar.h
    ui/text/textdiffribbon.cpp
    ui/text/textdiffribbon.h
    ui/text/texteditcontroller.cpp
    ui/text/texteditcontroller.h
    ui/text/texteditcontroller_find.cpp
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
    ui/text/textvisualhighlighter_status.cpp
    ui/text/textwraplayout.cpp
    ui/text/textwraplayout.h
    ui/text/textmergepage.cpp
    ui/text/textmergepage.h
    ui/text/textmergepage_conflicts.cpp
    ui/text/textmergepage_session.cpp
    ui/text/textmergestatecontroller.cpp
    ui/text/textmergestatecontroller.h
    ui/text/textmergestatecontroller_resolve.cpp
    ui/text/textmergevisualcontroller.cpp
    ui/text/textmergevisualcontroller.h
    ui/text/textmergevisualcontroller_find.cpp
    ui/text/textmergewidgets.cpp
    ui/text/textmergewidgets.h
    ui/text/textmergewidgets_builders.cpp
    ui/text/textminimapwidget.cpp
    ui/text/textminimapwidget.h
    ui/text/textpatchdialog.cpp
    ui/text/textpatchdialog.h
    ui/text/textrulepresetsdialog.cpp
    ui/text/textrulepresetsdialog.h
    ui/text/textsyntax.cpp
    ui/text/textsyntax.h
    ui/text/textvirtualcoordinator.cpp
    ui/text/textvirtualcoordinator.h
    ui/text/virtualtextpainter.cpp
    ui/text/virtualtextpainter.h
    ui/text/virtualtextpane.cpp
    ui/text/virtualtextpane.h
)
target_include_directories(bfc_ui_text PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ui/text")
target_compile_options(bfc_ui_text PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_text PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_text PUBLIC bfc_ui_kit)

add_library(bfc_ui_folder STATIC
    ui/folder/folder_factory.cpp
    ui/folder/folderactionexecutor.cpp
    ui/folder/folderactionexecutor.h
    ui/folder/folderactionexecutor_actions.cpp
    ui/folder/folderadvancedfilterdialog.cpp
    ui/folder/folderadvancedfilterdialog.h
    ui/folder/folderalignoverridedialog.cpp
    ui/folder/folderalignoverridedialog.h
    ui/folder/folderarchiveops.cpp
    ui/folder/folderarchiveops.h
    ui/folder/folderbatchrenamedialog.cpp
    ui/folder/folderbatchrenamedialog.h
    ui/folder/foldercomparepage.cpp
    ui/folder/foldercomparepage.h
    ui/folder/foldercomparepage_actions.cpp
    ui/folder/foldercomparepage_run.cpp
    ui/folder/foldercomparepage_ui.h
    ui/folder/foldercontextmenubuilder.cpp
    ui/folder/foldercontextmenubuilder.h
    ui/folder/folderfilterbar.cpp
    ui/folder/folderfilterbar.h
    ui/folder/folderfindinfilespanel.cpp
    ui/folder/folderfindinfilespanel.h
    ui/folder/folderquickpreviewpane.cpp
    ui/folder/folderquickpreviewpane.h
    ui/folder/folderresultmodel.cpp
    ui/folder/folderresultmodel.h
    ui/folder/foldersessioncodec.cpp
    ui/folder/foldersessioncodec.h
    ui/folder/foldersessionstate.cpp
    ui/folder/foldersessionstate.h
    ui/folder/foldersyncpanel.cpp
    ui/folder/foldersyncpanel.h
    ui/folder/foldertouchdialog.cpp
    ui/folder/foldertouchdialog.h
    ui/folder/foldertreecontroller.cpp
    ui/folder/foldertreecontroller.h
    ui/folder/folderwidgets.cpp
    ui/folder/folderwidgets.h
    ui/folder/foldermergepage.cpp
    ui/folder/foldermergepage.h
    ui/folder/foldermergepage_workflow.cpp
)
target_include_directories(bfc_ui_folder PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ui/folder")
target_compile_options(bfc_ui_folder PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_folder PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_folder PUBLIC bfc_ui_kit)

add_library(bfc_ui_table STATIC
    ui/table/table_factory.cpp
    ui/table/tablecelldelegate.cpp
    ui/table/tablecelldelegate.h
    ui/table/tablecolumnrulespanel.cpp
    ui/table/tablecolumnrulespanel.h
    ui/table/tablecomparepage.cpp
    ui/table/tablecomparepage.h
    ui/table/tablecomparepage_run.cpp
    ui/table/tableeditcontroller.cpp
    ui/table/tableeditcontroller.h
    ui/table/tablegridmodel.cpp
    ui/table/tablegridmodel.h
    ui/table/tablegridview.cpp
    ui/table/tablegridview.h
    ui/table/tablegridview_interaction.cpp
    ui/table/tablehelpers.cpp
    ui/table/tablehelpers.h
    ui/table/tablehelpers_ui.cpp
    ui/table/tableoverviewbar.cpp
    ui/table/tableoverviewbar.h
    ui/table/tableresultmodel.cpp
    ui/table/tableresultmodel.h
    ui/table/tablesessionstate.cpp
    ui/table/tablesessionstate.h
    ui/table/tablesheetcoordinator.cpp
    ui/table/tablesheetcoordinator.h
    ui/table/tablesheetcoordinator_rules.cpp
)
target_include_directories(bfc_ui_table PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ui/table")
target_compile_options(bfc_ui_table PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_table PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_table PUBLIC bfc_ui_kit)

add_library(bfc_ui_image STATIC
    ui/image/image_factory.cpp
    ui/image/imageblendcanvas.cpp
    ui/image/imageblendcanvas.h
    ui/image/imagecomparepage.cpp
    ui/image/imagecomparepage.h
    ui/image/imagecomparepage_run.cpp
    ui/image/imagecomparerunner.cpp
    ui/image/imagecomparerunner.h
    ui/image/imageflickercontroller.cpp
    ui/image/imageflickercontroller.h
    ui/image/imagemetadatapanel.cpp
    ui/image/imagemetadatapanel.h
    ui/image/imagenavigatoroverlay.cpp
    ui/image/imagenavigatoroverlay.h
    ui/image/imagesessionstate.cpp
    ui/image/imagesessionstate.h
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
    ui/viewers/archivecomparepage.cpp
    ui/viewers/archivecomparepage_extract.cpp
    ui/viewers/archivecomparepage_run.cpp
    ui/viewers/archivecomparepage_tree.cpp
    ui/viewers/archivecomparepage.h
    ui/viewers/archiveresultmodel.cpp
    ui/viewers/archiveresultmodel.h
    ui/viewers/archivetreemodel.cpp
    ui/viewers/archivetreemodel.h
    ui/viewers/archivepassworddialog.cpp
    ui/viewers/archivepassworddialog.h
    ui/viewers/archivesessionstate.cpp
    ui/viewers/archivesessionstate.h
    ui/viewers/archivewriteactions.cpp
    ui/viewers/archivewriteactions.h
    ui/viewers/executablecomparepage.cpp
    ui/viewers/executablecomparepage.h
    ui/viewers/executablecomparepage_model.cpp
    ui/viewers/executablecomparepage_model.h
    ui/viewers/mediacomparepage.cpp
    ui/viewers/mediacomparepage.h
    ui/viewers/mediacomparepage_model.cpp
    ui/viewers/mediacomparepage_model.h
    ui/viewers/mediacoverpanel.cpp
    ui/viewers/mediacoverpanel.h
    ui/viewers/registrycomparepage.cpp
    ui/viewers/registrycomparepage.h
    ui/viewers/registrycomparepage_model.cpp
    ui/viewers/registrycomparepage_model.h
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
    ui/shell/comparewindow_sessions.cpp
    ui/shell/comparewindow_tabs.cpp
    ui/shell/folderchildnavigator.cpp
    ui/shell/folderchildnavigator.h
    ui/shell/homedropzone.cpp
    ui/shell/homedropzone.h
    ui/shell/homepagewidget.cpp
    ui/shell/homepagewidget.h
    ui/shell/homepagewidget_sessions.cpp
    ui/shell/homesessiondetailcard.cpp
    ui/shell/homesessiondetailcard.h
    ui/shell/homesessionrail.cpp
    ui/shell/homesessionrail.h
    ui/shell/singleinstanceipc.cpp
    ui/shell/singleinstanceipc.h
    ui/shell/splitsessionview.cpp
    ui/shell/splitsessionview.h
    ui/shell/startupprofiler.cpp
    ui/shell/startupprofiler.h
    ui/shell/sessionrecoverycontroller.cpp
    ui/shell/sessionrecoverycontroller.h
    ui/shell/sessionscriptexportdialog.cpp
    ui/shell/sessionscriptexportdialog.h
    ui/shell/tabsessionstore.cpp
    ui/shell/tabsessionstore.h
    ui/shell/windowdroprouter.cpp
    ui/shell/windowdroprouter.h
    ui/shell/windowmenuactionbinder.cpp
    ui/shell/windowmenuactionbinder.h
    ui/shell/windowsessioncontroller.cpp
    ui/shell/windowsessioncontroller.h
    ui/shell/helpcontent.cpp
    ui/shell/helpcontent.h
    ui/shell/helpdialog.cpp
    ui/shell/helpdialog_find.cpp
    ui/shell/helpdialog.h
    ui/shell/settingsdialog.cpp
    ui/shell/settingsdialog.h
    ui/shell/settingsdialog_persistence.cpp
    ui/shell/settingsintegrationpage.cpp
    ui/shell/settingsintegrationpage.h
)
target_include_directories(bfc_shell PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ui/shell")
target_compile_options(bfc_shell PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_shell PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
add_library(bfc_help_resources STATIC)
target_link_libraries(bfc_help_resources PRIVATE Qt6::Core)
qt_add_resources(bfc_help_resources "compare_help"
    PREFIX "/help"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/help"
    FILES
        help/zh/quick_start.html
        help/zh/workspace_tabs.html
        help/zh/sessions_portable.html
        help/zh/shortcuts_menu.html
        help/zh/folder_compare.html
        help/zh/folder_sync.html
        help/zh/folder_merge.html
        help/zh/text_compare.html
        help/zh/text_merge.html
        help/zh/table_compare.html
        help/zh/binary_compare.html
        help/zh/image_compare.html
        help/zh/special_viewers.html
        help/zh/session_rules.html
        help/zh/global_settings.html
        help/zh/status_legend.html
        help/zh/cookbook_filters.html
        help/zh/cookbook_tables.html
        help/zh/tool_integration.html
        help/zh/cli_scripting.html
        help/zh/faq_troubleshooting.html
        help/zh/about_licenses.html
        help/en/quick_start.html
        help/en/workspace_tabs.html
        help/en/sessions_portable.html
        help/en/shortcuts_menu.html
        help/en/folder_compare.html
        help/en/folder_sync.html
        help/en/folder_merge.html
        help/en/text_compare.html
        help/en/text_merge.html
        help/en/table_compare.html
        help/en/binary_compare.html
        help/en/image_compare.html
        help/en/special_viewers.html
        help/en/session_rules.html
        help/en/global_settings.html
        help/en/status_legend.html
        help/en/cookbook_filters.html
        help/en/cookbook_tables.html
        help/en/tool_integration.html
        help/en/cli_scripting.html
        help/en/faq_troubleshooting.html
        help/en/about_licenses.html
)

target_link_libraries(bfc_shell
    PUBLIC bfc_ui_kit
    PRIVATE
        bfc_help_resources
        bfc_ui_binary
        bfc_ui_text
        bfc_ui_folder
        bfc_ui_table
        bfc_ui_image
        bfc_ui_viewers
        Qt6::PrintSupport
        Qt6::Svg
)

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
bfc_assert_no_forbidden_deps(performance_benchmark FORBIDDEN Qt6::Gui Qt6::GuiPrivate bfc_algo_media bfc_algo_platform ${BFC_UI_AND_QML_DEPS} bfc_qxlsx)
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

if(BFC_ENABLE_THIRD_PARTY_UNITY)
    foreach(bfc_tp_unity_target IN ITEMS
            bfc_qxlsx bfc_lexbor bfc_libxls bfc_bzip2)
        set_target_properties(${bfc_tp_unity_target} PROPERTIES
            UNITY_BUILD ON
            UNITY_BUILD_BATCH_SIZE 16
        )
    endforeach()
endif()

if(BFC_ENABLE_PCH)
    foreach(bfc_core_pch_target IN ITEMS
            bfc_algo_core bfc_infrastructure bfc_application)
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
            bfc_ui_binary bfc_ui_folder
            bfc_ui_table bfc_ui_image bfc_ui_viewers bfc_shell)
        target_precompile_headers(${bfc_pch_target} REUSE_FROM bfc_ui_text)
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
        if(layer MATCHES "^(bfc_domain|bfc_io|bfc_algo_core|bfc_algo_platform|bfc_execution)$")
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
add_bfc_test(tests/t1_core/formatregistry_tests test_formatregistry formatregistry bfc_infrastructure)
add_bfc_test(tests/t1_core/atomic_writer_tests test_atomicdocumentwriter atomicdocumentwriter bfc_io)

add_bfc_test(tests/t1_core/text_edit_tests test_texteditfile texteditfile bfc_algo_core)
add_bfc_test(tests/t1_core/binary_patch_tests test_binarypatch binarypatch bfc_algo_core)
add_bfc_test(tests/t1_core/document_extractor_tests test_document_extractor document_extractor bfc_algo_core)
target_link_libraries(test_document_extractor PRIVATE Qt6::ZlibPrivate)
add_bfc_test(tests/t1_core/structured_diff_tests test_structured_diff structured_diff bfc_algo_core)

add_bfc_test(tests/t1_core/executable_tests test_executablecomparer executablecomparer bfc_algo_platform)
target_sources(test_executablecomparer PRIVATE tests/t1_core/executable_tests/test_version.rc)
add_bfc_test(tests/t1_core/folder_copy_tests test_foldercopy foldercopy bfc_algo_core)
add_bfc_test(tests/t1_core/folder_merge_tests test_foldermerge foldermerge bfc_algo_core)
add_bfc_test(tests/t1_core/folder_operation_tests test_folderrename folderrename bfc_algo_core)
add_bfc_test(tests/t1_core/folder_sync_tests test_foldersync foldersync bfc_algo_core)
add_bfc_test(tests/t1_core/folder_tests test_foldercomparer foldercomparer bfc_algo_core)
add_bfc_test(tests/t1_core/image_tests test_imagecomparer imagecomparer bfc_algo_media)
add_bfc_test(tests/t1_core/search_tests test_filesearcher filesearcher bfc_algo_core)
add_bfc_test(tests/t1_core/table_tests test_tablecomparer tablecomparer bfc_algo_core)
add_bfc_test(tests/t1_core/text_merge_tests test_textmerger textmerger bfc_algo_core)
add_bfc_test(tests/t1_core/text_align_tests test_textalignmap textalignmap bfc_algo_core)
add_bfc_test(tests/t1_core/text_patch_tests test_textpatch textpatch bfc_algo_core)
add_bfc_test(tests/t1_core/text_tests test_textcomparer textcomparer bfc_algo_core)
add_bfc_test(tests/t1_core/text_tests test_textincrementaldiff textincrementaldiff bfc_algo_core)
add_bfc_test(tests/t1_core/devil_boundary_tests test_devil_boundaries_core devil_boundaries_core bfc_algo_core)
if(WIN32)
    target_link_libraries(test_devil_boundaries_core PRIVATE advapi32)
endif()

# T1 Execution tests (verified zero Widgets/QML/QXlsx linkage)
add_bfc_test(tests/t1_core/folder_operation_tests test_folderoperation folderoperation bfc_execution)
add_bfc_test(tests/t1_core/foundation_tests test_foundation foundation bfc_execution)

# T1 Infrastructure tests (verified zero Widgets/QML linkage)
add_bfc_test(tests/t1_core/archive_tests test_archivecomparer archivecomparer bfc_infrastructure)
target_link_libraries(test_archivecomparer PRIVATE archive_static)
add_bfc_test(tests/t1_core/archive_tests test_archivewriter archivewriter bfc_algo_core)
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
# Intentional test-only link: test constructs real .xlsx workbooks using QXlsx::Document and SQLite fixtures via bfc_sqlite
target_link_libraries(test_xlsx_adapter PRIVATE bfc_qxlsx bfc_sqlite)
add_bfc_test(tests/t1_core/sqlite_adapter_tests test_sqlite_table_adapter sqlite_table_adapter bfc_infrastructure)
target_link_libraries(test_sqlite_table_adapter PRIVATE bfc_sqlite)

# T1 Application / CLI tests (verified zero Widgets/QML linkage)
add_bfc_test(tests/t1_core/commandline_tests test_commandline commandline bfc_application)
add_dependencies(test_commandline Compare CompareCli)
add_bfc_test(tests/t1_core/cli_process_tests test_cli_process cli_process bfc_application)
add_bfc_test(tests/t1_core/script_engine_tests test_scriptengine scriptengine bfc_application)
add_dependencies(test_scriptengine Compare)

# T2 Isolated Module UI tests (each links ONLY its own module + bfc_ui_test_support)
add_bfc_test(tests/t2_ui/binary_ui_tests test_binarycomparepage binarycomparepage bfc_ui_binary)
add_bfc_test(tests/t2_ui/archive_ui_tests test_archivecomparepage archivecomparepage bfc_ui_viewers)
target_link_libraries(test_archivecomparepage PRIVATE archive_static)
add_bfc_test(tests/t2_ui/executable_ui_tests test_executablecomparepage executablecomparepage bfc_ui_viewers)
target_sources(test_executablecomparepage PRIVATE tests/t2_ui/executable_ui_tests/test_version.rc)
add_bfc_test(tests/t2_ui/media_ui_tests test_mediacomparepage mediacomparepage bfc_ui_viewers)
add_bfc_test(tests/t2_ui/registry_ui_tests test_registrycomparepage registrycomparepage bfc_ui_viewers)
add_bfc_test(tests/t2_ui/folder_ui_tests test_foldercomparepage foldercomparepage bfc_ui_folder)
add_bfc_test(tests/t2_ui/folder_merge_ui_tests test_foldermergepage foldermergepage bfc_ui_folder)
add_bfc_test(tests/t2_ui/image_ui_tests test_imagecomparepage imagecomparepage bfc_ui_image)
add_bfc_test(tests/t2_ui/table_ui_tests test_tablecomparepage tablecomparepage bfc_ui_table)
# Intentional test-only link: E2E verifies real multi-sheet .xlsx atomic writeback
target_link_libraries(test_tablecomparepage PRIVATE bfc_qxlsx)
add_bfc_test(tests/t2_ui/text_live_edit_ui_tests test_textliveedit textliveedit bfc_ui_text)
add_bfc_test(tests/t2_ui/text_merge_ui_tests test_textmergepage textmergepage bfc_ui_text)
add_bfc_test(tests/t2_ui/text_ui_tests test_textcomparepage textcomparepage bfc_ui_text)
target_sources(test_textcomparepage PRIVATE
    tests/t2_ui/text_ui_tests/test_textcomparepage.h
    tests/t2_ui/text_ui_tests/test_textcomparepage_common.cpp
    tests/t2_ui/text_ui_tests/test_textcomparepage_nav.cpp
    tests/t2_ui/text_ui_tests/test_textcomparepage_editing.cpp
    tests/t2_ui/text_ui_tests/test_textcomparepage_advanced.cpp
    compare_app/compare_resources.qrc)
add_bfc_test(tests/t2_ui/kit_ui_tests test_apptheme_kit apptheme_kit bfc_ui_kit)
add_bfc_test(tests/t2_ui/perf_ux_tests test_perf_budgets perf_budgets bfc_shell)
target_sources(test_perf_budgets PRIVATE
    tests/t2_ui/perf_ux_tests/test_perf_budgets_theme.h
    tests/t2_ui/perf_ux_tests/test_perf_budgets_theme.cpp
    compare_app/compare_resources.qrc)
target_link_libraries(test_perf_budgets PRIVATE
    bfc_ui_binary bfc_ui_text bfc_ui_folder bfc_ui_table bfc_ui_image bfc_ui_viewers)
add_dependencies(test_perf_budgets Compare)
target_include_directories(test_perf_budgets PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/qhexedit2"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/binary"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/text"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/folder"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/table"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/image"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/viewers")
set_tests_properties(test_perf_budgets PROPERTIES RUN_SERIAL TRUE COST 120)
set_tests_properties(test_textcomparepage PROPERTIES COST 80)
set_tests_properties(test_foldercomparepage PROPERTIES COST 75)
set_tests_properties(test_tablecomparepage PROPERTIES COST 65)
set_tests_properties(test_imagecomparepage PROPERTIES COST 60)
set_tests_properties(test_foldermergepage PROPERTIES COST 55)
set_tests_properties(test_textmergepage PROPERTIES COST 55)
add_bfc_test(tests/t2_ui/perf_ux_tests test_ux_contracts ux_contracts bfc_shell)
set_tests_properties(test_ux_contracts PROPERTIES RUN_SERIAL TRUE COST 70)
target_sources(test_ux_contracts PRIVATE compare_app/compare_resources.qrc)
target_link_libraries(test_ux_contracts PRIVATE
    bfc_ui_binary bfc_ui_text bfc_ui_folder bfc_ui_table bfc_ui_image bfc_ui_viewers)
target_include_directories(test_ux_contracts PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/binary"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/text"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/folder"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/table"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/image"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/viewers")
add_bfc_test(tests/t2_ui/perf_ux_tests test_v801_ux_security v801_ux_security bfc_shell)
set_tests_properties(test_v801_ux_security PROPERTIES COST 65)
target_sources(test_v801_ux_security PRIVATE compare_app/compare_resources.qrc)
target_link_libraries(test_v801_ux_security PRIVATE
    bfc_ui_binary bfc_ui_text bfc_ui_folder bfc_ui_table bfc_ui_image bfc_ui_viewers)
target_include_directories(test_v801_ux_security PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/binary"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/text"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/folder"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/table"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/image"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/viewers")
add_bfc_test(tests/t2_ui/printbus_ui_tests test_printbus printbus bfc_ui_kit)
# Intentional test-only link: verifies PrintBus PDF export against real Binary/Image widgets
target_link_libraries(test_printbus PRIVATE bfc_ui_binary bfc_ui_image Qt6::PrintSupport)
target_include_directories(test_printbus PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/binary"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/image")

# T3 Shell integration tests (bfc_shell + bfc_ui_test_support)
add_bfc_test(tests/t3_shell/compare_window_ui_tests test_comparewindow_ui comparewindow bfc_shell)
target_sources(test_comparewindow_ui PRIVATE
    tests/t3_shell/compare_window_ui_tests/test_comparewindow.h
    tests/t3_shell/compare_window_ui_tests/test_comparewindow_drops.cpp
    tests/t3_shell/compare_window_ui_tests/test_comparewindow_workflows.cpp
    tests/t3_shell/compare_window_ui_tests/test_comparewindow_surface_audit.cpp
    compare_app/compare_resources.qrc)
target_link_libraries(test_comparewindow_ui PRIVATE
    bfc_ui_binary bfc_ui_text bfc_ui_folder bfc_ui_table bfc_ui_image bfc_ui_viewers Qt6::PrintSupport)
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
    bfc_qxlsx)
target_include_directories(test_shell_e2e PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/binary"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/text"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/folder"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/table"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/image"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/viewers")

add_bfc_test(tests/t3_shell/devil_boundary_tests test_devil_boundaries_shell devil_boundaries_shell bfc_shell)
target_sources(test_devil_boundaries_shell PRIVATE compare_app/compare_resources.qrc)
target_link_libraries(test_devil_boundaries_shell PRIVATE
    bfc_ui_binary bfc_ui_text bfc_ui_folder bfc_ui_table bfc_ui_image bfc_ui_viewers)
if(WIN32)
    target_link_libraries(test_devil_boundaries_shell PRIVATE psapi user32)
endif()
target_include_directories(test_devil_boundaries_shell PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/binary"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/text"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/folder"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/table"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/image"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/viewers")
set_tests_properties(test_devil_boundaries_shell PROPERTIES RUN_SERIAL TRUE COST 140)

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
