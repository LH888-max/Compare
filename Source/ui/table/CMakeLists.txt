add_library(bfc_ui_table STATIC
    table_factory.cpp
    tablecelldelegate.cpp
    tablecelldelegate.h
    tablecolumnrulespanel.cpp
    tablecolumnrulespanel.h
    tablecomparepage.cpp
    tablecomparepage.h
    tablecomparepage_edit.cpp
    tablecomparepage_run.cpp
    tabledirtybuffer.cpp
    tabledirtybuffer.h
    tableeditcontroller.cpp
    tableeditcontroller.h
    tablegridmodel.cpp
    tablegridmodel.h
    tablegridview.cpp
    tablegridview.h
    tablegridview_interaction.cpp
    tablehelpers.cpp
    tablehelpers.h
    tablehelpers_ui.cpp
    tableoverviewbar.cpp
    tableoverviewbar.h
    tableresultmodel.cpp
    tableresultmodel.h
    tablesessionstate.cpp
    tablesessionstate.h
    tablesheetcoordinator.cpp
    tablesheetcoordinator.h
    tablesheetcoordinator_rules.cpp
)
target_include_directories(bfc_ui_table PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(bfc_ui_table PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_table PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_table
    PUBLIC bfc_ui_kit
    PRIVATE bfc_table_adapters
)
