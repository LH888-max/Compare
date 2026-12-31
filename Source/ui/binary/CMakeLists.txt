add_library(bfc_ui_binary STATIC
    binary_factory.cpp
    binarycomparepage.cpp
    binarycomparepage.h
    binarycomparepage_actions.cpp
    binarycomparepage_session.cpp
    binarycomparerunner.cpp
    binarycomparerunner.h
    binarypatchcontroller.cpp
    binarypatchcontroller.h
    binarypatchcontroller_report.cpp
    binaryreportdialog.cpp
    binaryreportdialog.h
    binarysessionstate.cpp
    binarysessionstate.h
    binarywidgets.cpp
    binarywidgets.h
    binarywidgets_state.cpp
    hexinspectorbar.cpp
    hexinspectorbar.h
    hexsearchbar.cpp
    hexsearchbar.h
    hexviewinteraction.cpp
    hexviewinteraction.h
    hexviewpainter.cpp
    hexviewpainter.h
    hexviewpainter_cache.cpp
    hexviewpainter_internal.h
    hexviewwidget.cpp
    hexviewwidget.h
    hexviewwidget_edit.cpp
    hexviewwidget_internal.h
)
target_include_directories(bfc_ui_binary PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(bfc_ui_binary PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_binary PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_binary
    PUBLIC bfc_ui_kit
    PRIVATE bfc_qhexedit2
)
