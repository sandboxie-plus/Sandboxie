#include "stdafx.h"
#include "../../version.h"
#include <QDesktopServices>
#include <QUrl>
#include "SbieView.h"
#include "../SandMan.h"
#include "BoxBackend.h"
#include "../QSbieAPI/SbieUtils.h"
#include "../../MiscHelpers/Common/SortFilterProxyModel.h"
#include "../../MiscHelpers/Common/Settings.h"
#include "../../MiscHelpers/Common/Common.h"
#include "../Windows/OptionsWindow.h"
#include "../Windows/SnapshotsWindow.h"
#include "../../MiscHelpers/Common/CheckableMessageBox.h"
#include "../Windows/RecoveryWindow.h"
#ifdef PRODUCT_WINEBOXIE
#include "../Windows/BoxLogWindow.h"
#endif
#include "../Views/FileView.h"
#ifdef _WIN32
#include "../Views/NtObjectView.h"
#endif
#include "../Wizards/NewBoxWizard.h"
#include "../Helpers/WinHelper.h"
#include "../Windows/BoxImageWindow.h"
#include "../MiscHelpers/Archive/Archive.h"
#include "../Windows/SettingsWindow.h"
#ifdef PRODUCT_WINEBOXIE
#include "../Windows/WineDebuggerDialog.h"
#endif
#include "../Windows/CompressDialog.h"
#include "../Windows/ExtractDialog.h"
#include "../Windows/RenameSandboxDialog.h"
#include "../BoxTransfer.h"

#include <QScrollBar>
#include <QMouseEvent>

#ifdef _WIN32
#include "qt_windows.h"
#include "qwindowdefs_win.h"
#include <shellapi.h>
#endif

CSbieView::CSbieView(QWidget* parent) : CPanelView(parent)
{
	m_pMainLayout = new QVBoxLayout();
	m_pMainLayout->setContentsMargins(0,0,0,0);
	this->setLayout(m_pMainLayout);

	m_HoldExpand = false;
	m_FilterActive = false;
	m_MoveBatchPending = false;
	m_MoveBatchChanged = false;
	m_LastScrollMs = 0;

	m_pSbieModel = new CSbieModel(this);
	m_pSbieModel->SetTree(true);
	m_pSbieModel->SetUseIcons(true);

	m_pSortProxy = new CSortFilterProxyModel(this);
	m_pSortProxy->setSortRole(Qt::EditRole);
	m_pSortProxy->setSourceModel(m_pSbieModel);
	m_pSortProxy->setDynamicSortFilter(true);

	// SbieTree
	m_pSbieTree = new QTreeViewEx();
	m_pSbieTree->SetEmptyDoubleClick(true); // switches back to the default desktop, see OnDoubleClicked
	m_pSbieTree->setColumnFixed(0, true);
	m_pSbieTree->setAlternatingRowColors(theConf->GetBool("Options/AltRowColors", false));
	m_pSbieTree->setExpandsOnDoubleClick(false);
	//m_pSbieTree->setItemDelegate(theGUI->GetItemDelegate());

	QByteArray Columns = theConf->GetBlob("MainWindow/BoxTree_Columns");
	if (Columns.isEmpty()) {
		m_pSbieTree->setColumnWidth(CSbieModel::eName,      300);
		m_pSbieTree->setColumnWidth(CSbieModel::eProcessId, 60);
		m_pSbieTree->setColumnWidth(CSbieModel::eTitle,     70);
		m_pSbieTree->setColumnWidth(CSbieModel::eStatus,    70);
		m_pSbieTree->setColumnWidth(CSbieModel::eCPU,       60);
		m_pSbieTree->setColumnWidth(CSbieModel::eMemory,    90);
		m_pSbieTree->setColumnWidth(CSbieModel::ePrivBytes, 90);
	} else
		m_pSbieTree->restoreState(Columns);

	m_pSbieTree->setModel(m_pSortProxy);
	connect(m_pSbieTree->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int) {
		m_LastScrollMs = GetCurTick();
	});
	connect(m_pSbieTree->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int) {
		m_LastScrollMs = GetCurTick();
	});

	bool bShowResColumns = theConf->GetBool("Options/ShowResourceColumns", true);
	if (!bShowResColumns) {
		m_pSbieTree->SetColumnHidden(CSbieModel::eCPU,       true);
		m_pSbieTree->SetColumnHidden(CSbieModel::eMemory,    true);
		m_pSbieTree->SetColumnHidden(CSbieModel::ePrivBytes, true);
	}

	int iViewMode = theConf->GetInt("Options/ViewMode", 1);
	int iLargeIcons = theConf->GetInt("Options/LargeIcons", 2);
	if (iLargeIcons == 2)
		iLargeIcons = iViewMode == 2 ? 1 : 0;
	if (iLargeIcons) {
		m_pSbieModel->SetLargeIcons();
		m_pSbieTree->setIconSize(QSize(32, 32));
	}

	m_pSbieTree->setDragDropMode(QAbstractItemView::InternalMove);

	m_pSbieTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_pSbieTree->setSortingEnabled(true);
	//m_pSbieTree->setSortingEnabled(false);
	//m_pSbieTree->header()->setSortIndicatorShown(true);
	//m_pSbieTree->header()->setSectionsClickable(true);
	if (iViewMode != 2) {
		connect(m_pSbieTree->header(), SIGNAL(sectionClicked(int)), this, SLOT(OnCustomSortByColumn(int)));
		connect(m_pSbieTree->header(), SIGNAL(sectionClicked(int)), this, SLOT(OnHeaderChange()));
		connect(m_pSbieTree->header(), SIGNAL(sectionMoved(int, int, int)), this, SLOT(OnHeaderChange()));
		connect(m_pSbieTree->header(), SIGNAL(sectionResized(int, int, int)), this, SLOT(OnHeaderChange()));
	}

	QStyle* pStyle = QStyleFactory::create("windows");
	m_pSbieTree->setStyle(pStyle);
	m_pSbieTree->setItemDelegate(iLargeIcons ? new CTreeItemDelegate2() : new CTreeItemDelegate());

	m_pSbieTree->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_pSbieTree, SIGNAL(customContextMenuRequested(const QPoint&)), this, SLOT(OnMenu(const QPoint &)));
	connect(m_pSbieTree, SIGNAL(pressed(const QModelIndex&)), this, SLOT(OnClicked(const QModelIndex&)));
	connect(m_pSbieTree, SIGNAL(doubleClicked(const QModelIndex&)), this, SLOT(OnDoubleClicked(const QModelIndex&)));
	connect(m_pSbieTree->selectionModel(), SIGNAL(selectionChanged(QItemSelection, QItemSelection)), SLOT(ProcessSelection(QItemSelection, QItemSelection)));
	connect(m_pSbieTree, SIGNAL(expanded(const QModelIndex &)), this, SLOT(OnExpanded(const QModelIndex &)));
	connect(m_pSbieTree, SIGNAL(collapsed(const QModelIndex &)), this, SLOT(OnCollapsed(const QModelIndex &)));

	//connect(theGUI, SIGNAL(ReloadPanels()), m_pSbieModel, SLOT(Clear()));

	connect(m_pSbieModel, SIGNAL(MoveBox(const QString&, const QString&, int)), this, SLOT(OnMoveItem(const QString&, const QString&, int)));
	connect(m_pSbieModel, SIGNAL(MoveGroup(const QString&, const QString&, int)), this, SLOT(OnMoveItem(const QString&, const QString&, int)));

	m_pMainLayout->addWidget(m_pSbieTree);
	// 

	CFinder* pFinder = new CFinder(NULL, this);
	pFinder->SetModel(m_pSortProxy);
	m_pMainLayout->addWidget(pFinder);
	pFinder->SetTree(m_pSbieTree);
	connect(pFinder, &CFinder::SetFilter, this, [this, pFinder](QRegularExpression RegExp, int Options, int Column) {
		// A pending Finder timer can emit search text after the bar is closed.
		if (!pFinder->isVisible()) {
			RegExp = QRegularExpression();
			Options = 0;
		}
		// Finder represents empty wildcard text as ".*.*" after its clear signal.
		const bool bFilter = !(Options & CFinder::eHighLight) && !RegExp.pattern().isEmpty()
			&& ((Options & CFinder::eRegExp) || RegExp.pattern() != ".*.*");
		const bool bRestore = m_FilterActive && !bFilter;
		if (m_FilterActive)
			CaptureExpandState(m_FilterExpandState);
		else if (bFilter) {
			m_PreFilterExpandState.clear();
			CaptureExpandState(m_PreFilterExpandState);
			m_FilterExpandState.clear();
		}

		m_FilterActive = bFilter;
		if (!bFilter && !(Options & CFinder::eHighLight))
			RegExp = QRegularExpression();
		m_HoldExpand = true;
		static_cast<CSortFilterProxyModel*>(m_pSortProxy)->SetFilter(RegExp, Options, Column);
		if (bRestore) {
			ApplyExpandState(theGUI->IsAutoExpand());
			m_PreFilterExpandState.clear();
			m_FilterExpandState.clear();
		}
		else if (bFilter)
			UpdateColapsed();
		m_HoldExpand = false;
	});


	connect(m_pSbieModel, SIGNAL(ToolTipCallback(const QVariant&, QString&)), this, SLOT(OnToolTipCallback(const QVariant&, QString&)), Qt::DirectConnection);

	if(iViewMode == 2)
		CreateOldMenu();
	else
		CreateMenu();

	m_pCtxMenu = new QMenu();
	m_pCtxPinToRun = m_pCtxMenu->addAction(tr("Pin to Run Menu"), this, SLOT(OnMenuContextAction()));
	m_pCtxPinToRun->setCheckable(true);
	m_pCtxMkLink = m_pCtxMenu->addAction(CSandMan::GetIcon("MkLink"), tr("Create Shortcut"), this, SLOT(OnMenuContextAction()));
#ifndef _WIN32
	m_pCtxMenu->addSeparator();
	m_pCtxDebug = m_pCtxMenu->addAction(CSandMan::GetIcon("Bug"), tr("Run under Debugger"), this, SLOT(OnMenuContextAction()));
#endif

	m_pRemove = new QAction(this);
	m_pRemove->setShortcut(QKeySequence::Delete);
	m_pRemove->setShortcutContext(Qt::WidgetWithChildrenShortcut);
	this->addAction(m_pRemove);
	connect(m_pRemove, SIGNAL(triggered()), this, SLOT(OnRemoveItem()));

	CreateGroupMenu();
	CreateTrayMenu();
	if (m_pMenuRunStart) {
		connect(m_pMenuRun->menuAction(), &QAction::hovered, this, &CSbieView::RequestStartMenuRefresh);
		connect(m_pMenuRun, &QMenu::aboutToShow, this, &CSbieView::RequestStartMenuRefresh);
		connect(m_pMenuRunStart, &QMenu::aboutToShow, this, [this]() {
			RequestStartMenuRefresh();
			m_StartMenuRefreshTimer.invalidate();
		});
		for (QMenu* pMenu : {m_pMenuBox, m_pMenuTray}) {
			pMenu->installEventFilter(this);
			connect(pMenu, &QMenu::aboutToShow, this, [this]() {
				m_pMenuRun->close();
				if (m_CurSandBoxes.count() == 1 && m_pMenuRun->isEnabled())
					ResetStartMenuRefresh(m_CurSandBoxes.first());
			});
			connect(pMenu, &QMenu::aboutToHide, this, &CSbieView::InvalidateStartMenuRefresh);
		}
		connect(m_pMenuRunStart, &QObject::destroyed, this, [this]() {
			InvalidateStartMenuRefresh();
			m_pMenuRunStart = nullptr;
		});
		connect(theAPI, &CBoxAPI::StatusChanged, this, [this]() {
			if (!theAPI || !theAPI->IsConnected()) {
				m_pMenuBox->close();
				m_pMenuTray->close();
				InvalidateStartMenuRefresh();
			}
		});
	}

	if (theConf->GetBool("MainWindow/BoxTree_UseOrder", false) || iViewMode == 2)
		SetCustomOrder();

	//m_pMenu = new QMenu();
	AddPanelItemsToMenu();

	AddCopyMenu(m_pMenuBox);
	AddCopyMenu(m_pMenuProcess);
	AddCopyMenu(m_pMenuGroup);
}

CSbieView::~CSbieView()
{
	// Disconnect before child-model teardown can release boxes and emit callbacks.
	InvalidateStartMenuRefresh();
	SaveState();
}

bool CSbieView::IsRecentlyScrolled(quint64 now, int graceMs) const
{
	return m_LastScrollMs != 0 && now >= m_LastScrollMs && now - m_LastScrollMs <= (quint64)graceMs;
}

void CSbieView::SaveState()
{
	theConf->SetBlob("MainWindow/BoxTree_Columns", m_pSbieTree->saveState());
	//theConf->SetValue("MainWindow/BoxTree_UseOrder", m_pSortProxy->sortRole() == Qt::InitialSortOrderRole);
}

void CSbieView::Clear()
{
	m_pMenuBox->close();
	m_pMenuTray->close();
	InvalidateStartMenuRefresh();
	m_Groups.clear();
	m_pSbieModel->Clear();
}

void CSbieView::CreateMenu()
{
	m_pNewBox = m_pMenu->addAction(CSandMan::GetIcon("NewBox"), tr("Create New Box"), this, SLOT(OnGroupAction()));
	m_pAddGroupe = m_pMenu->addAction(CSandMan::GetIcon("Group"), tr("Create Box Group"), this, SLOT(OnGroupAction()));
	m_pImportBox = m_pMenu->addAction(CSandMan::GetIcon("UnPackBox"), tr("Import Boxes"), this, SLOT(OnGroupAction()));
	m_pImportBox->setEnabled(CArchive::IsInit());


	m_pMenuBox = new QMenu();
	m_pStopAsync = m_pMenuBox->addAction(CSandMan::GetIcon("Stop"), tr("Stop Operations"), this, SLOT(OnSandBoxAction()));
	//m_pMenuBox->addSeparator();

	//m_pMenuRun = m_pMenuBox->addMenu(CSandMan::GetIcon("Start"), tr("Run"));
	m_pMenuRun = new CMenuEx(tr("Run"), m_pMenuBox);
	m_pMenuRun->setIcon(CSandMan::GetIcon("Start"));
	m_pMenuBox->addAction(m_pMenuRun->menuAction());
	connect(m_pMenuRun, SIGNAL(customContextMenuRequested(const QPoint&)), this, SLOT(OnMenuContextMenu(const QPoint&)));

		m_pMenuRunAny = m_pMenuRun->addAction(CSandMan::GetIcon("Run"), tr("Run Program"), this, SLOT(OnSandBoxAction()));
		m_pMenuRunMenu = m_pMenuRun->addAction(CSandMan::GetIcon("StartMenu"), tr("Run from Start Menu"), this, SLOT(OnSandBoxAction()));
		if (theConf->GetBool("Options/ScanStartMenu", true)) {
			m_pMenuRunStart = new QMenu(m_pMenuRun);
			QAction* pHostMenu = m_pMenuRunStart->addAction(CSandMan::GetIcon("StartMenu"), tr("(Host) Start Menu"), this, SLOT(OnSandBoxAction()));
			QAction* pHostSep = m_pMenuRunStart->addSeparator();
#ifndef _WIN32
			// a box has its own start menu and nothing of the host's; the two
			// stay in place, unseen, as the first entries the rest follows
			pHostMenu->setVisible(false);
			pHostSep->setVisible(false);
#endif
		}
		else
			m_pMenuRunStart = NULL;
		//m_pMenuRunTools->addSeparator();
		m_pMenuAutoRun = m_pMenuRun->addAction(CSandMan::GetIcon("ReloadIni"), theAPI->GetTarget() == CBoxAPI::eTargetWindows ? tr("Execute Autorun Entries") : tr("Run Windows' Startup Programs"), this, SLOT(OnSandBoxAction()));
		m_pMenuRunTools = m_pMenuRun->addMenu(CSandMan::GetIcon("Maintenance"), tr("Standard Applications"));
			m_pMenuRunBrowser = m_pMenuRunTools->addAction(CSandMan::GetIcon("Internet"), tr("Default Web Browser"), this, SLOT(OnSandBoxAction()));
			m_pMenuRunMailer = m_pMenuRunTools->addAction(CSandMan::GetIcon("Email"), tr("Default eMail Client"), this, SLOT(OnSandBoxAction()));

			m_pMenuRunExplorer = m_pMenuRunTools->addAction(CSandMan::GetIcon("Explore"), tr("Windows Explorer"), this, SLOT(OnSandBoxAction()));
			m_pMenuRunRegEdit = m_pMenuRunTools->addAction(CSandMan::GetIcon("RegEdit"), tr("Registry Editor"), this, SLOT(OnSandBoxAction()));
			m_pMenuRunAppWiz = m_pMenuRunTools->addAction(CSandMan::GetIcon("Software"), tr("Programs and Features"), this, SLOT(OnSandBoxAction()));
			
			m_pMenuRunTools->addSeparator();
			m_pMenuRunCmd = m_pMenuRunTools->addAction(CSandMan::GetIcon("Cmd"), tr("Command Prompt"), this, SLOT(OnSandBoxAction()));
			m_pMenuRunCmdAdmin = m_pMenuRunTools->addAction(CSandMan::GetIcon("Cmd"), tr("Command Prompt (as Admin)"), this, SLOT(OnSandBoxAction()));
#if defined(_WIN32) && !defined(_WIN64)
			if(CSbieAPI::IsWow64())
#endif
				m_pMenuRunCmd32 = m_pMenuRunTools->addAction(CSandMan::GetIcon("Cmd"), tr("Command Prompt (32-bit)"), this, SLOT(OnSandBoxAction()));
#ifdef PRODUCT_WINEBOXIE
			// Wine's own tools; a browser and a mail program of this system are no tools of the box's
			m_pMenuRunTools->setTitle(tr("Wine Tools"));
			m_pMenuRunBrowser->setVisible(false);
			m_pMenuRunMailer->setVisible(false);
			m_pMenuRunCmdAdmin->setVisible(false);	// Wine has no rights to raise
			QAction* pFirst = m_pMenuRunExplorer;
			m_pMenuRunWineCfg = new QAction(CSandMan::GetIcon("Settings"), tr("Wine Configuration (winecfg)"), m_pMenuRunTools);
			m_pMenuRunTaskMgr = new QAction(CSandMan::GetIcon("Job"), tr("Task Manager"), m_pMenuRunTools);
			m_pMenuRunControl = new QAction(CSandMan::GetIcon("Config"), tr("Control Panel"), m_pMenuRunTools);
			m_pMenuRunReboot = new QAction(CSandMan::GetIcon("Refresh"), tr("Restart Windows (wineboot -r)"), m_pMenuRunTools);
			m_pMenuRunReboot->setToolTip(tr("What a program's installer asks for when it wants Windows restarted: Wine runs what is to run at a restart, without ending the box's programs."));
			foreach(QAction* pAction, QList<QAction*>() << m_pMenuRunWineCfg << m_pMenuRunTaskMgr << m_pMenuRunControl) {
				m_pMenuRunTools->insertAction(pFirst, pAction);
				connect(pAction, SIGNAL(triggered()), this, SLOT(OnSandBoxAction()));
			}
			m_pMenuRunTools->addSeparator();
			m_pMenuRunTools->addAction(m_pMenuRunReboot);
			connect(m_pMenuRunReboot, SIGNAL(triggered()), this, SLOT(OnSandBoxAction()));
#endif
		m_pMenuRun->addSeparator();
		m_iMenuRun = m_pMenuRun->actions().count();
	m_pMenuEmptyBox = m_pMenuBox->addAction(CSandMan::GetIcon("EmptyAll"), tr("Terminate All Programs"), this, SLOT(OnSandBoxAction()));
	m_pMenuBox->addSeparator();
	m_pMenuSwitchDesk = m_pMenuBox->addAction(CSandMan::GetIcon("Monitor"), tr("Switch to Isolated Desktop"), this, SLOT(OnSandBoxAction()));
#ifdef SANDBOXIE_DESKTOP
	m_pMenuViewDesk = m_pMenuBox->addAction(CSandMan::GetIcon("Desktop"), tr("Open Desktop Viewer"), this, SLOT(OnSandBoxAction()));
	m_pMenuSeamlessDesk = m_pMenuBox->addAction(tr("Mirror Desktop Windows"), this, SLOT(OnSandBoxAction()));
	m_pMenuSeamlessDesk->setCheckable(true);
#endif
	m_pMenuBox->addSeparator();
	m_pMenuMount = m_pMenuBox->addAction(CSandMan::GetIcon("LockOpen"), tr("Mount Box Image"), this, SLOT(OnSandBoxAction()));
	m_pMenuUnmount = m_pMenuBox->addAction(CSandMan::GetIcon("LockClosed"), tr("Unmount Box Image"), this, SLOT(OnSandBoxAction()));
	m_pMenuRecover = m_pMenuBox->addAction(CSandMan::GetIcon("Recover"), tr("Recover Files"), this, SLOT(OnSandBoxAction()));
	m_pMenuCleanUp = m_pMenuBox->addAction(CSandMan::GetIcon("Erase"), tr("Delete Content"), this, SLOT(OnSandBoxAction()));
	m_pMenuContent = m_pMenuBox->addMenu(CSandMan::GetIcon("Compatibility"), tr("Box Content"));
		m_pMenuBrowse = m_pMenuContent->addAction(CSandMan::GetIcon("Folder"), tr("Browse Files"), this, SLOT(OnSandBoxAction()));
		m_pMenuContent->addSeparator();
		m_pMenuRefresh = m_pMenuContent->addAction(CSandMan::GetIcon("Refresh"), tr("Refresh Info"), this, SLOT(OnSandBoxAction()));
		m_pMenuMkLink = m_pMenuContent->addAction(CSandMan::GetIcon("MkLink"), tr("Create Shortcut"), this, SLOT(OnSandBoxAction()));
		m_pMenuContent->addSeparator();
		m_pMenuExplore = m_pMenuContent->addAction(CSandMan::GetIcon("Explore"), tr("Explore Content"), this, SLOT(OnSandBoxAction()));
#ifdef PRODUCT_WINEBOXIE
		m_pMenuShowLog = m_pMenuContent->addAction(CSandMan::GetIcon("SetLogging"), tr("Show Log"), this, SLOT(OnSandBoxAction()));
#endif
		m_pMenuRegEdit = m_pMenuContent->addAction(CSandMan::GetIcon("RegEdit"), tr("Open Registry"), this, SLOT(OnSandBoxAction()));
#ifndef _WIN32
		// On Windows this shows the box's own registry hive, what its programs
		// changed, in the system's editor. A Wine box has no such layer: its
		// registry is the prefix's, whole, and Run > Registry Editor opens it
		// in the box. Hidden, not removed (the tray menu adds it too).
		m_pMenuRegEdit->setVisible(false);
#endif
	m_pMenuSnapshots = m_pMenuBox->addAction(CSandMan::GetIcon("Snapshots"), tr("Snapshots Manager"), this, SLOT(OnSandBoxAction()));
	m_pMenuBox->addSeparator();
	m_pMenuOptions = m_pMenuBox->addAction(CSandMan::GetIcon("Options"), tr("Sandbox Options"), this, SLOT(OnSandBoxAction()));
	QFont f = m_pMenuOptions->font();
	f.setBold(true);
	m_pMenuOptions->setFont(f);

	m_pMenuPresets = m_pMenuBox->addMenu(CSandMan::GetIcon("Presets"), tr("Sandbox Presets"));
		m_pMenuPresetsAdmin = new QActionGroup(m_pMenuPresets);
		m_pMenuPresetsShowUAC = MakeAction(m_pMenuPresetsAdmin, m_pMenuPresets, tr("Ask for UAC Elevation"), 0);
		m_pMenuPresetsNoAdmin = MakeAction(m_pMenuPresetsAdmin, m_pMenuPresets, tr("Drop Admin Rights"), 1);
		m_pMenuPresetsFakeAdmin = MakeAction(m_pMenuPresetsAdmin, m_pMenuPresets, tr("Emulate Admin Rights"), 1 | 2);
		if (theAPI->IsRunningAsAdmin()) {
			m_pMenuPresetsNoAdmin->setEnabled(false);
			m_pMenuPresetsFakeAdmin->setEnabled(false);
		}
		connect(m_pMenuPresetsAdmin, SIGNAL(triggered(QAction*)), this, SLOT(OnSandBoxAction(QAction*)));

		m_pMenuPresets->addSeparator();
		m_pMenuPresetsINet = m_pMenuPresets->addAction(tr("Block Internet Access"), this, SLOT(OnSandBoxAction()));
		m_pMenuPresetsINet->setCheckable(true);
		m_pMenuPresetsShares = m_pMenuPresets->addAction(tr("Allow Network Shares"), this, SLOT(OnSandBoxAction()));
		m_pMenuPresetsShares->setCheckable(true);

		m_pMenuPresets->addSeparator();
		m_pMenuPresetsRecovery = m_pMenuPresets->addAction(tr("Immediate Recovery"), this, SLOT(OnSandBoxAction()));
		m_pMenuPresetsRecovery->setCheckable(true);
		m_pMenuPresetsForce = m_pMenuPresets->addAction(tr("Disable Force Rules"), this, SLOT(OnSandBoxAction()));
		m_pMenuPresetsForce->setCheckable(true);
		m_pMenuPresetsBreakout = m_pMenuPresets->addAction(tr("Disable Breakout Rules"), this, SLOT(OnSandBoxAction()));
		m_pMenuPresetsBreakout->setCheckable(true);
		if (theAPI->GetTarget() == CBoxAPI::eTargetWine) {
			// Windows' administrator rights, its shares and forced programs are not a Wine box's
			foreach(QAction* pAction, QList<QAction*>({ m_pMenuPresetsShowUAC, m_pMenuPresetsNoAdmin, m_pMenuPresetsFakeAdmin, m_pMenuPresetsShares, m_pMenuPresetsForce, m_pMenuPresetsBreakout }))
				pAction->setVisible(false);
		}
	
	m_pMenuTools = m_pMenuBox->addMenu(CSandMan::GetIcon("Maintenance"), tr("Sandbox Tools"));
		m_pMenuBrowseNT = m_pMenuTools->addAction(CSandMan::GetIcon("Objects"), tr("Browse NT Namespace"), this, SLOT(OnSandBoxAction()));
#ifndef _WIN32
		m_pMenuBrowseNT->setVisible(false); // the objects of Windows: there are none to browse here
#endif
		m_pMenuTools->addSeparator();
		m_pMenuDuplicate = m_pMenuTools->addAction(CSandMan::GetIcon("Duplicate"), tr("Duplicate Box Config"), this, SLOT(OnSandBoxAction()));
		m_pMenuDuplicateEx = m_pMenuTools->addAction(CSandMan::GetIcon("Duplicate"), tr("Duplicate Box with Content"), this, SLOT(OnSandBoxAction()));
		m_pMenuExport = m_pMenuTools->addAction(CSandMan::GetIcon("PackBox"), tr("Export Boxes"), this, SLOT(OnSandBoxAction()));
		m_pMenuExport->setEnabled(CArchive::IsInit());
	
	m_pMenuBox->addSeparator();
	m_pMenuRename = m_pMenuBox->addAction(CSandMan::GetIcon("Rename"), tr("Rename Sandbox"), this, SLOT(OnSandBoxAction()));
	m_pMenuMoveTo = m_pMenuBox->addMenu(CSandMan::GetIcon("Group"), tr("Move Sandbox"));
		m_pMenuMoveUp = m_pMenuMoveTo->addAction(CSandMan::GetIcon("Up"), tr("Move Up"), this, SLOT(OnGroupAction()));
		m_pMenuMoveUp->setShortcut(QKeySequence("Alt+Up"));
		m_pMenuMoveUp->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		this->addAction(m_pMenuMoveUp);
		//m_pMenuMoveBy = m_pMenuMoveTo->addAction(tr("Move to Position"), this, SLOT(OnGroupAction())); // does not seam that intuitive for users
		m_pMenuMoveDown = m_pMenuMoveTo->addAction(CSandMan::GetIcon("Down"), tr("Move Down"), this, SLOT(OnGroupAction()));
		m_pMenuMoveDown->setShortcut(QKeySequence("Alt+Down"));
		m_pMenuMoveDown->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		this->addAction(m_pMenuMoveDown);
		m_pMenuMoveTo->addSeparator();

		CreateGroupsMenu();

	m_pMenuRemove = m_pMenuBox->addAction(CSandMan::GetIcon("Remove"), tr("Remove Sandbox"), this, SLOT(OnSandBoxAction()));


	// Process Menu
	m_pMenuProcess = new QMenu();
	m_pMenuTerminate = m_pMenuProcess->addAction(CSandMan::GetIcon("Remove"), tr("Terminate"), this, SLOT(OnProcessAction()));
	this->addAction(m_pMenuTerminate);
	m_pMenuLinkTo = m_pMenuProcess->addAction(CSandMan::GetIcon("MkLink"), tr("Create Shortcut"), this, SLOT(OnProcessAction()));
	m_pMenuPreset = m_pMenuProcess->addMenu(CSandMan::GetIcon("Presets"), tr("Preset"));
		m_pMenuPinToRun = m_pMenuPreset->addAction(tr("Pin to Run Menu"), this, SLOT(OnProcessAction()));
		m_pMenuPinToRun->setCheckable(true);
		m_pMenuBlackList = m_pMenuPreset->addAction(tr("Block and Terminate"), this, SLOT(OnProcessAction()));
		//m_pMenuBlackList->setShortcut(QKeySequence("Shift+Del"));
		//m_pMenuBlackList->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		this->addAction(m_pMenuBlackList);
		m_pMenuAllowInternet = m_pMenuPreset->addAction(tr("Allow internet access"), this, SLOT(OnProcessAction()));
		m_pMenuAllowInternet->setCheckable(true);
		m_pMenuMarkForced = m_pMenuPreset->addAction(tr("Force into this sandbox"), this, SLOT(OnProcessAction()));
		m_pMenuMarkForced->setCheckable(true);
		m_pMenuMarkLinger = m_pMenuPreset->addAction(tr("Set Linger Process"), this, SLOT(OnProcessAction()));
		m_pMenuMarkLinger->setCheckable(true);
		m_pMenuMarkLeader = m_pMenuPreset->addAction(tr("Set Leader Process"), this, SLOT(OnProcessAction()));
		m_pMenuMarkLeader->setCheckable(true);
	m_pMenuSuspend = m_pMenuProcess->addAction(tr("Suspend"), this, SLOT(OnProcessAction()));
	m_pMenuResume = m_pMenuProcess->addAction(tr("Resume"), this, SLOT(OnProcessAction()));
}

void CSbieView::CreateGroupsMenu()
{
	m_pGroupList = new QWidgetAction(m_pMenuMoveTo);

	QWidget* pWidget = new CActionWidget();
	QHBoxLayout* pLayout = new QHBoxLayout();
	pLayout->setContentsMargins(0,0,0,0);
	pWidget->setLayout(pLayout);

	m_pGroupTree = new QTreeWidget();

	m_pGroupTree->setSortingEnabled(false);
	m_pGroupTree->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Maximum);
	m_pGroupTree->setRootIsDecorated(false);
	m_pGroupTree->setHeaderHidden(true);
	m_pGroupTree->setSelectionMode(QAbstractItemView::NoSelection);
	m_pGroupTree->setItemDelegate(new CTrayBoxesItemDelegate());

	m_pGroupTree->setStyle(QStyleFactory::create(theGUI->m_DefaultStyle));

	pLayout->insertSpacing(0, 1);// 32);

	pLayout->addWidget(m_pGroupTree);

	m_pGroupList->setDefaultWidget(pWidget);
	m_pMenuMoveTo->addAction(m_pGroupList);

	connect(m_pGroupTree, SIGNAL(itemClicked(QTreeWidgetItem*, int)), this, SLOT(OnMoveTo(QTreeWidgetItem*)));
}

void CSbieView::CreateOldMenu()
{
	m_pNewBox = m_pMenu->addAction(CSandMan::GetIcon("NewBox"), tr("Create New Box"), this, SLOT(OnGroupAction()));
	m_pAddGroupe = m_pMenu->addAction(CSandMan::GetIcon("Group"), tr("Create Box Group"), this, SLOT(OnGroupAction()));
	m_pImportBox = m_pMenu->addAction(CSandMan::GetIcon("UnPackBox"), tr("Import Boxes"), this, SLOT(OnGroupAction()));
	m_pImportBox->setEnabled(CArchive::IsInit());
	

	m_pMenuBox = new QMenu();
	m_pStopAsync = m_pMenuBox->addAction(CSandMan::GetIcon("Stop"), tr("Stop Operations"), this, SLOT(OnSandBoxAction()));
	//m_pMenuBox->addSeparator();

	//m_pMenuRun = m_pMenuBox->addMenu(CSandMan::GetIcon("Start"), tr("Run Sandboxed"));
	m_pMenuRun = new CMenuEx(tr("Run"), m_pMenuBox);
	m_pMenuRun->setIcon(CSandMan::GetIcon("Start"));
	m_pMenuBox->addAction(m_pMenuRun->menuAction());
	connect(m_pMenuRun, SIGNAL(customContextMenuRequested(const QPoint&)), this, SLOT(OnMenuContextMenu(const QPoint&)));

		m_pMenuRunBrowser = m_pMenuRun->addAction(CSandMan::GetIcon("Internet"), tr("Run Web Browser"), this, SLOT(OnSandBoxAction()));
		m_pMenuRunMailer = m_pMenuRun->addAction(CSandMan::GetIcon("Email"), tr("Run eMail Reader"), this, SLOT(OnSandBoxAction()));
#ifndef _WIN32
		m_pMenuRunBrowser->setVisible(false);	// no tools of the box's
		m_pMenuRunMailer->setVisible(false);
#endif
		m_pMenuRunAny = m_pMenuRun->addAction(CSandMan::GetIcon("Run"), tr("Run Any Program"), this, SLOT(OnSandBoxAction()));
		m_pMenuRunMenu = m_pMenuRun->addAction(CSandMan::GetIcon("StartMenu"), tr("Run From Start Menu"), this, SLOT(OnSandBoxAction()));
		if (theConf->GetBool("Options/ScanStartMenu", true)) {
			m_pMenuRunStart = new QMenu(m_pMenuRun);
			QAction* pHostMenu = m_pMenuRunStart->addAction(CSandMan::GetIcon("StartMenu"), tr("(Host) Start Menu"), this, SLOT(OnSandBoxAction()));
			QAction* pHostSep = m_pMenuRunStart->addSeparator();
#ifndef _WIN32
			// a box has its own start menu and nothing of the host's; the two
			// stay in place, unseen, as the first entries the rest follows
			pHostMenu->setVisible(false);
			pHostSep->setVisible(false);
#endif
		}
		else
			m_pMenuRunStart = NULL;
		m_pMenuRunExplorer = m_pMenuRun->addAction(CSandMan::GetIcon("Explore"), tr("Run Windows Explorer"), this, SLOT(OnSandBoxAction()));
		m_pMenuRunCmd = NULL;
		m_pMenuRunTools = NULL;
			m_pMenuRunCmdAdmin = NULL;
#ifdef _WIN64
			m_pMenuRunCmd32 = NULL;
#endif
			m_pMenuRunRegEdit = NULL;
			m_pMenuRunAppWiz = NULL;
			m_pMenuAutoRun = NULL;
		m_pMenuRun->addSeparator();
		m_iMenuRun = m_pMenuRun->actions().count();

	m_pMenuBox->addSeparator();
	m_pMenuEmptyBox = m_pMenuBox->addAction(CSandMan::GetIcon("EmptyAll"), tr("Terminate Programs"), this, SLOT(OnSandBoxAction()));
	m_pMenuSwitchDesk = m_pMenuBox->addAction(CSandMan::GetIcon("Monitor"), tr("Switch to Isolated Desktop"), this, SLOT(OnSandBoxAction()));
#ifdef SANDBOXIE_DESKTOP
	m_pMenuViewDesk = m_pMenuBox->addAction(CSandMan::GetIcon("Desktop"), tr("Open Desktop Viewer"), this, SLOT(OnSandBoxAction()));
	m_pMenuSeamlessDesk = m_pMenuBox->addAction(tr("Mirror Desktop Windows"), this, SLOT(OnSandBoxAction()));
	m_pMenuSeamlessDesk->setCheckable(true);
#endif
	m_pMenuMount = m_pMenuBox->addAction(CSandMan::GetIcon("LockOpen"), tr("Mount Box Image"), this, SLOT(OnSandBoxAction()));
	m_pMenuUnmount = m_pMenuBox->addAction(CSandMan::GetIcon("LockClosed"), tr("Unmount Box Image"), this, SLOT(OnSandBoxAction()));
	m_pMenuRecover = m_pMenuBox->addAction(CSandMan::GetIcon("Recover"), tr("Quick Recover"), this, SLOT(OnSandBoxAction()));
	m_pMenuCleanUp = m_pMenuBox->addAction(CSandMan::GetIcon("Erase"), tr("Delete Content"), this, SLOT(OnSandBoxAction()));
	m_pMenuExplore = m_pMenuBox->addAction(CSandMan::GetIcon("Explore"), tr("Explore Content"), this, SLOT(OnSandBoxAction()));
#ifdef PRODUCT_WINEBOXIE
	m_pMenuShowLog = m_pMenuBox->addAction(CSandMan::GetIcon("SetLogging"), tr("Show Log"), this, SLOT(OnSandBoxAction()));
#endif

	m_pMenuBox->addSeparator();
	m_pMenuOptions = m_pMenuBox->addAction(CSandMan::GetIcon("Options"), tr("Sandbox Settings"), this, SLOT(OnSandBoxAction()));

	m_pMenuTools = m_pMenuBox->addMenu(CSandMan::GetIcon("Maintenance"), tr("Sandbox Tools"));
		m_pMenuBrowse = m_pMenuTools->addAction(CSandMan::GetIcon("Tree"), tr("Browse Content"), this, SLOT(OnSandBoxAction()));
		m_pMenuSnapshots = m_pMenuTools->addAction(CSandMan::GetIcon("Snapshots"), tr("Snapshots Manager"), this, SLOT(OnSandBoxAction()));
		m_pMenuTools->addSeparator();
		m_pMenuBrowseNT = m_pMenuTools->addAction(CSandMan::GetIcon("Objects"), tr("Browse NT Namespace"), this, SLOT(OnSandBoxAction()));
#ifndef _WIN32
		m_pMenuBrowseNT->setVisible(false); // the objects of Windows: there are none to browse here
#endif
		m_pMenuTools->addSeparator();
		m_pMenuDuplicate = m_pMenuTools->addAction(CSandMan::GetIcon("Duplicate"), tr("Duplicate Sandbox Config"), this, SLOT(OnSandBoxAction()));
		m_pMenuDuplicateEx = m_pMenuTools->addAction(CSandMan::GetIcon("Duplicate"), tr("Duplicate Sandbox with Content"), this, SLOT(OnSandBoxAction()));
		m_pMenuExport = m_pMenuTools->addAction(CSandMan::GetIcon("PackBox"), tr("Export Sandbox"), this, SLOT(OnSandBoxAction()));
		m_pMenuExport->setEnabled(CArchive::IsInit());

		m_pMenuTools->addSeparator();
		m_pMenuRefresh = m_pMenuTools->addAction(CSandMan::GetIcon("Refresh"), tr("Refresh Info"), this, SLOT(OnSandBoxAction()));
		m_pMenuMkLink = m_pMenuTools->addAction(CSandMan::GetIcon("MkLink"), tr("Create Shortcut"), this, SLOT(OnSandBoxAction()));

	m_pMenuBox->addSeparator();
	m_pMenuRename = m_pMenuBox->addAction(CSandMan::GetIcon("Rename"), tr("Rename Sandbox"), this, SLOT(OnSandBoxAction()));
	m_pMenuMoveTo = m_pMenuBox->addMenu(CSandMan::GetIcon("Group"), tr("Move Sandbox"));
		m_pMenuMoveUp = m_pMenuMoveTo->addAction(CSandMan::GetIcon("Up"), tr("Move Up"), this, SLOT(OnGroupAction()));
		m_pMenuMoveUp->setShortcut(QKeySequence("Alt+Up"));
		m_pMenuMoveUp->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		this->addAction(m_pMenuMoveUp);
		//m_pMenuMoveBy = m_pMenuMoveTo->addAction(tr("Move to Position"), this, SLOT(OnGroupAction())); // does not seam that intuitive for users
		m_pMenuMoveDown = m_pMenuMoveTo->addAction(CSandMan::GetIcon("Down"), tr("Move Down"), this, SLOT(OnGroupAction()));
		m_pMenuMoveDown->setShortcut(QKeySequence("Alt+Down"));
		m_pMenuMoveDown->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		this->addAction(m_pMenuMoveDown);
		m_pMenuMoveTo->addSeparator();

		CreateGroupsMenu();

	m_pMenuRemove = m_pMenuBox->addAction(CSandMan::GetIcon("Remove"), tr("Remove Sandbox"), this, SLOT(OnSandBoxAction()));


	
	m_pMenuContent = NULL;
		m_pMenuRegEdit = NULL;
	
	m_pMenuPresets = NULL;
		m_pMenuPresetsAdmin = NULL;
		m_pMenuPresetsShowUAC = NULL;
		m_pMenuPresetsNoAdmin = NULL;
		m_pMenuPresetsFakeAdmin = NULL;
		
		m_pMenuPresetsINet = NULL;
		m_pMenuPresetsShares = NULL;

		m_pMenuPresetsRecovery = NULL;
		m_pMenuPresetsForce = NULL;
		m_pMenuPresetsBreakout = NULL;
		

	// Process Menu
	m_pMenuProcess = new QMenu();
	m_pMenuTerminate = m_pMenuProcess->addAction(CSandMan::GetIcon("Remove"), tr("Terminate"), this, SLOT(OnProcessAction()));
	this->addAction(m_pMenuTerminate);
	m_pMenuLinkTo = m_pMenuProcess->addAction(CSandMan::GetIcon("MkLink"), tr("Create Shortcut"), this, SLOT(OnProcessAction()));
	m_pMenuPreset = NULL;
		m_pMenuPinToRun = NULL;
		m_pMenuBlackList = NULL;
		m_pMenuAllowInternet = NULL;
		m_pMenuMarkForced = NULL;
		m_pMenuMarkLinger = NULL;
		m_pMenuMarkLeader = NULL;
	m_pMenuSuspend = NULL;
	m_pMenuResume = NULL;
}

void CSbieView::CreateGroupMenu()
{
	m_pMenuGroup = new QMenu();
	m_pMenuGroup->addAction(m_pNewBox);
	m_pMenuGroup->addAction(m_pAddGroupe);
	m_pMenuGroup->addAction(m_pImportBox);
	m_pMenuGroup->addSeparator();
	m_pRenGroupe = m_pMenuGroup->addAction(CSandMan::GetIcon("Rename"), tr("Rename Group"), this, SLOT(OnGroupAction()));
	m_pMenuGroup->addAction(CSandMan::GetIcon("Group"), tr("Move Group"))->setMenu(m_pMenuMoveTo);
	m_pDelGroupe = m_pMenuGroup->addAction(CSandMan::GetIcon("Remove"), tr("Remove Group"), this, SLOT(OnGroupAction()));
}

void CSbieView::CreateTrayMenu()
{
	m_pMenuTray = new QMenu();
	m_pMenuTray->addMenu(m_pMenuRun);
	m_pMenuTray->addAction(m_pMenuEmptyBox);
	m_pMenuTray->addSeparator();
	m_pMenuTray->addAction(m_pMenuSwitchDesk);
#ifdef SANDBOXIE_DESKTOP
	m_pMenuTray->addAction(m_pMenuViewDesk);
	m_pMenuTray->addAction(m_pMenuSeamlessDesk);
#endif
	m_pMenuTray->addSeparator();
	m_pMenuTray->addAction(m_pMenuBrowse);
	m_pMenuTray->addAction(m_pMenuExplore);
	m_pMenuTray->addAction(m_pMenuRegEdit);
	m_pMenuTray->addAction(m_pMenuSnapshots);
	m_pMenuTray->addAction(m_pMenuRecover);
	m_pMenuTray->addAction(m_pMenuCleanUp);
	m_pMenuTray->addSeparator();
	if (m_pMenuPresets) {
		m_pMenuTray->addAction(m_pMenuOptions);
		m_pMenuTray->addMenu(m_pMenuPresets);
	}
}

int CSbieView__ParseGroup(const QString& Grouping, QMap<QString, QStringList>& m_Groups, const QString& Parent = "", int Index = 0)
{
	QRegularExpression RegExp("[,()]", QRegularExpression::CaseInsensitiveOption);
	for (; ; )
	{
		int pos = Grouping.indexOf(RegExp, Index);
		QString Name;
		if (pos == -1) {
			Name = Grouping.mid(Index);
			Index = Grouping.length();
		}
		else {
			Name = Grouping.mid(Index, pos - Index);
			Index = pos + 1;
		}
		if (!Name.isEmpty())
			m_Groups[Parent].append(Name);
		if (pos == -1)
			break;
		if (Grouping.at(pos) == '(')
		{
			m_Groups[Name] = QStringList();
			Index = CSbieView__ParseGroup(Grouping, m_Groups, Name, Index);
		}
		else if (Grouping.at(pos) == ')')
			break;
	}
	return Index;
}

QString CSbieView__SerializeGroup(QMap<QString, QStringList>& m_Groups, const QString& Parent = "", QSet<QString> Test = QSet<QString>())
{
	QStringList Grouping;
	foreach(const QString& Name, m_Groups[Parent])
	{
		if (Test.contains(Name))
			continue; // recursion, skil
		Test.insert(Name);
		if (m_Groups.contains(Name))
			Grouping.append(Name + "(" + CSbieView__SerializeGroup(m_Groups, Name, Test) + ")");
		else
			Grouping.append(Name);
	}
	return Grouping.join(",");
}

void CSbieView::Refresh()
{
	NormalizeGroups();

	if (m_FilterActive)
		CaptureExpandState(m_FilterExpandState);
	QList<QVariant> Added = m_pSbieModel->Sync(theAPI->GetAllBoxes(), m_Groups, theGUI->IsShowHidden());

	if (!Added.isEmpty() || m_FilterActive)
		QTimer::singleShot(10, this, [this, Added]() {
			bool bAutoExpand = theGUI->IsAutoExpand();
			bool bLegacyAutoExpand = theConf->GetBool("Options/LegacyAutoExpandTree", false);

			// Filtered ancestors may become visible without being added to the source model.
			if (m_FilterActive) {
				m_HoldExpand = true;
				ApplyExpandState(true);
				m_HoldExpand = false;
				return;
			}

			foreach(const QVariant ID, Added) {

				QModelIndex ModelIndex = m_pSbieModel->FindIndex(ID);

				if (m_pSbieModel->GetType(ModelIndex) == CSbieModel::eProcess) {
					CBoxedProcessPtr pProcess = m_pSbieModel->GetProcess(ModelIndex);
					QString Key = GetProcessExpandKey(pProcess);
					bool bExpand = m_ProcessExpandState.value(Key, bAutoExpand);
					if (bExpand) {
						m_HoldExpand = true;
						m_pSbieTree->expand(m_pSortProxy->mapFromSource(ModelIndex));
						m_HoldExpand = false;
					}
					else {
						m_HoldExpand = true;
						m_pSbieTree->collapse(m_pSortProxy->mapFromSource(ModelIndex));
						m_HoldExpand = false;
					}
				}
				else
				{
					bool bExpand = m_BoxExpandState.value(GetExpandStateKey(ModelIndex),
						bLegacyAutoExpand ? true : bAutoExpand);
					if (bExpand) {
						m_HoldExpand = true;
						m_pSbieTree->expand(m_pSortProxy->mapFromSource(ModelIndex));
						m_HoldExpand = false;
					}
					else {
						m_HoldExpand = true;
						m_pSbieTree->collapse(m_pSortProxy->mapFromSource(ModelIndex));
						m_HoldExpand = false;
					}
				}
			}
		});

	CleanupProcessExpandState();

	// add new boxes to the default group

	foreach(const QStringList &list, m_Groups) {
		foreach(const QString &str, list)
			Added.removeAll(str);
	}

	if (!Added.isEmpty()) {
		bool bChanged = false;
		foreach(const QVariant& ID, Added) {
			if (ID.metaType().id() == QMetaType::QString) {
				QString id = ID.toString();
				if (id.left(1) != "!") {
					// a shadow (a copy of a box's settings made for trying something) is gone
					// again in a moment: it is shown while it is there, and not kept in the order
					CSandBoxPtr pBox = theAPI->GetBoxByName(id);
					if (pBox && pBox->GetBool("IsShadow", false))
						continue;
					bChanged = true;
					m_Groups[""].append(id);
				}
			}
		}

		if(bChanged)
			SaveBoxGrouping();
	}

	// What the settings file still says of a shadow that is gone: the order kept here does
	// not have it any more, and is written out once so that the file does not either.
	static const QRegularExpression Shadow("_Shadow[0-9]*(,|\\)|$)");
	if (!m_ShadowsTidied && theAPI->IsConnected()) {
		m_ShadowsTidied = true;
		if (theAPI->GetUserSettings()->GetText("BoxGrouping").contains(Shadow)) {
			bool bAny = false;
			foreach(const CSandBoxPtr& pBox, theAPI->GetAllBoxes())
				bAny |= pBox->GetBool("IsShadow", false);
			if (!bAny)
				SaveBoxGrouping();
			else
				m_ShadowsTidied = false; // when it is gone
		}
	}
}

void CSbieView::OnToolTipCallback(const QVariant& ID, QString& ToolTip)
{
	if (ID.metaType().id() == QMetaType::QString)
	{
		QString BoxName = ID.toString();
		CSandBoxPtr pBox = theAPI->GetBoxByName(BoxName);
		auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
		if (!pBoxEx)
			return;

		ToolTip = pBoxEx->GetBoxToolTip();
	}
	else if (quint32 ProcessId = ID.toUInt())
	{
		CBoxedProcessPtr pProcess = theAPI->GetProcessById(ProcessId);
		if (pProcess.isNull())
			return;

		ToolTip = QString("%1 (PID: %2)\n").arg(pProcess->GetProcessName()).arg(ProcessId);

		QModelIndex srcIdx = m_pSbieModel->FindIndex(ProcessId);
		if (srcIdx.isValid()) {
			QString cpuStr  = m_pSbieModel->data(m_pSbieModel->index(srcIdx.row(), CSbieModel::eCPU, srcIdx.parent()), Qt::DisplayRole).toString();
			QString memStr  = m_pSbieModel->data(m_pSbieModel->index(srcIdx.row(), CSbieModel::eMemory, srcIdx.parent()), Qt::DisplayRole).toString();
			QString privStr = m_pSbieModel->data(m_pSbieModel->index(srcIdx.row(), CSbieModel::ePrivBytes, srcIdx.parent()), Qt::DisplayRole).toString();
			if (!cpuStr.isEmpty() || !memStr.isEmpty())
				ToolTip += tr("    CPU: %1  |  Memory: %2  |  Private Bytes: %3\n").arg(cpuStr, memStr, privStr);
		}

		CSandBoxPtr pBox = theAPI->GetBoxByName(pProcess->GetBoxName());
		ToolTip += tr("    Sandbox: %1\n").arg(pBox ? CSandMan::GetBoxDisplayName(pBox) : pProcess->GetBoxName());
		if (!pProcess->GetFileName().isEmpty())
			ToolTip += tr("    Image: %1\n").arg(pProcess->GetFileName());
		QDateTime startTime = pProcess->GetTimeStamp();
		if (startTime.isValid())
			ToolTip += tr("    Start Time: %1\n").arg(startTime.toString("yyyy-MM-dd hh:mm:ss"));
	}
}

void CSbieView::OnCustomSortByColumn(int column)
{
	Qt::SortOrder order = m_pSbieTree->header()->sortIndicatorOrder();
	//m_pSbieTree->sortByColumn(column, order);
	//m_pSbieTree->header()->setSortIndicatorShown(true);
	if (column == 0) {
		if (m_pSortProxy->sortRole() == Qt::InitialSortOrderRole) {
			m_pSortProxy->sort(0, Qt::AscendingOrder);
			m_pSortProxy->setSortRole(Qt::EditRole);
			m_pSbieTree->header()->setSortIndicator(0, Qt::AscendingOrder);
			m_pSbieTree->header()->setSortIndicatorShown(true);
			theConf->SetValue("MainWindow/BoxTree_UseOrder", false);
		} else if (order == Qt::AscendingOrder) {
			SetCustomOrder();
			theConf->SetValue("MainWindow/BoxTree_UseOrder", true);
		}
	}
	else {
		m_pSortProxy->setSortRole(Qt::EditRole);
		m_pSbieTree->header()->setSortIndicatorShown(true);
		theConf->SetValue("MainWindow/BoxTree_UseOrder", false);
	}
}

void CSbieView::OnHeaderChange()
{
	SaveState();
}

bool CSbieView::UpdateMenu(bool bAdvanced, const CSandBoxPtr &pBox, int iSandBoxeCount, bool bBoxBusy, bool bBoxNotMounted)
{
	QList<QAction*> MenuActions = m_pMenu->actions();

	auto pBoxEx = pBox.objectCast<CSandBoxPlus>();

	m_pStopAsync->setVisible(bBoxBusy);

	m_pMenuMount->setVisible(bBoxNotMounted);
	m_pMenuMount->setEnabled(iSandBoxeCount == 1);

	if (bBoxBusy)
		iSandBoxeCount = 0;

	m_pMenuRun->setEnabled(iSandBoxeCount == 1);
	if(iSandBoxeCount == 1)
		UpdateRunMenu(pBox);

	m_pMenuRename->setText(iSandBoxeCount > 1 ? tr("Rename Sandboxes") : tr("Rename Sandbox"));
	m_pMenuRename->setEnabled(iSandBoxeCount > 1 || (iSandBoxeCount == 1 && pBoxEx->GetMountRoot().isEmpty()));
	// Wineboxie: the box Default is Wine's own ~/.wine, its entry always there (CSandMan::EnsureDefaultPrefixBox)
	bool bDefaultPrefix = false;
#ifdef PRODUCT_WINEBOXIE
	bDefaultPrefix = iSandBoxeCount == 1 && pBox && theAPI->GetTarget() == CBoxAPI::eTargetWine && CWineAPI::IsDefaultPrefixBox(pBox->GetName());
	if (bDefaultPrefix)
		m_pMenuRename->setEnabled(false);
	m_pMenuRemove->setEnabled(!bDefaultPrefix);
#endif

	m_pMenuOptions->setEnabled(iSandBoxeCount == 1);

	if (m_pMenuPresets) {
		m_pMenuPresets->setEnabled(iSandBoxeCount == 1);
		if (iSandBoxeCount == 1) {
			m_pMenuPresetsShowUAC->setChecked(pBox && !pBox->GetBool("DropAdminRights", false) && !pBox->GetBool("FakeAdminRights", false));
			m_pMenuPresetsNoAdmin->setChecked(pBox && pBox->GetBool("DropAdminRights", false) && !pBox->GetBool("FakeAdminRights", false));
			m_pMenuPresetsFakeAdmin->setChecked(pBox && pBox->GetBool("DropAdminRights", false) && pBox->GetBool("FakeAdminRights", false));
			m_pMenuPresetsINet->setChecked(pBox && pBox.objectCast<CSandBoxPlus>()->IsINetBlocked());
			m_pMenuPresetsShares->setChecked(pBox && pBox.objectCast<CSandBoxPlus>()->HasSharesAccess());
			m_pMenuPresetsRecovery->setChecked(pBox && pBox->GetBool("AutoRecover", false));
#ifdef PRODUCT_WINEBOXIE
			m_pMenuPresetsRecovery->setEnabled(!(pBox && theAPI->GetTarget() == CBoxAPI::eTargetWine && !pBox->GetBool("Isolated", false)));
#endif
			m_pMenuPresetsForce->setChecked(pBox && pBox->GetBool("DisableForceRules", false));
			m_pMenuPresetsBreakout->setChecked(pBox && pBox->GetBool("DisableBreakoutRules", false));
		}
	}

	if (bBoxNotMounted)
		iSandBoxeCount = 0;

	m_pMenuMkLink->setEnabled(iSandBoxeCount == 1);

	//m_pMenuTools->setEnabled(iSandBoxeCount == 1)
	m_pMenuBrowseNT->setEnabled(iSandBoxeCount == 1);
	m_pMenuDuplicate->setEnabled(iSandBoxeCount == 1);
	m_pMenuDuplicateEx->setEnabled(iSandBoxeCount == 1);

	m_pMenuUnmount->setVisible(pBoxEx && pBoxEx->UseImageFile() && !pBoxEx->GetMountRoot().isEmpty());
	// Wineboxie: an open box has no content of its own to recover or delete - its programs write where they write
	bool bOpenBox = false;
#ifdef PRODUCT_WINEBOXIE
	bOpenBox = iSandBoxeCount == 1 && pBox && theAPI->GetTarget() == CBoxAPI::eTargetWine && !pBox->GetBool("Isolated", false);
#endif
	m_pMenuRecover->setEnabled(iSandBoxeCount == 1 && !bOpenBox);
	m_pMenuCleanUp->setEnabled(iSandBoxeCount > 0 && !bOpenBox);
	if (m_pMenuContent) m_pMenuContent->setEnabled(iSandBoxeCount > 0);
	m_pMenuEmptyBox->setEnabled(iSandBoxeCount > 0 && !bOpenBox);

	m_pMenuSwitchDesk->setVisible(iSandBoxeCount == 1 /*&& !pBoxEx->GetDesktop().isEmpty()*/ && pBoxEx->GetBool("UseSandboxDesktop", false));
	m_pMenuSwitchDesk->setEnabled(iSandBoxeCount == 1 && !pBoxEx->GetDesktop().isEmpty());
#ifdef SANDBOXIE_DESKTOP
	m_pMenuViewDesk->setVisible(iSandBoxeCount == 1 /*&& !pBoxEx->GetDesktop().isEmpty()*/ && pBoxEx->GetBool("UseSandboxDesktop", false));
	m_pMenuViewDesk->setEnabled(iSandBoxeCount == 1 && !pBoxEx->GetDesktop().isEmpty());
	m_pMenuSeamlessDesk->setVisible(iSandBoxeCount == 1 /*&& !pBoxEx->GetDesktop().isEmpty()*/ && pBoxEx->GetBool("UseSandboxDesktop", false));
	//m_pMenuSeamlessDesk->setEnabled(iSandBoxeCount == 1 && !pBoxEx->GetDesktop().isEmpty());
	m_pMenuSeamlessDesk->setChecked(iSandBoxeCount == 1 && pBoxEx->GetBool("SeamlessDesktop", false));
#endif

	m_pMenuBrowse->setEnabled(iSandBoxeCount == 1);
	m_pMenuExplore->setEnabled(iSandBoxeCount == 1);
	if(m_pMenuRegEdit)m_pMenuRegEdit->setEnabled(iSandBoxeCount == 1);
	m_pMenuSnapshots->setEnabled(iSandBoxeCount == 1 && !bDefaultPrefix);

	m_pCopyCell->setVisible(bAdvanced);
	m_pCopyRow->setVisible(bAdvanced);
	m_pCopyPanel->setVisible(bAdvanced);

	return bBoxBusy == false;
}

void CSbieView::UpdateProcMenu(const CBoxedProcessPtr& pProcess, int iProcessCount, int iSuspendedCount)
{
	m_pMenuLinkTo->setEnabled(iProcessCount == 1);

	CSandBoxPlus* pBoxPlus = pProcess.objectCast<CSbieProcess>()->GetBox();
	QStringList RunOptions = pBoxPlus->GetTextList("RunCommand", true);

	QString FoundPin;
	QString FileName = pProcess->GetFileName();
	foreach(const QString& RunOption, RunOptions) {
		QVariantMap Entry = GetRunEntry(RunOption);
		QString CmdFile = pBoxPlus->GetCommandFile(Entry["Command"].toString());
		if(CmdFile.compare(FileName, Qt::CaseInsensitive) == 0) {
			FoundPin = RunOption;
			break;
		}
	}

	if (m_pMenuPreset) {
		m_pMenuPinToRun->setChecked(!FoundPin.isEmpty());
		m_pMenuPinToRun->setData(FoundPin);
		m_pMenuPinToRun->setProperty("WorkingDir", pProcess->GetWorkingDir());

		m_pMenuAllowInternet->setChecked(pProcess.objectCast<CSbieProcess>()->HasInternetAccess());

		m_pMenuMarkForced->setChecked(pProcess.objectCast<CSbieProcess>()->IsForcedProgram());

		int isLingering = pProcess.objectCast<CSbieProcess>()->IsLingeringProgram();
		m_pMenuMarkLinger->setChecked(isLingering != 0);
		m_pMenuMarkLinger->setEnabled(isLingering != 2);
		m_pMenuMarkLeader->setChecked(pProcess.objectCast<CSbieProcess>()->IsLeaderProgram());
	}

	if (m_pMenuSuspend) m_pMenuSuspend->setEnabled(iProcessCount > iSuspendedCount);
	if (m_pMenuResume) m_pMenuResume->setEnabled(iSuspendedCount > 0);
}

bool CSbieView::UpdateMenu()
{
	m_pMenuRun->close();
	InvalidateStartMenuRefresh();
	m_CurSandBoxes.clear();
	m_CurProcesses.clear();

	CSandBoxPtr pBox;
	bool bBoxBusy = false;
	bool bBoxNotMounted = false;
	CBoxedProcessPtr pProcess;
	int iProcessCount = 0;
	int iSandBoxeCount = 0;
	int iGroupe = 0;
	int iSuspendedCount = 0;
	QModelIndexList Rows = m_pSbieTree->selectedRows();
	foreach(const QModelIndex& Index, Rows)
	{
		QModelIndex ModelIndex = m_pSortProxy->mapToSource(Index);
		
		pProcess = m_pSbieModel->GetProcess(ModelIndex);
		if (pProcess)
		{
			m_CurProcesses.append(pProcess);
			iProcessCount++;
			if (pProcess->TestSuspended())
				iSuspendedCount++;
		}
		else
		{
			pBox = m_pSbieModel->GetSandBox(ModelIndex);
			if (pBox)
			{
				m_CurSandBoxes.append(pBox);

				if (!pBox->IsEnabled())
					iSandBoxeCount = -1;
				else if (iSandBoxeCount != -1)
					iSandBoxeCount++;

				auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
				if(pBoxEx->IsBoxBusy())
					bBoxBusy = true;
				if (pBoxEx->UseImageFile() && pBoxEx->GetMountRoot().isEmpty())
					bBoxNotMounted = true;
			}
			else
				iGroupe++;
		}
	}

	bool bAdvanced = theConf->GetInt("Options/ViewMode", 1) == 1
		|| (QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier) != 0;

	m_pRenGroupe->setVisible(iGroupe == 1 && iSandBoxeCount == 0 && iProcessCount == 0);
	m_pDelGroupe->setVisible(iGroupe > 0 && iSandBoxeCount == 0 && iProcessCount == 0);

	if (!pProcess.isNull())
		UpdateProcMenu(pProcess, iProcessCount, iSuspendedCount);

	return UpdateMenu(bAdvanced, pBox, iSandBoxeCount, bBoxBusy, bBoxNotMounted);
}

void CSbieView::OnMenu(const QPoint& Point)
{
	if (!theAPI->IsConnected())
		return;

	UpdateMenu();

	UpdateCopyMenu();
	if (!m_CurProcesses.isEmpty())
		m_pCurMenu = m_pMenuProcess;
	else if (!m_CurSandBoxes.isEmpty())
		m_pCurMenu = m_pMenuBox;
	else if (!GetSelectedGroups().isEmpty())
		m_pCurMenu = m_pMenuGroup;
	else
		m_pCurMenu = m_pMenu;

	m_pCurMenu->popup(QCursor::pos());
}

void CSbieView::UpdateMoveMenu()
{
    // update move-to menu

    // Clear existing entries that have data
    //foreach (QAction* pAction, m_pMenuMoveTo->actions()) {
    //    if (!pAction->data().toString().isNull())
    //        m_pMenuMoveTo->removeAction(pAction);
    //}

    // Build list of (groupKey, displayName)
    //struct Item { QString key; QString name; };
    //QList<Item> items;
    //foreach (const QString& Group, m_Groups.keys()) {
    //    // Compute full hierarchical name
    //    QString temp = Group;
    //    QString fullName = Group;
    //    while (true) {
    //        QString parent = FindParent(temp);
    //        if (parent.isEmpty())
    //            break;
    //        temp = parent;
    //        fullName.prepend(parent + " > ");
    //    }
    //    items.append({ Group, fullName });
    //}

    //// Sort hierarchically: compare segment-by-segment
    //std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
    //    const QStringList sa = a.name.split(" > ");
    //    const QStringList sb = b.name.split(" > ");
    //    int n = qMin(sa.size(), sb.size());
    //    for (int i = 0; i < n; ++i) {
    //        int cmp = QString::compare(sa[i], sb[i], Qt::CaseInsensitive);
    //        if (cmp != 0)
    //            return cmp < 0;
    //    }
    //    // if one is prefix of the other, shorter one first
    //    return sa.size() < sb.size();
    //});

    // Populate menu in sorted order
    //for (const Item& item : items) {
    //    QString display = item.name.isEmpty() ? tr("[None]") : item.name;
    //    QAction* pAction = m_pMenuMoveTo->addAction(display, this, SLOT(OnGroupAction()));
    //    pAction->setData(item.key);
    //}
    // Optionally enable only if more than one group
    // m_pMenuMoveTo->setEnabled(m_Groups.keys().count() > 1);

	m_pGroupTree->clear();
	//for (const Item& item : items) {
 //       QString display = item.name.isEmpty() ? tr("[None]") : item.name;
	//	QTreeWidgetItem* pItem = new QTreeWidgetItem;
	//	pItem->setText(0, display);
	//	pItem->setData(0, Qt::UserRole, item.key);
	//	m_pGroupTree->addTopLevelItem(pItem);
 //   }

	bool bPlus = (theAPI->GetFeatureFlags() & CBoxAPI::eSbieFeatureCert) != 0;
	QIcon Icon = QIcon(bPlus ? ":/Boxes/Group2" : ":/Boxes/Group"); // theGUI->GetBoxIcon(CSandBoxPlus::eDefault, false);

	QMap<QString, QTreeWidgetItem*> Map;
	
	auto AddItem = [&](QTreeWidgetItem* pParent, const QString& Key, const QString& Name)
	{
		if (Map.contains(Key))
			return Map.value(Key);
		QTreeWidgetItem* pItem = new QTreeWidgetItem;
		pItem->setIcon(0, Icon);
		pItem->setText(0, Name);
		pItem->setData(0, Qt::UserRole, Key);
		if (pParent)
			pParent->addChild(pItem);
		else
			m_pGroupTree->addTopLevelItem(pItem);
		Map.insert(Key, pItem);
		return pItem;
	};

	AddItem(nullptr, "", tr("[None]"));

	foreach(const QString& Group, m_Groups.keys())
	{
		QStringList Parents;
		for (QString Parent = Group;;) 
		{
			Parent = FindParent(Parent);
			if (Parent.isEmpty())
				break;
			Parents.prepend(Parent);
		}

		QTreeWidgetItem* pParent = nullptr;
		foreach(const QString & Parent, Parents)
			pParent = AddItem(pParent, Parent, Parent);

		AddItem(pParent, Group, Group);
	}

	m_pGroupTree->expandAll();

	auto palette = m_pGroupTree->palette();
	palette.setColor(QPalette::Base, m_pMenuMoveTo->palette().color(theGUI->m_DarkTheme ? QPalette::Base : QPalette::Window));
	m_pGroupTree->setPalette(palette);
	m_pGroupTree->setFrameShape(QFrame::NoFrame);

	//const int FrameWidth = m_pGroupTree->style()->pixelMetric(QStyle::PM_DefaultFrameWidth);
	int Height = 0; //m_pGroupTree->header()->height() + (2 * FrameWidth);

	for (QTreeWidgetItemIterator AllIterator(m_pGroupTree, QTreeWidgetItemIterator::All); *AllIterator; ++AllIterator)
		Height += m_pGroupTree->visualItemRect(*AllIterator).height();

	QRect scrRect = this->screen()->availableGeometry();
	int MaxHeight = scrRect.height() / 3;
	if (Height > MaxHeight) {
		Height = MaxHeight;
		if (Height < 64)
			Height = 64;
	}

	m_pGroupTree->setFixedHeight(Height);

	m_pMenuMoveTo->removeAction(m_pGroupList);
	m_pMenuMoveTo->addAction(m_pGroupList);

	//m_pGroupTree->setFocus();
}

void CSbieView::RenameGroup(const QString OldName, const QString NewName)
{
	auto Group = m_Groups.take(OldName);
	m_Groups.insert(NewName, Group);

	RenameItem(OldName, NewName);
}

void CSbieView::RenameItem(const QString OldName, const QString NewName)
{
	quint64 Size = theConf->GetValue("SizeCache/" + OldName, -1).toLongLong();
	theConf->DelValue("SizeCache/" + OldName);
	if(Size != -1) theConf->SetValue("SizeCache/" + NewName, Size);

	bool ExpandStateChanged = false;
	foreach(const QString& Prefix, QStringList() << "g|" << "b|") {
		QString OldKey = Prefix + OldName;
		if (m_BoxExpandState.contains(OldKey)) {
			m_BoxExpandState.insert(Prefix + NewName, m_BoxExpandState.take(OldKey));
			ExpandStateChanged = true;
		}
	}
	if (ExpandStateChanged && theConf->GetInt("Options/BoxGroupHandling", 0) == 0)
		SaveBoxExpandState();

	for (auto I = m_Groups.begin(); I != m_Groups.end(); ++I)
	{
		if (I.value().removeOne(OldName))
			I.value().append(NewName);
	}
}

QString CSbieView::FindParent(const QString& Name)
{
	for (auto I = m_Groups.begin(); I != m_Groups.end(); ++I)
	{
		if (I.value().contains(Name, Qt::CaseInsensitive))
			return I.key();
	}
	return QString();
}

bool CSbieView::IsParentOf(const QString& Name, const QString& Group)
{
	QString Parent = FindParent(Group);
	if (Parent == Name)
		return true;
	if (Parent.isEmpty())
		return false;
	return IsParentOf(Name, Parent);
}

QStringList CSbieView::GetSelectedGroups(bool bAndBoxes)
{
	QStringList list;
	foreach(const QModelIndex & Index, m_pSbieTree->selectedRows())
	{
		QModelIndex ModelIndex = m_pSortProxy->mapToSource(Index);
		QString Name;
		if (m_pSbieModel->GetType(ModelIndex) == CSbieModel::eGroup)
			Name = m_pSbieModel->GetID(ModelIndex).toString();
		else if (bAndBoxes && m_pSbieModel->GetType(ModelIndex) == CSbieModel::eBox)
			Name = m_pSbieModel->GetSandBox(ModelIndex)->GetName();

		if (Name.isEmpty())
				continue;

		list.append(Name);
	}
	return list;
}

void CSbieView::OnGroupAction()
{
	OnGroupAction(qobject_cast<QAction*>(sender()));
}

void CSbieView::OnGroupAction(QAction* Action)
{
	QStringList FocusBoxes = GetSelectedBoxNames();
	QStringList FocusGroups = GetSelectedGroups();
	QStringList FocusNames;
	QStringList DeleteMovedBoxes;
	bool bRestoreFocus = false;
	bool bRestoreNameFocus = false;
	bool bRestoreRootFocus = false;

	if (Action == m_pNewBox || Action == m_pAddGroupe)
	{
		QString TargetGroup;
		QStringList SelectedGroups = GetSelectedGroups();
		if (!SelectedGroups.isEmpty())
			TargetGroup = SelectedGroups.first();

		QString Name = Action == m_pNewBox ? AddNewBox() : AddNewGroup();
		if (Name.isEmpty())
			return;

		if (!TargetGroup.isEmpty() && TargetGroup != Name)
			MoveItem(Name, TargetGroup);

		if (Action == m_pAddGroupe) {
			bRestoreNameFocus = true;
			FocusNames.append(Name);
		}
	}
	else if (Action == m_pImportBox)
	{
		QString TargetGroup;
		QStringList SelectedGroups = GetSelectedGroups();
		if (!SelectedGroups.isEmpty())
			TargetGroup = SelectedGroups.first();

		QStringList BoxNames = ImportMultiBoxes(theGUI);
		if (BoxNames.isEmpty())
			return;

		if (!TargetGroup.isEmpty())
			foreach(const QString& Name, BoxNames)
				MoveItem(Name, TargetGroup);

		bRestoreFocus = true;
		FocusBoxes = BoxNames;
	}
	else if (Action == m_pRenGroupe)
	{
		QStringList List = GetSelectedGroups();
		if (List.isEmpty())
			return;
		
		QString OldValue = List.first();

		QString Value = QInputDialog::getText(this, "Sandboxie-Plus", tr("Please enter a new name for the Group."), QLineEdit::Normal, OldValue);
		if (Value.isEmpty() || Value == OldValue)
			return;
		if (!TestNameAndWarn(Value))
			return;

		RenameGroup(OldValue, Value);
		bRestoreNameFocus = true;
		FocusNames.append(Value);
	}
	else if (Action == m_pDelGroupe)
	{
		if (QMessageBox("Sandboxie-Plus", tr("Do you really want to remove the selected group(s)?"), QMessageBox::Question, QMessageBox::Yes, QMessageBox::No | QMessageBox::Default | QMessageBox::Escape, QMessageBox::NoButton, this).exec() != QMessageBox::Yes)
			return;

		QStringList SelectedGroups = GetSelectedGroups();
		QString PrimaryDeletedGroup = SelectedGroups.isEmpty() ? QString() : SelectedGroups.first();
		QString ParentGroup = PrimaryDeletedGroup.isEmpty() ? QString() : FindParent(PrimaryDeletedGroup);

		foreach(const QModelIndex& Index, m_pSbieTree->selectedRows())
		{
			QModelIndex ModelIndex = m_pSortProxy->mapToSource(Index);
			if (m_pSbieModel->GetType(ModelIndex) == CSbieModel::eGroup)
			{
				QString Group = m_pSbieModel->GetID(ModelIndex).toString();

				QStringList Items = m_Groups.take(Group); // remove group
				if (Group == PrimaryDeletedGroup) {
					foreach(const QString& Name, Items) {
						if (!theAPI->GetBoxByName(Name).isNull() && !DeleteMovedBoxes.contains(Name))
							DeleteMovedBoxes.append(Name);
					}
				}
		
				// remove from parents
				for (auto I = m_Groups.begin(); I != m_Groups.end(); ++I) {
					if (I.value().removeOne(Group)) {
						// move items to grand parent
						I.value().append(Items);
						break;
					}
				}
				m_BoxExpandState.remove("g|" + Group);
				if (theConf->GetInt("Options/BoxGroupHandling", 0) == 0)
					SaveBoxExpandState();
			}
		}

		if (!ParentGroup.isEmpty() && m_Groups.contains(ParentGroup)) {
			bRestoreNameFocus = true;
			FocusNames.append(ParentGroup);
		}
		else if (!DeleteMovedBoxes.isEmpty()) {
			bRestoreFocus = true;
			FocusBoxes = DeleteMovedBoxes;
		}
		else {
			bRestoreRootFocus = true;
		}
	}
	else if (Action == m_pMenuMoveUp /*|| Action == m_pMenuMoveBy*/ || Action == m_pMenuMoveDown)
	{
		bRestoreFocus = true;
		if (FocusBoxes.isEmpty() && !FocusGroups.isEmpty()) {
			bRestoreNameFocus = true;
			FocusNames = FocusGroups;
		}
		if (!theConf->GetBool("MainWindow/BoxTree_UseOrder", false)) {
			SetCustomOrder();
			theConf->SetValue("MainWindow/BoxTree_UseOrder", true);
		}

		int Offset = 0;
		if (Action == m_pMenuMoveUp)
			Offset = -1;
		else if (Action == m_pMenuMoveDown)
			Offset = 1;
		else
			Offset = QInputDialog::getInt(this, "Sandboxie-Plus", tr("Move entries by (negative values move up, positive values move down):"), 0);
		if (Offset == 0)
			return;

		// todo: fix behaviour on multiple selection
		QMap<QString, QVector<int>> GroupPositions;
		bool bOutBounded = false;
		auto FindPosition = [this, Offset, &bOutBounded, &GroupPositions](const QString& Name) -> bool {
			foreach(const QString& Group, m_Groups.keys()) {
				int pos = m_Groups[Group].indexOf(Name);
				if (pos != -1) {
					if (pos + Offset >= 0 && pos + Offset < m_Groups[Group].count())
						GroupPositions[Group].append(pos);
					else
						bOutBounded = true;
					return true;
				}
			}
			return false;
		};
		foreach(const QString& Name, GetSelectedGroups(true)) {
			if (!FindPosition(Name)) {
				m_Groups[""].prepend(Name);
				FindPosition(Name);
			}
			if (bOutBounded)
				break;
		}
		if (bOutBounded)
			QApplication::beep();
		else {
			foreach(const QString& Group, GroupPositions.keys()) {
				std::sort(GroupPositions[Group].begin(), GroupPositions[Group].end(), [Offset](const int& a, const int& b) {
					return Offset > 0 && a > b || Offset < 0 && a < b;
					});
				foreach(const int ItemIndex, GroupPositions[Group]) {
					m_Groups[Group].swapItemsAt(ItemIndex + Offset, ItemIndex);
				}
			}
		}
	}
	else // move to group
	{
		bRestoreFocus = true;
		if (FocusBoxes.isEmpty() && !FocusGroups.isEmpty()) {
			bRestoreNameFocus = true;
			FocusNames = FocusGroups;
		}
		OnMoveTo(Action->data().toString());
	}

	if (!(Action == m_pMenuMoveUp /*|| Action == m_pMenuMoveBy*/ || Action == m_pMenuMoveDown)) {
		m_pSbieModel->Clear(); //todo improve that
		Refresh();
	}

	UpdateMoveMenu();

	SaveBoxGrouping();

	if (bRestoreFocus)
		RestoreBoxSelectionLater(FocusBoxes);
	if (bRestoreNameFocus && !FocusNames.isEmpty()) {
		RestoreNameSelectionLater(FocusNames);
	}
	if (bRestoreRootFocus) {
		QTimer::singleShot(50, this, [this]() {
			m_pSbieTree->clearSelection();
			QModelIndex First = m_pSortProxy->index(0, 0);
			if (First.isValid()) {
				m_pSbieTree->setCurrentIndex(First);
				m_pSbieTree->setFocus(Qt::OtherFocusReason);
				m_pSbieTree->scrollTo(First, QAbstractItemView::PositionAtTop);
			}
			else {
				m_pSbieTree->setFocus(Qt::OtherFocusReason);
				m_pSbieTree->scrollToTop();
			}
		});
	}
}

void CSbieView::OnMoveTo(QTreeWidgetItem* pItem)
{
	QStringList FocusBoxes = GetSelectedBoxNames();
	QStringList FocusNames = GetSelectedGroups();

	OnMoveTo(pItem->data(0, Qt::UserRole).toString());

	m_pCurMenu->close();

	m_pSbieModel->Clear();
	Refresh();

	UpdateMoveMenu();

	SaveBoxGrouping();

	RestoreBoxSelectionLater(FocusBoxes);
	RestoreNameSelectionLater(FocusNames);
}

void CSbieView::OnMoveTo(const QString& Group)
{
	foreach(const QString& Name, GetSelectedGroups(true))
	{
		if (Name == Group || IsParentOf(Name, Group)) {
			QMessageBox("Sandboxie-Plus", tr("A group can not be its own parent."), QMessageBox::Critical, QMessageBox::Ok, QMessageBox::NoButton, QMessageBox::NoButton, this).exec();
			continue;
		}

		MoveItem(Name, Group);
	}
}

void CSbieView::SetCustomOrder()
{
	m_pSortProxy->sort(0, Qt::AscendingOrder);
	m_pSortProxy->setSortRole(Qt::InitialSortOrderRole);
	m_pSbieTree->header()->setSortIndicatorShown(false);
}

bool CSbieView::MoveItem(const QString& Name, const QString& To, int pos)
{
	QString From;

	// remove from old
	for (auto I = m_Groups.begin(); I != m_Groups.end(); ++I) {
		for (int i = 0; i < I.value().count(); i++) {
			if (I.value().at(i) == Name) {
				I.value().removeAt(i);
				From = I.key();
				if(From == To && i < pos)
					pos--;
				break;
			}
		}
	}

	// add to new
	// pos comes from the drop location, it can be past the end of the group (e.g. stale after the
	// removal above or counted against the view rather than m_Groups), QList::insert does not check
	if (pos < 0 || pos > m_Groups[To].size())
		m_Groups[To].append(Name);
	else
		m_Groups[To].insert(pos, Name);

	return From != To;
}

QString CSbieView::AddNewBox(bool bAlowTemp)
{
	QString BoxName = CNewBoxWizard::CreateNewBox(bAlowTemp, this);

	if (!BoxName.isEmpty()) {
		theAPI->ReloadBoxes();
		Refresh();
		// Two things prevent a direct SelectBox() call from working here:
		//
		// 1. The proxy model (QSortFilterProxyModel with dynamicSortFilter=true) reacts to
		//    layoutChanged from the source model by resetting itself via beginResetModel/
		//    endResetModel. The view's QAbstractItemView::reset() is called synchronously,
		//    which in turn calls scheduleDelayedItemsLayout() � a 0 ms QBasicTimer that
		//    recomputes the layout and scrolls back to the top.
		//    Qt docs explicitly state: "the ordering between zero timers and other sources
		//    of events is unspecified", so a singleShot(0) for SelectBox races with this
		//    0 ms layout-reset timer and can lose.
		//
		// 2. Refresh() already queues a singleShot(10 ms) to expand newly-added items.
		//    Expanding items recomputes the row layout and shifts the scroll position,
		//    undoing any scrollTo() that ran before it.
		//
		// Solution: use a > 10 ms real timer so that:
		//   � the layout-reset (0 ms timer) has already fired and scrolled to top,
		//   � the singleShot(10 ms) expansion inside Refresh() has already fired,
		//   � SelectBox() runs last and wins.
		QTimer::singleShot(50, this, [this, BoxName]() {
			SelectBox(BoxName);
		});
	}
	return BoxName;
}

void CSbieView::AddNewBoxAction()
{
	OnGroupAction(m_pNewBox);
}

QString CSbieView::AddNewGroup()
{
	QString Name = QInputDialog::getText(this, "Sandboxie-Plus", tr("Please enter a new group name"), QLineEdit::Normal);
	if (Name.isEmpty() || m_Groups.contains(Name))
		return "";
	if (!TestNameAndWarn(Name))
		return "";

	m_Groups[Name] = QStringList();
	m_Groups[""].append(Name);

	UpdateMoveMenu();

	SaveBoxGrouping();

	return Name;
}

void CSbieView::AddNewGroupAction()
{
	OnGroupAction(m_pAddGroupe);
}

void CSbieView::ImportBoxesAction()
{
	OnGroupAction(m_pImportBox);
}

bool CSbieView::TestNameAndWarn(const QString& Name)
{
	if (Name.contains(QRegularExpression("[,()\r\n\t]")))
	{
		QMessageBox::critical(this, "Sandboxie-Plus", tr("The Sandbox name and Box Group name cannot use the ',()' symbol or control characters."));
		return false;
	}

	if (m_Groups.contains(Name)) {
		QMessageBox::critical(this, "Sandboxie-Plus", tr("This name is already used for a Box Group."));
		return false;
	}

	if (!theAPI->GetBoxByName(QString(Name).replace(" ", "_")).isNull()) {
		QMessageBox::critical(this, "Sandboxie-Plus", tr("This name is already used for a Sandbox."));
		return false;
	}

	return true;
}

void CSbieView::OnSandBoxAction()
{
	OnSandBoxAction(qobject_cast<QAction*>(sender()), m_CurSandBoxes);
}

void CSbieView::OnSandBoxAction(QAction* pAction)
{
	OnSandBoxAction(pAction, m_CurSandBoxes);
}

void CSbieView::OnSandBoxAction(QAction* Action, const QList<CSandBoxPtr>& SandBoxes)
{
#ifdef PRODUCT_WINEBOXIE
	// The box Default is Wine's own ~/.wine: neither removed (its entry would come back) nor renamed.
	if ((Action == m_pMenuRemove || Action == m_pMenuRename) && theAPI->GetTarget() == CBoxAPI::eTargetWine) {
		QList<CSandBoxPtr> Others;
		foreach(const CSandBoxPtr& pBox, SandBoxes) {
			if (!CWineAPI::IsDefaultPrefixBox(pBox->GetName()))
				Others.append(pBox);
		}
		if (Others.count() != SandBoxes.count()) {
			if (Others.isEmpty()) {
				QMessageBox::information(this, "Wineboxie", tr("The box Default is Wine's own default prefix, ~/.wine, and is always there: it cannot be removed or renamed."));
				return;
			}
			OnSandBoxAction(Action, Others);
			return;
		}
	}
#endif
	auto RenderSandboxNameList_ = [&,this](const QList<CSandBoxPtr>& SandBoxes, int max_displayed = 10) -> QString
	{
		QString name_list = "";
		for (int i = 0; i < SandBoxes.count() && i < max_displayed; i++)
		{
			if (i != 0) name_list.append("<br />");
			name_list.append(QString::fromWCharArray(L"\u2022 ")); // Unicode bullet
			name_list.append("<b>" + SandBoxes[i].objectCast<CSandBoxPlus>()->GetDisplayName() + "</b>");
		}
		if (SandBoxes.count() > max_displayed) 
		{
			name_list.append(tr("<br />"));
			name_list.append(QString::fromWCharArray(L"\u2022 ")); // Unicode bullet
			name_list.append(tr("... and %1 more").arg(SandBoxes.count() - max_displayed));
		}
			
		return name_list;
	};

	QList<SB_STATUS> Results;

	if (SandBoxes.isEmpty())
		return;
	if (Action == m_pStopAsync)
	{
		foreach(const CSandBoxPtr& pBox, SandBoxes)
		{
			auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
			pBoxEx->OnCancelAsync();
		}
	}
	else if (Action == m_pMenuRunAny)
	{
		/*QString Command = ShowRunDialog(SandBoxes.first()->GetName());
		if(!Command.isEmpty())
			SandBoxes.first()->RunCommand(Command);*/

		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "run_dialog"));
	}
	else if (Action == m_pMenuRunBrowser)
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "default_browser"));
	else if (Action == m_pMenuRunMailer)
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "mail_agent"));
	else if (Action == m_pMenuRunExplorer)
	{
		if (theConf->GetInt("Options/ViewMode", 1) != 1 && theConf->GetBool("Options/BoxedExplorerInfo", true))
		{
			bool State = false;
			CCheckableMessageBox::question(this, "Sandboxie-Plus",
				theAPI->GetSbieMsgStr(0x00000DCDL, theGUI->m_LanguageId) // MSG_3533
				, tr("Don't show this message again."), &State, QDialogButtonBox::Ok, QDialogButtonBox::Ok, QMessageBox::Information);

			if (State)
				theConf->SetValue("Options/BoxedExplorerInfo", false);
		}

#ifdef _WIN32
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "explorer.exe /e,::{20D04FE0-3AEA-1069-A2D8-08002B30309D}"));
#else
		// Wine's explorer does not know the shell's name for "This PC" and ends at once when given it
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "explorer.exe"));
#endif
	}
	else if (Action == m_pMenuRunRegEdit)
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "regedit.exe"));
#ifdef PRODUCT_WINEBOXIE
	else if (Action == m_pMenuRunWineCfg && Action)
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "winecfg.exe"));
	else if (Action == m_pMenuRunTaskMgr && Action)
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "taskmgr.exe"));
	else if (Action == m_pMenuRunControl && Action)
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "control.exe"));
	else if (Action == m_pMenuRunReboot && Action)
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "wineboot.exe -r"));
#endif
	else if (Action == m_pMenuRunAppWiz)
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "\"C:\\WINDOWS\\System32\\control.exe\" \"C:\\Windows\\System32\\appwiz.cpl\""));
	else if (Action == m_pMenuAutoRun)
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "auto_run"));
	else if (Action == m_pMenuRunCmd)
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "cmd.exe"));
	else if (Action == m_pMenuRunCmdAdmin)
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "cmd.exe", CBoxAPI::eStartElevated));
#ifdef _WIN64
	else if (Action == m_pMenuRunCmd32)
		Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "C:\\WINDOWS\\SysWOW64\\cmd.exe"));
#endif
	else if (Action == m_pMenuPresetsShowUAC)
	{
		SandBoxes.first()->SetBoolSafe("DropAdminRights", false);
		SandBoxes.first()->SetBoolSafe("FakeAdminRights", false);
	}
	else if (Action == m_pMenuPresetsNoAdmin)
	{
		SandBoxes.first()->SetBoolSafe("DropAdminRights", true);
		SandBoxes.first()->SetBoolSafe("FakeAdminRights", false);
	}
	else if (Action == m_pMenuPresetsFakeAdmin)
	{
		SandBoxes.first()->SetBoolSafe("DropAdminRights", true);
		SandBoxes.first()->SetBoolSafe("FakeAdminRights", true);
	}
	else if (Action == m_pMenuPresetsINet)
		SandBoxes.first().objectCast<CSandBoxPlus>()->SetINetBlock(m_pMenuPresetsINet->isChecked());
	else if (Action == m_pMenuPresetsShares)
		SandBoxes.first().objectCast<CSandBoxPlus>()->SetAllowShares(m_pMenuPresetsShares->isChecked());
	else if (Action == m_pMenuPresetsRecovery)
		m_pMenuPresetsRecovery->setChecked(SandBoxes.first()->SetBoolSafe("AutoRecover", m_pMenuPresetsRecovery->isChecked()));
	else if (Action == m_pMenuPresetsForce)
		m_pMenuPresetsForce->setChecked(SandBoxes.first()->SetBoolSafe("DisableForceRules", m_pMenuPresetsForce->isChecked()));
	else if (Action == m_pMenuPresetsBreakout)
		m_pMenuPresetsBreakout->setChecked(SandBoxes.first()->SetBoolSafe("DisableBreakoutRules", m_pMenuPresetsBreakout->isChecked()));
	else if (Action == m_pMenuOptions)
		ShowOptions(SandBoxes.first());
	else if (Action == m_pMenuBrowse)
		ShowBrowse(SandBoxes.first());
	else if (Action == m_pMenuBrowseNT)
	{
#ifdef _WIN32
		CNtObjectBrowserWindow* pBrowserWindow = new CNtObjectBrowserWindow(SandBoxes.first());
		connect(theGUI, SIGNAL(Closed()), pBrowserWindow, SLOT(close()));
		CSandMan::SafeShow(pBrowserWindow);
#endif
	}
	else if (Action == m_pMenuRefresh)
	{
		foreach(const CSandBoxPtr& pBox, SandBoxes)
		{
			pBox.objectCast<CSandBoxPlus>()->UpdateSize();
			if (theConf->GetBool("Options/ScanStartMenu", true))
				pBox.objectCast<CSandBoxPlus>()->ScanStartMenu();
		}	
	}
#ifdef PRODUCT_WINEBOXIE
	else if (Action == m_pMenuShowLog && m_pMenuShowLog)
	{
		// the box's log, in a window of ours
		CBoxLogWindow::ShowFor(SandBoxes.first()->GetName(), theGUI);
	}
#endif
	else if (Action == m_pMenuExplore)
	{
		if (SandBoxes.first()->IsEmpty()) {
			QMessageBox("Sandboxie-Plus", tr("This Sandbox is empty."), QMessageBox::Information, QMessageBox::Ok, QMessageBox::NoButton, QMessageBox::NoButton, this).exec();
			return;
		}

		if (theConf->GetInt("Options/ViewMode", 1) != 1 && theConf->GetBool("Options/ExplorerInfo", true))
		{
			bool State = false;
			CCheckableMessageBox::question(this, "Sandboxie-Plus",
				theAPI->GetSbieMsgStr(0x00000DCEL, theGUI->m_LanguageId) // MSG_3534
				, tr("Don't show this message again."), &State, QDialogButtonBox::Ok, QDialogButtonBox::Ok, QMessageBox::Information);

			if (State)
				theConf->SetValue("Options/ExplorerInfo", false);
		}

#ifdef _WIN32
		::ShellExecuteW(NULL, NULL, SandBoxes.first()->GetFileRoot().toStdWString().c_str(), NULL, NULL, SW_SHOWNORMAL);
#else
		QDesktopServices::openUrl(QUrl::fromLocalFile(SandBoxes.first()->GetFileRoot()));
#endif
	}
	else if (Action == m_pMenuRegEdit)
	{
		if (SandBoxes.first()->IsEmpty()) {
			QMessageBox("Sandboxie-Plus", tr("This Sandbox is empty."), QMessageBox::Information, QMessageBox::Ok, QMessageBox::NoButton, QMessageBox::NoButton, this).exec();
			return;
		}

 		if (theConf->GetInt("Options/WarnOpenRegistry", -1) == -1)
		{
			bool State = false;
			if (CCheckableMessageBox::question(this, "Sandboxie-Plus", tr("WARNING: The opened registry editor is not sandboxed, please be careful and only do changes to the preselected sandbox locations.")
			  , tr("Don't show this warning in future"), &State, QDialogButtonBox::Ok | QDialogButtonBox::Cancel, QDialogButtonBox::Yes, QMessageBox::Information) != QDialogButtonBox::Ok)
				return;

			if (State)
				theConf->SetValue("Options/WarnOpenRegistry", 1);
		}

		std::wstring path = QCoreApplication::applicationFilePath().toStdWString();

		QStringList RegRoot = SandBoxes.first()->GetRegRoot().split("\\");
		while (RegRoot.first().isEmpty())
			RegRoot.removeFirst();
		RegRoot[0] = QString("Computer");
		if(RegRoot[1] == "USER")
			RegRoot[1] = QString("HKEY_USERS");
		else if(RegRoot[1] == "MACHINE")
			RegRoot[1] = QString("HKEY_LOCAL_MACHINE");
		std::wstring params = L"/OpenReg \"" + RegRoot.join("\\").toStdWString() + L"\"";
		if (SandBoxes.first()->GetActiveProcessCount() == 0)
			params += L" \"" + theAPI->GetStartPath().toStdWString() + L" /box:" + SandBoxes.first()->GetName().toStdWString() + L" mount_hive\"";

#ifdef _WIN32 // not offered elsewhere, see where the entry is made
		SHELLEXECUTEINFOW shex;
		memset(&shex, 0, sizeof(shex));
		shex.cbSize = sizeof(shex);
		shex.fMask = SEE_MASK_FLAG_NO_UI;
		shex.hwnd = NULL;
		shex.lpFile = path.c_str();
		shex.lpParameters = params.c_str();
		shex.nShow = SW_SHOWNORMAL;
		shex.lpVerb = L"runas";

		ShellExecuteExW(&shex);
#endif
	}
	else if (Action == m_pMenuSnapshots)
	{
		ShowSnapshots(SandBoxes.first());
	}
	else if (Action == m_pMenuDuplicate || Action == m_pMenuDuplicateEx)
	{
		CSandBoxPtr pSrcBox = theAPI->GetBoxByName(SandBoxes.first()->GetName());
		if (!pSrcBox) return;
		QString sourceGroup = FindParent(pSrcBox->GetName());
		QString sourceAlias = pSrcBox->GetText("BoxAlias");
		bool sourceAliasActive = !sourceAlias.isEmpty() && pSrcBox->GetText("BoxAliasDisabled").isEmpty();

		QString OldValue = pSrcBox->GetName().replace("_", " ");
		QString Value = QInputDialog::getText(this, "Sandboxie-Plus", tr("Please enter a new name for the duplicated Sandbox."), QLineEdit::Normal, tr("%1 Copy").arg(OldValue));
		if (Value.isEmpty() || Value == OldValue)
			return;
		
		QString Name = Value.replace(" ", "_");
		SB_STATUS Status = theAPI->CreateBox(Name, false);
		
		if (!Status.IsError())
		{
			QString Section; 
			Section = theAPI->SbieIniGetEx(pSrcBox->GetName(), "");
			Status = theAPI->SbieIniSet(Name, "", Section);
			theAPI->ReloadBoxes(true);
		}

		CSandBoxPtr pDestBox;
		if (!Status.IsError())
		{
			pDestBox = theAPI->GetBoxByName(Name);
			if(!pDestBox)
				Status = SB_ERR(SB_FailedCopyConf, QVariantList() << SandBoxes.first()->GetName() << tr("Not Created"));
			else {
				if (sourceAliasActive) {
					QString copiedAlias = tr("%1 Copy").arg(sourceAlias);
					pDestBox->SetText("BoxAlias", copiedAlias);
					pDestBox->DelValue("BoxAliasDisabled");
				}
				MoveItem(Name, sourceGroup);
				SaveBoxGrouping();
			}
		}

		if (Action == m_pMenuDuplicateEx && !Status.IsError())
		{
			auto pSrcBoxEx = pSrcBox.objectCast<CSandBoxPlus>();
			if (!pSrcBoxEx)
				Status = SB_ERR(SB_FailedCopyConf, QVariantList() << SandBoxes.first()->GetName() << tr("Not Created"));
			SB_PROGRESS Progress = pSrcBoxEx ? pSrcBoxEx->CopyBox(pDestBox->GetFileRoot()) : SB_PROGRESS(Status);

			if (Progress.GetStatus() == OP_ASYNC)
				Status = theGUI->AddAsyncOp(Progress.GetValue(), false, tr("Copying: %1").arg(Value));
			else
				Status = Progress;
		}

		if (!Status.IsError()) {
			Refresh();
			RestoreBoxSelectionLater(QStringList() << Name);
		}
		
		Results.append(Status);
	}
	else if (Action == m_pMenuExport)
	{
		ExportMultiBoxes(this, SandBoxes);
	}
	else if (Action == m_pMenuRename)
	{
		struct SRenameDraft
		{
			CSandBoxPtr Box;
			QString SavedName;
			QString SavedAlias;
			bool SavedAliasDisabled = false;
			QString Name;
			QString Alias;
			bool AliasDisabled = false;
			bool AliasPending = false;
			bool UseGuidName = false;
			QString ManualName;
		};
		auto ReadSavedAlias = [](SRenameDraft& Draft) {
			QString DisabledAlias = Draft.Box->GetText("BoxAliasDisabled");
			Draft.SavedAliasDisabled = !DisabledAlias.isEmpty();
			Draft.SavedAlias = Draft.SavedAliasDisabled ? DisabledAlias : Draft.Box->GetText("BoxAlias");
		};
		auto HasChanges = [](const SRenameDraft& Draft) {
			return Draft.AliasPending
				|| QString(Draft.Name).trimmed().replace(" ", "_").compare(Draft.SavedName, Qt::CaseInsensitive) != 0
				|| Draft.Alias.trimmed() != Draft.SavedAlias.trimmed()
				|| (Draft.AliasDisabled && !Draft.Alias.trimmed().isEmpty())
					!= (Draft.SavedAliasDisabled && !Draft.SavedAlias.trimmed().isEmpty());
		};
		QList<SRenameDraft> Drafts;
		for (const CSandBoxPtr& pBox : SandBoxes) {
			SRenameDraft Draft;
			Draft.Box = pBox;
			Draft.SavedName = pBox->GetName();
			ReadSavedAlias(Draft);
			Draft.Name = QString(Draft.SavedName).replace("_", " ");
			Draft.ManualName = Draft.Name;
			Draft.Alias = Draft.SavedAlias;
			Draft.AliasDisabled = Draft.SavedAliasDisabled;
			Drafts.append(Draft);
		}

		auto CheckStatus = [&](const SB_STATUS& Status) {
			if (!Status.IsError())
				return true;
			theGUI->CheckResults(QList<SB_STATUS>() << Status, this);
			return false;
		};
		auto CheckTarget = [&](const SRenameDraft& Draft) {
			QString Reason;
			if (!theAPI->IsConnected()
				|| Draft.Box->GetName().compare(Draft.SavedName, Qt::CaseInsensitive) != 0
				|| theAPI->GetBoxByName(Draft.SavedName) != Draft.Box) {
				Reason = tr("Sandbox %1 was removed or changed while this dialog was open. "
					"Close the dialog and select the sandbox again.").arg(Draft.SavedName);
			} else {
				auto pBoxEx = Draft.Box.objectCast<CSandBoxPlus>();
				if (!pBoxEx)
					Reason = tr("Sandbox %1 cannot be edited by this dialog.").arg(Draft.SavedName);
				else if (!Draft.Box->IsEnabled())
					Reason = tr("Sandbox %1 is disabled.").arg(Draft.SavedName);
				else if (pBoxEx->IsBoxBusy(false))
					Reason = tr("Sandbox %1 has an active or queued operation. "
						"Wait for it to finish before saving.").arg(Draft.SavedName);
			}
			if (!Reason.isEmpty()) {
				QMessageBox::warning(this, "Sandboxie-Plus", Reason + "\n\n"
					+ tr("Changes already saved are kept. Unsaved edits remain as drafts."));
				return false;
			}
			return true;
		};
		auto ValidateDraft = [&](const SRenameDraft& Draft) {
			if (!CheckTarget(Draft))
				return false;
			QString NewName = QString(Draft.Name).trimmed().replace(" ", "_");
			if (NewName.compare(Draft.SavedName, Qt::CaseInsensitive) != 0) {
				auto pBoxEx = Draft.Box.objectCast<CSandBoxPlus>();
				if (!pBoxEx->GetMountRoot().isEmpty()) {
					QMessageBox::warning(this, "Sandboxie-Plus",
						tr("Unmount sandbox %1 before renaming it.").arg(Draft.SavedName));
					return false;
				}
				return TestNameAndWarn(Draft.Name) && CheckStatus(CBoxAPI::ValidateName(NewName));
			}
			return true;
		};
		auto SaveDraft = [&](SRenameDraft& Draft) {
			if (!ValidateDraft(Draft))
				return false;
			QString NewName = QString(Draft.Name).trimmed().replace(" ", "_");
			if (NewName.compare(Draft.SavedName, Qt::CaseInsensitive) != 0) {
				QString OldName = Draft.SavedName;
				if (!CheckStatus(Draft.Box->RenameBox(NewName)))
					return false;
				Draft.SavedName = Draft.Box->GetName();
				RenameItem(OldName, Draft.SavedName);
				if (CSandMan::GetDefaultBox().compare(OldName, Qt::CaseInsensitive) == 0)
					theAPI->GetGlobalSettings()->SetText("DefaultBox", Draft.SavedName);
				Refresh();
				RestoreBoxSelectionLater(QStringList() << Draft.SavedName);
				SaveBoxGrouping();
			}
			QString Alias = Draft.Alias.trimmed();
			bool AliasDisabled = Draft.AliasDisabled && !Alias.isEmpty();
			if (Draft.AliasPending || Alias != Draft.SavedAlias.trimmed()
				|| AliasDisabled != (Draft.SavedAliasDisabled && !Draft.SavedAlias.trimmed().isEmpty())) {
				if (!CheckTarget(Draft))
					return false;
				Draft.AliasPending = true;
				SB_STATUS Status;
				if (Alias.isEmpty()) {
					Status = Draft.Box->DelValue("BoxAlias");
					if (!Status.IsError())
						Status = Draft.Box->DelValue("BoxAliasDisabled");
				} else {
					Status = Draft.Box->SetText(AliasDisabled ? "BoxAliasDisabled" : "BoxAlias", Alias);
					if (!Status.IsError())
						Status = Draft.Box->DelValue(AliasDisabled ? "BoxAlias" : "BoxAliasDisabled");
				}
				ReadSavedAlias(Draft);
				Draft.Box->UpdateDetails();
				if (!CheckStatus(Status))
					return false;
				Draft.AliasPending = false;
				Refresh();
				RestoreBoxSelectionLater(QStringList() << Draft.SavedName);
			}
			Draft.Name = QString(Draft.SavedName).replace("_", " ");
			Draft.Alias = Draft.SavedAlias;
			Draft.AliasDisabled = Draft.SavedAliasDisabled;
			return true;
		};

		int i = 0;
		while (i < Drafts.count()) {
			SRenameDraft& Draft = Drafts[i];
			bool PendingDrafts = Draft.AliasPending;
			for (int j = 0; j < Drafts.count(); ++j) {
				if (j != i && HasChanges(Drafts[j]))
					PendingDrafts = true;
			}
			CRenameSandboxDialog dlg(QString(Draft.SavedName).replace("_", " "), Draft.SavedAlias,
				Draft.SavedAliasDisabled, !Draft.SavedAlias.isEmpty(), this, i, Drafts.count(), PendingDrafts);
			dlg.SetDraft(Draft.Name, Draft.Alias, Draft.AliasDisabled, Draft.UseGuidName, Draft.ManualName);
			int Result = theGUI->SafeExec(&dlg);
			if (Result == QDialog::Rejected)
				return;
			Draft.Name = dlg.GetBoxName();
			Draft.Alias = dlg.GetAlias();
			Draft.AliasDisabled = dlg.IsAliasDisabled();
			Draft.UseGuidName = dlg.IsGuidName();
			Draft.ManualName = dlg.GetManualName();
			if (Result == CRenameSandboxDialog::ePrevious) {
				if (i > 0)
					--i;
				continue;
			}
			if (Result == CRenameSandboxDialog::eNext) {
				if (i + 1 < Drafts.count())
					++i;
				continue;
			}
			if (Result != QDialog::Accepted)
				return;

			QList<int> ToSave;
			for (int j = 0; j < Drafts.count(); ++j) {
				if ((j == i || i + 1 == Drafts.count()) && HasChanges(Drafts[j]))
					ToSave.append(j);
			}
			if (!ToSave.isEmpty() && !CheckStatus(theAPI->ReloadBoxes()))
				continue;
			bool Ready = true;
			QSet<QString> NewNames;
			for (int j : ToSave) {
				const SRenameDraft& Pending = Drafts[j];
				QString NewName = QString(Pending.Name).trimmed().replace(" ", "_");
				if (!ValidateDraft(Pending)) {
					i = j;
					Ready = false;
					break;
				}
				if (NewNames.contains(NewName.toLower())) {
					QMessageBox::warning(this, "Sandboxie-Plus",
						tr("More than one draft uses the sandbox name %1. Choose different names.").arg(NewName));
					i = j;
					Ready = false;
					break;
				}
				NewNames.insert(NewName.toLower());
			}
			if (!Ready)
				continue;
			for (int j : ToSave) {
				if (!SaveDraft(Drafts[j])) {
					i = j;
					Ready = false;
					break;
				}
			}
			if (!Ready)
				continue;
			++i;
		}
	}
	else if (Action == m_pMenuMount)
	{
		Results.append(theGUI->ImBoxMount(SandBoxes.first()));
	}
	else if (Action == m_pMenuUnmount)
	{
		foreach(const CSandBoxPtr& pBox, SandBoxes) {
			auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
			pBoxEx->TerminateAll();
#ifdef _WIN32
			Results.append(pBox->ImBoxUnmount());
#endif
		}
	}
	else if (Action == m_pMenuRecover)
	{
		theGUI->ShowRecovery(SandBoxes.first());
	}
	else if (Action == m_pMenuRemove)
	{
		QString message = tr("Do you really want to remove the following sandbox(es)?<br /><br />%1<br /><br />Warning: The box content will also be deleted!")
			.arg(RenderSandboxNameList_(SandBoxes));
		bool bDeletePrefix = false;
#ifdef _WIN32
		if (QMessageBox("Sandboxie-Plus", message, QMessageBox::Warning, QMessageBox::Yes, QMessageBox::No | QMessageBox::Default | QMessageBox::Escape, QMessageBox::NoButton, this).exec() != QMessageBox::Yes)
			return;
#elif defined(PRODUCT_WINEBOXIE)
		// The box's content goes; its Wine prefix - the programs installed in
		// it, and their data - only when asked for: it may well be one that
		// was there before this program and is used without it.
		message = tr("Do you really want to remove the following box(es)?<br /><br />%1<br /><br />The files their programs wrote to your home folder will be deleted as well.")
			.arg(RenderSandboxNameList_(SandBoxes));
		if (CCheckableMessageBox::question(this, "Wineboxie", message
			, tr("Also delete the Wine prefix with all programs installed in it"), &bDeletePrefix, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::No, QMessageBox::Warning) != QDialogButtonBox::Yes)
			return;
#endif

		bool bChanged = false;
		foreach(const CSandBoxPtr& pBox, SandBoxes)
		{
			auto pBoxPlus = pBox.objectCast<CSandBoxPlus>();
#ifdef _WIN32
			if (pBoxPlus->UseImageFile() && !pBoxPlus->GetMountRoot().isEmpty())
				pBoxPlus->ImBoxUnmount();
#endif

			SB_STATUS Status = SB_OK;

			if (!pBox->GetBool("IsShadow")) {
				if (pBox->GetBool("NeverRemove", false))
					Status = SB_ERR(SB_DeleteProtect);
				else {
					Status = theGUI->DeleteBoxContent(pBox, CSandMan::eForDelete);
					if (Status.GetMsgCode() == SB_Canceled)
						break;
				}
			}

#ifdef PRODUCT_WINEBOXIE
			if (!Status.IsError() && bDeletePrefix && QFileInfo::exists(pBox->GetFileRoot()))
				Status = theAPI->BoxCleanBoxFolders(pBox.data(), QStringList(pBox->GetFileRoot()));
#endif

#ifdef PRODUCT_WINEBOXIE
			// the prefix is kept: as it was before it was a box, without our files in it
			if (!Status.IsError() && !bDeletePrefix)
				theAPI->RemoveBoxTraces(pBox->GetName());
#endif

			QString Name = pBox->GetName();
			if (!Status.IsError())
				Status = pBox->RemoveBox();

			if (!Status.IsError()) {
				theConf->DelValue("SizeCache/" + Name);
				m_BoxExpandState.remove("b|" + Name);
				if (theConf->GetInt("Options/BoxGroupHandling", 0) == 0)
					SaveBoxExpandState();
				for (auto I = m_Groups.begin(); I != m_Groups.end(); ++I)
				{
					if (I.value().removeOne(Name)) {
						bChanged = true;
						break;
					}
				}
			}

			Results.append(Status);
		}

		if(bChanged)
			SaveBoxGrouping();
	}
	else if (Action == m_pMenuCleanUp)
	{
		bool DeleteSnapshots = false;

		if (SandBoxes.count() == 1)
		{
			if (SandBoxes.first()->IsEmpty()
#ifndef _WIN32
				&& !SandBoxes.first()->HasSnapshots() // its prefix can still go back to a snapshot
#endif
				) {
				QMessageBox("Sandboxie-Plus", tr("This Sandbox is already empty."), QMessageBox::Information, QMessageBox::Ok, QMessageBox::NoButton, QMessageBox::NoButton, this).exec();
				return;
			}

			if (theConf->GetBool("Options/ShowRecovery", false))
			{
				// Use recovery dialog in place of the confirmation messagebox for box clean up
				if(!theGUI->OpenRecovery(SandBoxes.first(), DeleteSnapshots))
					return;
			}
			else
			{
				QString message = tr("Do you want to delete the content of the following sandbox?<br /><br />%1")
					.arg(RenderSandboxNameList_(SandBoxes));
#ifdef PRODUCT_WINEBOXIE
				message += tr("<br /><br />This deletes the files its programs wrote to your home folder. The Wine prefix with the installed programs is kept.");
#endif
				
#ifdef PRODUCT_WINEBOXIE
				if (SandBoxes.first()->HasSnapshots()) {
					// here the box stands for "and the prefix back to its snapshot"
					if (CCheckableMessageBox::question(this, "Wineboxie", message
						, tr("Also take the Wine prefix back to the snapshot it is on: what was installed or changed in it since is lost"), &DeleteSnapshots, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::Yes) != QDialogButtonBox::Yes)
						return;
				} else
#endif
				if (SandBoxes.first()->HasSnapshots()) {
					if (CCheckableMessageBox::question(this, "Sandboxie-Plus", message
						, tr("Also delete all Snapshots"), &DeleteSnapshots, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::Yes) != QDialogButtonBox::Yes)
						return;
				} else {
					if (QMessageBox::question(this, "Sandboxie-Plus", message , QMessageBox::Yes, QMessageBox::No) != QMessageBox::Yes)
						return;
				}
			}
		}
		else
		{
			QString message = tr("Do you really want to delete the content of the following sandboxes?<br /><br />%1")
					.arg(RenderSandboxNameList_(SandBoxes));

			bool HashSnapshots = false;
			foreach(const CSandBoxPtr& pBox, SandBoxes) {
				if (pBox->HasSnapshots()) {
					HashSnapshots = true;
					break;
				}
			}

#ifndef _WIN32
			HashSnapshots = false; // several at once: the home folder's layers only
#endif
			if (HashSnapshots) {
				if (CCheckableMessageBox::question(this, "Sandboxie-Plus", message
					, tr("Also delete all Snapshots"), &DeleteSnapshots, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::Yes) != QDialogButtonBox::Yes)
					return;
			} else {
				if (QMessageBox::question(this, "Sandboxie-Plus", message , QMessageBox::Yes, QMessageBox::No) != QMessageBox::Yes)
					return;
			}
		}

		foreach(const CSandBoxPtr& pBox, SandBoxes)
		{
			SB_STATUS Status = theGUI->DeleteBoxContent(pBox, CSandMan::eCleanUp, DeleteSnapshots);
			if (Status.GetMsgCode() == SB_Canceled)
				break;
			Results.append(Status);
		}	
	}
	else if (Action == m_pMenuEmptyBox)
	{
 		if (theConf->GetInt("Options/WarnTerminate", -1) == -1)
		{
			bool State = false;
			if(CCheckableMessageBox::question(this, "Sandboxie-Plus",  tr("Do you want to terminate all processes in the selected sandbox(es)?")
				, tr("Terminate without asking"), &State, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::Yes) != QDialogButtonBox::Yes)
				return;

			if (State)
				theConf->SetValue("Options/WarnTerminate", 1);
		}

#ifdef PRODUCT_WINEBOXIE
		// Wine sets a prefix up with the box's first program; ended in the middle, the prefix is
		// left unfinished. Asked always, also where ending is not asked about: this costs something.
		if (!CSandMan::ConfirmEndDuringSetup(SandBoxes, this))
			return;
#endif

		foreach(const CSandBoxPtr& pBox, SandBoxes)
			Results.append(pBox->TerminateAll());
	}
	else if (Action == m_pMenuSwitchDesk)
	{
		Results.append(SandBoxes.first()->SwitchToDesktop());
	}
#ifdef SANDBOXIE_DESKTOP
	else if (Action == m_pMenuViewDesk)
	{
		if (theConf->GetBool("Options/WarnDesktop", true)) {
            bool State = false;
            CCheckableMessageBox::question(this, "Sandboxie-Plus",
                tr("Capturing an inactive desktop is highly experimental. Certain features may not function properly, and some windows might fail to render. If you encounter issues, you can always switch to that desktop.")
                , tr("Don't show this message again."), &State, QDialogButtonBox::Ok, QDialogButtonBox::Ok, QMessageBox::Information);

            if (State)
                theConf->SetValue("Options/WarnDesktop", false);
        }

		extern void OpenDesktopViewer(const CSandBoxPtr& pBox);
		OpenDesktopViewer(SandBoxes.first());
	}
	else if (Action == m_pMenuSeamlessDesk)
	{
		// toggle the SeamlessDesktop flag live and start/stop proxying immediately
		CSandBoxPtr pBox = SandBoxes.first();
		bool enable = m_pMenuSeamlessDesk->isChecked();
		pBox->SetBool("SeamlessDesktop", enable);
		extern void SetSeamlessDesktop(const QString& BoxName, bool enabled);
		SetSeamlessDesktop(pBox->GetName(), enable);
	}
#endif
	else if (Action == m_pMenuMkLink)
	{
 		if (theConf->GetInt("Options/InfoMkLink", -1) == -1)
		{
			bool State = false;
			CCheckableMessageBox::question(this, "Sandboxie-Plus",
#ifndef _WIN32
				tr("Choose a program of the box next: one from its start menu, or any other in it. A shortcut to it is then made on your desktop or in your applications menu; started from there, the program runs in this box.")
#else
				tr("The Sandboxie Start Menu will now be displayed. Select an application from the menu, and Sandboxie will create a new "
				"shortcut icon on your real desktop, which you can use to invoke the selected application under the supervision of Sandboxie.")
#endif
				
				, tr("Don't show this message again."), &State, QDialogButtonBox::Ok, QDialogButtonBox::Ok, QMessageBox::Information);
			if (State)
				theConf->SetValue("Options/InfoMkLink", 1);
		}

#ifdef _WIN32
		QString BoxName = SandBoxes.first()->GetName();
		QString LinkPath, IconPath, WorkDir;
		quint32 IconIndex;
		if (!CSbieUtils::GetStartMenuShortcut(theAPI, BoxName, LinkPath, IconPath, IconIndex, WorkDir))
			return;
		
		CreateShortcutEx(LinkPath, BoxName, "", IconPath, IconIndex, WorkDir);
#elif defined(PRODUCT_WINEBOXIE)
		// The box's own start menu and desktop to pick from, or any program.
		auto pBoxEx = SandBoxes.first().objectCast<CSandBoxPlus>();
		pBoxEx->ScanStartMenu();
		QList<CSandBoxPlus::SLink> Links;
		QStringList Names;
		foreach(const CSandBoxPlus::SLink& Link, pBoxEx->GetStartMenu()) {
			if (Link.Url)
				continue;
			Links.append(Link);
			Names.append(Link.Folder.isEmpty() ? Link.Name : Link.Folder + "/" + Link.Name);
		}
		QString Other = tr("Another program...");
		Names.append(Other);
		bool Ok = false;
		QString Picked = QInputDialog::getItem(this, "Wineboxie", tr("Create a shortcut to which program of box %1?").arg(pBoxEx->GetName()), Names, 0, false, &Ok);
		if (!Ok)
			return;
		if (Picked == Other) {
			QString Dir = QFileInfo(pBoxEx->GetFileRoot() + "/drive_c").isDir() ? pBoxEx->GetFileRoot() + "/drive_c" : QDir::homePath();
			QString Program = QFileDialog::getOpenFileName(this, tr("Select a program of box %1").arg(pBoxEx->GetName()), Dir, tr("Windows programs (*.exe *.msi *.bat *.cmd *.lnk *.EXE *.MSI);;All files (*)"));
			if (Program.isEmpty())
				return;
			CreateShortcutEx("\"" + Program + "\"", pBoxEx->GetName(), "", Program, 0, QFileInfo(Program).absolutePath());
		}
		else {
			const CSandBoxPlus::SLink& Link = Links.at(Names.indexOf(Picked));
			QString Command = (Link.Target.contains(' ') ? "\"" + Link.Target + "\"" : Link.Target) + (Link.Arguments.isEmpty() ? QString() : " " + Link.Arguments);
			CreateShortcutEx(Command, pBoxEx->GetName(), Link.Name, Link.Icon, Link.IconIndex, Link.WorkDir);
		}
#endif
	}
	else // custom run menu command
	{
		QString Command = Action->data().toString();
		QString WorkingDir = Action->property("WorkingDir").toString();
		if (Command.isEmpty())
			Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), "start_menu", CBoxAPI::eStartDefault, WorkingDir));
		else {
			auto pBoxEx = SandBoxes.first().objectCast<CSandBoxPlus>();
			Results.append(theGUI->RunStart(SandBoxes.first()->GetName(), pBoxEx->GetFullCommand(Command), CBoxAPI::eStartDefault, pBoxEx->GetFullCommand(WorkingDir)));
		}
	}

	theGUI->CheckResults(Results, this);
}

bool CSbieView::CreateShortcutEx(const QString& LinkPath, const QString& BoxName, QString LinkName, const QString &IconPath, int IconIndex, const QString &WorkDir)
{
#ifdef _WIN32
	if (LinkName.isEmpty()) {
		int pos = LinkPath.lastIndexOf(L'\\');
		if (pos == -1)
			return false;
		if (pos == 2 && LinkPath.length() == 3)
			LinkName = QObject::tr("Drive %1").arg(LinkPath.left(1));
		else {
			LinkName = LinkPath.mid(pos + 1);
			pos = LinkName.indexOf(QRegularExpression("[" + QRegularExpression::escape("\":;,*?.") + "]"));
			if (pos != -1)
				LinkName = LinkName.left(pos);
		}
	}

	QString Path = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation).replace("/", "\\");
	//Path = QFileDialog::getExistingDirectory(this, tr("Select Directory to create Shortcut in"), Path).replace("/", "\\");
	//if (Path.isEmpty())
	//	return;

	if (Path.right(1) != "\\")
		Path.append("\\");
	Path += "[" + BoxName + "] " + LinkName;

	Path = QFileDialog::getSaveFileName(theGUI, tr("Create Shortcut to sandbox %1").arg(BoxName), Path, QString("Shortcut files (*.lnk)")).replace("/", "\\");
	if (Path.isEmpty())
		return false;

	QString StartExe = theAPI->GetSbiePath() + "\\SandMan.exe";
	return CSbieUtils::CreateShortcut(StartExe, Path, LinkName, BoxName, LinkPath, IconPath, IconIndex, WorkDir);
#elif defined(PRODUCT_WINEBOXIE)
	// LinkPath is the command to run: a program as Windows or this system
	// writes it, with or without arguments.
	if (LinkName.isEmpty()) {
		QString Program = QProcess::splitCommand(LinkPath).value(0);
		LinkName = Program.mid(qMax(Program.lastIndexOf('\\'), Program.lastIndexOf('/')) + 1);
		int Dot = LinkName.lastIndexOf('.');
		if (Dot > 0)
			LinkName = LinkName.left(Dot);
	}
	if (LinkName.isEmpty())
		return false;

	// On the desktop, in the applications menu, or wherever the user says.
	QMessageBox Where(QMessageBox::Question, "Wineboxie", tr("Where should the shortcut to \"%1\" in box %2 be created?").arg(LinkName).arg(BoxName), QMessageBox::NoButton, theGUI);
	QPushButton* pDesktop = Where.addButton(tr("Desktop"), QMessageBox::AcceptRole);
	QPushButton* pMenu = Where.addButton(tr("Applications menu"), QMessageBox::AcceptRole);
	QPushButton* pOther = Where.addButton(tr("Choose..."), QMessageBox::ActionRole);
	Where.addButton(QMessageBox::Cancel);
	Where.setDefaultButton(pDesktop);
	Where.exec();

	// the shortcut is named after the program with the box behind it
	QString FileName = QString(LinkName).replace('/', '_') + " [" + BoxName + "]";
	QString Path;
	if (Where.clickedButton() == pDesktop)
		Path = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation) + "/" + FileName + ".desktop";
	else if (Where.clickedButton() == pMenu) // a name without what a menu file may not have
		Path = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + "/wineboxie-" + BoxName + "-" + QString(LinkName).replace(QRegularExpression("[^A-Za-z0-9_.-]"), "_") + ".desktop";
	else if (Where.clickedButton() == pOther)
		Path = QFileDialog::getSaveFileName(theGUI, tr("Create Shortcut to sandbox %1").arg(BoxName),
			QStandardPaths::writableLocation(QStandardPaths::DesktopLocation) + "/" + FileName + ".desktop", tr("Desktop entries (*.desktop)"));
	if (Path.isEmpty())
		return false;

	// what a shortcut runs: the starter, which needs no user interface (it hands over to this program where it is open)
	QString Starter = QCoreApplication::applicationDirPath() + "/" MY_START_NAME;
	if (!QFileInfo(Starter).isExecutable())
		Starter = QCoreApplication::applicationFilePath();
	if (!CSbieUtils::CreateShortcut(Starter, Path, LinkName + " [" + BoxName + "]", BoxName, LinkPath, IconPath, IconIndex, WorkDir)) {
		QMessageBox::warning(theGUI, "Wineboxie", tr("The shortcut %1 could not be written.").arg(Path));
		return false;
	}
	return true;
#endif
}

void CSbieView::OnProcessAction()
{
	OnProcessAction(qobject_cast<QAction*>(sender()), m_CurProcesses);
}

void CSbieView::OnProcessAction(QAction* Action, const QList<CBoxedProcessPtr>& Processes)
{
	QList<SB_STATUS> Results;

	if (Action == m_pMenuTerminate || Action == m_pMenuBlackList)
	{
 		if (theConf->GetInt("Options/WarnTerminate", -1) == -1)
		{
			if (Processes.isEmpty())
				return;

			bool State = false;
			if(CCheckableMessageBox::question(this, "Sandboxie-Plus", tr("Do you want to terminate %1?").arg(Processes.count() == 1 ? Processes[0]->GetProcessName() : tr("the selected processes"))
				, tr("Terminate without asking"), &State, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::Yes) != QDialogButtonBox::Yes)
				return;

			if (State)
				theConf->SetValue("Options/WarnTerminate", 1);
		}
	}

	foreach(const CBoxedProcessPtr& pProcess, Processes)
	{
		if (Action == m_pMenuTerminate)
			Results.append(pProcess->Terminate());
		else if (Action == m_pMenuLinkTo)
		{
			QString BoxName = pProcess->GetBoxName();
			QString LinkName = pProcess->GetProcessName();
			QString LinkPath = pProcess->GetFileName();
			QString WorkingDir = pProcess->GetWorkingDir();
#ifndef _WIN32
			// the running program, as it was started
			QString Command = pProcess->GetCommandLine();
			if (Command.isEmpty())
				Command = LinkPath.contains(' ') ? "\"" + LinkPath + "\"" : LinkPath;
			else if (LinkPath.contains(' ') && Command.startsWith(LinkPath))
				Command = "\"" + LinkPath + "\"" + Command.mid(LinkPath.length());
			CreateShortcutEx(Command, BoxName, QFileInfo(QString(LinkName).replace('\\', '/')).completeBaseName(), LinkPath, 0, WorkingDir);
			return;
#endif

			QString Path = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation).replace("/", "\\");
			//Path = QFileDialog::getExistingDirectory(this, tr("Select Directory to create Shortcut in"), Path).replace("/", "\\");
			//if (Path.isEmpty())
			//	return;

			if (Path.right(1) != "\\")
				Path.append("\\");
			Path += "[" + BoxName + "] " + LinkName;

			Path = QFileDialog::getSaveFileName(this, tr("Create Shortcut to sandbox %1").arg(BoxName), Path, QString("Shortcut files (*.lnk)")).replace("/", "\\");
			if (Path.isEmpty())
				return;

			QString StartExe = theAPI->GetSbiePath() + "\\SandMan.exe";
			CSbieUtils::CreateShortcut(StartExe, Path, LinkName, BoxName, LinkPath, LinkPath, 0, WorkingDir);
		}
		else if (Action == m_pMenuPinToRun)
		{
			CSandBoxPlus* pBoxPlus = pProcess.objectCast<CSbieProcess>()->GetBox();
			if (m_pMenuPinToRun->isChecked())
			{
				QVariantMap Entry;
				Entry["Name"] = pProcess->GetProcessName();
				Entry["WorkingDir"] = pProcess->GetWorkingDir();
				Entry["Command"] = pBoxPlus->MakeBoxCommand(pProcess->GetFileName());
				pBoxPlus->AppendText("RunCommand", MakeRunEntry(Entry));
			}
			else if(!m_pMenuPinToRun->data().toString().isEmpty())
				pBoxPlus->DelValue("RunCommand", m_pMenuPinToRun->data().toString());
		}
		else if (Action == m_pMenuBlackList)
		{
			Results.append(pProcess->Terminate());
			pProcess.objectCast<CSbieProcess>()->BlockProgram();
		}
		else if (Action == m_pMenuAllowInternet)
		{
			if (!pProcess.objectCast<CSbieProcess>()->GetBox()->IsINetBlocked())
			{
				if (QMessageBox("Sandboxie-Plus", tr("This box does not have Internet restrictions in place, do you want to enable them?"), QMessageBox::Question, QMessageBox::Yes, QMessageBox::No | QMessageBox::Default | QMessageBox::Escape, QMessageBox::NoButton, this).exec() != QMessageBox::Yes)
					return;
				pProcess.objectCast<CSbieProcess>()->GetBox()->SetINetBlock(true);
			}
			pProcess.objectCast<CSbieProcess>()->SetInternetAccess(m_pMenuAllowInternet->isChecked());
		}
		else if (Action == m_pMenuMarkForced)
			pProcess.objectCast<CSbieProcess>()->SetForcedProgram(m_pMenuMarkForced->isChecked());
		else if (Action == m_pMenuMarkLinger)
			pProcess.objectCast<CSbieProcess>()->SetLingeringProgram(m_pMenuMarkLinger->isChecked());
		else if (Action == m_pMenuMarkLeader)
			pProcess.objectCast<CSbieProcess>()->SetLeaderProgram(m_pMenuMarkLeader->isChecked());
		else if (Action == m_pMenuSuspend)
			Results.append(pProcess->SetSuspended(true));
		else if (Action == m_pMenuResume)
			Results.append(pProcess->SetSuspended(false));
	}

	theGUI->CheckResults(Results, this);
}

void CSbieView::ShowOptions(const CSandBoxPtr& pBox)
{
	auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
	if (pBoxEx->m_pOptionsWnd == NULL) {
		pBoxEx->m_pOptionsWnd = new COptionsWindow(pBox, pBoxEx->GetDisplayName());
		connect(theGUI, SIGNAL(Closed()), pBoxEx->m_pOptionsWnd, SLOT(close()));
		connect(pBoxEx->m_pOptionsWnd, &COptionsWindow::Closed, [pBoxEx]() {
			pBoxEx->m_pOptionsWnd = NULL;
		});
		CSandMan::SafeShow(pBoxEx->m_pOptionsWnd);
	}
	else {
		pBoxEx->m_pOptionsWnd->setWindowState((pBoxEx->m_pOptionsWnd->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
#ifdef _WIN32
		SetForegroundWindow((HWND)pBoxEx->m_pOptionsWnd->winId());
#else
		pBoxEx->m_pOptionsWnd->activateWindow();
		pBoxEx->m_pOptionsWnd->raise();
#endif
	}
}

void CSbieView::ShowBrowse(const CSandBoxPtr& pBox)
{
	if (pBox->IsEmpty()) {
		QMessageBox("Sandboxie-Plus", tr("This Sandbox is empty."), QMessageBox::Information, QMessageBox::Ok, QMessageBox::NoButton, QMessageBox::NoButton, this).exec();
		return;
	}

	static QMap<void*, CFileBrowserWindow*> FileBrowserWindows;
	CFileBrowserWindow* pFileBrowserWindow = FileBrowserWindows.value(pBox.data());
	if (pFileBrowserWindow == NULL) {
		pFileBrowserWindow = new CFileBrowserWindow(pBox);
		connect(theGUI, SIGNAL(Closed()), pFileBrowserWindow, SLOT(close()));
		FileBrowserWindows.insert(pBox.data(), pFileBrowserWindow);
		connect(pFileBrowserWindow, &CFileBrowserWindow::Closed, [this, pBox]() {
			FileBrowserWindows.remove(pBox.data());
		});
		CSandMan::SafeShow(pFileBrowserWindow);
	}
	else {
		pFileBrowserWindow->setWindowState((pFileBrowserWindow->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
#ifdef _WIN32
		SetForegroundWindow((HWND)pFileBrowserWindow->winId());
#else
		pFileBrowserWindow->activateWindow();
		pFileBrowserWindow->raise();
#endif
	}
}

void CSbieView::OnDoubleClicked(const QModelIndex& index)
{
	if (!index.isValid()) {
		if (!theGUI->GetBoxDesktop().isEmpty() && theConf->GetBool("Options/QuickDesktopSwitch", true))
			theAPI->SwitchToDesktop("Default");
		return;
	}

	QModelIndex ModelIndex = m_pSortProxy->mapToSource(index);

	CBoxedProcessPtr pProcess = m_pSbieModel->GetProcess(ModelIndex);
	if (pProcess) {
		emit ProcessDblClicked(pProcess->GetProcessId());
		return;
	}

	CSandBoxPtr pBox = m_pSbieModel->GetSandBox(ModelIndex);

	if (index.column() == CSbieModel::ePath) {
		if (!pBox.isNull())
			OnSandBoxAction(m_pMenuExplore, QList<CSandBoxPtr>() << pBox);
		return;
	}

	//if (index.column() != CSbieModel::eName)
	//	return;

	OnDoubleClicked(pBox);
}

void CSbieView::OnDoubleClicked(const CSandBoxPtr &pBox)
{
	if (pBox.isNull())
		return;

	if ((QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier) != 0) {
		ShowOptions(pBox);
		return;
	}

	if (!pBox->GetDesktop().isEmpty() && theConf->GetBool("Options/QuickDesktopSwitch", true) && theGUI->GetBoxDesktop().compare(pBox->GetName(), Qt::CaseInsensitive) != 0) {
		pBox->SwitchToDesktop();
		return;
	}

	if (!pBox->IsEnabled())
	{
		if (QMessageBox("Sandboxie-Plus", tr("This sandbox is currently disabled or restricted to specific groups or users. Would you like to allow access for everyone?"), QMessageBox::Question, QMessageBox::Yes, QMessageBox::No | QMessageBox::Default | QMessageBox::Escape, QMessageBox::NoButton, this).exec() == QMessageBox::Yes)
			pBox->SetText("Enabled", "y");// Fix #3999
	}
	
	QString Action = pBox->GetText("DblClickAction");
	if (Action.compare("!browse", Qt::CaseInsensitive) == 0)
		ShowBrowse(pBox);
	else if (Action.compare("!recovery", Qt::CaseInsensitive) == 0)
		theGUI->ShowRecovery(pBox);
	else if (Action.compare("!run", Qt::CaseInsensitive) == 0)
		pBox->RunStart("run_dialog");
	else if (!Action.isEmpty() && Action.left(1) != "!")
	{
		if (Action.left(1) == "\\")
			Action.prepend(pBox->GetFileRoot());
		pBox->RunStart(Action);
	}
	else
		ShowOptions(pBox);
}

void CSbieView::OnClicked(const QModelIndex& index)
{
	emit BoxSelected();
}

void CSbieView::ProcessSelection(const QItemSelection& selected, const QItemSelection& deselected)
{
	if (selected.empty()) 
		return;

	QItemSelectionModel* selectionModel = m_pSbieTree->selectionModel();
	QItemSelection selection = selectionModel->selection();
	QItemSelection invalid;

	/*
	QModelIndex root_parent = m_pSbieTree->currentIndex().parent();
	while (root_parent.isValid() && root_parent.parent().isValid())
		root_parent = root_parent.parent();

	foreach(const QModelIndex& index, selection.indexes())
	{
		QModelIndex parent = index.parent();
		while (parent.isValid() && parent.parent().isValid())
			parent = parent.parent();

		if (parent != root_parent)
			invalid.select(index, index);
	}*/

	int Type = m_pSbieModel->GetType(m_pSortProxy->mapToSource(m_pSbieTree->currentIndex()));

	foreach(const QModelIndex& index, selection.indexes())
	{
		if (m_pSbieModel->GetType(m_pSortProxy->mapToSource(index)) != Type)
			invalid.select(index, index);
	}

	selectionModel->select(invalid, QItemSelectionModel::Deselect);
}

bool CSbieView::IsCurrentBoxOrGroup() const
{
	const auto type = m_pSbieModel->GetType(m_pSortProxy->mapToSource(m_pSbieTree->currentIndex()));
	return type == CSbieModel::eBox || type == CSbieModel::eGroup;
}

QList<CSandBoxPtr> CSbieView::GetSelectedBoxes()
{
	QList<CSandBoxPtr> List;
	foreach(const QModelIndex& Index, m_pSbieTree->selectedRows())
	{
		QModelIndex ModelIndex = m_pSortProxy->mapToSource(Index);
		CSandBoxPtr pBox = m_pSbieModel->GetSandBox(ModelIndex);
		if (!pBox)
			continue;
		List.append(pBox);
	}
	return  List;
}

QList<CBoxedProcessPtr> CSbieView::GetSelectedProcesses()
{
	QList<CBoxedProcessPtr> List;
	foreach(const QModelIndex& Index, m_pSbieTree->selectedRows())
	{
		QModelIndex ModelIndex = m_pSortProxy->mapToSource(Index);
		CBoxedProcessPtr pProcess = m_pSbieModel->GetProcess(ModelIndex);
		if (!pProcess)
			return QList < CBoxedProcessPtr>();
		List.append(pProcess);
	}
	return  List;
}

QMenu* CSbieView::GetMenuFolder(const QString& Folder, QMenu* pParent, QMap<QString, QMenu*>& Folders)
{
	QMenu* &pMenu = Folders[Folder];
	if (!pMenu)
	{
		QString Title;
		QStringList Names = Folder.split("/");
		StrPair Tmp = Split2(Folder, "/", true);
		if (!Tmp.second.isEmpty()) {
			pParent = GetMenuFolder(Tmp.first, pParent, Folders);
			Title = Tmp.second;
		}
		else
			Title = Tmp.first;

		pMenu = new CMenuEx(Title, pParent);
		pMenu->setIcon(m_IconProvider.icon(QFileIconProvider::Folder));
	    pParent->addAction(pMenu->menuAction());

		connect(pMenu, SIGNAL(customContextMenuRequested(const QPoint&)), this, SLOT(OnMenuContextMenu(const QPoint&)));
	}
	return pMenu;
}

void CSbieView::OnMenuContextMenu(const QPoint& point)
{
	QMenu* pMenu = (QMenu*)sender();
	QAction* pAction = pMenu->actionAt(point);
	if (!pAction) return;
	QString LinkTarget = pAction->data().toString();
	if (!LinkTarget.isEmpty()) {

		auto pBoxPlus = m_CurSandBoxes.first().objectCast<CSandBoxPlus>();
		QStringList RunOptions = pBoxPlus->GetTextList("RunCommand", true);

		QString FoundPin;
		QString Arguments;
		QString FileName = pBoxPlus->GetCommandFile(LinkTarget, &Arguments);
		foreach(const QString& RunOption, RunOptions) {
			QVariantMap Entry = GetRunEntry(RunOption);
			QString CurArgs;
			QString CmdFile = pBoxPlus->GetCommandFile(Entry["Command"].toString(), &CurArgs);
			if(CmdFile.compare(FileName, Qt::CaseInsensitive) == 0 && Arguments == CurArgs) {
				FoundPin = RunOption;
				break;
			}
		}

		m_pCtxPinToRun->setChecked(!FoundPin.isEmpty());
		if (FoundPin.isEmpty()) {
			QVariantMap Entry;
			Entry["Name"] = pAction->text();
			Entry["Icon"] = pAction->property("Icon").toString().replace(pBoxPlus->GetFileRoot(), "%BoxRoot%", Qt::CaseInsensitive) + "," + pAction->property("IconIndex").toString();
			Entry["WorkingDir"] = pBoxPlus->MakeBoxCommand(pAction->property("WorkingDir").toString());
			Entry["Command"] = pBoxPlus->MakeBoxCommand(LinkTarget);
			m_pCtxPinToRun->setData(MakeRunEntry(Entry));
		}
		else
			m_pCtxPinToRun->setData(FoundPin);

		m_pCtxMkLink->setData(pBoxPlus->GetFullCommand(LinkTarget));
		m_pCtxMkLink->setProperty("Name", pAction->text());
		m_pCtxMkLink->setProperty("Icon", pBoxPlus->GetFullCommand(pAction->property("Icon").toString()));
		m_pCtxMkLink->setProperty("IconIndex", pAction->property("IconIndex"));
		m_pCtxMkLink->setProperty("WorkingDir", pBoxPlus->GetFullCommand(pAction->property("WorkingDir").toString()));

#ifdef PRODUCT_WINEBOXIE
		if (m_pCtxDebug) {
			// Wine's debugger waits on a port of this computer; a box with a network of its own has
			// its own ports, which gdb here does not reach
			CWineAPI::SBoxPolicy Policy = theAPI->GetBoxPolicy(pBoxPlus->GetName());
			bool bReachable = !Policy.BlockNetwork && !Policy.FilterNetwork;
			m_pCtxDebug->setEnabled(bReachable);
			m_pCtxDebug->setToolTip(bReachable ? tr("Starts the program stopped, with Wine's debugger waiting for gdb or an IDE.")
				: tr("The box has a network of its own (blocked, or with firewall rules): the port Wine's debugger waits on cannot be reached from here."));
			m_pCtxMenu->setToolTipsVisible(true);
			m_pCtxDebug->setData(pBoxPlus->GetFullCommand(LinkTarget));
			m_pCtxDebug->setProperty("Name", pAction->text());
			m_pCtxDebug->setProperty("WorkingDir", pBoxPlus->GetFullCommand(pAction->property("WorkingDir").toString()));
		}
#endif

		m_pCtxMenu->exec(QCursor::pos());
	}
}

void CSbieView::OnMenuContextAction()
{
	QAction* pAction = (QAction*)sender();

	auto pBoxPlus = m_CurSandBoxes.first().objectCast<CSandBoxPlus>();

	if (pAction == m_pCtxPinToRun)
	{
		QString Link = m_pCtxPinToRun->data().toString();
		if (!Link.isEmpty()) {
			if (m_pCtxPinToRun->isChecked())
				pBoxPlus->AppendText("RunCommand", Link);
			else
				pBoxPlus->DelValue("RunCommand", Link);
		}
	}
	else if (pAction == m_pCtxMkLink)
	{
		QString LinkTarget = m_pCtxMkLink->data().toString();
		QString LinkName = m_pCtxMkLink->property("Name").toString();
		QString Icon = m_pCtxMkLink->property("Icon").toString();
		int IconIndex = m_pCtxMkLink->property("IconIndex").toInt();
		QString WorkingDir = m_pCtxMkLink->property("WorkingDir").toString();
		QString BoxName = pBoxPlus->GetName();

		CreateShortcutEx(LinkTarget, BoxName, LinkName, Icon, IconIndex, WorkingDir);
	}
#ifdef PRODUCT_WINEBOXIE
	else if (pAction == m_pCtxDebug)
	{
		// winedbg starts the program and waits, before its first instruction, for gdb on a port chosen here
		int Port = CWineDebuggerDialog::FreePort();
		if (!Port) {
			QMessageBox::warning(this, "Wineboxie", tr("No free port was found for the debugger."));
			return;
		}
		QString Command = QString("winedbg --gdb --no-start --port %1 %2").arg(Port).arg(m_pCtxDebug->data().toString());
		SB_RESULT(quint32) Result = theGUI->RunStart(pBoxPlus->GetName(), Command, CBoxAPI::eStartDefault, m_pCtxDebug->property("WorkingDir").toString());
		if (Result.IsError())
			theGUI->CheckResults(QList<SB_STATUS>() << Result, this);
		else
			CWineDebuggerDialog::Show(pBoxPlus->GetName(), m_pCtxDebug->property("Name").toString(), Port, false);
	}
#endif
}

static QIcon CSbieView__GetCachedWindowsIcon(const QString& iconFile, int iconIndex, QMap<QString, QIcon>& cache)
{
	QString cacheKey = iconFile + "|" + QString::number(iconIndex);
	auto it = cache.constFind(cacheKey);
	if (it != cache.constEnd())
		return it.value();

	QIcon icon;
	if (QFile::exists(iconFile))
		icon = LoadWindowsIcon(iconFile, iconIndex);

	cache.insert(cacheKey, icon);
	return icon;
}

static QIcon CSbieView__GetCachedFileIcon(const QString& filePath, QFileIconProvider& iconProvider, QMap<QString, QIcon>& cache)
{
	auto it = cache.constFind(filePath);
	if (it != cache.constEnd())
		return it.value();

	QIcon icon = iconProvider.icon(QFileInfo(filePath));
	cache.insert(filePath, icon);
	return icon;
}

void CSbieView::UpdateStartMenu(CSandBoxPlus* pBoxEx)
{
	foreach(const CSandBoxPlus::SLink& Link, pBoxEx->GetStartMenu())
	{
		QMenu* pMenu = GetMenuFolder(Link.Folder, m_pMenuRunStart, m_MenuFolders);

		QAction* pAction = pMenu->addAction(Link.Name, this, SLOT(OnSandBoxAction()));
		QIcon Icon;
		if(Link.IconIndex == -1)
			Icon = theGUI->GetIcon("Internet");
		else if (!Link.Icon.isEmpty()) {
			Icon = CSbieView__GetCachedWindowsIcon(Link.Icon, Link.IconIndex, m_RunMenuWinIconCache);
			if (Icon.isNull())
				Icon = theGUI->GetIcon("File");
		}
		if (Icon.isNull()) Icon = CSbieView__GetCachedFileIcon(Link.Target, m_IconProvider, m_RunMenuFileIconCache);
		pAction->setIcon(Icon);
		QString Command;
		if(Link.Target.contains(" "))
			Command = "\"" + Link.Target + "\"";
		else
			Command = Link.Target;
		if(!Link.Arguments.isEmpty())
			Command += " " + Link.Arguments;
		pAction->setData(Command);
		if(!Link.Icon.isEmpty()) pAction->setProperty("Icon", Link.Icon);
		pAction->setProperty("IconIndex", Link.IconIndex);
		pAction->setProperty("WorkingDir", Link.WorkDir);
	}
}

bool CSbieView::eventFilter(QObject* watched, QEvent* event)
{
	if (watched == m_pMenuBox || watched == m_pMenuTray) {
		if (event->type() == QEvent::Leave || event->type() == QEvent::Hide)
			m_StartMenuRunHovered = false;
		else if (event->type() == QEvent::MouseMove) {
			auto pMenu = static_cast<QMenu*>(watched);
			auto pMouse = static_cast<QMouseEvent*>(event);
			const bool Hovered = pMenu->actionAt(pMouse->pos()) == m_pMenuRun->menuAction();
			if (Hovered && !m_StartMenuRunHovered
				&& m_StartMenuRefreshRequested && !m_StartMenuRefreshRequest
				&& (!m_StartMenuRefreshTimer.isValid() || m_StartMenuRefreshTimer.elapsed() >= 30000)
				&& m_pMenuRunStart && !m_pMenuRunStart->isVisible() && m_pMenuRun->isEnabled()
				&& theConf->GetBool("Options/ScanStartMenu", true) && theAPI->IsConnected()
				&& m_CurSandBoxes.count() == 1 && m_StartMenuBox
				&& m_CurSandBoxes.first().data() == m_StartMenuBox.data()
				&& IsMenuForBox(m_StartMenuBox->GetName())
				&& m_StartMenuBox->IsEnabled() && !m_StartMenuBox->IsBoxBusy()) {
				// Replace only a hidden scanner section, never the surrounding Run commands.
				ResetStartMenuRefresh(m_CurSandBoxes.first());
				RequestStartMenuRefresh();
			}
			// Latch even rejected gestures; completion must not turn mouse motion into a retry.
			m_StartMenuRunHovered = Hovered;
		}
	}
	return CPanelView::eventFilter(watched, event);
}

void CSbieView::InvalidateStartMenuRefresh()
{
	++m_StartMenuInvocation;
	if (m_pStartMenuStatus) m_pStartMenuStatus->setText(tr("Unable to refresh Start Menu"));
	for (const QMetaObject::Connection& Connection : m_StartMenuConnections)
		disconnect(Connection);
	m_StartMenuConnections.clear();
	m_StartMenuBox.clear();
	m_StartMenuRefreshRequest = 0;
	m_StartMenuRefreshRequested = false;
	m_StartMenuRefreshTimer.invalidate();
	m_StartMenuRunHovered = false;
}

void CSbieView::ResetStartMenuRefresh(const CSandBoxPtr& pBox)
{
	InvalidateStartMenuRefresh();
	if (!m_pMenuRunStart) return;
	// Only prepare a hidden scanner section, never rebuild actions during navigation.
	m_pMenuRunStart->close();
	while (m_pMenuRunStart->actions().count() > 2) {
		QAction* pAction = m_pMenuRunStart->actions().at(2);
		m_pMenuRunStart->removeAction(pAction);
		if (!pAction->menu()) pAction->deleteLater();
	}
	while (!m_MenuFolders.isEmpty())
		m_MenuFolders.take(m_MenuFolders.firstKey())->deleteLater();
	m_pStartMenuStatus.clear();
	if (!theConf->GetBool("Options/ScanStartMenu", true)) {
		m_pMenuRunMenu->setMenu(nullptr);
		return;
	}
	m_StartMenuBox = pBox.objectCast<CSandBoxPlus>().data();
	m_pStartMenuStatus = m_pMenuRunStart->addAction(tr("Refreshing\u2026"));
	m_pStartMenuStatus->setEnabled(false);
	// Keep this attached even after an empty scan, so hover can discover new shortcuts.
	m_pMenuRunMenu->setMenu(m_pMenuRunStart);
}

void CSbieView::RequestStartMenuRefresh()
{
	if (m_StartMenuRefreshRequested || !m_StartMenuBox || !m_pMenuRun->isEnabled()
		|| !m_pMenuRunStart || !theConf->GetBool("Options/ScanStartMenu", true))
		return;
	m_StartMenuRefreshRequested = true;
	m_StartMenuRefreshTimer.start();
	QPointer<CSandBoxPlus> Box = m_StartMenuBox;
	if (!theAPI->IsConnected() || theAPI->GetBoxByName(Box->GetName()).data() != Box.data()
		|| !Box->IsEnabled() || Box->IsBoxBusy()) {
		FinishStartMenuRefresh(false);
		return;
	}
	const quint64 Invocation = m_StartMenuInvocation;
	QPointer<QMenu> Menu = m_pMenuRunStart;
	m_StartMenuConnections.append(connect(Box.data(), &CSandBoxPlus::StartMenuScanFinished, this,
		[this, Box, Menu, Invocation](quint64 Request, bool Success) {
			if (Invocation != m_StartMenuInvocation || !Box || Box != m_StartMenuBox
				|| !Menu || Menu.data() != m_pMenuRunStart || !m_StartMenuRefreshRequest
				|| Request != m_StartMenuRefreshRequest)
				return;
			FinishStartMenuRefresh(Success);
		}));
	m_StartMenuConnections.append(connect(Box.data(), &QObject::destroyed, this, [this, Invocation]() {
		if (Invocation != m_StartMenuInvocation) return;
		InvalidateStartMenuRefresh();
	}));
	m_StartMenuRefreshRequest = Box->RequestStartMenuRefresh();
	if (!m_StartMenuRefreshRequest) FinishStartMenuRefresh(false);
}

void CSbieView::FinishStartMenuRefresh(bool Success)
{
	m_StartMenuRefreshRequest = 0;
	if (!m_pStartMenuStatus) return;
	auto Box = m_StartMenuBox;
	if (!Success || !Box || !theAPI->IsConnected() || !theConf->GetBool("Options/ScanStartMenu", true)
		|| theAPI->GetBoxByName(Box->GetName()).data() != Box.data() || !Box->IsEnabled() || Box->IsBoxBusy()) {
		m_pStartMenuStatus->setText(tr("Unable to refresh Start Menu"));
		return;
	}
	if (Box->GetStartMenu().isEmpty()) {
		m_pStartMenuStatus->setText(tr("No sandbox Start Menu entries"));
		return;
	}
	// The only action removed here is the disabled placeholder. The host action stays intact.
	m_pMenuRunStart->removeAction(m_pStartMenuStatus);
	m_pStartMenuStatus->deleteLater();
	m_pStartMenuStatus.clear();
	UpdateStartMenu(Box.data());
}

void CSbieView::UpdateRunMenu(const CSandBoxPtr& pBox)
{
	m_pMenuRun->close();
	auto pBoxEx = pBox.objectCast<CSandBoxPlus>();

	while (m_iMenuRun < m_pMenuRun->actions().count())
		m_pMenuRun->removeAction(m_pMenuRun->actions().at(m_iMenuRun));
	while (!m_RunFolders.isEmpty())
		m_RunFolders.take(m_RunFolders.firstKey())->deleteLater();

	QStringList RunOptions = pBox->GetTextList("RunCommand", true, false, true);
	foreach(const QString& RunOption, RunOptions) 
	{
		QVariantMap Entry = GetRunEntry(RunOption);

		QMenu* pMenu;
		StrPair FolderName = Split2(Entry["Name"].toString(), "\\", true);
		if (FolderName.second.isEmpty()) {
			FolderName.second = FolderName.first;
			pMenu = m_pMenuRun;
		} else
			pMenu = GetMenuFolder(FolderName.first.replace("\\", "/"), m_pMenuRun, m_RunFolders);

		StrPair FileIndex = Split2(Entry["Icon"].toString(), ",", true);

		QString CmdFile = pBoxEx->GetCommandFile(Entry["Command"].toString());

		QString IconFile;
		int IconIndex ;
		if (FileIndex.second.isEmpty()) {
			IconFile = CmdFile;
			IconIndex = FileIndex.first.toInt();
		}
		else {
			if (FileIndex.first.isEmpty())
				IconFile = CmdFile;
			else
				IconFile = FileIndex.first.replace("%BoxRoot%", pBoxEx->GetFileRoot(), Qt::CaseInsensitive);
			IconIndex = FileIndex.second.toInt();
		}

		QAction* pAction = pMenu->addAction(FolderName.second, this, SLOT(OnSandBoxAction()));
		QIcon Icon;
		if(IconIndex == -1)
			Icon = theGUI->GetIcon("Internet");
		else if (!IconFile.isEmpty()) {
			Icon = CSbieView__GetCachedWindowsIcon(IconFile, IconIndex, m_RunMenuWinIconCache);
			if (Icon.isNull())
				Icon = theGUI->GetIcon("File");
		}
		if (Icon.isNull()) Icon = CSbieView__GetCachedFileIcon(CmdFile, m_IconProvider, m_RunMenuFileIconCache);
		pAction->setIcon(Icon);
		pAction->setData(Entry["Command"].toString());
		pAction->setProperty("Icon", IconFile);
		pAction->setProperty("IconIndex", IconIndex);
		pAction->setProperty("WorkingDir", Entry["WorkingDir"]);
	}

	ResetStartMenuRefresh(pBox);
}

void CSbieView::SelectBox(const QString& Name)
{
	if(m_pSbieModel->Count() == 0)
		Refresh();

	QModelIndex Index = m_pSbieModel->FindIndex(Name);
	if (!Index.isValid())
		return;
	QModelIndex ModelIndex = m_pSortProxy->mapFromSource(Index);
	if (!ModelIndex.isValid())
		return;

	QModelIndex ModelL = m_pSortProxy->index(ModelIndex.row(), 0, ModelIndex.parent());
	QModelIndex ModelR = m_pSortProxy->index(ModelIndex.row(), m_pSortProxy->columnCount() - 1, ModelIndex.parent());

	QItemSelection SelectedItems;
	SelectedItems.append(QItemSelectionRange(ModelL, ModelR));

	m_pSbieTree->setCurrentIndex(ModelIndex);
	m_pSbieTree->setFocus(Qt::OtherFocusReason);
	m_pSbieTree->scrollTo(ModelL);
	m_pSbieTree->selectionModel()->select(SelectedItems, QItemSelectionModel::ClearAndSelect);
}

void CSbieView::SelectBoxes(const QStringList& Names)
{
	if (Names.size() == 1) {
		SelectBox(Names.first());
		return;
	}

	if (m_pSbieModel->Count() == 0)
		Refresh();

	QItemSelection SelectedItems;
	QModelIndex FirstModelIndex;
	QList<QPersistentModelIndex> SelectedIndexes;

	foreach (const QString& Name, Names)
	{
		QModelIndex Index = m_pSbieModel->FindIndex(Name);
		if (!Index.isValid())
			continue;

		QModelIndex ModelIndex = m_pSortProxy->mapFromSource(Index);
		if (!ModelIndex.isValid())
			continue;

		if (!FirstModelIndex.isValid())
			FirstModelIndex = ModelIndex;
		SelectedIndexes.append(QPersistentModelIndex(ModelIndex));

		QModelIndex ModelL = m_pSortProxy->index(ModelIndex.row(), 0, ModelIndex.parent());
		QModelIndex ModelR = m_pSortProxy->index(ModelIndex.row(), m_pSortProxy->columnCount() - 1, ModelIndex.parent());
		SelectedItems.append(QItemSelectionRange(ModelL, ModelR));
	}

	if (!FirstModelIndex.isValid() || SelectedItems.isEmpty() || SelectedIndexes.isEmpty())
		return;

	m_pSbieTree->setCurrentIndex(FirstModelIndex);
	m_pSbieTree->setFocus(Qt::OtherFocusReason);
	m_pSbieTree->scrollTo(FirstModelIndex, QAbstractItemView::PositionAtCenter);
	m_pSbieTree->selectionModel()->select(SelectedItems, QItemSelectionModel::ClearAndSelect);

	// Keep the full multi-selection in view when possible.
	QTimer::singleShot(0, this, [this, SelectedIndexes]() {
		if (SelectedIndexes.isEmpty())
			return;

		int Top = INT_MAX;
		int Bottom = INT_MIN;
		int Count = 0;
		QModelIndex TopIndex;
		QModelIndex BottomIndex;

		foreach (const QPersistentModelIndex& PIndex, SelectedIndexes) {
			if (!PIndex.isValid())
				continue;
			QRect Rect = m_pSbieTree->visualRect(PIndex);
			if (!Rect.isValid() || Rect.isEmpty())
				continue;
			if (Rect.top() < Top) {
				Top = Rect.top();
				TopIndex = PIndex;
			}
			if (Rect.bottom() > Bottom) {
				Bottom = Rect.bottom();
				BottomIndex = PIndex;
			}
			Count++;
		}

		if (Count == 0)
			return;

		int ViewHeight = m_pSbieTree->viewport()->height();
		if (Top >= 0 && Bottom < ViewHeight)
			return;

		if (TopIndex.isValid())
			m_pSbieTree->scrollTo(TopIndex, QAbstractItemView::PositionAtTop);
		if (BottomIndex.isValid())
			m_pSbieTree->scrollTo(BottomIndex, QAbstractItemView::PositionAtBottom);
	});
}

void CSbieView::SelectNames(const QStringList& Names)
{
	if (Names.isEmpty())
		return;

	if (m_pSbieModel->Count() == 0)
		Refresh();

	QItemSelection SelectedItems;
	QModelIndex FirstModelIndex;
	QList<QPersistentModelIndex> SelectedIndexes;

	foreach (const QString& Name, Names)
	{
		QModelIndex Index = m_pSbieModel->FindIndex(Name); // box
		if (!Index.isValid())
			Index = m_pSbieModel->FindIndex("!" + Name); // group
		if (!Index.isValid())
			continue;

		QModelIndex ModelIndex = m_pSortProxy->mapFromSource(Index);
		if (!ModelIndex.isValid())
			continue;

		if (!FirstModelIndex.isValid())
			FirstModelIndex = ModelIndex;
		SelectedIndexes.append(QPersistentModelIndex(ModelIndex));

		QModelIndex ModelL = m_pSortProxy->index(ModelIndex.row(), 0, ModelIndex.parent());
		QModelIndex ModelR = m_pSortProxy->index(ModelIndex.row(), m_pSortProxy->columnCount() - 1, ModelIndex.parent());
		SelectedItems.append(QItemSelectionRange(ModelL, ModelR));
	}

	if (!FirstModelIndex.isValid() || SelectedItems.isEmpty() || SelectedIndexes.isEmpty())
		return;

	m_pSbieTree->setCurrentIndex(FirstModelIndex);
	m_pSbieTree->setFocus(Qt::OtherFocusReason);
	m_pSbieTree->scrollTo(FirstModelIndex, QAbstractItemView::PositionAtCenter);
	m_pSbieTree->selectionModel()->select(SelectedItems, QItemSelectionModel::ClearAndSelect);

	QTimer::singleShot(0, this, [this, SelectedIndexes]() {
		if (SelectedIndexes.isEmpty())
			return;

		int Top = INT_MAX;
		int Bottom = INT_MIN;
		int Count = 0;
		QModelIndex TopIndex;
		QModelIndex BottomIndex;

		foreach (const QPersistentModelIndex& PIndex, SelectedIndexes) {
			if (!PIndex.isValid())
				continue;
			QRect Rect = m_pSbieTree->visualRect(PIndex);
			if (!Rect.isValid() || Rect.isEmpty())
				continue;
			if (Rect.top() < Top) {
				Top = Rect.top();
				TopIndex = PIndex;
			}
			if (Rect.bottom() > Bottom) {
				Bottom = Rect.bottom();
				BottomIndex = PIndex;
			}
			Count++;
		}

		if (Count == 0)
			return;

		int ViewHeight = m_pSbieTree->viewport()->height();
		if (Top >= 0 && Bottom < ViewHeight)
			return;

		if (TopIndex.isValid())
			m_pSbieTree->scrollTo(TopIndex, QAbstractItemView::PositionAtTop);
		if (BottomIndex.isValid())
			m_pSbieTree->scrollTo(BottomIndex, QAbstractItemView::PositionAtBottom);
	});
}

QStringList CSbieView::GetSelectedBoxNames()
{
	QStringList FocusBoxes;
	foreach (const QString& Name, GetSelectedGroups(true)) {
		if (!theAPI->GetBoxByName(Name).isNull() && !FocusBoxes.contains(Name))
			FocusBoxes.append(Name);
	}
	return FocusBoxes;
}

void CSbieView::RestoreBoxSelectionLater(const QStringList& Names, int Delay)
{
	if (Names.isEmpty())
		return;

	QTimer::singleShot(Delay, this, [this, Names]() {
		SelectBoxes(Names);
	});
}

void CSbieView::RestoreNameSelectionLater(const QStringList& Names, int Delay)
{
	if (Names.isEmpty())
		return;

	QTimer::singleShot(Delay, this, [this, Names]() {
		SelectNames(Names);
	});
}

void CSbieView::PopUpMenu(const QString& Name)
{
	m_pMenuRun->close();
	InvalidateStartMenuRefresh();
	//SelectBox(Name);
	CSandBoxPtr pBox = theAPI->GetBoxByName(Name);
	m_CurSandBoxes = QList<CSandBoxPtr>() << pBox;
	if (pBox.isNull() || !UpdateMenu(false, pBox)) return;
	m_pMenuTray->exec(QCursor::pos());
	//m_pMenuTray->popup(QCursor::pos());
	//OnMenu(QCursor::pos());
}

bool CSbieView::IsMenuForBox(const QString& Name) const
{
	CSandBoxPtr pBox = theAPI->GetBoxByName(Name);
	// The same tray action can be revisited after a context menu changed the selection.
	return pBox && m_CurSandBoxes.count() == 1 && m_CurSandBoxes.first() == pBox;
}

QMenu* CSbieView::GetMenu(const QString& Name)
{
	m_pMenuRun->close();
	InvalidateStartMenuRefresh();
	//SelectBox(Name);
	CSandBoxPtr pBox = theAPI->GetBoxByName(Name);
	m_CurSandBoxes = QList<CSandBoxPtr>() << pBox;
	if (pBox.isNull()) return NULL;
	UpdateMenu(false, pBox);
	return m_pMenuBox;
}

void CSbieView::ShowOptions(const QString& Name)
{
	QModelIndex Index = m_pSbieModel->FindIndex(Name);
	QModelIndex ModelIndex = m_pSortProxy->mapFromSource(Index);

	OnDoubleClicked(ModelIndex);
}

void CSbieView::ChangeExpand(const QModelIndex& index, bool bExpand)
{
	if (m_HoldExpand)
		return;

	QModelIndex ModelIndex = m_pSortProxy->mapToSource(index);
	if (m_FilterActive) {
		QString Key = GetExpandStateKey(ModelIndex);
		if (!Key.isEmpty())
			m_FilterExpandState.insert(Key, bExpand);
		return;
	}

	if (m_pSbieModel->GetType(ModelIndex) == CSbieModel::eProcess) {
		QString Key = GetProcessExpandKey(m_pSbieModel->GetProcess(ModelIndex));
		if (!Key.isEmpty()) {
			m_ProcessExpandState.insert(Key, bExpand);
			SaveProcessExpandState();
		}
		return;
	}

	QString Key = GetExpandStateKey(ModelIndex);
	if (!Key.isEmpty()) {
		m_BoxExpandState.insert(Key, bExpand);
		SaveBoxExpandState();
	}
}

void CSbieView::ShowSnapshots(const CSandBoxPtr& pBox)
{
	if (pBox.isNull())
		return;

	static QMap<void*, CSnapshotsWindow*> SnapshotWindows;
	CSnapshotsWindow* pSnapshotsWindow = SnapshotWindows.value(pBox.data());
	if (pSnapshotsWindow == NULL) {
		pSnapshotsWindow = new CSnapshotsWindow(pBox, this);
		connect(theGUI, SIGNAL(Closed()), pSnapshotsWindow, SLOT(close()));
		SnapshotWindows.insert(pBox.data(), pSnapshotsWindow);
		connect(pSnapshotsWindow, &CSnapshotsWindow::Closed, [pBox]() {
			SnapshotWindows.remove(pBox.data());
		});
		CSandMan::SafeShow(pSnapshotsWindow);
	}
	else {
		pSnapshotsWindow->Refresh();
		pSnapshotsWindow->setWindowState((pSnapshotsWindow->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
#ifdef _WIN32
		SetForegroundWindow((HWND)pSnapshotsWindow->winId());
#else
		pSnapshotsWindow->activateWindow();
		pSnapshotsWindow->raise();
#endif
	}
}

void CSbieView::SetAutoExpand(bool bExpand, bool bLegacy)
{
	if (bLegacy) {
		if (bExpand)
			m_pSbieTree->expandAll();
		else
			m_pSbieTree->collapseAll();
		return;
	}

	m_HoldExpand = true;
	ApplyExpandState(bExpand);
	m_HoldExpand = false;
}

void CSbieView::ApplyExpandState(bool bDefaultExpand, const QModelIndex& Parent)
{
	const bool bBoxDefaultExpand = bDefaultExpand || theConf->GetBool("Options/LegacyAutoExpandTree", false);
	for (int Row = 0; Row < m_pSortProxy->rowCount(Parent); ++Row) {
		QModelIndex Index = m_pSortProxy->index(Row, 0, Parent);
		QModelIndex ModelIndex = m_pSortProxy->mapToSource(Index);

		QString StateKey = GetExpandStateKey(ModelIndex);
		bool bExpand;
		if (m_FilterActive)
			bExpand = m_FilterExpandState.value(StateKey, true);
		else if (m_PreFilterExpandState.contains(StateKey))
			bExpand = m_PreFilterExpandState.value(StateKey);
		else if (m_pSbieModel->GetType(ModelIndex) == CSbieModel::eProcess) {
			QString Key = GetProcessExpandKey(m_pSbieModel->GetProcess(ModelIndex));
			bExpand = m_ProcessExpandState.value(Key, bDefaultExpand);
		}
		else
			bExpand = m_BoxExpandState.value(StateKey, bBoxDefaultExpand);

		m_pSbieTree->setExpanded(Index, bExpand);
		if (m_FilterActive && !StateKey.isEmpty() && m_pSortProxy->rowCount(Index) > 0)
			m_FilterExpandState.insert(StateKey, bExpand);
		ApplyExpandState(bDefaultExpand, Index);
	}
}

void CSbieView::CaptureExpandState(QHash<QString, bool>& State, const QModelIndex& Parent)
{
	for (int Row = 0; Row < m_pSortProxy->rowCount(Parent); ++Row) {
		QModelIndex Index = m_pSortProxy->index(Row, 0, Parent);
		if (m_pSortProxy->rowCount(Index) == 0)
			continue;
		QString Key = GetExpandStateKey(m_pSortProxy->mapToSource(Index));
		if (!Key.isEmpty())
			State.insert(Key, m_pSbieTree->isExpanded(Index));
		CaptureExpandState(State, Index);
	}
}

QString CSbieView::GetExpandStateKey(const QModelIndex& ModelIndex) const
{
	if (m_pSbieModel->GetType(ModelIndex) == CSbieModel::eProcess) {
		QString Key = GetProcessExpandKey(m_pSbieModel->GetProcess(ModelIndex));
		return Key.isEmpty() ? QString() : "p|" + Key;
	}
	if (m_pSbieModel->GetType(ModelIndex) == CSbieModel::eGroup)
		return "g|" + m_pSbieModel->GetID(ModelIndex).toString();
	if (m_pSbieModel->GetType(ModelIndex) == CSbieModel::eBox)
		return "b|" + m_pSbieModel->GetSandBox(ModelIndex)->GetName();
	return QString();
}

QString CSbieView::GetProcessExpandKey(const CBoxedProcessPtr& pProcess) const
{
	if (pProcess.isNull() || !pProcess->GetTimeStamp().isValid())
		return QString();

	return QString("%1|%2|%3").arg(pProcess->GetBoxName())
		.arg(pProcess->GetProcessId()).arg(pProcess->GetTimeStamp().toMSecsSinceEpoch());
}

void CSbieView::SaveBoxExpandState()
{
	if (m_BoxExpandState.isEmpty()) {
		theConf->DelValue("UIConfig/BoxTreeState");
		theConf->DelValue("UIConfig/BoxCollapsedView");
		return;
	}

	QStringList State;
	QSet<QString> Collapsed;
	for (auto I = m_BoxExpandState.constBegin(); I != m_BoxExpandState.constEnd(); ++I) {
		State.append(QString(I.value() ? "e|" : "c|") + I.key());
		if (!I.value())
			Collapsed.insert(I.key().mid(2));
	}
	State.sort();
	theConf->SetValue("UIConfig/BoxTreeState", State);
	if (Collapsed.isEmpty())
		theConf->DelValue("UIConfig/BoxCollapsedView");
	else
		theConf->SetValue("UIConfig/BoxCollapsedView", SetToList(Collapsed).join(","));
}

void CSbieView::SaveProcessExpandState()
{
	if (m_ProcessExpandState.isEmpty()) {
		theConf->DelValue("UIConfig/ProcessTreeState");
		return;
	}

	QStringList State;
	for (auto I = m_ProcessExpandState.constBegin(); I != m_ProcessExpandState.constEnd(); ++I)
		State.append(QString(I.value() ? "e|" : "c|") + I.key());
	State.sort();
	theConf->SetValue("UIConfig/ProcessTreeState", State);
}

void CSbieView::CleanupProcessExpandState()
{
	if (!theAPI->IsProcessListInitialized())
		return;

	QMap<quint32, CBoxedProcessPtr> Processes = theAPI->GetAllProcesses();
	QSet<QString> LiveProcesses;
	foreach(const CBoxedProcessPtr& pProcess, Processes) {
		if (!pProcess->IsTerminated()) {
			QString Key = GetProcessExpandKey(pProcess);
			if (!Key.isEmpty())
				LiveProcesses.insert(Key);
		}
	}
	bool Changed = false;
	for (auto I = m_ProcessExpandState.begin(); I != m_ProcessExpandState.end();) {
		if (!LiveProcesses.contains(I.key())) {
			I = m_ProcessExpandState.erase(I);
			Changed = true;
		}
		else
			++I;
	}
	if (Changed)
		SaveProcessExpandState();
}

void CSbieView::UpdateColapsed()
{
	if (m_FilterActive || !theConf->GetBool("Options/LegacyAutoExpandTree", false)) {
		m_HoldExpand = true;
		ApplyExpandState(theGUI->IsAutoExpand());
		m_HoldExpand = false;
		return;
	}

	foreach(const QString& Group, m_Groups.keys())
	{
		if (m_BoxExpandState.value("g|" + Group, true)) {
			QModelIndex index = m_pSbieModel->FindGroupIndex(Group);
			if(index.isValid())
				m_pSbieTree->expand(m_pSortProxy->mapFromSource(index));
		}
	}
}

void CSbieView::ReloadUserConfig()
{
	if (!theAPI->IsConnected())
		return;

	m_Groups = theAPI->GetUserSettings()->GetTextMap("BoxGrouping");
	if (m_Groups.isEmpty()) { // try legacy entries
		QString Grouping = theConf->GetString("UIConfig/BoxDisplayOrder");
		if (Grouping.isEmpty())
			Grouping = theAPI->GetUserSettings()->GetText("BoxDisplayOrder");
		CSbieView__ParseGroup(Grouping, m_Groups);
	}
	NormalizeGroups();

	UpdateMoveMenu();

	int Handling = theConf->GetInt("Options/BoxGroupHandling", 0);
	m_BoxExpandState.clear();
	if(Handling == 1 || Handling == 2) {
		foreach(const QString& Group, m_Groups.keys())
			m_BoxExpandState.insert("g|" + Group, Handling == 1);
	}
	else if (Handling == 0)
	{
		QStringList BoxState = theConf->GetStringList("UIConfig/BoxTreeState");
		if (BoxState.isEmpty()) {
			QString State = theConf->GetString("UIConfig/BoxTreeState");
			if (!State.isEmpty())
				BoxState.append(State);
		}
		foreach(const QString& State, BoxState) {
			if (State.length() > 4 && State.at(1) == '|'
			 && (State.at(0) == 'e' || State.at(0) == 'c')
			 && (State.mid(2, 2) == "g|" || State.mid(2, 2) == "b|"))
				m_BoxExpandState.insert(State.mid(2), State.at(0) == 'e');
		}
		if (m_BoxExpandState.isEmpty()) {
			foreach(const QString& Name, SplitStr(theConf->GetString("UIConfig/BoxCollapsedView"), ",")) {
				if (m_Groups.contains(Name))
					m_BoxExpandState.insert("g|" + Name, false);
				else
					m_BoxExpandState.insert("b|" + Name, false);
			}
		}
	}

	m_ProcessExpandState.clear();
	QStringList ProcessState = theConf->GetStringList("UIConfig/ProcessTreeState");
	if (ProcessState.isEmpty()) {
		QString State = theConf->GetString("UIConfig/ProcessTreeState");
		if (!State.isEmpty())
			ProcessState.append(State);
	}
	foreach(const QString& State, ProcessState) {
		if (State.length() > 2 && State.at(1) == '|'
		 && (State.at(0) == 'e' || State.at(0) == 'c'))
			m_ProcessExpandState.insert(State.mid(2), State.at(0) == 'e');
	}
	if (m_ProcessExpandState.isEmpty())
		theConf->DelValue("UIConfig/ProcessTreeState");

	ClearUserUIConfig();
}

bool CSbieView::NormalizeGroups()
{
	bool Changed = false;

	if (!m_Groups.contains("")) {
		m_Groups[""] = QStringList();
		Changed = true;
	}

	for (auto I = m_Groups.begin(); I != m_Groups.end(); ++I) {
		QSet<QString> Seen;
		QStringList Sanitized;
		foreach(const QString& Name, I.value()) {
			if (Name.isEmpty() || Name == I.key() || Seen.contains(Name)) {
				Changed = true;
				continue;
			}
			Seen.insert(Name);
			Sanitized.append(Name);
		}
		if (Sanitized != I.value())
			I.value() = Sanitized;
	}

	QSet<QString> GroupKeys = ListToSet(m_Groups.keys());

	QHash<QString, QString> ParentOf;
	for (auto I = m_Groups.begin(); I != m_Groups.end(); ++I) {
		QStringList UniqueOwners;
		foreach(const QString& Name, I.value()) {
			auto KnownParent = ParentOf.find(Name);
			if (KnownParent == ParentOf.end()) {
				ParentOf.insert(Name, I.key());
				UniqueOwners.append(Name);
			}
			else if (KnownParent.value() == I.key())
				UniqueOwners.append(Name);
			else
				Changed = true;
		}
		if (UniqueOwners != I.value())
			I.value() = UniqueOwners;
	}

	auto FindParent = [this](const QString& Group) -> QString {
		for (auto J = m_Groups.constBegin(); J != m_Groups.constEnd(); ++J) {
			if (J.value().contains(Group))
				return J.key();
		}
		return QString();
	};

	foreach(const QString& Group, GroupKeys) {
		if (Group.isEmpty())
			continue;

		QSet<QString> Visited;
		QString Current = Group;
		while (!Current.isEmpty()) {
			if (Visited.contains(Current)) {
				QString Parent = FindParent(Current);
				if (!Parent.isEmpty()) {
					m_Groups[Parent].removeAll(Current);
					Changed = true;
				}
				break;
			}
			Visited.insert(Current);
			Current = FindParent(Current);
		}
	}

	QSet<QString> ReferencedGroups;
	for (auto I = m_Groups.constBegin(); I != m_Groups.constEnd(); ++I) {
		foreach(const QString& Name, I.value()) {
			if (GroupKeys.contains(Name))
				ReferencedGroups.insert(Name);
		}
	}

	foreach(const QString& Group, GroupKeys) {
		if (Group.isEmpty())
			continue;
		if (!ReferencedGroups.contains(Group) && !m_Groups[""].contains(Group)) {
			m_Groups[""].append(Group);
			Changed = true;
		}
	}

	return Changed;
}

void CSbieView::ClearUserUIConfig(const QMap<QString, CSandBoxPtr> AllBoxes, bool bBoxesLoaded)
{
	if (!AllBoxes.isEmpty())
	{
		for (auto I = m_Groups.begin(); I != m_Groups.end(); ++I) 
		{
			QStringList Temp = I.value();
			foreach(QString Name, I.value()) {
				if (AllBoxes.contains(Name.toLower()) || m_Groups.keys().contains(Name))
					continue;
				Temp.removeOne(Name);
			}
			I.value() = Temp;
		}
	}

	bool ExpandStateChanged = false;
	if (bBoxesLoaded) {
		for (auto I = m_BoxExpandState.begin(); I != m_BoxExpandState.end();) {
			QString Name = I.key().mid(2);
			bool Exists = I.key().startsWith("g|") ? m_Groups.contains(Name)
				: AllBoxes.contains(Name.toLower());
			if (!Exists) {
				I = m_BoxExpandState.erase(I);
				ExpandStateChanged = true;
			}
			else
				++I;
		}
	}
	if (ExpandStateChanged && theConf->GetInt("Options/BoxGroupHandling", 0) == 0)
		SaveBoxExpandState();
}

void CSbieView::SaveBoxGrouping()
{
	if (!theAPI->IsConnected() || !theGUI->GetBoxDesktop().isEmpty())
		return;

	NormalizeGroups();

	theAPI->GetUserSettings()->SetRefreshOnChange(false);

	auto Groups = m_Groups;
	// clean up non existing entries
	for (auto I = Groups.begin(); I != Groups.end(); ++I) {
		foreach(const QString &Name, I.value()) {
			if (theAPI->GetBoxByName(Name).isNull() && !Groups.contains(Name))
				I->removeAll(Name);
		}
	}
	theAPI->GetUserSettings()->SetTextMap("BoxGrouping", Groups);

	theAPI->GetUserSettings()->SetRefreshOnChange(true);
	theAPI->CommitIniChanges();
}

void CSbieView::OnMoveItem(const QString& Name, const QString& To, int row)
{
	if (!theAPI->GetBoxByName(Name).isNull()) {
		if (!m_MoveBatchFocusBoxes.contains(Name))
			m_MoveBatchFocusBoxes.append(Name);
	}
	else {
		if (!m_MoveBatchFocusNames.contains(Name))
			m_MoveBatchFocusNames.append(Name);
	}

	QModelIndex index;
	if (!To.isEmpty()) { // only groups can be parents so add the group marker "!"
		QModelIndex index0 = m_pSbieModel->FindIndex("!" + To);
		index = m_pSbieModel->index(row, 0, index0);
	} else
		index = m_pSbieModel->index(row, 0);
	QModelIndex index2 = m_pSortProxy->mapFromSource(index);
	int row2 = index2.row();
	m_MoveBatchChanged = MoveItem(Name, To, row2) || m_MoveBatchChanged;

	if (m_MoveBatchPending)
		return;

	m_MoveBatchPending = true;
	QTimer::singleShot(0, this, [this]() {
		m_MoveBatchPending = false;

		bool bChanged = m_MoveBatchChanged;
		m_MoveBatchChanged = false;

		QStringList FocusBoxes = m_MoveBatchFocusBoxes;
		m_MoveBatchFocusBoxes.clear();
		QStringList FocusNames = m_MoveBatchFocusNames;
		m_MoveBatchFocusNames.clear();

		if (!bChanged)
			return;

		m_pSbieModel->Clear(); //todo improve that
		Refresh();

		UpdateMoveMenu();
		SaveBoxGrouping();

		RestoreBoxSelectionLater(FocusBoxes);
		RestoreNameSelectionLater(FocusNames);
	});
}

void CSbieView::OnRemoveItem() 
{
	UpdateMenu();

	if (!m_CurProcesses.isEmpty())
		OnProcessAction(m_pMenuTerminate, m_CurProcesses);
	else if (!m_CurSandBoxes.isEmpty())
		OnSandBoxAction(m_pMenuRemove, m_CurSandBoxes);
	else if (!GetSelectedGroups().isEmpty())
		OnGroupAction(m_pDelGroupe);
}
