#
# What used to be the one library MiscHelpers, now two, as in TaskExplorer:
#
#   CoreHelpers - QtCore and QtNetwork only: settings, archives, the HTTP server
#   GuiHelpers  - the widgets, dialogs and item models
#
# TE_WITH_WIDGETS makes Common.h include CommonGui.h. Whoever links GuiHelpers
# has it defined, CoreHelpers itself has not and so cannot use a widget by accident.
#

# Archive.cpp, ArchiveExtractor.cpp, ArchiveInterface.cpp, ArchiveOpener.cpp and
# ArchiveUpdater.cpp are included by ArchiveHelper.cpp
add_library(CoreHelpers SHARED
    Archive/ArchiveFS.cpp
    Archive/ArchiveHelper.cpp
    Archive/ArchiveThread.cpp
    Archive/CachedArchive.cpp
    Archive/SplitFile.cpp
    Common/Buffer.cpp
    Common/Common.cpp
    Common/Compat.cpp
    Common/CredentialStore.cpp
    Common/Crypto.cpp
    Common/DebugHelpers.cpp
    Common/HttpServer/HttpHelper.cpp
    Common/HttpServer/HttpServer.cpp
    Common/HttpServer/HttpSocket.cpp
    Common/HttpServer/HttpTransport.cpp
    Common/IPC/Discovery.cpp
    Common/IPC/IPCServer.cpp
    Common/IPC/IPCSocket.cpp
    Common/MT/ThreadLock.cpp
    Common/NetworkAccessManager.cpp
    Common/ObjectTracker.cpp
    Common/OtherFunctions.cpp
    Common/PasswordHash.cpp
    Common/qRC4.cpp
    Common/Settings.cpp
    Common/Status.cpp
    Common/Strings.cpp
    Common/Variant.cpp
    Common/Xml.cpp
    Common/XVariant.cpp
    stdafx.cpp

    Archive/Archive.h
    Archive/ArchiveExtractor.h
    Archive/ArchiveFS.h
    Archive/ArchiveHelper.h
    Archive/ArchiveInterface.h
    Archive/ArchiveIO.h
    Archive/ArchiveOpener.h
    Archive/ArchiveThread.h
    Archive/ArchiveUpdater.h
    Archive/CachedArchive.h
    Archive/SplitFile.h
    Common/Buffer.h
    Common/Common.h
    Common/Compat.h
    Common/CredentialStore.h
    Common/Credentials.h
    Common/Crypto.h
    Common/DebugHelpers.h
    Common/Exception.h
    Common/FlexError.h
    Common/HttpServer/HttpHelper.h
    Common/HttpServer/HttpServer.h
    Common/HttpServer/HttpSocket.h
    Common/HttpServer/HttpTransport.h
    Common/IPC/Discovery.h
    Common/IPC/IPCServer.h
    Common/IPC/IPCSocket.h
    Common/IPC/VariantCache.h
    Common/MT/ThreadLock.h
    Common/NetworkAccessManager.h
    Common/ObjectTracker.h
    Common/OtherFunctions.h
    Common/PasswordHash.h
    Common/PoolAllocator.h
    Common/qRC4.h
    Common/SerialExport.h
    Common/Settings.h
    Common/Status.h
    Common/Strings.h
    Common/Types.h
    Common/Variant.h
    Common/VariantDefs.h
    Common/Xml.h
    Common/XVariant.h
    corehelpers_global.h
    stdafx.h
)

target_compile_definitions(CoreHelpers PRIVATE COREHELPERS_LIB)
target_include_directories(CoreHelpers PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_precompile_headers(CoreHelpers PRIVATE stdafx.h)
target_link_libraries(CoreHelpers
    PUBLIC Qt6::Core Qt6::Network
    PRIVATE Qt6::CorePrivate)
if(WIN32)
    target_link_libraries(CoreHelpers PRIVATE user32 shell32 oleaut32)
else()
    # StdAfx.h for the 7-Zip sources compiled into ArchiveHelper.cpp; for that
    # one file only, so that it cannot be taken for our stdafx.h
    set_source_files_properties(Archive/ArchiveHelper.cpp PROPERTIES
        INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/Archive/7z/CPP/Windows"
        COMPILE_OPTIONS "-Wno-missing-field-initializers")
    target_link_libraries(CoreHelpers PRIVATE ${CMAKE_DL_LIBS})
endif()

sbie_check_vcxproj(CoreHelpers CoreHelpers.vcxproj)

add_library(GuiHelpers SHARED
    Common/CheckableComboBox.cpp
    Common/CheckableMessageBox.cpp
    Common/CodeEdit.cpp
    Common/CollapsibleGroupBox.cpp
    Common/ComboInputDialog.cpp
    Common/CommonGui.cpp
    Common/CustomTheme.cpp
    Common/Finder.cpp
    Common/FlowLayout.cpp
    Common/ItemChooser.cpp
    Common/KeyValueInputDialog.cpp
    Common/ListItemModel.cpp
    Common/MultiErrorDialog.cpp
    Common/MultiLineInputDialog.cpp
    Common/PanelView.cpp
    Common/SettingsWidgets.cpp
    Common/SmartGridWidget.cpp
    Common/SplitTreeView.cpp
    Common/TabPanel.cpp
    Common/TreeItemModel.cpp
    MiscHelpers.cpp
    stdafx.cpp

    Common/CheckableComboBox.h
    Common/CheckableMessageBox.h
    Common/CheckList.h
    Common/CodeEdit.h
    Common/CollapsibleGroupBox.h
    Common/ComboInputDialog.h
    Common/CommonGui.h
    Common/CustomStyles.h
    Common/CustomTheme.h
    Common/ExitDialog.h
    Common/Finder.h
    Common/FlowLayout.h
    Common/HistoryGraph.h
    Common/ItemChooser.h
    Common/KeyValueInputDialog.h
    Common/ListItemModel.h
    Common/MultiErrorDialog.h
    Common/MultiLineInputDialog.h
    Common/NeonEffect.h
    Common/PanelView.h
    Common/ProgressDialog.h
    Common/SettingsWidgets.h
    Common/SmartGridWidget.h
    Common/SortFilterProxyModel.h
    Common/SplitTreeView.h
    Common/TabPanel.h
    Common/TreeItemModel.h
    Common/TreeViewEx.h
    Common/TreeWidgetEx.h
    guihelpers_global.h
    MiscHelpers.h
    mischelpers_global.h
    stdafx.h
)

target_compile_definitions(GuiHelpers PRIVATE GUIHELPERS_LIB PUBLIC TE_WITH_WIDGETS)
target_include_directories(GuiHelpers PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_precompile_headers(GuiHelpers PRIVATE stdafx.h)
target_link_libraries(GuiHelpers
    PUBLIC CoreHelpers qextwidgets Qt6::Gui Qt6::Widgets)
if(WIN32)
    target_link_libraries(GuiHelpers PRIVATE user32 shell32)
endif()

sbie_check_vcxproj(GuiHelpers GuiHelpers.vcxproj)
