add_library(bfc_shell STATIC
    cmdpalette.cpp
    cmdpalette.h
    comparewindow.cpp
    comparewindow.h
    comparewindow_events.cpp
    comparewindow_sessions.cpp
    comparewindow_tabs.cpp
    folderchildnavigator.cpp
    folderchildnavigator.h
    homedropzone.cpp
    homedropzone.h
    homepagewidget.cpp
    homepagewidget.h
    homepagewidget_sessions.cpp
    homesessiondetailcard.cpp
    homesessiondetailcard.h
    homesessionrail.cpp
    homesessionrail.h
    onboardingdialog.cpp
    onboardingdialog.h
    singleinstanceipc.cpp
    singleinstanceipc.h
    splitsessionview.cpp
    splitsessionview.h
    startupprofiler.cpp
    startupprofiler.h
    sessionrecoverycontroller.cpp
    sessionrecoverycontroller.h
    sessionfolderrulesdialog.cpp
    sessionfolderrulesdialog.h
    sessionscriptexportdialog.cpp
    sessionscriptexportdialog.h
    tabsessionstore.cpp
    tabsessionstore.h
    windowdroprouter.cpp
    windowdroprouter.h
    windowmenuactionbinder.cpp
    windowmenuactionbinder.h
    windowsessioncontroller.cpp
    windowsessioncontroller.h
    helpcontent.cpp
    helpcontent.h
    helpdialog.cpp
    helpdialog_find.cpp
    helpdialog.h
    helpnavigation.cpp
    helpnavigation.h
    settingsdialog.cpp
    settingsdialog.h
    settingsdialog_persistence.cpp
    settingsintegrationpage.cpp
    settingsintegrationpage.h
)
target_include_directories(bfc_shell PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(bfc_shell PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_shell PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)

add_library(bfc_help_resources STATIC)
target_link_libraries(bfc_help_resources PRIVATE Qt6::Core)
qt_add_resources(bfc_help_resources "compare_help"
    PREFIX "/help"
    BASE "${PROJECT_SOURCE_DIR}/help"
    FILES
        "${PROJECT_SOURCE_DIR}/help/zh/quick_start.html"
        "${PROJECT_SOURCE_DIR}/help/zh/workspace_tabs.html"
        "${PROJECT_SOURCE_DIR}/help/zh/sessions_portable.html"
        "${PROJECT_SOURCE_DIR}/help/zh/shortcuts_menu.html"
        "${PROJECT_SOURCE_DIR}/help/zh/folder_compare.html"
        "${PROJECT_SOURCE_DIR}/help/zh/folder_sync.html"
        "${PROJECT_SOURCE_DIR}/help/zh/folder_merge.html"
        "${PROJECT_SOURCE_DIR}/help/zh/text_compare.html"
        "${PROJECT_SOURCE_DIR}/help/zh/text_merge.html"
        "${PROJECT_SOURCE_DIR}/help/zh/table_compare.html"
        "${PROJECT_SOURCE_DIR}/help/zh/binary_compare.html"
        "${PROJECT_SOURCE_DIR}/help/zh/image_compare.html"
        "${PROJECT_SOURCE_DIR}/help/zh/special_viewers.html"
        "${PROJECT_SOURCE_DIR}/help/zh/session_rules.html"
        "${PROJECT_SOURCE_DIR}/help/zh/global_settings.html"
        "${PROJECT_SOURCE_DIR}/help/zh/status_legend.html"
        "${PROJECT_SOURCE_DIR}/help/zh/cookbook_filters.html"
        "${PROJECT_SOURCE_DIR}/help/zh/cookbook_tables.html"
        "${PROJECT_SOURCE_DIR}/help/zh/tool_integration.html"
        "${PROJECT_SOURCE_DIR}/help/zh/cli_scripting.html"
        "${PROJECT_SOURCE_DIR}/help/zh/faq_troubleshooting.html"
        "${PROJECT_SOURCE_DIR}/help/zh/about_licenses.html"
        "${PROJECT_SOURCE_DIR}/help/en/quick_start.html"
        "${PROJECT_SOURCE_DIR}/help/en/workspace_tabs.html"
        "${PROJECT_SOURCE_DIR}/help/en/sessions_portable.html"
        "${PROJECT_SOURCE_DIR}/help/en/shortcuts_menu.html"
        "${PROJECT_SOURCE_DIR}/help/en/folder_compare.html"
        "${PROJECT_SOURCE_DIR}/help/en/folder_sync.html"
        "${PROJECT_SOURCE_DIR}/help/en/folder_merge.html"
        "${PROJECT_SOURCE_DIR}/help/en/text_compare.html"
        "${PROJECT_SOURCE_DIR}/help/en/text_merge.html"
        "${PROJECT_SOURCE_DIR}/help/en/table_compare.html"
        "${PROJECT_SOURCE_DIR}/help/en/binary_compare.html"
        "${PROJECT_SOURCE_DIR}/help/en/image_compare.html"
        "${PROJECT_SOURCE_DIR}/help/en/special_viewers.html"
        "${PROJECT_SOURCE_DIR}/help/en/session_rules.html"
        "${PROJECT_SOURCE_DIR}/help/en/global_settings.html"
        "${PROJECT_SOURCE_DIR}/help/en/status_legend.html"
        "${PROJECT_SOURCE_DIR}/help/en/cookbook_filters.html"
        "${PROJECT_SOURCE_DIR}/help/en/cookbook_tables.html"
        "${PROJECT_SOURCE_DIR}/help/en/tool_integration.html"
        "${PROJECT_SOURCE_DIR}/help/en/cli_scripting.html"
        "${PROJECT_SOURCE_DIR}/help/en/faq_troubleshooting.html"
        "${PROJECT_SOURCE_DIR}/help/en/about_licenses.html"
)

target_link_libraries(bfc_shell
    PUBLIC bfc_ui_kit bfc_application
    PRIVATE
        bfc_help_resources
        bfc_ui_binary
        bfc_ui_text
        bfc_ui_folder
        bfc_ui_table
        bfc_ui_image
        bfc_ui_archive
        bfc_ui_executable
        bfc_ui_media
        bfc_ui_registry
        Qt6::PrintSupport
        Qt6::Svg
)
