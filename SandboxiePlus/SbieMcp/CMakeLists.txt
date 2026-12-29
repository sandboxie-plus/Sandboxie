#
# The bridge between an MCP client that speaks stdio and the endpoint SandMan
# serves: SbieMcp.exe on Windows, elsewhere named after the product.
#
add_executable(SbieMcp main.cpp)
set_target_properties(SbieMcp PROPERTIES OUTPUT_NAME "${SBIE_MCP_NAME}")

target_link_libraries(SbieMcp PRIVATE Qt6::Core Qt6::Network)
if(WIN32)
    target_link_libraries(SbieMcp PRIVATE user32)
endif()

sbie_embed_appinfo(SbieMcp DESCRIPTION "${SBIE_PRODUCT} MCP bridge"
    ICON "${CMAKE_SOURCE_DIR}/SandboxiePlus/SandMan/Resources/sandbox-system.png")

sbie_check_vcxproj(SbieMcp SbieMcp.vcxproj)
