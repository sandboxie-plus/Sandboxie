# A multi-row QTabBar and QTabWidget, from TaskExplorer
add_library(qextwidgets SHARED
    qtabbarex.cpp
    qtabwidgetex.cpp

    qextwidgets_global.h
    qtabbarex.h
    qtabbarex_p.h
    qtabwidgetex.h
    qtabwidgetex_p.h
)

target_compile_definitions(qextwidgets PRIVATE QEXTWIDGETS_LIB)

# moc's output needs the private classes, which the public headers only declare
set_target_properties(qextwidgets PROPERTIES AUTOMOC_MOC_OPTIONS
    "-f${CMAKE_CURRENT_SOURCE_DIR}/qtabbarex_p.h;-f${CMAKE_CURRENT_SOURCE_DIR}/qtabwidgetex_p.h")

target_link_libraries(qextwidgets
    PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets
    PRIVATE Qt6::CorePrivate Qt6::GuiPrivate Qt6::WidgetsPrivate)

sbie_check_vcxproj(qextwidgets qextwidgets.vcxproj)
