#include "stdafx.h"
#include "OptionsWindow.h"

#ifdef _WIN32

// Here every page and every setting is Sandboxie's: nothing is taken out of
// sight. What the other kinds of box have is below.

bool COptionsWindow::IsSbieTarget() { return true; }
void COptionsWindow::ApplyPlatform() {}
void COptionsWindow::ApplyPlatformColumns() {}
void COptionsWindow::LoadWineLists() {}
void COptionsWindow::SaveWineLists() {}

#else

#include "SettingsWindow.h"
#include "SandMan.h"
#include <QTreeWidget>
#include <QRegularExpression>
#include <QHostAddress>
#include <QMessageBox>
#include <QInputDialog>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QComboBox>
#include <QLineEdit>
#include <QFileDialog>
#include <QPushButton>
#include <QLabel>
#include <QStandardItemModel>
#include <QStandardPaths>

///////////////////////////////////////////////////////////////////////////////
// What of the options applies where
//
// The window is one for every kind of box this program manages: Sandboxie's
// on Windows, Wine prefixes, and - to come - boxes for programs of Linux.
// Much of it is about what only Windows has. Here, in one place, is said
// which pages and which settings a kind of box has; what it has not is
// taken out of sight, never out of the program. A setting that is not
// shown is not written either: the pages write what was changed.
//
// Wine: what happens inside the prefix - registry, windows, COM, the
// Windows security model - is Wine's own and the same for every box; a box
// is told apart from this system by its files and its network.
//
// Linux (to be filled in when that backend is): the files and network
// pages as for Wine; "IPC" and "Wnd" are the places where bus names,
// sockets and the display will go, "Job Object" where the limits of a
// control group will.
//

namespace {
	const int Sbie = 1;		// Sandboxie on Windows
	const int Wine = 2;		// Wine prefixes
	const int Linux = 4;	// programs of Linux
	const int All = Sbie | Wine | Linux;

	struct SWhere { QWidget* pWidget; int Where; };
}


// A heading may have been given an icon: the two then sit in a holder of their own, which goes with them.
static void HideSetting(QWidget* pWidget)
{
	pWidget->setVisible(false);
	pWidget->setProperty("hidden", true); // the search skips what is marked so
	QWidget* pHolder = pWidget->parentWidget();
	if (qobject_cast<QLabel*>(pWidget) && pHolder && qobject_cast<QHBoxLayout*>(pHolder->layout()) && pHolder->layout()->count() == 2) {
		QLabel* pIcon = qobject_cast<QLabel*>(pHolder->layout()->itemAt(0)->widget());
		if (pIcon && !pIcon->pixmap(Qt::ReturnByValue).isNull())
			pHolder->setVisible(false);
	}
}

bool COptionsWindow::IsSbieTarget()
{
	return theAPI->GetTarget() == CBoxAPI::eTargetWindows;
}

// The lists that have a column for the program a rule is for: there are no
// rules by program here, and none are offered. The firewall's first column
// stays, for the box that switches a rule on and off.
void COptionsWindow::ApplyPlatformColumns()
{
	if (IsSbieTarget())
		return;
	ui.treeFiles->setColumnHidden(1, true);
	ui.treeProxy->header()->resizeSection(0, 40);	// the check box alone: one proxy for all programs
	ui.treeCfgDump->header()->resizeSection(0, 220);	// Debug: the names are what one reads, the type is a word
	ui.treeCfgDump->header()->resizeSection(1, 110);
	ui.treeNetFw->setColumnHidden(0, false);
	ui.treeNetFw->headerItem()->setText(0, tr("On"));
	ui.treeNetFw->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	// the same for the filter on names: no program to choose, the first column is the switch of the line
	ui.treeDns->setColumnHidden(0, false);
	ui.treeDns->headerItem()->setText(0, tr("On"));
	ui.treeDns->headerItem()->setText(1, tr("Host name"));
	ui.treeDns->headerItem()->setText(2, tr("Answer with (empty: blocked)"));
	ui.treeDns->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	if (ui.treeDns->columnWidth(1) < 260)
		ui.treeDns->setColumnWidth(1, 260);
}

void COptionsWindow::ApplyPlatform()
{
	int Target = Sbie;
	switch (theAPI->GetTarget()) {
	case CBoxAPI::eTargetWine:	Target = Wine; break;
	case CBoxAPI::eTargetLinux:	Target = Linux; break;
	default: return; // all of it is Sandboxie's
	}

	if (Target == Wine)
		CreateWineTabs();

	// the half of the merged recovery page that is about immediate recovery
	QWidget* pImmediateRecovery = ui.gridLayout_56 ? ui.gridLayout_56->parentWidget() : NULL;

	const QList<SWhere> Pages = {
		// General Options
		{ ui.tabBoxBorder,			Sbie | Wine },		// on Windows drawn by this program; in a Wine box by the helper inside it
		{ ui.tabMigration,			Sbie },				// an overlay copies a file as a whole, in the kernel
		{ ui.tabRestrictions,		Sbie },
		{ ui.tabOtherRestrictions,	Sbie },
		// Security Options: the levels are the box type; the rest is Windows' security model
		{ ui.tabSecurity,			Sbie },
		// Program Control
		{ ui.tabForceProgs,			Sbie },
		{ ui.tabBreakout,			Sbie },
		// Resource Access
		{ ui.tabKeys,				Sbie },
		{ ui.tabIPC,				Sbie | Linux },
		{ ui.tabWnd,				Sbie | Linux },
		{ ui.tabCOM,				Sbie },
		// Network Options
		{ ui.tabNetFw,				Sbie | Wine | Linux },	// rules by address, port and protocol, for the box
		{ ui.tabDNS,				Sbie | Wine | Linux },	// names blocked or answered differently, for the box
		{ ui.tabNetProxy,			Sbie | Wine },		// all connections of the box through a proxy (SOCKS5)
		{ ui.tabNetConfig,			Sbie },
		// File Recovery
		{ pImmediateRecovery,		Sbie | Wine },		// a watch on the box's layer over the home folder
		// Various Options
		{ ui.tabOther,				Sbie },
		// Advanced Options
		{ ui.tabMisc,				Sbie },
		{ ui.tabProcesses,			Sbie },
		{ ui.tabPrivacy,			Sbie },
		{ ui.tabUsers,				Sbie },
		{ ui.tabTracing,			Sbie | Wine | Linux },	// what Wine can be told to say, and what the box's resolver sees
		{ ui.tabDebugConfig,		Sbie },
		// App Templates
		{ ui.tab_12,				Sbie },				// folders for the placeholders of Sandboxie's templates
		{ ui.tab_13,				Sbie },
	};

	const QList<SWhere> Settings = {
		// Box border: the frame itself is drawn in a Wine box - its colour, width, when it shows,
		// and the box's name on it. What it is not: see-through, a label of another kind or in
		// another place, kept off the task bar or out of captures.
		{ ui.label_75, Sbie }, { ui.spinBorderAlpha, Sbie }, { ui.chkBorderInsideMaximized, Sbie },
		{ ui.chkBorderLabelOnly, Sbie },	// (the box's name on the frame, and whether within or outside it, are drawn)
		{ ui.label_78, Sbie }, { ui.spinLabelWidth, Sbie }, { ui.btnBorderLabelFont, Sbie }, { ui.btnResetBorderLabelFont, Sbie },
		{ ui.lblBorderLabelFont, Sbie }, { ui.lblBorderLabelPlacement, Sbie }, { ui.cmbBorderLabelPlacement, Sbie },
		{ ui.lblBorderLabelPercent, Sbie }, { ui.spinBorderLabelPercent, Sbie }, { ui.lblBorderLabelText, Sbie }, { ui.cmbBorderLabelText, Sbie },
		{ ui.lblBorderMovement, Sbie }, { ui.cmbBorderMovement, Sbie }, { ui.btnBorderLabelHelp, Sbie },
		{ ui.lblBorderBehaviorTitle, Sbie }, { ui.lblBorderTaskbar, Sbie }, { ui.cmbBorderTaskbar, Sbie },
		{ ui.lblBorderCapture, Sbie }, { ui.cmbBorderCapture, Sbie },

		// Box Options
		{ ui.cmbBoxIndicator,		Sbie },	// a mark in the title of the box's windows; its label stays, for the icon button beside it
		// File Options
		{ ui.chkSeparateUserFolders, Sbie }, { ui.chkForceProtection, Sbie }, { ui.cmbVersion, Sbie }, { ui.lblScheme, Sbie },
		{ ui.chkUseVolumeSerialNumbers, Sbie }, { ui.lblImDisk, Sbie }, { ui.btnPassword, Sbie }, { ui.chkEncrypt, Sbie }, { ui.lblCrypto, Sbie },
		{ ui.chkRawDiskNotify, Sbie }, { ui.chkRawDiskRead, Sbie }, { ui.lblRawDisk, Sbie }, { ui.chkRamBox, Sbie }, { ui.chkAllowEfs, Sbie },
		{ ui.lblWhenEmpty, Sbie }, { ui.lblStructure, Sbie },
		// auto delete empties the box's home layer; the prefix and its snapshots are not what it takes away
		{ ui.lblAutoDeleteSnapshot, Sbie }, { ui.cmbAutoDeleteSnapshot, Sbie }, { ui.btnAutoDeleteSnapshots, Sbie },
		// Network: the box as a whole, not program by program
		{ ui.chkINetBlockMsg, Sbie }, { ui.chkINetBlockPrompt, Sbie }, { ui.btnAddINetProg, Sbie }, { ui.btnDelINetProg, Sbie },
		{ ui.label_11, Sbie }, { ui.treeINet, Sbie },
		// Firewall: the test of a rule against a program is the driver's
		{ ui.label_48, Sbie }, { ui.txtProgFwTest, Sbie }, { ui.label_49, Sbie }, { ui.txtPortFwTest, Sbie }, { ui.label_50, Sbie },
		{ ui.txtIPFwTest, Sbie }, { ui.label_51, Sbie }, { ui.cmbProtFwTest, Sbie }, { ui.btnClearFwTest, Sbie },
		// Access Policies: there are no rules by program
		{ ui.chkNoOpenForBox, Sbie }, { ui.chkCloseForBox, Sbie },
		// Start Restrictions
		{ ui.chkAlertBeforeStart, Sbie },
		// Triggers
		{ ui.btnAddAutoSvc, Sbie },
	};

	// Files: the rules are for the box as a whole - what it is given is put
	// in place when it starts, for all its programs alike.
	ApplyPlatformColumns();
	ui.label_7->setText(tr("Files and folders of this system an isolated box is given as they are (Open), shown without the right to change them (Read Only), "
		"kept from (Closed), or given an own, empty copy of (Box Only). Paths are those of this system; %HOME% stands for your home folder. "
		"Of two rules the one for the longer path holds for what is under it. The rules are those in force when the box starts, and an open box has none: it reaches everything."));
	ui.label_20->setText(tr("Box icon:"));
	// the button stood behind the field that is out of sight here: it goes where that field was, next to its label
	ui.gridLayout_8->removeWidget(ui.btnBoxIcon);
	ui.gridLayout_8->addWidget(ui.btnBoxIcon, 1, 3, 1, 6, Qt::AlignLeft | Qt::AlignVCenter);
	ui.radStartSelected->setText(tr("Allow only selected programs to start in this box."));
	ui.chkStartBlockMsg->setText(tr("Show a message when a program was ended for this"));
	ui.label_12->setText(tr("Network access of the box:"));
	ui.label_19->setWordWrap(true);
	ui.label_19->setText(tr("Host names the programs of the box do not get resolved, or get resolved to addresses given here. A name is taken as written; * stands for any run of characters, "
		"so *.example.com is every name below example.com. Several addresses are separated by semicolons. A box with such a filter gets a network connection and a resolver of its own "
		"(the packages passt and nftables are needed), and its programs cannot ask any other resolver; names looked up through a web service (DNS over HTTPS) are not seen. "
		"A firewall rule may name a host in place of an address as well. Changes hold from the next start of the box."));
	// Firewall: for the box as a whole
	ui.lblNoWfp->setWordWrap(true);
	{ QFont Font = ui.lblNoWfp->font(); Font.setBold(false); ui.lblNoWfp->setFont(Font); ui.lblNoWfp->setStyleSheet(QString()); }
	ui.lblNoWfp->setText(tr("Rules for all programs of the box: allow or block by port, address and protocol. What no rule speaks of is allowed, "
		"or refused when Network Access is set to block - the rules are then the exceptions, and looking up names needs a rule that allows port 53. "
		"Of two rules that fit, the one that says more holds. A box with rules gets a network connection of its own; this needs the packages passt and nftables, "
		"and a box whose rules cannot be put in place is not started. Rules hold from the next start of the box. "
		"An open box is changed in nothing else by this: its programs see this system as it is, but for the network."));
	if (ui.tabsInternet->indexOf(ui.tabINet) != -1)
		ui.tabsInternet->setTabText(ui.tabsInternet->indexOf(ui.tabINet), tr("Network Access"));
	// Sandboxie's words for what is the same here
	ui.chkShowForRun->setText(tr("Offer this box where a program is started in a box of one's choice"));
	ui.chkPinToTray->setText(tr("Always show this box in the tray icon's menu (pinned)"));
	ui.label_13->setText(tr("Templates add settings to the box: components to install, a Windows version, settings for particular programs, and what an isolated box may reach."));
	// Start restrictions: said as what they are here
	ui.label_4->setText(tr("Note: Wine starts programs itself, nothing outside it can keep one from starting. A program that may not run is ended as soon as it is seen, about a second after it started. "
		"While the setup steps of the box run, every program may."));
	ui.label_4->setWordWrap(true);
	ui.label_54->setVisible(false);
	ui.chkUseSpecificity->setVisible(false); // always so here
	HideSetting(ui.lblPolicy);	// nothing is left under it (marked so, it gets no icon)
	ui.chkPrivacy->setText(tr("Data protection: an empty home folder, but for the prefix and the box's folders"));
	// Data protection, as it is here (QWineAPI/WineAPI.h)
	ui.label_55->setText(tr("With data protection the box's programs see an empty home folder: only the prefix and the folders the box is given (Files tab) are there. "
		"The rest of the system they see as an isolated box does. The same as the box types \"with Data Protection\"."));

	// The ini editor: Sandboxie's list of its settings is what checks, explains and completes them; it
	// knows none of Wine's, and is not shipped with this program
	foreach(QWidget* pWidget, QList<QWidget*>({ ui.chkEnableTooltips, ui.chkEnableAutoCompletion, ui.chkValidateIniKeys }))
		HideSetting(pWidget);

	// Tracing: Sandboxie's driver sees every access; here Wine is told to say what it does, area by
	// area, and the box's resolver notes the names it is asked for. What has no counterpart goes.
	if (Target == Wine) {
		foreach(QWidget* pWidget, QList<QWidget*>({ ui.lblMonitor, ui.chkDisableMonitor, ui.chkCallTrace, ui.chkPipeTrace, ui.chkIpcTrace, ui.chkGuiTrace,
			ui.chkHookTrace, ui.chkErrTrace, ui.label_38 }))
			HideSetting(pWidget);
		ui.lblTracing->setText(tr("What the programs of this box do, written to the box's log and shown in the Trace Log"));
		// The heading sat in the first column alone and made it as wide as itself, pushing the boxes
		// to the middle of the page: it spans the page, and the first column is the indent under it.
		{
			QWidget* pHead = ui.lblTracing;
			if (ui.gridLayout_32->indexOf(pHead) == -1 && pHead->parentWidget() && ui.gridLayout_32->indexOf(pHead->parentWidget()) != -1)
				pHead = pHead->parentWidget(); // with its icon, in a holder of the two
			ui.gridLayout_32->removeWidget(pHead);
			ui.gridLayout_32->addWidget(pHead, 2, 0, 1, ui.gridLayout_32->columnCount());
			ui.gridLayout_32->setColumnMinimumWidth(0, 20);
			ui.gridLayout_32->setColumnStretch(0, 0);
		}
		ui.chkFileTrace->setText(tr("Files: every file opened, with its path and the result"));
		ui.chkKeyTrace->setText(tr("Registry: every key opened, and the values read and set"));
		ui.chkComTrace->setText(tr("COM objects created"));
		ui.chkDbgTrace->setText(tr("What programs write for a debugger"));
		ui.chkApiTrace->setText(tr("Every call into Windows' libraries (a great deal of output, and slow)"));
		ui.chkAutoRecovery->setText(tr("Offer files for recovery as soon as a program of the box has saved them (Immediate Recovery)"));
		ui.chkAutoRecovery->setToolTip(tr("For an isolated box, while it runs: a file saved into one of the folders above is offered at once. With no folders listed these are your desktop, documents, downloads, music, pictures and videos folders."));
		ui.chkNetFwTrace->setText(tr("Network connections: where the box's programs connect to, and what the firewall refused"));
		ui.chkNetFwTrace->setToolTip(tr("TCP and UDP, by address and port. Noted by the box's firewall, which the box is given for this: the packages passt and nftables are needed."));
		ui.gridLayout_32->removeWidget(ui.chkNetFwTrace);
		ui.gridLayout_32->addWidget(ui.chkNetFwTrace, 8, 1, 1, 4);	// where the GUI trace was, under the host names
		ui.chkDnsTrace->setText(tr("Host names looked up (DNS)"));
		ui.chkDnsTrace->setToolTip(tr("Noted by a resolver of the box's own, which the box is given for this: the packages passt and nftables are needed."));
		m_pImageTrace = new QCheckBox(tr("Libraries loaded, and whether Wine's own or a Windows one"));
		connect(m_pImageTrace, SIGNAL(clicked(bool)), this, SLOT(OnAdvancedChanged()));
		ui.gridLayout_32->addWidget(m_pImageTrace, 5, 1, 1, 4);		// where the pipe trace was
		ui.gridLayout_32->removeWidget(ui.chkDnsTrace);
		ui.gridLayout_32->addWidget(ui.chkDnsTrace, 7, 1, 1, 4);	// where the IPC trace was
		ui.gridLayout_32->removeWidget(ui.label_26);
		ui.label_26->setWordWrap(true);
		ui.label_26->setText(tr("These hold for programs started after they were set. Errors are written to the log in any case. "
			"The log is the file .wineboxie/programs.log in the box's folder (the box's menu, Box Content, Show Log); with the Trace Log switched on in the View menu, what is added to it is shown there as it comes."));
		ui.gridLayout_32->addWidget(ui.label_26, 14, 1, 1, 4);		// below them all
	}

	// Resource limits: Sandboxie's job object is a control group here. The tab moves out of the
	// Security Options, which go as a whole, to the Advanced Options; what is about job objects
	// themselves, and the limit per process (which a control group has not), stays out of sight.
	if (Target == Wine || Target == Linux) {
		ui.tabsAdvanced->insertTab(1, ui.tabJob, CSandMan::GetIcon("Job"), tr("Resource Limits"));
		foreach(QWidget* pWidget, QList<QWidget*>({ ui.lblJob, ui.chkAddToJob, ui.chkNestedJobs, ui.label_63, ui.label_53, ui.txtSingleMemory, ui.lblSingleMemory }))
			HideSetting(pWidget);
		ui.lblLimit->setText(tr("Limits on what the programs of this box may use, all of them together"));
		ui.label_56->setText(tr("Memory:"));
		ui.label_86->setText(tr("Processes and threads:"));
		ui.label_cpu_limit->setText(tr("Processor time (% of all processors):"));
		ui.txtTotalMemory->setToolTip(tr("In bytes, or with a unit: 512M, 8G; empty: no limit. A program that needs more than is left is ended by the system; nothing is moved to swap space to get around the limit."));
		ui.txtTotalNumber->setToolTip(tr("Empty: no limit. Threads count as well as processes: Wine alone uses some dozens, a program easily a hundred."));
		ui.txtCpuRateLimit->setToolTip(tr("1 to 100; empty: no limit. 100 is all processors of this computer fully used."));
		// What is left laid out again: Sandboxie's grid keeps the places of what is hidden, and has
		// the units in columns of their own. A label, the field, the unit - three columns.
		if (QGridLayout* pGrid = ui.gridLayout_50) {
			while (QLayoutItem* pItem = pGrid->takeAt(0)) {
				if (!pItem->widget()) delete pItem;	// the spacers
				else delete pItem;					// the widget stays, as a child of the tab
			}
			for (int i = 0; i < 8; i++) { pGrid->setColumnStretch(i, 0); pGrid->setRowStretch(i, 0); }
			QFont Bold = ui.lblLimit->font();
			Bold.setBold(true);
			ui.lblLimit->setFont(Bold);
			pGrid->addWidget(ui.lblLimit, 0, 0, 1, 3);
			int Row = 1;
			for (const auto& Line : QList<QList<QWidget*>>({ { ui.label_56, ui.txtTotalMemory, ui.lblTotalMemory },
					{ ui.label_86, ui.txtTotalNumber, ui.lblTotalNumber }, { ui.label_cpu_limit, ui.txtCpuRateLimit, ui.lblCpuRateLimit } })) {
				pGrid->addWidget(Line[0], Row, 0);
				Line[1]->setMaximumWidth(160);
				pGrid->addWidget(Line[1], Row, 1);
				pGrid->addWidget(Line[2], Row, 2);
				Row++;
			}
			pGrid->setColumnStretch(2, 1);
			QString Note = tr("The limits are those of a control group of your session's systemd, in which every program of the box is started. They hold from the next program started, and for what runs in the box already. "
				"A box whose limits cannot be put in force is not started.");
			QString Why = theAPI->CheckLimitSupport();
			if (!Why.isEmpty())
				Note += "\n\n" + tr("On this system: %1.").arg(Why);
			QLabel* pNote = new QLabel(Note);
			pNote->setWordWrap(true);
			pGrid->addWidget(pNote, Row++, 0, 1, 3);
			pGrid->addItem(new QSpacerItem(0, 0, QSizePolicy::Minimum, QSizePolicy::Expanding), Row, 0);
		}
	}

	// "Not ended by Terminate All" is on a page that is Sandboxie's (compatibility), and holds
	// here as well: it is put with the other settings on how a box stops.
	if (Target != Sbie)
		ui.gridLayout_17->addWidget(ui.chkNoPanic, ui.gridLayout_17->rowCount(), 0, 1, 2);

	// The border of a Wine box frames the window in front: "all windows" is not offered.
	// And a line on who draws it, and what that needs.
	if (Target == Wine) {
		for (int i = ui.cmbBoxBorder->count() - 1; i >= 0; i--) {
			if (ui.cmbBoxBorder->itemData(i).toString().startsWith("all"))
				ui.cmbBoxBorder->removeItem(i);
		}
		if (QGridLayout* pGrid = qobject_cast<QGridLayout*>(ui.tabBoxBorder->layout())) {
			QString Note = tr("The frame is drawn inside Wine, by the helper this program keeps in every running box, around the window of the box that is in front. "
				"It is there while this program runs. Changes show at once.");
			if (theAPI->GetGlobalSettings()->GetText("WineHelper").compare("n", Qt::CaseInsensitive) == 0)
				Note += "\n\n" + tr("The helper is switched off in the global settings (Wine page): no frame is drawn until it is switched on there.");
			QLabel* pNote = new QLabel(Note);
			pNote->setWordWrap(true);
			pGrid->addWidget(pNote, pGrid->rowCount(), 0, 1, pGrid->columnCount());
		}
	}

	// The network of a Wine box beyond switching it off: rules on connections need a certificate in force,
	// a filter on names, a proxy and ports passed on one with the network option as well - as the service
	// has it (BoxDaemon/BoxUp.cpp). Shown, but not to be changed, without; what is set stays.
	if (Target == Wine) {
		bool bCert = g_CertInfo.active;
		bool bNetOption = bCert && g_CertInfo.opt_net;
		QString NeedsCert = tr("This needs a supporter certificate. Switching the network of an open box off does not.");
		QString NeedsNetOption = tr("This needs a supporter certificate with the network option.");
		SetPageUsable(ui.tabNetFw, bCert, NeedsCert);
		SetSettingUsable(ui.chkNetFwTrace, bCert, NeedsCert);
		SetPageUsable(ui.tabDNS, bNetOption, NeedsNetOption);
		SetPageUsable(ui.tabNetProxy, bNetOption, NeedsNetOption);
		SetPageUsable(m_pForwardTree ? m_pForwardTree->parentWidget() : NULL, bNetOption, NeedsNetOption);
		SetSettingUsable(ui.chkDnsTrace, bNetOption, NeedsNetOption);
	}

	// A page that is not for this kind of box is taken out of its tabs and
	// kept, unseen: what refers to it still finds it.
	QWidget* pUnseen = new QWidget(this);
	pUnseen->setVisible(false);
	foreach(const SWhere& Page, Pages) {
		if (Page.pWidget && !(Page.Where & Target))
			Page.pWidget->setParent(pUnseen);
	}
	foreach(const SWhere& Setting, Settings) {
		if (Setting.pWidget && !(Setting.Where & Target))
			HideSetting(Setting.pWidget);
	}
}

///////////////////////////////////////////////////////////////////////////////
// Tabs of a Wine box that Sandboxie's window has no place for

static QTreeWidget* MakeListTab(QTabWidget* pTabs, const QIcon& Icon, const QString& Title, const QString& About, const QStringList& Columns, QPushButton** ppAdd, QPushButton** ppRemove)
{
	QWidget* pTab = new QWidget();
	QGridLayout* pLayout = new QGridLayout(pTab);
	QLabel* pAbout = new QLabel(About);
	pAbout->setWordWrap(true);
	pLayout->addWidget(pAbout, 0, 0, 1, 2);
	QTreeWidget* pTree = new QTreeWidget();
	pTree->setHeaderLabels(Columns);
	pTree->setRootIsDecorated(false);
	pTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
	pLayout->addWidget(pTree, 1, 0, 3, 1);
	*ppAdd = new QPushButton(COptionsWindow::tr("Add"));
	*ppRemove = new QPushButton(COptionsWindow::tr("Remove"));
	pLayout->addWidget(*ppAdd, 1, 1);
	pLayout->addWidget(*ppRemove, 2, 1);
	pLayout->setRowStretch(3, 1);
	pLayout->setColumnStretch(0, 1);
	pTabs->addTab(pTab, Icon, Title);
	return pTree;
}

void COptionsWindow::CreateWineTabs()
{
	if (m_pForwardTree)
		return;
	QPushButton* pAdd;
	QPushButton* pRemove;

	m_pForwardTree = MakeListTab(ui.tabsInternet, CSandMan::GetIcon("Port"), tr("Port Forwarding"),
		tr("Ports of this system passed on into the box, for a program in it that is to be reached from outside. A box with a network of its own - one with firewall rules, "
		   "a filter on names, a proxy or a port named here - is reached by nothing else. Changes hold from the next start of the box."),
		QStringList() << tr("Port here") << tr("Port in the box") << tr("Protocol") << tr("Address here"), &pAdd, &pRemove);
	connect(pAdd, &QPushButton::clicked, this, [this]() { OnAddForward(); });
	connect(pRemove, &QPushButton::clicked, this, [this]() {
		qDeleteAll(m_pForwardTree->selectedItems());
		m_WineListsChanged = true;
		OnOptChanged();
	});

	m_pDriveTree = MakeListTab(ui.tabsAccess, CSandMan::GetIcon("Disk"), tr("Drives"),
		tr("Folders of this system the box has as drives of its Windows - a stick, a disk, any folder - and images of discs (ISO), for an old game that wants its CD. "
		   "The box may read and write a folder, whatever its kind; an image only read. A drive appears with the next program started; an isolated box that is running "
		   "has to be ended and started again to see it."),
		QStringList() << tr("Drive") << tr("Folder or image") << tr("Type"), &pAdd, &pRemove);
	connect(pAdd, &QPushButton::clicked, this, [this]() { OnAddDrive(); });
	connect(pRemove, &QPushButton::clicked, this, [this]() {
		qDeleteAll(m_pDriveTree->selectedItems());
		m_WineListsChanged = true;
		OnOptChanged();
	});

	// The proxy: one for the box as a whole.
	ui.chkProxyResolveHostnames->setVisible(false);
	ui.btnMoveProxyUp->setVisible(false);
	ui.btnMoveProxyDown->setVisible(false);
	ui.chkUseProxyThreads->setVisible(false); // how Sandboxie's library does it in a Windows process
	ui.treeProxy->headerItem()->setText(1, tr("Address"));
	ui.treeProxy->headerItem()->setText(6, tr("Bypass"));
	// at the top, in the place of Sandboxie's line, as on the other tabs
	ui.label_180->setText(tr("All TCP connections of the box go through this proxy - SOCKS5, or a web proxy where the address is written http://... - but for the addresses and names listed under Bypass; anything else but questions for names does not leave the box. "
		"One proxy, for all programs of the box. Names are looked up by the proxy, not by this system. The box gets a network connection of its own for this "
		"(the packages passt and nftables are needed). Changes hold from the next start of the box."));
	ui.label_180->setWordWrap(true);
	ui.treeProxy->headerItem()->setText(0, QString());	// the check box alone: one proxy for all programs
}

// "8080:80;Protocol=TCP;Address=127.0.0.1" in its parts; a line that is not of this shape is shown as it is.
static QTreeWidgetItem* MakeForwardItem(const QString& Line)
{
	QTreeWidgetItem* pItem = new QTreeWidgetItem();
	pItem->setData(0, Qt::UserRole, Line);
	QStringList Parts = Line.split(';');
	QString Ports = Parts.value(0).trimmed();
	pItem->setText(0, Ports.section(':', 0, 0));
	pItem->setText(1, Ports.contains(':') ? Ports.section(':', 1) : COptionsWindow::tr("the same"));
	QString Protocol = COptionsWindow::tr("TCP and UDP"), Address = COptionsWindow::tr("all");
	for (int i = 1; i < Parts.size(); i++) {
		QString Name = Parts[i].section('=', 0, 0).trimmed().toLower(), Value = Parts[i].section('=', 1).trimmed();
		if (Name == "protocol") Protocol = Value.toUpper();
		else if (Name == "address") Address = Value;
	}
	pItem->setText(2, Protocol);
	pItem->setText(3, Address);
	return pItem;
}

// "D:/folder;Type=cdrom" in its parts
static QString DriveTypeText(const QString& Type)
{
	if (Type == "cdrom")	return COptionsWindow::tr("CD-ROM");
	if (Type == "floppy")	return COptionsWindow::tr("Floppy disk");
	if (Type == "network")	return COptionsWindow::tr("Network drive");
	return COptionsWindow::tr("Disk");
}

static QTreeWidgetItem* MakeDriveItem(const QString& Line)
{
	QTreeWidgetItem* pItem = new QTreeWidgetItem();
	pItem->setData(0, Qt::UserRole, Line);
	pItem->setText(0, Line.left(2).toUpper());
	QString Path = Line.section(';', 0, 0).mid(2);
	pItem->setText(1, Path);
	pItem->setText(2, DriveTypeText(CWineAPI::DriveType(Line)));
	if (QFileInfo(Path).isFile())
		pItem->setToolTip(1, COptionsWindow::tr("An image of a disc: mounted for the box, read only."));
	return pItem;
}

void COptionsWindow::LoadWineLists()
{
	if (!m_pForwardTree)
		return;
	m_pForwardTree->clear();
	foreach(const QString& Line, m_pBox->GetTextList("NetworkForwardPort", m_Template))
		m_pForwardTree->addTopLevelItem(MakeForwardItem(Line));
	m_pDriveTree->clear();
	foreach(const QString& Line, m_pBox->GetTextList("BoxDrive", m_Template))
		m_pDriveTree->addTopLevelItem(MakeDriveItem(Line));
	m_WineListsChanged = false;
}

void COptionsWindow::SaveWineLists()
{
	if (!m_pForwardTree)
		return;
	QStringList Forwards, Drives;
	for (int i = 0; i < m_pForwardTree->topLevelItemCount(); i++)
		Forwards.append(m_pForwardTree->topLevelItem(i)->data(0, Qt::UserRole).toString());
	for (int i = 0; i < m_pDriveTree->topLevelItemCount(); i++)
		Drives.append(m_pDriveTree->topLevelItem(i)->data(0, Qt::UserRole).toString());
	WriteTextList("NetworkForwardPort", Forwards);
	WriteTextList("BoxDrive", Drives);
	m_WineListsChanged = false;
}

void COptionsWindow::OnAddForward()
{
	QDialog Dialog(this);
	Dialog.setWindowTitle(tr("Pass a Port on into the Box"));
	Dialog.setMinimumWidth(460);
	QFormLayout* pForm = new QFormLayout(&Dialog);
	QLineEdit* pPorts = new QLineEdit();
	pPorts->setPlaceholderText(tr("8080, or a range: 5000-5010"));
	QLineEdit* pBoxPorts = new QLineEdit();
	pBoxPorts->setPlaceholderText(tr("the same"));
	QComboBox* pProtocol = new QComboBox();
	pProtocol->addItem(tr("TCP and UDP"), QString());
	pProtocol->addItem("TCP", "TCP");
	pProtocol->addItem("UDP", "UDP");
	QLineEdit* pAddress = new QLineEdit();
	pAddress->setPlaceholderText(tr("all; 127.0.0.1 for this computer alone"));
	pForm->addRow(tr("Port of this system:"), pPorts);
	pForm->addRow(tr("Port in the box:"), pBoxPorts);
	pForm->addRow(tr("Protocol:"), pProtocol);
	pForm->addRow(tr("On the address:"), pAddress);
	QDialogButtonBox* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	pForm->addRow(pButtons);
	connect(pButtons, &QDialogButtonBox::accepted, &Dialog, &QDialog::accept);
	connect(pButtons, &QDialogButtonBox::rejected, &Dialog, &QDialog::reject);
	pPorts->setFocus();
	for (;;) {
		if (theGUI->SafeExec(&Dialog) != QDialog::Accepted)
			return;
		static const QRegularExpression Range("^[1-9][0-9]{0,4}(-[1-9][0-9]{0,4})?$");
		QString Ports = pPorts->text().trimmed(), BoxPorts = pBoxPorts->text().trimmed(), Address = pAddress->text().trimmed();
		if (!Range.match(Ports).hasMatch() || (!BoxPorts.isEmpty() && !Range.match(BoxPorts).hasMatch())) {
			QMessageBox::warning(this, "Sandboxie-Plus", tr("A port is a number from 1 to 65535, or a range of them: 5000-5010."));
			continue;
		}
		if (!Address.isEmpty() && QHostAddress(Address).isNull()) {
			QMessageBox::warning(this, "Sandboxie-Plus", tr("%1 is not an address of this system.").arg(Address));
			continue;
		}
		QString Line = Ports + (BoxPorts.isEmpty() ? QString() : ":" + BoxPorts);
		if (!pProtocol->currentData().toString().isEmpty())
			Line += ";Protocol=" + pProtocol->currentData().toString();
		if (!Address.isEmpty())
			Line += ";Address=" + Address;
		m_pForwardTree->addTopLevelItem(MakeForwardItem(Line));
		m_WineListsChanged = true;
		OnOptChanged();
		return;
	}
}

void COptionsWindow::OnAddDrive()
{
	// a letter no drive of the list has yet, nor the prefix of its own (Wine gives it this system's
	// media and devices); C: is the prefix's own, Z: is Wine's for the whole system
	QString Devices = theAPI->GetPrefixView(m_pBox->GetName()) + "/dosdevices";
	QStringList Letters;
	for (char Letter = 'D'; Letter <= 'Y'; Letter++) {
		bool bUsed = false;
		for (int i = 0; i < m_pDriveTree->topLevelItemCount(); i++)
			bUsed |= m_pDriveTree->topLevelItem(i)->text(0).startsWith(QChar(Letter));
		QFileInfo Own(Devices + "/" + QChar(Letter).toLower() + ":");
		if (Own.isSymLink() || Own.exists()) {
			bool bOurs = false;	// one the service made for a drive of the list
			for (int i = 0; i < m_pDriveTree->topLevelItemCount(); i++)
				bOurs |= m_pDriveTree->topLevelItem(i)->text(0).startsWith(QChar(Letter));
			bUsed |= !bOurs;
		}
		if (!bUsed)
			Letters.append(QString(QChar(Letter)) + ":");
	}
	if (Letters.isEmpty())
		return;

	QDialog Dialog(this);
	Dialog.setWindowTitle(tr("Add a Drive to the Box"));
	Dialog.setMinimumWidth(520);
	QFormLayout* pForm = new QFormLayout(&Dialog);
	QComboBox* pKind = new QComboBox();
	pKind->addItem(tr("A folder of this system"), false);
	pKind->addItem(tr("An image of a disc (ISO)"), true);
	// an image is mounted by the service with fuseiso; without it there is nothing to offer
	bool bCanMount = !QStandardPaths::findExecutable("fuseiso").isEmpty();
	if (!bCanMount) {
		if (QStandardItemModel* pModel = qobject_cast<QStandardItemModel*>(pKind->model())) {
			pModel->item(1)->setEnabled(false);
			pModel->item(1)->setToolTip(tr("Images are mounted with fuseiso, which is not installed (package fuseiso)."));
		}
	}
	QWidget* pPathRow = new QWidget();
	QHBoxLayout* pPathLayout = new QHBoxLayout(pPathRow);
	pPathLayout->setContentsMargins(0, 0, 0, 0);
	QLineEdit* pPath = new QLineEdit();
	QPushButton* pBrowse = new QPushButton(tr("Browse..."));
	pPathLayout->addWidget(pPath);
	pPathLayout->addWidget(pBrowse);
	QComboBox* pType = new QComboBox();
	pType->addItem(DriveTypeText(QString()), QString());
	pType->addItem(DriveTypeText("cdrom"), "cdrom");
	pType->addItem(DriveTypeText("floppy"), "floppy");
	pType->addItem(DriveTypeText("network"), "network");
	pType->setToolTip(tr("What Windows programs are told the drive is. A game that checks for its disc wants a CD-ROM."));
	QComboBox* pLetter = new QComboBox();
	pLetter->addItems(Letters);
	pForm->addRow(tr("Drive of:"), pKind);
	pForm->addRow(tr("Folder or image:"), pPathRow);
	pForm->addRow(tr("Type:"), pType);
	pForm->addRow(tr("Letter in the box:"), pLetter);
	QDialogButtonBox* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	pForm->addRow(pButtons);
	connect(pButtons, &QDialogButtonBox::accepted, &Dialog, &QDialog::accept);
	connect(pButtons, &QDialogButtonBox::rejected, &Dialog, &QDialog::reject);
	connect(pKind, qOverload<int>(&QComboBox::currentIndexChanged), &Dialog, [pKind, pType, pPath]() {
		bool bImage = pKind->currentData().toBool();
		pPath->clear();
		pType->setCurrentIndex(pType->findData(bImage ? "cdrom" : ""));
		pType->setEnabled(!bImage);	// an image is a disc
	});
	connect(pBrowse, &QPushButton::clicked, &Dialog, [this, pKind, pPath]() {
		QString Path = pKind->currentData().toBool()
			? QFileDialog::getOpenFileName(this, tr("Select the image of a disc"), QDir::homePath(), tr("Images of discs (*.iso *.ISO);;All files (*)"))
			: QFileDialog::getExistingDirectory(this, tr("Select the folder the box is to have as a drive"), QDir::homePath());
		if (!Path.isEmpty())
			pPath->setText(Path);
	});
	for (;;) {
		if (theGUI->SafeExec(&Dialog) != QDialog::Accepted)
			return;
		QString Path = QDir::cleanPath(pPath->text().trimmed());
		bool bImage = pKind->currentData().toBool();
		if (!QDir::isAbsolutePath(Path) || (bImage ? !QFileInfo(Path).isFile() : !QFileInfo(Path).isDir())) {
			QMessageBox::warning(this, "Sandboxie-Plus", bImage ? tr("Select an image of a disc, a file of this system.") : tr("Select a folder of this system."));
			continue;
		}
		if (Path.contains(';')) {
			QMessageBox::warning(this, "Sandboxie-Plus", tr("A path with a ';' in it cannot be a drive of the box."));
			continue;
		}
		QString Line = pLetter->currentText() + Path;
		QString Type = pType->currentData().toString();
		if (!Type.isEmpty())
			Line += ";Type=" + Type;
		m_pDriveTree->addTopLevelItem(MakeDriveItem(Line));
		m_WineListsChanged = true;
		OnOptChanged();
		return;
	}
}

///////////////////////////////////////////////////////////////////////////////
// What can be had, and what not
//

// A page that is not to be changed: all on it greyed out, and a line at its top that says why,
// in plain colours. What it held stays, and comes back when the page may be changed again.
void COptionsWindow::SetPageUsable(QWidget* pPage, bool bUsable, const QString& Why)
{
	if (!pPage || !pPage->layout())
		return;
	QLabel* pNote = pPage->findChild<QLabel*>("wb_unusable_note", Qt::FindDirectChildrenOnly);
	if (!pNote) {
		if (bUsable)
			return; // nothing to undo
		pNote = new QLabel(pPage);
		pNote->setObjectName("wb_unusable_note");
		pNote->setWordWrap(true);
		QFont Font = pNote->font();
		Font.setBold(true);
		pNote->setFont(Font);
		// at the top: a grid moves down by a row, a box layout takes it first
		if (QGridLayout* pGrid = qobject_cast<QGridLayout*>(pPage->layout())) {
			struct SItem { QLayoutItem* pItem; int Row, Col, RowSpan, ColSpan; };
			QList<SItem> Items;
			for (int i = pGrid->count() - 1; i >= 0; i--) {
				SItem Item;
				pGrid->getItemPosition(i, &Item.Row, &Item.Col, &Item.RowSpan, &Item.ColSpan);
				Item.pItem = pGrid->takeAt(i);
				Items.append(Item);
			}
			QMap<int, int> Stretch;
			for (int r = 0; r < pGrid->rowCount(); r++)
				Stretch[r] = pGrid->rowStretch(r);
			foreach(const SItem& Item, Items)
				pGrid->addItem(Item.pItem, Item.Row + 1, Item.Col, Item.RowSpan, Item.ColSpan);
			for (auto I = Stretch.begin(); I != Stretch.end(); ++I) {
				pGrid->setRowStretch(I.key(), 0);
				pGrid->setRowStretch(I.key() + 1, I.value());
			}
			pGrid->addWidget(pNote, 0, 0, 1, qMax(1, pGrid->columnCount()));
		}
		else if (QBoxLayout* pBox = qobject_cast<QBoxLayout*>(pPage->layout()))
			pBox->insertWidget(0, pNote);
		else
			pNote->move(0, 0);
	}
	pNote->setText(Why);
	pNote->setVisible(!bUsable);
	foreach(QWidget* pChild, pPage->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
		if (pChild != pNote)
			pChild->setEnabled(bUsable);
	}
}

// One setting: greyed out, and why as its tooltip; its own tooltip again when it may be changed.
void COptionsWindow::SetSettingUsable(QWidget* pWidget, bool bUsable, const QString& Why)
{
	if (!pWidget)
		return;
	if (!pWidget->property("wb_tip").isValid())
		pWidget->setProperty("wb_tip", pWidget->toolTip());
	pWidget->setEnabled(bUsable);
	pWidget->setToolTip(bUsable ? pWidget->property("wb_tip").toString() : Why);
}

// An open box does not isolate: what is only of use where a box does is shown, but not to be changed.
// The box's own home layer is what recovery watches and auto delete empties, and an open box has none.
void COptionsWindow::ApplyOpenBox()
{
#ifdef PRODUCT_WINEBOXIE
	if (theAPI->GetTarget() != CBoxAPI::eTargetWine || m_Template)
		return;
	bool bIsolated = m_bWineIsolated;
	QString Why = tr("No effect in an open box: it does not isolate. What is set here is kept, for when the box is made an isolated one.");
	SetPageUsable(ui.tabRecovery, bIsolated, Why);
	SetPageUsable(ui.tabFiles, bIsolated, Why);
	SetSettingUsable(ui.chkAutoEmpty, bIsolated, Why);
	SetSettingUsable(ui.chkPrivacy, bIsolated, Why);
	SetSettingUsable(m_pOpenLinks, bIsolated, tr("An open box does not isolate: its links always go to this system's browser and mail program."));
	SetSettingUsable(ui.btnAddRecoveryCmd, bIsolated, Why);	// the trigger On File Recovery
	// and file recovery as what a double-click does
	if (QStandardItemModel* pModel = qobject_cast<QStandardItemModel*>(ui.cmbDblClick->model())) {
		int Index = ui.cmbDblClick->findData("!recovery");
		if (QStandardItem* pItem = Index != -1 ? pModel->item(Index) : NULL) {
			pItem->setEnabled(bIsolated || ui.cmbDblClick->currentIndex() == Index);
			pItem->setToolTip(bIsolated ? QString() : Why);
		}
	}
	ApplyOpenBoxTemplates();
#endif
}

// The templates of what an isolated box may reach are file rules; the one that takes the network away holds in an open box too.
void COptionsWindow::ApplyOpenBoxTemplates()
{
#ifdef PRODUCT_WINEBOXIE
	if (theAPI->GetTarget() != CBoxAPI::eTargetWine || m_Template)
		return;
	QString Why = tr("No effect in an open box: it does not isolate.");
	for (int i = 0; i < ui.treeTemplates->topLevelItemCount(); i++) {
		QTreeWidgetItem* pItem = ui.treeTemplates->topLevelItem(i);
		if (pItem->data(0, Qt::UserRole).toString().compare("WineIsolation", Qt::CaseInsensitive) != 0)
			continue;
		if (pItem->data(1, Qt::UserRole).toString().compare("Template_IsoNoNetwork", Qt::CaseInsensitive) == 0)
			continue;
		pItem->setDisabled(!m_bWineIsolated);
		pItem->setToolTip(1, m_bWineIsolated ? QString() : Why);
	}
#endif
}

#endif
