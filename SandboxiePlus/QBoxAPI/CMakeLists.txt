#
# QBoxAPI - the box model the programs are written against: the interface of a
# backend, the box, the process, the ini section, and the bookkeeping that
# means the same for every backend.
#
# Qt Core only. The Linux service and its agents use this too.
#
add_library(QBoxAPI SHARED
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
    qboxapi_global.h
    stdafx.h
)

target_compile_definitions(QBoxAPI PRIVATE QBOXAPI_LIB)
target_include_directories(QBoxAPI PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_precompile_headers(QBoxAPI PRIVATE stdafx.h)
target_link_libraries(QBoxAPI PUBLIC Qt6::Core)
if(WIN32)
    target_link_libraries(QBoxAPI PRIVATE ntdll)
endif()

sbie_check_vcxproj(QBoxAPI QBoxAPI.vcxproj)
