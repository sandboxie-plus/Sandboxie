#include "stdafx.h"
#include "SettingsWindow.h"

#ifdef _WIN32

// Here every page and every setting is Sandboxie's: nothing is taken out of
// sight. What the other kinds of box have is below.

void CSettingsWindow::ApplyPlatform() {}

#else

#include "SandMan.h"
#include "WineRunnersPage.h"

///////////////////////////////////////////////////////////////////////////////
// What of the global settings applies where
//
// As for the box options (OptionsPlatform.cpp): one window for every kind
// of box, and here the one place that says what a kind has. What it has
// not is taken out of sight and left in the program.
//
// Wine: there is no driver and no service to configure, no Explorer to add
// menus to, no programs to force into a box or to watch for outside one.
// What is about this program's own windows, the tray, the run menu, the
// certificate, templates and the ini file stays.
//

namespace {
	const int Sbie = 1;		// Sandboxie on Windows
	const int Wine = 2;		// Wine prefixes
	const int Linux = 4;	// programs of Linux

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

void CSettingsWindow::ApplyPlatform()
{
	int Target = Sbie;
	switch (theAPI->GetTarget()) {
	case CBoxAPI::eTargetWine:	Target = Wine; break;
	case CBoxAPI::eTargetLinux:	Target = Linux; break;
	default: return; // all of it is Sandboxie's
	}

	const QList<SWhere> Pages = {
		{ ui.tabAddons,			Sbie },				// drivers and tools for Windows
		{ ui.tabDiagnostics,	Sbie },				// Sandboxie's troubleshooting scripts
		{ ui.tabControl,		Sbie },				// alerts for, and forcing of, programs outside a box
		{ ui.tabAppCompat,		Sbie },				// a scan of this system's software; a box is looked at by itself
	};

	// Keys that work everywhere on the desktop: a program can take them under X11, not under
	// Wayland - there they are set in the desktop's own shortcut settings, see below.
	bool bCanTakeKeys = QGuiApplication::platformName().compare("xcb", Qt::CaseInsensitive) == 0;
	int Keys = bCanTakeKeys ? (Sbie | Wine | Linux) : Sbie;

	const QList<SWhere> Settings = {
		// General Options: keys that work everywhere on the desktop are Windows' to give
		{ ui.chkPanic, Keys }, { ui.keyPanic, Keys }, { ui.chkTop, Keys }, { ui.keyTop, Keys },
		{ ui.chkPauseForce, Sbie }, { ui.keyPauseForce, Sbie }, { ui.chkSuspend, Keys }, { ui.keySuspend, Keys },
		{ ui.chkSandboxUrls, Sbie }, { ui.chkSkipUAC, Sbie }, { ui.chkUseW11Style, Sbie },
		{ ui.chkRandomGuidName, Sbie },				// random names for new boxes: not offered for Wine boxes
		// Notifications
		{ ui.lblMessages, Sbie }, { ui.treeMessages, Sbie }, { ui.btnAddMessage, Sbie }, { ui.btnDelMessage, Sbie }, { ui.label_12, Sbie },
		{ ui.chkSilentMode, Sbie }, { ui.chkCopyProgress, Sbie },
		// Shell integration: Explorer's menus and the boxed desktop
		{ ui.chkShellMenu2, Sbie }, { ui.chkShellMenu3, Sbie }, { ui.chkShellMenu4, Sbie },
		{ ui.lblDesktop, Sbie }, { ui.chkDeskAutoSwitch, Sbie }, { ui.chkDeskQuickSwitch, Sbie }, { ui.chkSvcStart, Sbie },
		// Interface
		{ ui.chkHideCore, Sbie }, { ui.chkHide, Sbie },
		// Updater
		{ m_pUpdaterPage->Option("Options/CheckForAddons"), Sbie }, { m_pUpdaterPage->Option("Options/CheckForIssues"), Sbie },
		// Advanced: where the registry and the objects of a box are kept, and what the driver does
		{ ui.label_16, Sbie }, { ui.regRoot, Sbie }, { ui.label_17, Sbie }, { ui.ipcRoot, Sbie }, { ui.chkAutoRoot, Sbie },
		{ ui.lblBoxFeatures, Sbie }, { ui.chkSbieAll, Sbie }, { ui.chkObjCb, Sbie }, { ui.chkLockBox, Sbie }, { ui.chkWin32k, Sbie },
		{ ui.chkWFP, Sbie }, { ui.chkSbieLogon, Sbie }, { ui.chkSbieUAC, Sbie },
		// the ini's protection is the driver's to enforce
		{ ui.lblProtection, Sbie }, { ui.label_30, Sbie }, { ui.btnSetPassword, Sbie }, { ui.chkAdminOnly, Sbie },
		{ ui.chkPassRequired, Sbie }, { ui.chkAdminOnlyFP, Sbie }, { ui.chkClearPass, Sbie },
	};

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

	// What only this kind has: the Wines to run programs with, right after the general options.
	if (Target == Wine)
	{
		CWineRunnersPage* pRunners = new CWineRunnersPage(false, this);
		foreach(QWidget* pChild, pRunners->findChildren<QWidget*>())
			pChild->setProperty("pending_value_excluded", true); // it writes at once
		ui.tabs->insertTab(1, pRunners, CSandMan::GetIcon("Software"), tr("Wine"));
	}

	// What the keys do, as commands: for the shortcut settings of the desktop, which work
	// in every session, and are the only way under Wayland.
	if (QGridLayout* pGrid = qobject_cast<QGridLayout*>(ui.chkPanic->parentWidget()->layout())) {
		QString Program = QCoreApplication::applicationFilePath();
		if (Program.contains(' ')) Program = "\"" + Program + "\"";
		QLabel* pCommands = new QLabel((bCanTakeKeys
			? tr("The same can be put on keys in your desktop's own shortcut settings, with these commands:")
			: tr("In this session (Wayland) a program cannot take keys for itself. Put these commands on keys in your desktop's own shortcut settings:"))
			+ QString("<br><tt>%1 -op </tt>").arg(Program.toHtmlEscaped())
			+ tr("<tt>TerminateAll</tt> (end all boxed programs), <tt>SuspendAll</tt>, <tt>ResumeAll</tt>, <tt>ShowWindow</tt> (bring this window to the front)"));
		pCommands->setTextFormat(Qt::RichText);
		pCommands->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
		pCommands->setWordWrap(true);
		pGrid->addWidget(pCommands, pGrid->rowCount(), 0, 1, pGrid->columnCount());
	}

	// Under Wayland a program is not told where its windows are and cannot put them anywhere.
	if (QGuiApplication::platformName().startsWith("wayland", Qt::CaseInsensitive))
		ui.tabWindowLocation->setParent(pUnseen);

	ui.chkAutoStart->setText(tr("Start Wineboxie when you log in"));
	ui.chkShellMenu->setText(tr("Add 'Run Sandboxed' to the file manager's context menu"));
	ui.chkShellMenu->setToolTip(tr("For programs of Windows and their installers: an entry in Dolphin's menu, a script for Files (Nautilus), and an entry under \"Open With\" for every other file manager."));
	if (ui.tabsShell->indexOf(ui.tabWindows) != -1)
		ui.tabsShell->setTabText(ui.tabsShell->indexOf(ui.tabWindows), tr("Desktop"));
}

#endif
