# --- Layer 1: bfc_domain (contracts, codecs, format registry, drop decisions) ---

add_library(bfc_domain STATIC
    core/appidentity.h
    core/apppaths.cpp
    core/apppaths.h
    core/appversion.h
    core/formatutils.cpp
    core/formatutils.h
    core/i18n.cpp
    core/i18n.h
    core/maskedpattern.cpp
    core/maskedpattern.h
    core/winhandle.h
    core/workflowid.h
    binary/binarysession.cpp
    binary/binarysession.h
    core/textcodec.cpp
    core/textcodec.h
)
target_include_directories(bfc_domain PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/binary"
    "${CMAKE_CURRENT_SOURCE_DIR}/text"
    "${CMAKE_CURRENT_SOURCE_DIR}/folder"
    "${CMAKE_CURRENT_SOURCE_DIR}/table"
    "${CMAKE_CURRENT_SOURCE_DIR}/archive"
    "${CMAKE_CURRENT_SOURCE_DIR}/media"
    "${CMAKE_CURRENT_SOURCE_DIR}/platform"
    "${CMAKE_CURRENT_SOURCE_DIR}/cli"
)
target_compile_options(bfc_domain PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_domain PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_domain
    PUBLIC Qt6::Core
    PRIVATE Qt6::Core5Compat
)

# Compile and embed English translation catalog (:/i18n/compare_en_US.qm) via dedicated resource library
set(BFC_EN_TS "${PROJECT_SOURCE_DIR}/translations/compare_en_US.ts")
set(BFC_EN_QM_DIR "${PROJECT_BINARY_DIR}/translations")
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
    core/atomicdocumentwriter.cpp
    core/atomicdocumentwriter.h
    platform/sharedreadfile_win.cpp
    platform/sharedreadfile_win.h
)
target_compile_options(bfc_io PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_io PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_io PUBLIC bfc_domain)

# --- Layer 2: Isolated domain algorithm libraries ---

# Heavy archive domain (libarchive + bzip2 + lz4 + zstd + liblzma + zlib)
add_library(bfc_algo_archive STATIC
    archive/archivecomparer.cpp
    archive/archivecomparer.h
    archive/archivecomparer_internal.h
    archive/archivecomparer_tar.cpp
    archive/archiveextract.cpp
    archive/archiveextract.h
    archive/archivewriter.cpp
    archive/archivewriter.h
    archive/archivewriter_internal.h
    archive/archivewriter_tar.cpp
    archive/archivewriter_zip64.cpp
)
target_compile_options(bfc_algo_archive PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_algo_archive PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_algo_archive
    PUBLIC bfc_io
    PRIVATE archive_static Qt6::ZlibPrivate
)

# Isolated table engine (pure Core, zero QXlsx/SQLite/Lexbor/libxls)
add_library(bfc_algo_table STATIC
    table/tablecomparer.cpp
    table/tablecomparer.h
    table/tablecomparer_detect.cpp
    table/tablecomparer_internal.h
    table/tablecomparer_reader.cpp
    table/tablecomparer_sort.cpp
    table/tablecomparer_unsorted.cpp
    table/tablecomparer_value.cpp
    table/tableedit.cpp
    table/tablefixedwidth.cpp
    table/tablefixedwidth.h
    table/tabletextarena.cpp
    table/tabletextarena.h
)
target_compile_options(bfc_algo_table PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_algo_table PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_algo_table
    PUBLIC bfc_io
    PRIVATE bfc_xxhash
)

# Heavy third-party table format adapters (QXlsx, libxls, SQLite, Lexbor, yyjson)
add_library(bfc_table_adapters STATIC
    table/htmltableparser.cpp
    table/htmltableparser.h
    table/jsonl_table_adapter.cpp
    table/jsonl_table_adapter.h
    table/ods_table_adapter.cpp
    table/ods_table_adapter.h
    table/sqlite_table_adapter.cpp
    table/sqlite_table_adapter.h
    table/tableadapter.cpp
    table/tableadapter.h
    table/xls_table_adapter.cpp
    table/xls_table_adapter.h
    table/xlsx_number_format.cpp
    table/xlsx_number_format.h
    table/xlsx_stream_reader.cpp
    table/xlsx_stream_reader.h
    table/xlsx_table_adapter.cpp
    table/xlsx_table_adapter.h
    table/xlsx_table_batch_edit.cpp
)
target_compile_options(bfc_table_adapters PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_table_adapters PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_table_adapters
    PUBLIC bfc_algo_table
    PRIVATE bfc_qxlsx bfc_libxls bfc_sqlite bfc_yyjson bfc_lexbor
)

# Lightweight interdependent core algorithms (binary, folder, text)
add_library(bfc_algo_core STATIC
    binary/binarypatch.cpp
    binary/binarypatch.h
    binary/binarypatch_build.cpp
    binary/binarypatch_internal.h
    binary/filecomparer.cpp
    binary/filecomparer.h
    binary/filecomparer_internal.h
    binary/filecomparer_resync.cpp
    binary/filereplacer.cpp
    binary/filereplacer.h
    binary/filesearcher.cpp
    binary/filesearcher.h
    folder/folderalignoverride.cpp
    folder/folderalignoverride.h
    folder/foldercomparer.cpp
    folder/foldercomparer.h
    folder/foldercomparer_internal.h
    folder/foldercomparer_pairing.cpp
    folder/foldercomparer_parallel.cpp
    folder/foldercomparer_stream.cpp
    folder/foldercopy.cpp
    folder/foldercopy.h
    folder/folderincremental.cpp
    folder/folderincremental.h
    folder/foldermerge.cpp
    folder/foldermerge.h
    folder/folderoperation.cpp
    folder/folderoperation.h
    folder/folderoperation_journal.cpp
    folder/folderpaireval.cpp
    folder/folderpaireval.h
    folder/folderpathfilter.cpp
    folder/folderpathfilter.h
    folder/folderrename.cpp
    folder/folderrename.h
    folder/folderscancache.cpp
    folder/folderscancache.h
    folder/foldersnapshot.cpp
    folder/foldersync.cpp
    folder/foldersync.h
    folder/folderwinfs.cpp
    folder/folderwinfs.h
    text/document_extractor.cpp
    text/document_extractor.h
    text/document_extractor_pdf.cpp
    text/document_extractor_pdf_layout.cpp
    text/document_extractor_pdf_layout.h
    text/document_extractor_pdf_stream.cpp
    text/document_extractor_rtf.cpp
    text/externalconverter.cpp
    text/externalconverter.h
    text/filecontentpipeline.cpp
    text/filecontentpipeline.h
    text/linediff.cpp
    text/linediff.h
    text/pagedtextindex.cpp
    text/pagedtextindex.h
    text/pagedtextpatch.cpp
    text/pagedtextpatch.h
    text/structured_diff.cpp
    text/structured_formats.cpp
    text/structured_history.cpp
    text/structured_merge.cpp
    text/structured_merge.h
    text/structured_merge_array.cpp
    text/structured_merge_internal.h
    text/structured_merge_output.cpp
    text/structured_patch.cpp
    text/structured_patch_internal.h
    text/structured_patch_json.cpp
    text/structured_toml.cpp
    text/structured_yaml.cpp
    text/structuredsemantic.cpp
    text/structuredsemantic.h
    text/textalignmap.cpp
    text/textalignmap.h
    text/textcomparer.cpp
    text/textcomparer.h
    text/textcomparer_align.cpp
    text/textcomparer_inline.cpp
    text/textcomparer_internal.h
    text/textcomparer_reader.cpp
    text/textcomparer_structured.cpp
    text/textcomparer_unsorted.cpp
    text/texteditfile.cpp
    text/texteditfile.h
    text/textincrementaldiff.cpp
    text/textincrementaldiff.h
    text/textlexer.cpp
    text/textlexer.h
    text/textlexer_extra.cpp
    text/textlexer_grammar.cpp
    text/textlexer_internal.h
    text/textlexer_tables.cpp
    text/textmerger.cpp
    text/textmerger.h
    text/textmerger_changes.cpp
    text/textmerger_internal.h
    text/textmerger_resolve.cpp
    text/textmerger_resolve.h
    text/textmovedetect.cpp
    text/textmovedetect.h
    text/textpatch.cpp
    text/textpatch.h
    text/textrulepresets.cpp
    text/textrulepresets.h
    text/textwindowreader.cpp
    text/textwindowreader.h
)
target_compile_options(bfc_algo_core PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_algo_core PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_algo_core
    PUBLIC bfc_io
    PRIVATE bfc_algo_archive bfc_xxhash bfc_xdiff bfc_yyjson bfc_tomlplusplus bfc_ryml Qt6::ZlibPrivate
)

add_library(bfc_algo_media STATIC
    media/imagealign.cpp
    media/imagealign.h
    media/imagecolordiff.cpp
    media/imagecolordiff.h
    media/imagecomparer.cpp
    media/imagecomparer.h
    media/imagecomparer_internal.h
    media/imagecomparer_page.cpp
    media/imagemetadata.cpp
    media/imagemetadata.h
    media/mediacomparer.cpp
    media/mediacomparer.h
    media/mediacomparer_internal.h
    media/mediacomparer_mkv.cpp
    media/mediacomparer_mp4.cpp
    media/mediacomparer_riff_ogg.cpp
    media/mediacover.cpp
    media/mediacover.h
    platform/imagestream_win.cpp
    platform/imagestream_win.h
)
target_compile_options(bfc_algo_media PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_algo_media PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_algo_media
    PUBLIC bfc_io Qt6::Gui
    PRIVATE bfc_taglib windowscodecs ole32
)

add_library(bfc_algo_platform STATIC
    platform/executablecomparer.cpp
    platform/executablecomparer.h
    platform/executablecomparer_internal.h
    platform/executablecomparer_tables.cpp
    platform/peauthenticode.cpp
    platform/peauthenticode.h
    platform/registrycomparer.cpp
    platform/registrycomparer.h
)
target_compile_options(bfc_algo_platform PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_algo_platform PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_algo_platform
    PUBLIC bfc_io
    PRIVATE bfc_algo_table version crypt32
)

add_library(bfc_algorithms INTERFACE)
target_compile_definitions(bfc_algorithms INTERFACE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_algorithms INTERFACE
    bfc_algo_archive
    bfc_algo_table
    bfc_algo_core
    bfc_algo_media
    bfc_algo_platform
)

# --- Layer 3: bfc_execution (task lifecycle, cancellation, workers, sinks) ---

add_library(bfc_execution STATIC
    core/asynctaskhost.cpp
    core/asynctaskhost.h
    core/filewatchservice.cpp
    core/filewatchservice.h
    text/texttask.cpp
    text/texttask.h
)
target_compile_options(bfc_execution PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_execution PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_execution PUBLIC bfc_algo_core)

# --- Layer 4: bfc_infrastructure (persistence, reports, format & OS adapters) ---

add_library(bfc_infrastructure STATIC
    archive/archivereport.cpp
    archive/archivereport.h
    binary/binaryreport.cpp
    binary/binaryreport.h
    core/comparesession.cpp
    core/comparesession.h
    core/compareworkspace.cpp
    core/compareworkspace.h
    platform/consolecancel.cpp
    platform/consolecancel.h
    platform/crashdump.cpp
    platform/crashdump.h
    core/diagnosticreport.cpp
    core/diagnosticreport.h
    platform/executablereport.cpp
    platform/executablereport.h
    core/externaltoolconfig.cpp
    core/externaltoolconfig.h
    core/formatregistry.cpp
    core/formatregistry.h
    core/sessionfoldertree.cpp
    core/sessionfoldertree.h
    core/settingsstore.cpp
    core/settingsstore.h
    folder/folderreport.cpp
    folder/folderreport.h
    folder/folderpatch.cpp
    folder/folderpatch.h
    core/htmlreport2.cpp
    core/htmlreport2.h
    media/mediareport.cpp
    media/mediareport.h
    platform/registryreport.cpp
    platform/registryreport.h
    platform/regsnapshot.cpp
    platform/regsnapshot.h
    table/tablereport.cpp
    table/tablereport.h
    text/textreport.cpp
    text/textreport.h
)
target_compile_options(bfc_infrastructure PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_infrastructure PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_infrastructure
    PUBLIC bfc_execution bfc_algo_archive bfc_algo_table bfc_algo_media bfc_algo_platform
    PRIVATE advapi32
)

# --- Layer 5: bfc_application (headless CLI & workflow orchestration) ---

add_library(bfc_application STATIC
    cli/cliautomation.cpp
    cli/cliautomation.h
    cli/commandline.cpp
    cli/commandline.h
    cli/commandline_internal.h
    cli/commandline_modes.cpp
    cli/commandline_patch.cpp
    cli/commandline_reports.cpp
    cli/commandline_specialized_modes.cpp
    cli/commandline_table.cpp
    cli/scriptengine.cpp
    cli/scriptengine.h
    cli/scriptengine_reports.cpp
    cli/scriptengine_reports.h
    cli/workflowrouter.cpp
    cli/workflowrouter.h
)
target_compile_options(bfc_application PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_application PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_application
    PUBLIC bfc_infrastructure
    PRIVATE bfc_table_adapters
)
