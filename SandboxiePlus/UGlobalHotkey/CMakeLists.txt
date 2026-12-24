add_library(UGlobalHotkey SHARED
    uexception.cpp
    uglobalhotkeys.cpp
    ukeysequence.cpp

    hotkeymap.h
    uexception.h
    uglobal.h
    uglobalhotkeys.h
    ukeysequence.h
)

target_compile_definitions(UGlobalHotkey PRIVATE UGLOBALHOTKEY_LIBRARY)
target_link_libraries(UGlobalHotkey
    PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets
    PRIVATE Qt6::GuiPrivate)
if(WIN32)
    target_link_libraries(UGlobalHotkey PRIVATE user32)
else()
    # through X11: a Wayland session has no way for a program to grab a key like this
    target_link_libraries(UGlobalHotkey PRIVATE xcb xcb-keysyms)
endif()

sbie_check_vcxproj(UGlobalHotkey uglobalhotkey.vcxproj)
