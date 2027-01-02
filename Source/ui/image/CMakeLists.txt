add_library(bfc_ui_image STATIC
    image_factory.cpp
    imageblendcanvas.cpp
    imageblendcanvas.h
    imagecomparepage.cpp
    imagecomparepage.h
    imagecomparepage_run.cpp
    imagecomparerunner.cpp
    imagecomparerunner.h
    imageflickercontroller.cpp
    imageflickercontroller.h
    imagemetadatapanel.cpp
    imagemetadatapanel.h
    imagenavigatoroverlay.cpp
    imagenavigatoroverlay.h
    imageregioncontroller.cpp
    imageregioncontroller.h
    imagesessionstate.cpp
    imagesessionstate.h
    imageviewportcontroller.cpp
    imageviewportcontroller.h
    imageworkbenchlayout.cpp
    imageworkbenchlayout.h
)
target_include_directories(bfc_ui_image PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(bfc_ui_image PRIVATE /utf-8 /W4 /we4062 /we4267 /we4834)
target_compile_definitions(bfc_ui_image PRIVATE QT_DISABLE_DEPRECATED_BEFORE=0x060600)
target_link_libraries(bfc_ui_image PUBLIC bfc_ui_kit)
