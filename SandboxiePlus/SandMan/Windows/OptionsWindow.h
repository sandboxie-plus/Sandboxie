#pragma once

#include <QtWidgets/QMainWindow>
#include "ui_OptionsWindow.h"
#include "SbiePlusAPI.h"
#include "PendingChanges.h"
#include "../../MiscHelpers/Common/SettingsWidgets.h"

//////////////////////////////////////////////////////////////////////////
// COptionsWindow

class COptionsWindow : public CConfigDialog
{
	Q_OBJECT

public:
	COptionsWindow(const QSharedPointer<CSbieIni>& pBox, const QString& Name, QWidget *parent = Q_NULLPTR);
	~COptionsWindow();

	virtual void accept() {}
	virtual void reject();

	QStringList		GetCurrentGroups();
	QSet<QString>	GetPrograms() { return  m_Programs; }
	bool			IsRuleExtensionsEnabled() const;
	QSet<int>		GetUsedRulePriorities(const QTreeWidgetItem* pExclude) const;
	QMap<int, QStringList>	GetUsedRulePrioritySources(const QTreeWidgetItem* pExclude) const;
	QSet<QString>	GetUsedRuleRecursiveValues(const QTreeWidgetItem* pExclude) const;

	static void		TriggerPathReload();
	static void		ShowForceBreakoutPriority(QWidget* parent);
	static bool		ConfirmDisableGlobalRuleExtensions(QWidget* parent);

	enum EntryTypes {
		eUndefined = 0,
		eProcess,
		ePath,
		eText,
		eTemplate,
		eParent
	};
	enum { PendingItemTemplateRole = Qt::UserRole + 103 };

	void LoadCompletionConsent();
	void SaveCompletionConsent();
	QString localizedCompletionShortcut();
	int ShowConsentDialog(); // Returns: 0=Unchecked, 1=PartiallyChecked(Basic), 2=Checked(Full)

signals:
	//void OptionsChanged();
	void Closed();

public slots:
	void ok();
	bool apply();

	void showTab(const QString& Name);
	void showForceBreakoutTab(bool breakout);

private slots:

	//void OnWithTemplates();

	void OnOptChanged();

	void OnUseIcon(bool bUse);
	bool OnPickIcon();
	void OnPickColor();
	void OnColorSlider(int value);
	void OnColorReset();

	void OnBoxTypChanged();
	void UpdateBoxType();

	void OnCopyItemDoubleClicked(QTreeWidgetItem* pItem, int Column);
	void OnCopySelectionChanged() { CloseCopyEdit(); OnOptChanged(); }
	void OnCopyChanged(QTreeWidgetItem* pItem, int Column);
	void OnShowCopyTmpl() { LoadCopyRulesTmpl(true); }
	void OnAddCopyRule();
	void OnDelCopyRule();

	void OnBrowsePath();
	void OnAddCommand();
	void OnCommandUp();
	void OnCommandDown();
	void OnDelCommand();
	void OnRunChanged() { m_GeneralChanged = true;  OnOptChanged(); }

	void OnVmRead();

	void OnDiskChanged();
	void OnSetPassword();
	void OnBackupHeader();
	void OnRestoreHeader();

	void OnAddGroup();
	void OnAddProg();
	void OnDelProg();
	void OnShowGroupTmpl()			{ LoadGroupsTmpl(true); }
	void OnGroupsChanged(QTreeWidgetItem* pItem, int Index) { m_GroupsChanged = true;  OnOptChanged(); }

	void OnForceProg();
	void OnForceBrowseProg();
	void OnForceChild();
	void OnForceBrowseChild();
	void OnForceDir();
	void OnDelForce();
	void OnShowForceTmpl()			{ LoadForcedTmpl(true); }
	void OnForcedChanged();
	void OnForcedChanged(QTreeWidgetItem *pItem, int);
	void OnRuleExtensionsToggled(int state);

	void OnBreakoutProg();
	void OnBreakoutBrowse();
	void OnBreakoutDir();
	void OnBreakoutDoc();
	void OnDelBreakout();
	void OnShowBreakoutTmpl()		{ LoadBreakoutTmpl(true); }
	void OnBreakoutChanged(QTreeWidgetItem *pItem, int);
	void OnBreakoutUseTargetDirToggled(int state);
	void OnManageForceBreakoutPriority();

	void OnAddLingering();
	void OnDelStopProg();
	void OnShowStopTmpl()			{ LoadStopTmpl(true); }	
	void OnStopChanged()			{ m_StopChanged = true;  OnOptChanged(); }
	void OnAddLeader();

	void OnRestrictStart();
	void OnAddStartProg();
	void OnDelStartProg();
	//void OnShowStartTmpl() 			{ LoadStartTmpl(true); }
	void OnStartChanged(QTreeWidgetItem* pItem, int Index);

	void OnToggleInjectDll(QTreeWidgetItem* pItem, int Column);
	void OnDblClickInjedtDll(QTreeWidgetItem* pItem, int Column);

	void OnHostProtectChanged();

	// net
	void OnINetItemDoubleClicked(QTreeWidgetItem* pItem, int Column);
	void OnINetSelectionChanged()	{ CloseINetEdit(); OnOptChanged();}
	void OnINetChanged(QTreeWidgetItem* pItem, int Column);
	void OnBlockINet();
	void OnAddINetProg();
	void OnDelINetProg();

	void OnNetFwItemDoubleClicked(QTreeWidgetItem* pItem, int Column);
	void OnNetFwSelectionChanged()	{ CloseNetFwEdit(); OnOptChanged();}
	void OnNetFwChanged(QTreeWidgetItem* pItem, int Column);
	void OnAddNetFwRule();
	void OnDelNetFwRule();
	void OnShowNetFwTmpl()			{ LoadNetFwRulesTmpl(true); }

	void OnTestNetFwRule();
	void OnClearNetFwTest();

	void OnAddDnsFilter();
	void OnDelDnsFilter();
	void OnDnsFilterChanged(QTreeWidgetItem * pItem, int Column) { m_DnsFilterChanged = true; OnOptChanged(); }

	void OnNetProxyItemDoubleClicked(QTreeWidgetItem* pItem, int Column);
	void OnNetProxySelectionChanged() { CloseNetProxyEdit(); OnOptChanged(); }
	void OnAddNetProxy();
	void OnDelNetProxy();
	void OnTestNetProxy();
	void OnProxyResolveHostnames();
	void OnNetProxyMoveUp();
	void OnNetProxyMoveDown();
	void OnNetProxyChanged(QTreeWidgetItem * pItem, int Column) { m_NetProxyChanged = true; OnOptChanged(); }

	void OnBlockDns();
	void OnBlockSamba();

	void OnNetworkChanged() { m_NetworkChanged = true; OnOptChanged(); }
	void OnAdapterChanged();
	//
	
	// access
	//void OnAccessItemClicked(QTreeWidgetItem* pItem, int Column);
	void OnAccessItemDoubleClicked(QTreeWidgetItem* pItem, int Column);
	void OnAccessSelectionChanged() { CloseAccessEdit(); OnOptChanged();}
	void OnAccessChanged(QTreeWidgetItem* pItem, int Column);

	void OnAddFile()				{ AddAccessEntry(eFile, eOpen, "", ""); OnAccessChanged(); }
	void OnBrowseFile();
	void OnBrowseFolder();
	void OnDelFile()				{ DeleteAccessEntry(ui.treeFiles->currentItem()); OnAccessChanged(); }
	void OnShowFilesTmpl()			{ LoadAccessListTmpl(eFile, ui.chkShowFilesTmpl->isChecked(), true); }
	void OnAddKey()					{ AddAccessEntry(eKey, eOpen, "", ""); OnAccessChanged(); }
	void OnDelKey()					{ DeleteAccessEntry(ui.treeKeys->currentItem()); OnAccessChanged(); }
	void OnShowKeysTmpl()			{ LoadAccessListTmpl(eKey, ui.chkShowKeysTmpl->isChecked(), true); }
	void OnAddIPC()					{ AddAccessEntry(eIPC, eOpen, "", ""); OnAccessChanged(); }
	void OnDelIPC()					{ DeleteAccessEntry(ui.treeIPC->currentItem()); OnAccessChanged(); }
	void OnShowIPCTmpl()			{ LoadAccessListTmpl(eIPC, ui.chkShowIPCTmpl->isChecked(), true); }
	void OnAddWnd()					{ AddAccessEntry(eWnd, eOpen, "", ""); OnAccessChanged(); }
	void OnDelWnd()					{ DeleteAccessEntry(ui.treeWnd->currentItem()); OnAccessChanged(); }
	void OnShowWndTmpl()			{ LoadAccessListTmpl(eWnd, ui.chkShowWndTmpl->isChecked(), true); }
	void OnAddCOM()					{ AddAccessEntry(eCOM, eOpen, "", ""); OnAccessChanged(); }
	void OnDelCOM()					{ DeleteAccessEntry(ui.treeCOM->currentItem()); OnAccessChanged(); }
	void OnShowCOMTmpl()			{ LoadAccessListTmpl(eCOM, ui.chkShowCOMTmpl->isChecked(), true); }
	//void OnDelAccess()			{ DeleteAccessEntry(ui.treeAccess->currentItem()); OnAccessChanged(); }
	//void OnShowAccessTmpl()			{ LoadAccessListTmpl(true); }
	//

	void OnAddRecFolder();
	void OnAddRecIgnore();
	void OnAddRecIgnoreExt();
	void OnDelRecEntry();
	void OnDelRecIgnoreEntry();
	void OnShowRecoveryTmpl()		{ LoadRecoveryListTmpl(true); }
	void OnShowRecIgnoreTmpl()		{ LoadRecIgnoreListTmpl(true); }

	// advanced
	void OnNoWindowRename();

	void OnAddOption();
	void OnShowOptionTmpl()			{ LoadOptionListTmpl(true); }
	void OnDelOption();

	//void OnOptionItemClicked(QTreeWidgetItem* pItem, int Column);
	void OnOptionItemDoubleClicked(QTreeWidgetItem* pItem, int Column);
	void OnOptionSelectionChanged() { CloseOptionEdit(); OnOptChanged();}
	void OnOptionChanged(QTreeWidgetItem* pItem, int Column);


	void OnTriggerChanged()			{ m_AdvancedChanged = true; OnOptChanged(); }
	void OnShowTriggersTmpl()		{ ShowTriggersTmpl(true); }
	void OnAddAutoRun();
	void OnAddAutoSvc();
	void OnAddAutoExec();
	void OnAddRecoveryCheck();
	void OnAddDeleteCmd();
	void OnAddTerminateCmd();
	void OnDelAuto();

	void OnDumpFW();

	void OnAddProcess();
	void OnDelProcess();
	void OnShowHiddenProcTmpl()		{ ShowHiddenProcTmpl(true); }

	void OnConfidentialChanged();
	void OnLessConfidentialChanged();
	void OnHostProcessAllow();
	void OnHostProcessDeny();
	void OnDelHostProcess();
	void OnShowHostProcTmpl()		{ ShowHostProcTmpl(true); }

	void OnAddUser();
	void OnDelUser();
	//

	void OnFilterTemplates()		{ FilterTemplates(); }
	void OnTemplateClicked(QTreeWidgetItem* pItem, int Column);
	void OnTemplateDoubleClicked(QTreeWidgetItem* pItem, int Column);
	void OnAddTemplates();
	void OnTemplateWizard();
	void OnOpenTemplate();
	void OnDelTemplates();
	void OnFolderChanged();
	void OnScreenReaders();

	void OnTab() { OnTab(ui.tabs->currentWidget()); }
	void OnAccessTab()  { OnTab(ui.tabsAccess->currentWidget()); }
	void OnInternetTab()  { OnTab(ui.tabsInternet->currentWidget()); }

	void OnGeneralChanged();
	void OnSelectBorderLabelFont();
	void OnBorderLabelSizeChanged(double points);
	void OnResetBorderLabelFont();
	void OnPSTChanged();
	void OnActionChanged();
	void OnSecurityMode();
	void OnStartChanged()			{ m_StartChanged = true; OnOptChanged(); }
	//void OnRestrictionChanged()		{ m_RestrictionChanged = true; OnOptChanged(); }
	void OnINetBlockChanged()		{ m_INetBlockChanged = true; OnOptChanged(); }
	void OnRecoveryChanged()		{ m_RecoveryChanged = true; OnOptChanged(); }
	void OnAccessChanged();
	void OnAccessChangedEx();
	void OnSysSvcChanged();
	void OnAdvancedChanged();
	void OnOpenCOM();
	void OnIsolationChanged();
	void OnDebugChanged();
	void OnDumpConfig();

	void SetIniEdit(bool bEnable);
	void OnEditIni();
	void OnIniValidationToggled(int state);
	void OnTooltipToggled(int state);
	void OnAutoCompletionToggled(int state);
	void OnAutoCompletionModeChanged(int state);
	void OnEditorSettings();
	void OnSaveIni();
	void OnIniChanged();
	void OnCancelEdit();

	void OnSetTree();

protected:
	void closeEvent(QCloseEvent *e);

	bool eventFilter(QObject *watched, QEvent *e);

	void OnTab(QWidget* pTab);

public:
	enum ECopyAction
	{
		eCopyAlways,
		eDontCopy,
		eCopyEmpty,
		eCopyNewer,
	};

	enum ENetWfAction
	{
		eAllow,
		eBlock
	};

	enum ENetWfProt
	{
		eAny,
		eTcp,
		eUdp,
		eIcmp,
	};

	enum EAccessEntry
	{
		eNormalFilePath,
		eOpenFilePath,
		eOpenPipePath,
		eClosedFilePath,
		eReadFilePath,
		eWriteFilePath,

		eNormalKeyPath,
		eOpenKeyPath,
		eOpenConfPath,
		eClosedKeyPath,
		eReadKeyPath,
		eWriteKeyPath,

		eNormalIpcPath,
		eOpenIpcPath,
		eClosedIpcPath,
		eReadIpcPath,

		eOpenWinClass,
		eNoRenameWinClass,

		eOpenCOM,
		eClosedCOM,
		eClosedCOM_RT,
		eOpenCOM_RT,

		eMaxAccessEntry
	};

	enum EAccessType
	{
		eFile,
		eKey,
		eIPC,
		eWnd,
		eCOM,

		eMaxAccessType
	};

	enum EAccessMode
	{
		eNormal,
		eOpen,
		eOpen4All,
		eNoRename,
		eClosed,
		eClosedRT,
		eOpenRT,
		eReadOnly,
		eBoxOnly,
		eIgnoreUIPI,

		eMaxAccessMode
	};

	enum ETriggerAction {
		eOnStartCmd,
		eOnStartSvc,
		eAutoExec,
		eRecoveryCheck,
		eDeleteCmd,
		eTerminateCmd
	};

    enum EAuthMode {
		eAuthDisabled,
		eAuthEnabled ,
	};

	static QString AccessTypeToName(EAccessEntry Type);
	static QPair<EAccessType, EAccessMode> SplitAccessType(EAccessEntry Type);

	static QString	GetAccessTypeStr(EAccessType Type);
	static QString	GetAccessModeStr(EAccessMode Mode);
	static QString	GetAccessModeTip(EAccessMode Mode);

    static QString GetAuthModeStr(EAuthMode Mode);

protected:
	void SetBoxColor(const QColor& color);
	void UpdateBoxColor();

	QString GetActionFile();

	static constexpr int CopyHelpActionRole = Qt::UserRole + 104;
	QString GetCopyActionStr(ECopyAction Action);
	void ParseAndAddCopyRule(const QString& Value, ECopyAction Action, bool disabled = false, const QString& Template = QString());
	void CloseCopyEdit(bool bSave = true);
	void CloseCopyEdit(QTreeWidgetItem* pItem, bool bSave = true);

	void SetProgramItem(QString Program, QTreeWidgetItem* pItem, int Column, const QString& Suffix = QString(), bool bList = true);

	QString SelectProgram(bool bOrGroup = true);
	void AddProgramToGroup(const QString& Program, const QString& Group);
	bool DelProgramFromGroup(const QString& Program, const QString& Group);
	QTreeWidgetItem* FindGroupByName(const QString& Group, bool bAdd = false);

	void CopyGroupToList(const QString& Group, QTreeWidget* pTree, bool disabled = false);
	QTreeWidgetItem* GetAccessEntry(EAccessType Type, const QString& Program, EAccessMode Mode, const QString& Path);
	bool IsAccessEntrySet(EAccessType Type, const QString& Program, EAccessMode Mode, const QString& Path);
	void SetAccessEntry(EAccessType Type, const QString& Program, EAccessMode Mode, const QString& Path);
	void DelAccessEntry(EAccessType Type, const QString& Program, EAccessMode Mode, const QString& Path);

	bool RunImBox(const QStringList& Arguments);

	void ApplyPlatform(); // OptionsPlatform.cpp
	// Wineboxie: what has no effect in an open box (it does not isolate) shown, but not to be changed;
	// again whenever the box type changes. And a page or setting that cannot be had, with the reason.
	void ApplyOpenBox();
#ifdef PRODUCT_WINEBOXIE
	void LoadWineMenus();
	bool SaveWineMenus();
#endif
	void SaveProgramDefaults();	// the run menu's programs' "AppDefaults" as the box's per-program lines
	void ApplyOpenBoxTemplates();
	void SetPageUsable(QWidget* pPage, bool bUsable, const QString& Why);
	void SetSettingUsable(QWidget* pWidget, bool bUsable, const QString& Why);
	void ApplyPlatformColumns(); // again after the columns were put back as they were last time

	// What a Wine box has and Sandboxie's window has no place for, each a tab made in
	// OptionsPlatform.cpp: ports of this system passed on into the box (NetworkForwardPort=)
	// and folders the box has as drives (BoxDrive=).
	void CreateWineTabs();
	void LoadWineLists();
	void SaveWineLists();
	void OnAddForward();
	void OnAddDrive();
	class QTreeWidget* m_pForwardTree = nullptr;
	class QTreeWidget* m_pDriveTree = nullptr;
	bool m_WineListsChanged = false;
	// whether the box is one of Sandboxie's; other kinds have paths of this system and no rules by program
	static bool IsSbieTarget();
	class QCheckBox* m_pImageTrace = NULL;	// tracing of libraries loaded: only where the box's programs are Wine's
	void LoadConfig();
	void SaveConfig();
	void UpdateCurrentTab();

	void CreateGeneral();
	void LoadGeneral();
	void SetBorderLabelFont(const QString& value);
	void UpdateBorderLabelFontName();
	void SaveGeneral();

	void LoadCopyRules();
	void LoadCopyRulesTmpl(bool bUpdate = false);
	void SaveCopyRules();

	void UpdateBoxSecurity();

	void LoadGroups();
	void LoadGroupsTmpl(bool bUpdate = false);
	void SaveGroups();

	void LoadForced();
	void LoadForcedTmpl(bool bUpdate = false);
	void AddForcedEntry(const QString& Name, int type, bool disabled = false, const QString& Template = QString());
	void LoadBreakoutTmpl(bool bUpdate = false);
	void AddBreakoutEntry(const QString& Name, int type, bool disabled = false, const QString& Template = QString());
	void SaveForced();
	bool CheckForcedItem(const QString& Value, int type);


	void InitStop();
	void LoadStop();
	void LoadStopTmpl(bool bUpdate = false);
	void AddStopEntry(const QString& Name, bool leader, bool disabled = false, const QString& Template = QString());
	void SaveStop();
	bool ConfirmStopConflicts(const QString& Section = QString(), bool FromIni = false);

	void LoadStart();
	//void LoadStartTmpl(bool bUpdate = false);
	void SaveStart();

	// Network
	void CreateNetwork();

	int GroupToINetMode(const QString& Mode);
	QString INetModeToGroup(int Mode);
	void LoadBlockINet();
	QString	GetINetModeStr(int Mode);
	void CloseINetEdit(bool bSave = true);
	void CloseINetEdit(QTreeWidgetItem* pItem, bool bSave = true);
	bool FindEntryInSettingList(const QString& Name, const QString& Value);
	void LoadINetAccess();
	void SaveINetAccess();

	void LoadNetwork();
	void SaveNetwork();

	void ParseAndAddFwRule(const QString& Value, bool disabled = false, const QString& Template = QString());
	void CloseNetFwEdit(bool bSave = true);
	void CloseNetFwEdit(QTreeWidgetItem* pItem, bool bSave = true);
	ENetWfProt GetFwRuleProt(const QString& Value);
	QString GetFwRuleProtStr(ENetWfProt Prot);
	ENetWfAction GetFwRuleAction(const QString& Value);
	QString GetFwRuleActionStr(ENetWfAction Action);
	void LoadNetFwRules();
	void SaveNetFwRules();
	void LoadNetFwRulesTmpl(bool bUpdate = false);

	void LoadDnsFilter();
	void AddDnsFilter(const QString& Value, bool disabled = false, const QString& Template = QString());
	void AddDnsFilter(const QString& Prog, const QString& Domain, const QStringList& IPs = QStringList(), bool disabled = false, const QString& Template = QString());
	void SaveDnsFilter();

	void ParseAndAddNetProxy(const QString& Value, bool disabled = false, const QString& Template = QString());
	void CloseNetProxyEdit(bool bSave = true);
	void CloseNetProxyEdit(QTreeWidgetItem* pItem, bool bSave = true);
	EAuthMode GetAuthMode(const QString& Value);
	void LoadNetProxy();
	void SaveNetProxy();
	void WriteNetProxy(const QString& Setting, const QStringList& List);
	//
	
	// access
	void CreateAccess();

	void LoadAccessList();
	void LoadAccessListTmpl(bool bUpdate = false);
	void LoadAccessListTmpl(EAccessType Type, bool bChecked, bool bUpdate = false);
	void ParseAndAddAccessEntry(EAccessEntry EntryType, const QString& Value, bool disabled = false, const QString& Template = QString());
	void ParseAndAddAccessEntry(EAccessType Type, EAccessMode Mode, const QString& Value, bool disabled = false, const QString& Template = QString());
	QString ExpandPath(EAccessType Type, const QString& Path);
	void AddAccessEntry(EAccessType Type, EAccessMode Mode, QString Program, const QString& Path, bool disabled = false, const QString& Template = QString());
	QString MakeAccessStr(EAccessType Type, EAccessMode Mode);
	QString AccessHelpSetting(EAccessType type, int mode);
	static QString CopyHelpSetting(int action);
	QStringList InternetHelpTopics(int mode, bool exception) const;
	void SaveAccessList();
	QList<EAccessMode> GetAccessModes(EAccessType Type);
	void DeleteAccessEntry(QTreeWidgetItem* pItem, int Column = 0);

	void CloseAccessEdit(bool bSave = true);
	void CloseAccessEdit(QTreeWidgetItem* pItem, bool bSave = true);

	void UpdateAccessPolicy();

	void UpdateJobOptions();

	QTreeWidget* GetAccessTree(EAccessType Type);
	//

	void LoadRecoveryList();
	void LoadRecoveryListTmpl(bool bUpdate = false);
	void LoadRecIgnoreListTmpl(bool bUpdate = false);
	void AddRecoveryEntry(const QString& Name, const QString& Template = QString());
	void AddRecIgnoreEntry(const QString& Name, const QString& Template = QString());
	void SaveRecoveryList();

	// advanced 
	void CreateAdvanced();
	void LoadAdvanced();
	void SaveAdvanced();
	void UpdateBoxIsolation();
	void ShowTriggersTmpl(bool bUpdate = false);
	void AddTriggerItem(const QString& Value, ETriggerAction Type, bool disabled = false, const QString& Template = QString());
	void ShowHiddenProcTmpl(bool bUpdate = false);
	void ShowHostProcTmpl(bool bUpdate = false);
	void AddHiddenProcEntry(const QString& Name, const QString& Template = QString());
	void AddHostProcEntry(const QString& Name, bool Deny, const QString& Template = QString());
	void CheckOpenCOM();
	//

	void LoadOptionList();
	void LoadOptionListTmpl(bool bUpdate = false);
	void SaveOptionList();

	void AddOptionEntry(const QString& Name, QString Program, const QString& Value, const QString& Template = QString());

	void CloseOptionEdit(bool bSave = true);
	void CloseOptionEdit(QTreeWidgetItem* pItem, bool bSave = true);

	void CreateDebug();
	void LoadDebug();
	void SaveDebug();

	void LoadTemplates();
	void ShowTemplates();
	void FilterTemplates();
	void SaveTemplates();
	void SetTemplate(const QString& Template, bool bEnabled);

	void LoadFolders();
	void ShowFolders();
	void SaveFolders();

	void LoadIniSection();
	bool SaveIniSection();

	void ApplyIniEditFont();
	
	// Autocompletion support
	void UpdateAutoCompletion();
	void ApplyAutoCompletionMode(int state);

	QString GetCategoryName(const QString& Category);

	bool m_HoldChange;
	bool m_SkipSaveOnToggle; // Skip saving to config when applying reset settings

	bool m_ConfigDirty;
	bool m_SettingsHelpPending = false;
	bool m_IniHelpPending = false;
	bool m_IniEditing = false;
	bool m_StartRadioBaselineLoaded;
	CPendingChanges m_PendingChanges{this, &m_HoldChange, PendingItemTemplateRole, false};
	QColor m_BorderColor;
	int m_BorderAlpha;
	int m_BorderLabelLegacySize = 6;
	QString m_BoxIcon;
	bool m_CustomColor;
	bool m_SliderCustomColor;

	bool m_HoldBoxType;

	bool m_GeneralChanged;
	bool m_CopyRulesChanged;
	bool m_GroupsChanged;
	bool m_ForcedChanged;
	bool m_StopChanged;
	int m_StopTypeWidth = 0;
	bool m_StopColumnsPending = false;
	bool m_StopColumnsSized = false;
	bool m_StartChanged;
	//bool m_RestrictionChanged;
	bool m_INetBlockChanged;
	bool m_NetFwRulesChanged;
	bool m_DnsFilterChanged;
	bool m_NetProxyChanged;
	bool m_NetworkChanged;
	bool m_AccessChanged;
	bool m_TemplatesChanged;
	bool m_FoldersChanged;
	bool m_RecoveryChanged;
	bool m_AdvancedChanged;

	bool m_WFPisBlocking;

	bool m_Template;

	QMultiMap<QString, QPair<QString, QString>> m_AllTemplates;
	QStringList m_GlobalTemplates;
	QStringList m_BoxTemplates;
	QStringList m_BoxFolders;

	QList<CSbieIni::SbieIniValue> m_Settings;

	QSharedPointer<CSbieIni> m_pBox;

	QSet<QString> m_Programs;

	enum EProcCpec {
		eNoSpec,
		eSpec,
		eOnlySpec,
		eList
	};

	struct SAdvOption
	{
		EProcCpec ProcSpec;
		QStringList Values;
		QString Description;
	};

	QMap<QString, SAdvOption> m_AdvOptions;

	QString m_Password;
	quint64 m_ImageSize;

private:

	QCheckBox* m_pPortableBox = NULL; // Wineboxie only
	QCheckBox* m_pWineMenus = NULL; // Wineboxie only: Wine's own menu builder in this box (DllOverride=winemenubuilder.exe,builtin)
	QCheckBox* m_pOpenLinks = NULL; // Wineboxie only: links of an isolated box go to this system's browser
	QCheckBox* m_pAskMono = NULL; // Wineboxie only: Wine's questions about Mono and Gecko when the prefix is made
	QComboBox* m_pWineWindows = NULL; // Wineboxie only: the box's Windows version (WindowsVersion= without a program)
	class CWineDisplayPage* m_pWineDisplay = NULL; // Wineboxie only: the pages of the Wine page, written on Apply
	class CWineGamingPage* m_pWineGaming = NULL;
	class CWineEnvPage* m_pWineEnv = NULL;
	class CWineDebugPage* m_pWineDebug = NULL;	// Advanced Options, Debug: the first page
	class CWineDllPage* m_pWineDlls = NULL;
	bool				AddWineProgram(const QString& Command, const QString& Name);
	QComboBox* m_pWineRunner = NULL;
	bool m_bWineIsolated = false; // Wineboxie: the box is of an isolated type, not an open box
	QComboBox* m_pWineArch = NULL;

	void ReadAdvancedCheck(const QString& Name, QCheckBox* pCheck, const QString& Value = "y");
	void ReadGlobalCheck(QCheckBox* pCheck, const QString& Setting, bool bDefault);
	void WriteGlobalCheck(QCheckBox* pCheck, const QString& Setting, bool bDefault);
	void WriteAdvancedCheck(QCheckBox* pCheck, const QString& Name, const QString& Value = "y");
	void WriteAdvancedCheck(QCheckBox* pCheck, const QString& Name, const QString& OnValue, const QString& OffValue);
	void WriteText(const QString& Name, const QString& Value);
	void WriteTextList(const QString& Setting, const QStringList& List);
	void WriteTextSafe(const QString& Name, const QString& Value);
	QString ReadTextSafe(const QString& Name, const QString& Default);

	void BindSettingHelp();
	void BindRuleHelp();
	class CControlHelp* m_pControlHelp = nullptr;
	Ui::OptionsWindow ui;
	QCheckBox* m_pUseIcon;
	QToolButton* m_pPickIcon;
	QSlider* m_pColorSlider;
	QToolButton* m_pColorReset;

	struct SDbgOpt {
		QString Name;
		QString Value;
		bool Changed;
	};
	QMap<QCheckBox*, SDbgOpt> m_DebugOptions;

	void InitLangID();

	class CCodeEdit* m_pCodeEdit = nullptr;
	class CIniHighlighter* m_pIniHighlighter = nullptr;

	bool m_IniValidationEnabled = true;
	bool m_AutoCompletionConsent;
};

