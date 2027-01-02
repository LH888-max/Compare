# --- Third-party static adapter libraries (strictly isolated to specific layers) ---

file(GLOB BFC_QXLSX_SOURCES CONFIGURE_DEPENDS
    qxlsx/source/*.cpp
    qxlsx/header/*.h)
add_library(bfc_qxlsx STATIC ${BFC_QXLSX_SOURCES})
target_include_directories(bfc_qxlsx PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/qxlsx/header")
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
    qhexedit2/chunks.cpp
    qhexedit2/chunks.h
    qhexedit2/commands.cpp
    qhexedit2/commands.h
)
target_include_directories(bfc_qhexedit2 PUBLIC "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(bfc_qhexedit2 PUBLIC Qt6::Core Qt6::Gui)

add_library(bfc_xxhash STATIC
    xxhash/xxhash.c
    xxhash/xxhash.h
    xxhash/xxh3.h
)
set_target_properties(bfc_xxhash PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_xxhash PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/xxhash")
target_compile_options(bfc_xxhash PRIVATE /W0 /utf-8)

add_library(bfc_xdiff STATIC
    xdiff/git-xdiff.h
    xdiff/xdiff.h
    xdiff/xdiffi.c
    xdiff/xdiffi.h
    xdiff/xemit.c
    xdiff/xemit.h
    xdiff/xhistogram.c
    xdiff/xinclude.h
    xdiff/xmacros.h
    xdiff/xmerge.c
    xdiff/xpatience.c
    xdiff/xprepare.c
    xdiff/xprepare.h
    xdiff/xtypes.h
    xdiff/xutils.c
    xdiff/xutils.h
)
set_target_properties(bfc_xdiff PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_xdiff PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/xdiff")
target_compile_options(bfc_xdiff PRIVATE /W0 /utf-8)

add_library(bfc_sqlite STATIC
    sqlite/sqlite3.c
    sqlite/sqlite3.h
)
set_target_properties(bfc_sqlite PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_sqlite PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/sqlite")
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
    yyjson/yyjson.c
    yyjson/yyjson.h
)
set_target_properties(bfc_yyjson PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_yyjson PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/yyjson")
target_compile_options(bfc_yyjson PRIVATE /W0 /utf-8)

add_library(bfc_tomlplusplus INTERFACE)
target_include_directories(bfc_tomlplusplus INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/tomlplusplus")
target_compile_definitions(bfc_tomlplusplus INTERFACE TOML_EXCEPTIONS=0)

add_library(bfc_ryml STATIC
    ryml/ryml.cpp
    ryml/ryml.hpp
)
set_target_properties(bfc_ryml PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_ryml PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ryml")
target_compile_definitions(bfc_ryml PUBLIC
    C4_ERROR_THROWS_EXCEPTION
    RYML_DEFAULT_CALLBACK_USES_EXCEPTIONS
)
target_compile_options(bfc_ryml PRIVATE /W0 /utf-8 /bigobj)

file(GLOB_RECURSE BFC_LEXBOR_SOURCES CONFIGURE_DEPENDS
    lexbor/lexbor/*.c
)
add_library(bfc_lexbor STATIC ${BFC_LEXBOR_SOURCES})
set_target_properties(bfc_lexbor PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_lexbor PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/lexbor")
target_compile_definitions(bfc_lexbor PUBLIC LEXBOR_STATIC)
target_compile_options(bfc_lexbor PRIVATE /W0 /utf-8)

add_library(bfc_libxls STATIC
    libxls/config.h
    libxls/include/xls.h
    libxls/include/libxls/brdb.c.h
    libxls/include/libxls/brdb.h
    libxls/include/libxls/endian.h
    libxls/include/libxls/locale.h
    libxls/include/libxls/ole.h
    libxls/include/libxls/xlsstruct.h
    libxls/include/libxls/xlstool.h
    libxls/include/libxls/xlstypes.h
    libxls/src/endian.c
    libxls/src/locale.c
    libxls/src/ole.c
    libxls/src/win_codepage.c
    libxls/src/xls.c
    libxls/src/xlstool.c
)
set_target_properties(bfc_libxls PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    AUTOMOC OFF
    AUTORCC OFF
)
target_include_directories(bfc_libxls
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/libxls/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/libxls"
)
target_compile_definitions(bfc_libxls PRIVATE
    _CRT_SECURE_NO_WARNINGS
    _CRT_NONSTDC_NO_DEPRECATE
    BFC_LIBXLS_MAX_CELLS=1000000ULL
)
target_compile_options(bfc_libxls PRIVATE /W0 /utf-8)

file(GLOB_RECURSE BFC_TAGLIB_SOURCES CONFIGURE_DEPENDS
    taglib/taglib/*.cpp
)
add_library(bfc_taglib STATIC ${BFC_TAGLIB_SOURCES})
set_target_properties(bfc_taglib PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_taglib PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/ape"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/asf"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/flac"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/matroska"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/matroska/ebml"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/mp4"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/mpc"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/mpeg"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/mpeg/id3v1"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/mpeg/id3v2"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/mpeg/id3v2/frames"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/ogg"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/ogg/flac"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/ogg/opus"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/ogg/speex"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/ogg/vorbis"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/riff"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/riff/aiff"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/riff/wav"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/toolkit"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/taglib/wavpack"
    "${CMAKE_CURRENT_SOURCE_DIR}/taglib/3rdparty/utfcpp"
)
target_compile_definitions(bfc_taglib
    PUBLIC TAGLIB_STATIC
    PRIVATE HAVE_CONFIG_H
)
target_compile_options(bfc_taglib PRIVATE /W0 /utf-8 /bigobj)
target_link_libraries(bfc_taglib PRIVATE Qt6::Core Qt6::ZlibPrivate)

# Embedded bzip2 + lz4 + zstd + xz(liblzma) + libarchive (100% static source build, zero external tar.exe)
add_library(bfc_bzip2 STATIC
    libarchive/deps/bzip2/blocksort.c
    libarchive/deps/bzip2/bzlib.c
    libarchive/deps/bzip2/bzlib.h
    libarchive/deps/bzip2/bzlib_private.h
    libarchive/deps/bzip2/compress.c
    libarchive/deps/bzip2/crctable.c
    libarchive/deps/bzip2/decompress.c
    libarchive/deps/bzip2/huffman.c
    libarchive/deps/bzip2/randtable.c
)
set_target_properties(bfc_bzip2 PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_bzip2 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/libarchive/deps/bzip2")
target_compile_definitions(bfc_bzip2 PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_options(bfc_bzip2 PRIVATE /W0 /utf-8)

add_library(bfc_lz4 STATIC
    libarchive/deps/lz4/lz4.c
    libarchive/deps/lz4/lz4.h
    libarchive/deps/lz4/lz4hc.c
    libarchive/deps/lz4/lz4hc.h
)
set_target_properties(bfc_lz4 PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_lz4 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/libarchive/deps/lz4")
target_compile_definitions(bfc_lz4 PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_options(bfc_lz4 PRIVATE /W0 /utf-8)

file(GLOB BFC_ZSTD_SOURCES CONFIGURE_DEPENDS
    libarchive/deps/zstd/common/*.c
    libarchive/deps/zstd/compress/*.c
    libarchive/deps/zstd/decompress/*.c
)
add_library(bfc_zstd STATIC ${BFC_ZSTD_SOURCES})
set_target_properties(bfc_zstd PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_include_directories(bfc_zstd
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/libarchive/deps/zstd"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/libarchive/deps/zstd/common"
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
add_subdirectory(libarchive/deps/xz EXCLUDE_FROM_ALL)
unset(CMAKE_SKIP_INSTALL_RULES)
set_target_properties(liblzma PROPERTIES AUTOMOC OFF AUTORCC OFF)
target_compile_options(liblzma PRIVATE /W0 /utf-8)

set(BFC_EMBEDDED_LIBARCHIVE ON CACHE BOOL "" FORCE)
set(BFC_LIBARCHIVE_ZLIB_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libarchive/deps/zlib_qt_compat" CACHE PATH "" FORCE)
set(BFC_LIBARCHIVE_BZIP2_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libarchive/deps/bzip2" CACHE PATH "" FORCE)
set(BFC_LIBARCHIVE_LZ4_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libarchive/deps/lz4" CACHE PATH "" FORCE)
set(BFC_LIBARCHIVE_ZSTD_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libarchive/deps/zstd" CACHE PATH "" FORCE)
set(BFC_LIBARCHIVE_LZMA_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libarchive/deps/xz/src/liblzma/api" CACHE PATH "" FORCE)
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
add_subdirectory(libarchive EXCLUDE_FROM_ALL)

if(BFC_ENABLE_THIRD_PARTY_UNITY)
    foreach(bfc_tp_unity_target IN ITEMS
            bfc_qxlsx bfc_lexbor bfc_libxls bfc_bzip2)
        set_target_properties(${bfc_tp_unity_target} PROPERTIES
            UNITY_BUILD ON
            UNITY_BUILD_BATCH_SIZE 16
        )
    endforeach()
endif()
