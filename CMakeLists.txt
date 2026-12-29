cmake_minimum_required(VERSION 3.25)

#
# The Qt programs and libraries in SandboxiePlus/, for the CI and for Linux, and
# the core of the Linux products in SandboxieLinux/.
# For work on Windows there is SandboxiePlus/SandboxiePlus.sln; the two are kept
# in step by sbie_check_vcxproj(), see cmake/SbieHelpers.cmake.
#
# The Windows core, the driver, SbieShell and the tools are built by their own solutions.
#
# On Windows use SandboxiePlus/cmake_plus.cmd, which finds the compiler and Qt.
#

project(SandboxiePlus LANGUAGES C CXX)

#
# Which product is made, see SandboxiePlus/version.h
#
if(WIN32)
    set(SBIE_PRODUCT "SandboxiePlus" CACHE STRING "The product to build")
else()
    set(SBIE_PRODUCT "Wineboxie" CACHE STRING "The product to build")
endif()
if(WIN32 AND SBIE_PRODUCT STREQUAL "SandboxiePlus")
    # no define: this is what the sources make when nothing is said
elseif(NOT WIN32 AND SBIE_PRODUCT STREQUAL "Wineboxie")
    add_compile_definitions(PRODUCT_WINEBOXIE)
else()
    message(FATAL_ERROR "SBIE_PRODUCT=${SBIE_PRODUCT} cannot be built for this system")
endif()

# The names of its programs, as in version.h (SandboxiePlus/ and SandboxieLinux/)
if(SBIE_PRODUCT STREQUAL "Wineboxie")
    set(SBIE_MANAGER_NAME "WineMan")
    set(SBIE_DAEMON_NAME "WineboxieDaemon")
    set(SBIE_AGENT_NAME "WineboxieAgent")
    set(SBIE_START_NAME "WineboxieStart")
    set(SBIE_MCP_NAME "WineboxieMcp")
else()
    set(SBIE_MANAGER_NAME "SandMan")
    set(SBIE_MCP_NAME "SbieMcp")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(WIN32)
    set(CMAKE_CXX_EXTENSIONS OFF)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(SbieHelpers)

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core Gui Widgets Network Concurrent Qml LinguistTools)
if(NOT WIN32)
    # q4wine's list of prefixes is an SQLite file; the certificate is checked with OpenSSL
    find_package(Qt6 REQUIRED COMPONENTS Sql)
    find_package(OpenSSL REQUIRED COMPONENTS Crypto)
    find_package(Threads REQUIRED)
endif()
message(STATUS "Qt ${Qt6_VERSION}: ${Qt6_DIR}")

set(CMAKE_AUTOMOC ON)
if(MSVC)
    # moc does not know the compiler's own defines, and without them it passes
    # over what only Windows has. SandMan.vcxproj says the same to its moc.
    set(CMAKE_AUTOMOC_MOC_OPTIONS -D_WIN32 -D_WIN64)
endif()
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

if(NOT WIN32)
    enable_testing()
endif()

add_subdirectory(SandboxiePlus)
