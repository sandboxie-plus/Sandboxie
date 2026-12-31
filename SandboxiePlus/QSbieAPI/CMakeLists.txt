# Built without optimization, as it always was with qmake
string(REPLACE "/O2" "" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")

add_library(QSbieAPI SHARED
    stdafx.cpp
    SbieAPI.cpp
    SbieUtils.cpp
    Sandboxie/BoxBorder.cpp
    Sandboxie/SandBox.cpp
    Sandboxie/SbieTemplates.cpp
    Helpers/NtIO.cpp
    Helpers/DbgHelper.cpp

    qsbieapi_global.h
    stdafx.h
    ../../Sandboxie/common/win32_ntddk.h
    SbieUtils.h
    SbieAPI.h
    Sandboxie/BoxBorder.h
    Sandboxie/SbieTemplates.h
    Helpers/NtIO.h
    Helpers/DbgHelper.h

    QSbieAPI.rc
)

# QBoxBase is folded into this backend DLL (OBJECT lib absorbed PRIVATE below),
# so QSbieAPI must export its classes: define QBOXBASE_LIB here too.
target_compile_definitions(QSbieAPI PRIVATE QSBIEAPI_LIB QBOXBASE_LIB)
target_include_directories(QSbieAPI PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_precompile_headers(QSbieAPI PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/stdafx.h>")
target_link_libraries(QSbieAPI
    PUBLIC Qt6::Core Qt6::Concurrent
    PRIVATE QBoxBase ntdll advapi32 ole32 user32 shell32 gdi32)

# The seamless Sandboxie-desktop backend (PrintDesktop/PrintWindow GUI proxy)
# is private; key it off the same sentinel SandMan uses (DesktopViewer.cpp) so
# both modules define the macro together and keep a consistent CSbieAPI vtable.
if(EXISTS "${CMAKE_SOURCE_DIR}/SandboxiePlus/SandMan/Helpers/DesktopViewer.cpp")
    target_compile_definitions(QSbieAPI PRIVATE SANDBOXIE_DESKTOP)
endif()

sbie_check_vcxproj(QSbieAPI QSbieAPI.vcxproj)
