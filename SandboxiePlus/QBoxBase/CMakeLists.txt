#
# QBoxBase - the box model the programs are written against: the interface of a
# backend, the box, the process, the ini section, and the bookkeeping that
# means the same for every backend.
#
# Qt Core only. The Linux service and its agents use this too.
#
add_library(QBoxBase OBJECT
    BoxAPI.cpp
    SbieTrace.cpp
    Sandboxie/BoxedProcess.cpp
    Sandboxie/SandBox.cpp
    Sandboxie/SbieIni.cpp
    stdafx.cpp

    BoxAPI.h
    SbieStatus.h
    Sandboxie/BoxedProcess.h
    Sandboxie/SandBox.h
    Sandboxie/SbieIni.h
    SbieDefs.h
    SbieTrace.h
    qboxbase_global.h
    stdafx.h
)

target_compile_definitions(QBoxBase PRIVATE QBOXBASE_LIB)
target_include_directories(QBoxBase PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_precompile_headers(QBoxBase PRIVATE stdafx.h)
target_link_libraries(QBoxBase PUBLIC Qt6::Core)
if(WIN32)
    target_link_libraries(QBoxBase PRIVATE ntdll)
endif()

sbie_check_vcxproj(QBoxBase QBoxBase.vcxproj)
