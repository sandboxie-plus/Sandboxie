# qtlockedfile.cpp and qtlockedfile_win.cpp are included by qtlocalpeer.cpp
add_library(QtSingleApp SHARED
    src/qtlocalpeer.cpp
    src/qtsingleapplication.cpp
    src/qtsinglecoreapplication.cpp

    src/qtlocalpeer.h
    src/qtlockedfile.h
    src/qtsingleapplication.h
    src/qtsinglecoreapplication.h
)

target_compile_definitions(QtSingleApp PRIVATE QT_QTSINGLEAPPLICATION_EXPORT)
target_link_libraries(QtSingleApp PUBLIC Qt6::Core Qt6::Network Qt6::Widgets)

sbie_check_vcxproj(QtSingleApp qtsingleapp/qtsingleapp/qtsingleapp.vcxproj)
