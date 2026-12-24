#
# sbie_embed_appinfo(<target> DESCRIPTION <text> [ICON <png>] [JSON <template>])
#
# Gives an ELF program its own description and icon, inside the file: the
# "appinfo.json" and "appinfo.png" sections, as RootCommander defines them
# (RootCommander's Docs/17-appinfo/170-appinfo-sections.md) and shows them in
# its Properties window and file lists. What a Windows program has in its
# version resource and icon; on Windows this does nothing, the .rc file is the
# place there.
#
# JSON: a template, configured into the build folder; cmake/appinfo.json.in
# when none is given, with @APPINFO_DESCRIPTION@ and @APPINFO_FILENAME@ filled
# in besides @SBIE_VERSION@ and the like.
# ICON: a PNG file, put in as it is.
#
# Added after linking with objcopy. Not allocated: the sections take no memory
# when the program runs, and strip keeps them.
#
# The worker programs share SandMan/Resources/sandbox-system.png (drawn after
# Sandboxie's apps/res/sandbox-system2.ico; its source is the .svg beside it).
set(SBIE_APPINFO_TEMPLATE "${CMAKE_CURRENT_LIST_DIR}/appinfo.json.in")

function(sbie_embed_appinfo target)
    cmake_parse_arguments(ARG "" "DESCRIPTION;JSON;ICON" "" ${ARGN})
    if(WIN32 OR APPLE)
        return()
    endif()
    if(NOT CMAKE_OBJCOPY)
        message(WARNING "sbie_embed_appinfo(${target}): no objcopy; the program gets no description")
        return()
    endif()

    if(ARG_JSON)
        get_filename_component(json_in "${ARG_JSON}" ABSOLUTE)
    else()
        set(json_in "${SBIE_APPINFO_TEMPLATE}")
    endif()
    set(APPINFO_DESCRIPTION "${ARG_DESCRIPTION}")
    get_target_property(APPINFO_FILENAME ${target} OUTPUT_NAME)
    if(NOT APPINFO_FILENAME)
        set(APPINFO_FILENAME "${target}")
    endif()
    set(json_out "${CMAKE_CURRENT_BINARY_DIR}/${target}.appinfo.json")
    configure_file("${json_in}" "${json_out}" @ONLY)

    set(sections --add-section "appinfo.json=${json_out}"
                 --set-section-flags "appinfo.json=noload,readonly")
    set(inputs "${json_out}")
    if(ARG_ICON)
        get_filename_component(icon "${ARG_ICON}" ABSOLUTE)
        list(APPEND sections --add-section "appinfo.png=${icon}"
                             --set-section-flags "appinfo.png=noload,readonly")
        list(APPEND inputs "${icon}")
    endif()

    # A changed description or icon links the program again, and so runs this again.
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${inputs})
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_OBJCOPY}" ${sections} "$<TARGET_FILE:${target}>"
        COMMENT "Embedding appinfo into ${target}"
        VERBATIM)
endfunction()
