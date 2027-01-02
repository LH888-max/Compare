add_library(bfc_ui_folder STATIC
    folder_factory.cpp
    folderactionexecutor.cpp
    folderactionexecutor.h
    folderactionexecutor_actions.cpp
    folderactionexecutor_internal.h
    folderactionexecutor_plan.cpp
    folderadvancedfilterdialog.cpp
    folderadvancedfilterdialog.h
    folderalignoverridedialog.cpp
    folderalignoverridedialog.h
    folderarchiveops.cpp
    folderarchiveops.h
    folderbatchprogressdrawer.cpp
    folderbatchprogressdrawer.h
    folderbatchrenamedialog.cpp
    folderbatchrenamedialog.h
    foldercomparepage.cpp
    foldercomparepage.h
    foldercomparepage_actions.cpp
    foldercomparepage_run.cpp
    foldercomparepage_ui.h
    foldercontextmenubuilder.cpp
    foldercontextmenubuilder.h
    folderfilterbar.cpp
    folderfilterbar.h
    folderfindinfilespanel.cpp
    folderfindinfilespanel.h
    folderquickpreviewpane.cpp
    folderquickpreviewpane.h
    folderresultmodel.cpp
    folderresultmodel.h
    foldersessioncodec.cpp
    foldersessioncodec.h
    foldersessionstate.cpp
    foldersessionstate.h
    foldersyncpanel.cpp
    foldersyncpanel.h
    foldertouchdialog.cpp
    foldertouchdialog.h
    foldertreecontroller.cpp
    foldertreecontroller.h
    folderwidgets.cpp
    folderwidgets.h
    foldermergepage.cpp
    foldermergepage.h
    foldermergepage_workflow.cpp
    foldermergetablemodel.cpp
    foldermergetablemodel.h
)
target_include_directories(bfc_ui_folder PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(bfc_ui_folder PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_folder PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_folder PUBLIC bfc_ui_kit)
