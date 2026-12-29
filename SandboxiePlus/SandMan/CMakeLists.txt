add_executable(SandMan WIN32
    main.cpp
    stdafx.cpp
    SandMan.cpp
    SbiePlusAPI.cpp
    Brand.cpp
    SbieProcess.cpp
    BoxJob.cpp
    BoxMonitor.cpp
    Models/TraceModel.cpp
    Models/MonitorModel.cpp
    Models/SbieModel.cpp
    Views/SbieView.cpp
    Views/FileView.cpp
    Views/TraceView.cpp
    Views/StackView.cpp
    Helpers/IniHighlighter.cpp
    Helpers/Documentation.cpp
    Helpers/DocumentationSearch.cpp
    Windows/DocumentationWindow.cpp
    Helpers/TabOrder.cpp
    Windows/BorderFontDialog.cpp
    Windows/OptionsWindow.cpp
    Windows/OptionsPlatform.cpp
    Windows/EditorSettingsWindow.cpp
    Windows/PopUpWindow.cpp
    Windows/RecoveryWindow.cpp
    Windows/SettingsWindow.cpp
    Windows/SettingsPlatform.cpp
    Windows/SnapshotsWindow.cpp
    Windows/SelectBoxWindow.cpp
    Windows/ShellBoxSelector.cpp
    Windows/TestProxyDialog.cpp
    ../Support/OnlineUpdater.cpp
    ../Support/SupportCert.cpp
    ../Support/SupportDialog.cpp
    SbieSupport.cpp
    ../Support/SupportPage.cpp
    ../Support/UpdaterPage.cpp
    Wizards/NewBoxWizard.cpp
    Wizards/TemplateWizard.cpp
    Wizards/SetupWizard.cpp
    Wizards/BoxAssistant.cpp
    Windows/BoxImageWindow.cpp
    Windows/CompressDialog.cpp
    Windows/ExtractDialog.cpp
    Windows/RenameSandboxDialog.cpp
    Mcp/McpClientSetup.cpp
    Mcp/McpConnectDialog.cpp
    Mcp/McpSessionWindow.cpp
    Mcp/McpSubmitDialog.cpp
    Mcp/McpAudit.cpp
    Mcp/McpStream.cpp
    Mcp/McpConsent.cpp
    Mcp/McpOperate.cpp
    Mcp/McpReport.cpp
    Mcp/McpKnowledge.cpp
    Mcp/McpProtocol.cpp
    Mcp/McpRedact.cpp
    Mcp/McpSession.cpp
    Mcp/McpServer.cpp
    Mcp/McpTools.cpp
    Boxes/BoxReport.cpp
    Boxes/BoxShadows.cpp
    Engine/BoxEngine.cpp
    Engine/ScriptManager.cpp
    Engine/BoxObject.cpp
    Engine/IniObject.cpp
    Engine/SbieObject.cpp
    Engine/JSEngineExt.cpp
    Engine/SysObject.cpp
    AddonManager.cpp
    BoxTransfer.cpp

    stdafx.h
    SandMan.h
    SbiePlusAPI.h
    BoxBackend.h
    BoxPlusHost.h
    Brand.h
    SbieProcess.h
    BoxJob.h
    BoxMonitor.h
    Models/SbieModel.h
    Models/TraceModel.h
    Models/MonitorModel.h
    Views/SbieView.h
    Views/FileView.h
    Views/TraceView.h
    Views/LogAutoScroll.h
    Views/StackView.h
    Helpers/FindTool.h
    Helpers/FullScreen.h
    Helpers/WinAdmin.h
    Helpers/WinHelper.h
    Helpers/StorageInfo.h
    Helpers/ReadDirectoryChanges.h
    Helpers/ReadDirectoryChangesPrivate.h
    Helpers/TabOrder.h
    Helpers/IniHighlighter.h
    Helpers/Documentation.h
    Helpers/DocumentationSearch.h
    Windows/DocumentationWindow.h
    Helpers/IniValueTokenizer.h
    Helpers/MiniDumpFilter.h
    Windows/RecoveryWindow.h
    Windows/PopUpWindow.h
    Windows/SnapshotsWindow.h
    Windows/SettingsWindow.h
    Windows/BorderFontDialog.h
    Windows/OptionsWindow.h
    Windows/PendingChanges.h
    Windows/EditorSettingsWindow.h
    Windows/SelectBoxWindow.h
    Windows/ShellBoxSelector.h
    Windows/TestProxyDialog.h
    ../Support/OnlineUpdater.h
    ../Support/SupportCert.h
    ../Support/SupportDialog.h
    SbieSupport.h
    SupportConfig.h
    ../Support/SupportPage.h
    ../Support/UpdaterPage.h
    Wizards/NewBoxWizard.h
    Wizards/TemplateWizard.h
    Wizards/SetupWizard.h
    Wizards/BoxAssistant.h
    Windows/BoxImageWindow.h
    Windows/CompressDialog.h
    Windows/ExtractDialog.h
    Windows/RenameSandboxDialog.h
    Mcp/McpServer.h
    Mcp/McpSession.h
    Mcp/McpClientSetup.h
    Mcp/McpConnectDialog.h
    Mcp/McpSessionWindow.h
    Mcp/McpSubmitDialog.h
    Mcp/McpAudit.h
    Mcp/McpStream.h
    Mcp/McpOperate.h
    Mcp/McpReport.h
    Mcp/McpKnowledge.h
    Mcp/McpConsent.h
    Mcp/McpProtocol.h
    Mcp/McpRedact.h
    Mcp/McpTools.h
    Boxes/BoxReport.h
    Boxes/BoxShadows.h
    Engine/BoxEngine.h
    Engine/ScriptManager.h
    Engine/BoxObject.h
    Engine/IniObject.h
    Engine/SbieObject.h
    Engine/SysObject.h
    Engine/V4ScriptDebuggerApi.h
    Engine/JSEngineExt.h
    Engine/WizardObject.h
    CustomStyles.h
    AddonManager.h
    BoxTransfer.h

    Forms/EditorSettingsWindow.ui
    Forms/SelectBoxWindow.ui
    Forms/ShellBoxSelector.ui
    Forms/OptionsWindow.ui
    Forms/PopUpWindow.ui
    Forms/RecoveryWindow.ui
    Forms/SettingsWindow.ui
    Forms/SnapshotsWindow.ui
    Forms/BoxImageWindow.ui
    Forms/CompressDialog.ui
    Forms/ExtractDialog.ui
    Forms/RenameSandboxDialog.ui
    Forms/TestProxyDialog.ui
    ../Support/SupportPage.ui
    ../Support/UpdaterPage.ui

    Resources/SandMan.qrc
)

# What only Windows has
if(WIN32)
    target_sources(SandMan PRIVATE
        SbiePlusAPI_win.cpp
        ../../SandboxieTools/Common/verify.c
        Models/NtObjectModel.cpp
        Views/NtObjectView.cpp
        Helpers/FindTool.cpp
        Helpers/FullScreen.cpp
        Helpers/WinAdmin.cpp
        Helpers/WinHelper.cpp
        Helpers/StorageInfo.cpp
        Helpers/ReadDirectoryChanges.cpp
        Helpers/ReadDirectoryChangesPrivate.cpp
        Helpers/WindowFromPointEx.cpp
        Helpers/MiniDumpFilter.cpp
        Models/NtObjectModel.h
        Views/NtObjectView.h
        SandMan.rc
    )
else()
    target_sources(SandMan PRIVATE Helpers/LinuxHelper.cpp)
    target_link_libraries(SandMan PRIVATE xcb)
endif()

if(WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Helpers/DesktopViewer.cpp")
    target_sources(SandMan PRIVATE
        Helpers/DesktopViewer.cpp
        Helpers/ProxyDesktop.cpp
        Helpers/DesktopViewer.h
    )
    target_compile_definitions(SandMan PRIVATE SANDBOXIE_DESKTOP)
endif()

# What only Wineboxie has
if(SBIE_PRODUCT STREQUAL "Wineboxie")
    target_sources(SandMan PRIVATE
        Windows/BoxLogWindow.cpp
        Windows/BoxLogWindow.h
        Windows/CatalogWindow.cpp
        Windows/CatalogWindow.h
        Windows/PrefixImportWindow.cpp
        Windows/PrefixImportWindow.h
        Windows/WineDebugPage.cpp
        Windows/WineDebugPage.h
        Windows/WineDebuggerDialog.cpp
        Windows/WineDebuggerDialog.h
        Windows/WineDisplayPage.cpp
        Windows/WineDisplayPage.h
        Windows/WineDllPage.cpp
        Windows/WineDllPage.h
        Windows/WineEnvPage.cpp
        Windows/WineEnvPage.h
        Windows/WineGamingPage.cpp
        Windows/WineGamingPage.h
        Windows/WinePresetPage.cpp
        Windows/WinePresetPage.h
        Windows/WineProgramDialog.cpp
        Windows/WineProgramDialog.h
        Windows/WineRunnersPage.cpp
        Windows/WineRunnersPage.h
        Windows/WineSetupPage.cpp
        Windows/WineSetupPage.h
        Wizards/WineBoxPages.cpp
        Wizards/WineBoxPages.h
        Resources/Wineboxie.qrc
    )
endif()

set_target_properties(SandMan PROPERTIES AUTOUIC_SEARCH_PATHS "${CMAKE_CURRENT_SOURCE_DIR}/Forms")
target_include_directories(SandMan PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_precompile_headers(SandMan PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/stdafx.h>")
target_link_libraries(SandMan PRIVATE
    CoreHelpers GuiHelpers QtSingleApp UGlobalHotkey
    Qt6::Core Qt6::Gui Qt6::Network Qt6::Widgets Qt6::Concurrent Qt6::Qml
    Qt6::CorePrivate Qt6::WidgetsPrivate Qt6::QmlPrivate)
if(WIN32)
    target_link_libraries(SandMan PRIVATE QSbieAPI
        ntdll advapi32 ole32 user32 shell32 gdi32 comctl32
        bcrypt version taskschd ws2_32 iphlpapi)
endif()
if(SBIE_PRODUCT STREQUAL "Wineboxie")
    target_link_libraries(SandMan PRIVATE QWineAPI)
endif()
set_target_properties(SandMan PROPERTIES OUTPUT_NAME "${SBIE_MANAGER_NAME}")
sbie_embed_appinfo(SandMan DESCRIPTION "${SBIE_PRODUCT} Manager" ICON Resources/SandMan-Wine.png)

sbie_check_vcxproj(SandMan SandMan.vcxproj)

#
# Translations, put where Installer/copy_build.cmd takes them from; on Linux
# where the program looks for them
#
if(WIN32)
    set(SBIE_QM_DIR "${CMAKE_SOURCE_DIR}/SandboxiePlus/Build_SandMan_${SBIE_ARCH}/release")
else()
    set(SBIE_QM_DIR "${SBIE_OUTPUT_DIR}/translations")
endif()
file(GLOB SANDMAN_TS CONFIGURE_DEPENDS sandman_*.ts)
set(SANDMAN_QM "")
foreach(ts IN LISTS SANDMAN_TS)
    cmake_path(GET ts STEM name)
    set(qm "${SBIE_QM_DIR}/${name}.qm")
    add_custom_command(OUTPUT "${qm}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${SBIE_QM_DIR}"
        COMMAND Qt6::lrelease -silent "${ts}" -qm "${qm}"
        DEPENDS "${ts}"
        VERBATIM)
    list(APPEND SANDMAN_QM "${qm}")
endforeach()
add_custom_target(SandManTranslations ALL DEPENDS ${SANDMAN_QM})
