#
# What the projects in SandboxiePlus/ have in common.
#

# The architecture, by the names used in the installer scripts
if(WIN32)
    set(SBIE_ARCH "${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}")
else()
    set(SBIE_ARCH "linux-${CMAKE_SYSTEM_PROCESSOR}")
endif()

# The same place the qmake build used, Installer/copy_build.cmd collects from there
if(WIN32)
    set(SBIE_OUTPUT_DIR "${CMAKE_SOURCE_DIR}/SandboxiePlus/Bin/${SBIE_ARCH}/$<CONFIG>")
    set(SBIE_LIBRARY_DIR "${SBIE_OUTPUT_DIR}")
else()
    # One folder that can be run and packed as it is: the programs, and the
    # libraries in lib/ below them.
    set(SBIE_OUTPUT_DIR "${CMAKE_SOURCE_DIR}/SandboxiePlus/Bin/${SBIE_ARCH}")
    set(SBIE_LIBRARY_DIR "${SBIE_OUTPUT_DIR}/lib")
endif()
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${SBIE_OUTPUT_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${SBIE_LIBRARY_DIR}")

if(MSVC)
    add_compile_definitions(UNICODE _UNICODE _ENABLE_EXTENDED_ALIGNED_STORAGE)
    add_compile_options(/MP /utf-8)

    # Release builds are optimized and have symbols, as with qmake
    add_compile_options("$<$<CONFIG:Release>:/Zi>")
    add_link_options("$<$<CONFIG:Release>:/DEBUG;/OPT:REF;/OPT:ICF;/INCREMENTAL:NO>")
endif()

if(NOT WIN32)
    # The code comes from Visual Studio and leans on what GCC and Clang are noisy about
    add_compile_options(-Wno-unused-parameter -Wno-unused-variable -Wno-unused-function -Wno-reorder -Wno-switch)

    # The libraries are looked for beside the program. DT_RPATH, not DT_RUNPATH:
    # only the former also counts for what a library in lib/ needs itself.
    # CMake adds the folder of the Qt it was built with until that is packed too.
    set(CMAKE_BUILD_RPATH "$ORIGIN/lib" "$ORIGIN")
    set(CMAKE_INSTALL_RPATH "$ORIGIN/lib" "$ORIGIN")
    add_link_options(-Wl,--disable-new-dtags -Wl,--as-needed)

    # The version: the Linux products have their own
    file(STRINGS "${CMAKE_SOURCE_DIR}/SandboxieLinux/version.h" _lines REGEX "^#define VERSION_(MJR|MIN|REV)[ \t]+[0-9]+")
    list(TRANSFORM _lines REPLACE "^#define VERSION_[A-Z]+[ \t]+([0-9]+).*$" "\\1")
    list(JOIN _lines "." SBIE_VERSION)
    message(STATUS "${SBIE_PRODUCT} ${SBIE_VERSION}")
endif()

# sbie_embed_appinfo(): a Linux program's description and icon, inside the file
include(SbieAppInfo)

set(SBIE_PROJECT_CHECK "error" CACHE STRING
    "What to do when a CMakeLists.txt and its .vcxproj name different files: error, warning or off")
set_property(CACHE SBIE_PROJECT_CHECK PROPERTY STRINGS error warning off)

#
# sbie_check_vcxproj(<target> <vcxproj>)
#
# Compares the files a target is built from with those of its Visual Studio
# project, so that a file added to one is not forgotten in the other. Looks at
# everything that is compiled or run through moc, uic, rcc or rc; plain headers
# do not matter to either build and are left alone.
#
function(sbie_check_vcxproj target vcxproj)
    # the Visual Studio projects are for Windows and name what is built there
    if(SBIE_PROJECT_CHECK STREQUAL "off" OR NOT WIN32)
        return()
    endif()

    cmake_path(ABSOLUTE_PATH vcxproj NORMALIZE)
    cmake_path(GET vcxproj PARENT_PATH vcx_dir)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${vcxproj}")

    file(STRINGS "${vcxproj}" lines REGEX
        "<(ClCompile|QtMoc|QtUic|QtRcc|ResourceCompile) Include=|<ExcludedFromBuild.*>true<")
    set(vcx_files "")
    set(current "")
    foreach(line IN LISTS lines)
        if(line MATCHES "ExcludedFromBuild")
            # belongs to the file named last, it is included by another one
            list(REMOVE_ITEM vcx_files "${current}")
        elseif(line MATCHES "Include=\"([^\"]+)\"")
            string(REPLACE "\\" "/" current "${CMAKE_MATCH_1}")
            cmake_path(ABSOLUTE_PATH current BASE_DIRECTORY "${vcx_dir}" NORMALIZE)
            list(APPEND vcx_files "${current}")
        endif()
    endforeach()
    if(NOT vcx_files)
        message(FATAL_ERROR "No files found in ${vcxproj}")
    endif()

    get_target_property(sources ${target} SOURCES)
    set(cmake_files "")
    set(cmake_headers "")
    foreach(source IN LISTS sources)
        cmake_path(ABSOLUTE_PATH source NORMALIZE)
        if(source MATCHES "\\.(c|cpp|ui|qrc|rc)$")
            list(APPEND cmake_files "${source}")
        else()
            list(APPEND cmake_headers "${source}")
        endif()
    endforeach()

    set(report "")
    foreach(file IN LISTS vcx_files)
        if(NOT file IN_LIST cmake_files AND NOT file IN_LIST cmake_headers)
            string(APPEND report "\n  only in the .vcxproj:      ${file}")
        endif()
    endforeach()
    foreach(file IN LISTS cmake_files)
        if(NOT file IN_LIST vcx_files)
            string(APPEND report "\n  only in the CMakeLists.txt: ${file}")
        endif()
    endforeach()

    if(report)
        if(SBIE_PROJECT_CHECK STREQUAL "warning")
            set(level WARNING)
        else()
            set(level SEND_ERROR)
        endif()
        message(${level} "${target}: the CMake and Visual Studio projects differ${report}")
    endif()
endfunction()
