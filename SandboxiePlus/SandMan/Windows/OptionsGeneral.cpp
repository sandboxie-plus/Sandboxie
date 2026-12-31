#include "stdafx.h"
#include <QDesktopServices>
#include <QStyledItemDelegate>
#include "OptionsWindow.h"
#include "BorderFontDialog.h"
#include "SandMan.h"
#include "SettingsWindow.h"
#include "../MiscHelpers/Common/Settings.h"
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/ComboInputDialog.h"
#include "../MiscHelpers/Common/SettingsWidgets.h"
#include "Helpers/WinAdmin.h"
#include "Helpers/WinHelper.h"
#include "Windows/BoxImageWindow.h"
#ifdef PRODUCT_WINEBOXIE
#include "WinePresetPage.h"
#include "WineSetupPage.h"
#include "WineEnvPage.h"
#include "WineDebugPage.h"
#include "WineDllPage.h"
#include "WineGamingPage.h"
#include "WineDisplayPage.h"
#include "../Brand.h"
#include "WineProgramDialog.h"
#endif
#include "AddonManager.h"
#include "../Views/SbieView.h"
#ifdef _WIN32
#include "../../../SandboxieTools/ImBox/ImBox.h"
#endif
#include "../QSbieAPI/Sandboxie/BoxBorder.h"
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QSignalBlocker>
#include <QGuiApplication>
#include <QSet>
#include <QStyle>
#include <functional>

class CCertBadge: public QLabel
{
public:
	CCertBadge(bool bAdvanced, QWidget* parent = NULL): QLabel(parent) 
	{
		m_bAdvanced = bAdvanced;
		setPixmap(QPixmap(":/Actions/Cert.png").scaled(16, 16, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
		if(bAdvanced)
			setToolTip(COptionsWindow::tr("This option requires an active <b>advanced</b> supporter certificate"));
		else
			setToolTip(COptionsWindow::tr("This option requires an active supporter certificate"));
		setCursor(Qt::PointingHandCursor);
	}

protected:
	void mousePressEvent(QMouseEvent* event)
	{
		if(m_bAdvanced && g_CertInfo.active)
			theGUI->OpenUrl(QUrl("https://sandboxie-plus.com/go.php?to=sbie-upgrade-cert"));
		else
			theGUI->OpenUrl(QUrl("https://sandboxie-plus.com/go.php?to=sbie-get-cert"));
	}
	bool m_bAdvanced;
};

// The badge and its option sit in a holder of their own: an option taken out
// of sight (where a kind of box has it not, OptionsPlatform.cpp) takes the
// holder and its badge with it, whether before or after the badge was added.
class CCertBadgeHolder: public QWidget
{
public:
	CCertBadgeHolder(QWidget* pOption): m_pOption(pOption)
	{
		pOption->installEventFilter(this);
	}

	void Follow()
	{
		// hidden on purpose; a widget being moved into a layout is hidden for a moment too
		setVisible(!(m_pOption->isHidden() && m_pOption->testAttribute(Qt::WA_WState_ExplicitShowHide)));
	}

protected:
	bool eventFilter(QObject* pObject, QEvent* pEvent)
	{
		if (pObject == m_pOption && (pEvent->type() == QEvent::ShowToParent || pEvent->type() == QEvent::HideToParent))
			Follow();
		return QWidget::eventFilter(pObject, pEvent);
	}

	QWidget* m_pOption;
};

void COptionsWindow__AddCertIcon(QWidget* pOriginalWidget, bool bAdvanced = false)
{
	CCertBadgeHolder* pWidget = new CCertBadgeHolder(pOriginalWidget);
	QHBoxLayout* pLayout = new QHBoxLayout(pWidget);
	pLayout->setContentsMargins(0, 0, 0, 0);
	pLayout->setSpacing(0);
	pLayout->addWidget(new CCertBadge(bAdvanced));
	pLayout->setAlignment(Qt::AlignLeft);
	pOriginalWidget->parentWidget()->layout()->replaceWidget(pOriginalWidget, pWidget);
	pLayout->insertWidget(0, pOriginalWidget);
	pWidget->Follow();
}

void COptionsWindow::CreateGeneral()
{
	ui.cmbBoxIndicator->addItem(tr("Don't alter the window title"), "-");
	ui.cmbBoxIndicator->addItem(tr("Display [#] indicator only"), "n");
	ui.cmbBoxIndicator->addItem(tr("Display box name in title"), "y");

	ui.cmbBoxBorderText->addItem(tr("Don't show in border"), "no");
	ui.cmbBoxBorderText->addItem(tr("Show within the border"), "in");
	ui.cmbBoxBorderText->addItem(tr("Show outside the border"), "out");
	ui.cmbBorderLabelPlacement->addItem(tr("Top"), "top");
	ui.cmbBorderLabelPlacement->addItem(tr("Bottom"), "bottom");
	ui.cmbBorderLabelPlacement->addItem(tr("Left"), "left");
	ui.cmbBorderLabelPlacement->addItem(tr("Right"), "right");
	ui.cmbBorderLabelText->addItem(tr("Stacked upright letters"), "stacked");
	ui.cmbBorderLabelText->addItem(tr("Stacked (compact)"), "stacked-compact");
	ui.cmbBorderLabelText->addItem(tr("Rotated down"), "rotated");
	ui.cmbBorderLabelText->addItem(tr("Rotated up"), "mirrored");
	ui.cmbBorderMovement->addItem(tr("Fixed"), "fixed");
	ui.cmbBorderMovement->addItem(tr("Adaptive (same edge)"), "adaptive");
	ui.cmbBorderMovement->addItem(tr("Adaptive (opposite edge)"), "adaptive-opposite");
	ui.cmbBorderMovement->addItem(tr("Adaptive (any edge)"), "adaptive-any");
	ui.cmbBorderTaskbar->addItem(tr("Use inherited/default setting"), "");
	ui.cmbBorderTaskbar->addItem(tr("Avoid covering the taskbar"), "y");
	ui.cmbBorderTaskbar->addItem(tr("Allow covering the taskbar"), "n");
	ui.cmbBorderCapture->addItem(tr("Use inherited/automatic setting"), "");
	ui.cmbBorderCapture->addItem(tr("Hide border and label from capture"), "y");
	ui.cmbBorderCapture->addItem(tr("Include border and label in capture"), "n");

	ui.cmbBoxBorder->addItem(tr("Border disabled"), "off");
	ui.cmbBoxBorder->addItem(tr("Show only when title is in focus"), "ttl");
	ui.cmbBoxBorder->addItem(tr("Always show (focused window only)"), "on");
	ui.cmbBoxBorder->addItem(tr("Show for all windows in this box"), "all");
	QString outsideSuffix = tr(" (outside)");
	ui.cmbBoxBorder->addItem(tr("Show only when title is in focus") + outsideSuffix, "ttloutside");
	ui.cmbBoxBorder->addItem(tr("Always show (focused window only)") + outsideSuffix, "onoutside");
	ui.cmbBoxBorder->addItem(tr("Show for all windows in this box") + outsideSuffix, "alloutside");

	ui.cmbAutoDeleteSnapshot->addItem(tr("Active snapshot"), "Current");
	ui.cmbAutoDeleteSnapshot->addItem(tr("Default snapshot"), "Default");
	ui.cmbAutoDeleteSnapshot->setToolTip(tr("Selects the snapshot restored by SandMan after automatic deletion. The active state may be the empty sandbox rather than a saved snapshot."));
	ui.btnAutoDeleteSnapshots->setIcon(CSandMan::GetIcon("Snapshots"));
	connect(ui.btnAutoDeleteSnapshots, &QToolButton::clicked, this, [this]() {
		auto pBox = m_pBox.objectCast<CSandBox>();
		if (!pBox.isNull())
			theGUI->GetBoxView()->ShowSnapshots(pBox);
	});


#ifndef _WIN32
	// a Wine prefix and nothing more; the others are levels of isolation on top
	ui.cmbBoxType->addItem(theGUI->GetBoxIcon(CSandBoxPlus::eOpen), tr("Open Box (no isolation)"), (int)CSandBoxPlus::eOpen);
#endif
	ui.cmbBoxType->addItem(theGUI->GetBoxIcon(CSandBoxPlus::eHardenedPlus), tr("Hardened Sandbox with Data Protection"), (int)CSandBoxPlus::eHardenedPlus);
	ui.cmbBoxType->addItem(theGUI->GetBoxIcon(CSandBoxPlus::eHardened), tr("Security Hardened Sandbox"), (int)CSandBoxPlus::eHardened);
	ui.cmbBoxType->addItem(theGUI->GetBoxIcon(CSandBoxPlus::eDefaultPlus), tr("Sandbox with Data Protection"), (int)CSandBoxPlus::eDefaultPlus);
	ui.cmbBoxType->addItem(theGUI->GetBoxIcon(CSandBoxPlus::eDefault), tr("Standard Isolation Sandbox (Default)"), (int)CSandBoxPlus::eDefault);
	//ui.cmbBoxType->addItem(theGUI->GetBoxIcon(CSandBoxPlus::eInsecure), tr("INSECURE Configuration (please change)"), (int)CSandBoxPlus::eInsecure);
	ui.cmbBoxType->addItem(theGUI->GetBoxIcon(CSandBoxPlus::eAppBoxPlus), tr("Application Compartment with Data Protection"), (int)CSandBoxPlus::eAppBoxPlus);
	ui.cmbBoxType->addItem(theGUI->GetBoxIcon(CSandBoxPlus::eAppBox), tr("Application Compartment"), (int)CSandBoxPlus::eAppBox);

#ifndef _WIN32
	// The list of a combo box is drawn like a menu by the styles here, and menus go without
	// icons where the desktop says so. The type's icon is what tells the types apart: with a
	// delegate of its own the list is drawn as a list, icons and all.
	ui.cmbBoxType->setItemDelegate(new QStyledItemDelegate(ui.cmbBoxType));
#endif

	connect(ui.lblBoxInfo, SIGNAL(linkActivated(const QString&)), theGUI, SLOT(OpenUrl(const QString&)));

	ui.lblSupportCert->setVisible(false);
	if (!g_CertInfo.active)
	{
		ui.lblSupportCert->setVisible(true);
		connect(ui.lblSupportCert, SIGNAL(linkActivated(const QString&)), theGUI, SLOT(OpenUrl(const QString&)));

		for (int i = 0; i < ui.cmbBoxType->count(); i++)
		{
			int BoxType = ui.cmbBoxType->itemData(i, Qt::UserRole).toInt();
#ifdef _WIN32
			bool disabled = BoxType != CSandBoxPlus::eDefault;
#else
			bool disabled = BoxType != CSandBoxPlus::eOpen; // every isolated type needs the certificate
#endif

			QStandardItemModel* model = qobject_cast<QStandardItemModel*>(ui.cmbBoxType->model());
			QStandardItem* item = model->item(i);
			item->setFlags(disabled ? item->flags() & ~Qt::ItemIsEnabled : item->flags() | Qt::ItemIsEnabled);
		}
	}

	if (!g_CertInfo.opt_sec) {
		QWidget* ExWidgets[] = { ui.chkSecurityMode, ui.chkLockDown, ui.chkRestrictDevices, ui.chkPrivacy, ui.chkUseSpecificity, ui.chkNoSecurityIsolation, ui.chkNoSecurityFiltering, ui.chkHostProtect, NULL };
		for (QWidget** ExWidget = ExWidgets; *ExWidget != NULL; ExWidget++)
			COptionsWindow__AddCertIcon(*ExWidget);
	}
	if (!g_CertInfo.active)
		COptionsWindow__AddCertIcon(ui.chkRamBox, true);
	if (!g_CertInfo.opt_enc) {
		COptionsWindow__AddCertIcon(ui.chkConfidential, true);
		COptionsWindow__AddCertIcon(ui.chkEncrypt, true);
		COptionsWindow__AddCertIcon(ui.chkAllowEfs, true);
	}


	m_HoldBoxType = false;

	connect(ui.cmbBoxType, SIGNAL(currentIndexChanged(int)), this, SLOT(OnBoxTypChanged()));

	connect(ui.chkSecurityMode, SIGNAL(clicked(bool)), this, SLOT(UpdateBoxType()));
	connect(ui.chkPrivacy, SIGNAL(clicked(bool)), this, SLOT(UpdateBoxType()));
	connect(ui.chkNoSecurityIsolation, SIGNAL(clicked(bool)), this, SLOT(UpdateBoxType()));
	//connect(ui.chkNoSecurityFiltering, SIGNAL(clicked(bool)), this, SLOT(UpdateBoxType()));

	
	ui.btnBorderColor->setPopupMode(QToolButton::MenuButtonPopup);
	ui.btnBorderColor->setStyle(QStyleFactory::create("Fusion"));
	QMenu* pColorMenu = new QMenu(this);
	QMenu* pIconMenu = new QMenu(this);
	ui.btnBoxIcon->setPopupMode(QToolButton::InstantPopup);
	ui.btnBoxIcon->setMenu(pIconMenu);

	QWidgetAction* pActionWidget = new QWidgetAction(this);
	QWidget* pIconWidget = new QWidget(this);
	QHBoxLayout* pIconLayout = new QHBoxLayout(pIconWidget);
	pIconLayout->setContentsMargins(0, 0, 0, 0);
	m_pUseIcon = new QCheckBox(tr("Custom icon"));
	connect(m_pUseIcon, SIGNAL(clicked(bool)), this, SLOT(OnUseIcon(bool)));
	pIconLayout->addWidget(m_pUseIcon);
	m_pPickIcon = new QToolButton(this);
	m_pPickIcon->setText("...");
	connect(m_pPickIcon, SIGNAL(clicked(bool)), this, SLOT(OnPickIcon()));
	pIconLayout->addWidget(m_pPickIcon);
    pActionWidget->setDefaultWidget(pIconWidget);
	pIconMenu->addAction(pActionWidget);

	QWidget* pSliderWidget = new QWidget(this);
	QHBoxLayout* pSliderLayout = new QHBoxLayout(pSliderWidget);
	pSliderLayout->setContentsMargins(0, 0, 0, 0);
	pSliderLayout->setSpacing(0);
	m_pColorSlider = new QSlider(Qt::Horizontal, this);
	m_pColorSlider->setMinimum(0);
	m_pColorSlider->setMaximum(359);
	m_pColorSlider->setMinimumHeight(16);
	m_pColorSlider->setMinimumWidth(120);
	connect(m_pColorSlider, SIGNAL(valueChanged(int)), this, SLOT(OnColorSlider(int)));
	m_pColorReset = new QToolButton(this);
	m_pColorReset->setText(QChar(0x21BA));
	connect(m_pColorReset, SIGNAL(clicked(bool)), this, SLOT(OnColorReset()));
	int maxButtonWidth = qMax(m_pPickIcon->sizeHint().width(), m_pColorReset->sizeHint().width());
	m_pPickIcon->setMinimumWidth(maxButtonWidth);
	m_pColorReset->setMinimumWidth(maxButtonWidth);
	pSliderLayout->addWidget(m_pColorSlider);
	pSliderLayout->addWidget(m_pColorReset);
	pActionWidget = new QWidgetAction(this);
    pActionWidget->setDefaultWidget(pSliderWidget);
	pColorMenu->addAction(pActionWidget);
	ui.btnBorderColor->setMenu(pColorMenu);

	connect(ui.cmbBoxIndicator, SIGNAL(currentIndexChanged(int)), this, SLOT(OnGeneralChanged()));
	connect(ui.cmbBoxBorder, SIGNAL(currentIndexChanged(int)), this, SLOT(OnGeneralChanged()));
	connect(ui.cmbBoxBorderText, SIGNAL(currentIndexChanged(int)), this, SLOT(OnGeneralChanged()));
	connect(ui.cmbBorderLabelPlacement, SIGNAL(currentIndexChanged(int)), this, SLOT(OnGeneralChanged()));
	connect(ui.spinBorderLabelPercent, SIGNAL(valueChanged(int)), this, SLOT(OnGeneralChanged()));
	connect(ui.cmbBorderLabelText, SIGNAL(currentIndexChanged(int)), this, SLOT(OnGeneralChanged()));
	ui.btnBorderLabelHelp->setIcon(ui.btnBorderLabelHelp->style()->standardIcon(QStyle::SP_MessageBoxInformation));
	ui.btnBorderLabelHelp->setToolTip("<qt>" + ui.btnBorderLabelHelp->toolTip().toHtmlEscaped() + "</qt>");
	connect(ui.btnBorderLabelHelp, &QToolButton::clicked, this, [this]() {
		QToolTip::showText(ui.btnBorderLabelHelp->mapToGlobal(QPoint(0, ui.btnBorderLabelHelp->height())),
			ui.btnBorderLabelHelp->toolTip(), ui.btnBorderLabelHelp);
	});
	connect(ui.cmbBorderMovement, SIGNAL(currentIndexChanged(int)), this, SLOT(OnGeneralChanged()));
	connect(ui.cmbBorderTaskbar, SIGNAL(currentIndexChanged(int)), this, SLOT(OnGeneralChanged()));
	connect(ui.cmbBorderCapture, SIGNAL(currentIndexChanged(int)), this, SLOT(OnGeneralChanged()));
	connect(ui.btnBorderColor, SIGNAL(clicked(bool)), this, SLOT(OnPickColor()));
	connect(ui.spinBorderWidth, SIGNAL(valueChanged(int)), this, SLOT(OnGeneralChanged()));
	connect(ui.spinBorderAlpha, SIGNAL(valueChanged(int)), this, SLOT(OnGeneralChanged()));
	connect(ui.spinLabelWidth, SIGNAL(valueChanged(double)), this, SLOT(OnBorderLabelSizeChanged(double)));
	ui.btnBorderLabelFont->setIcon(CSandMan::GetIcon("Font"));
	ui.btnResetBorderLabelFont->setIcon(CSandMan::GetIcon("ResetFont"));
	ui.lblBorderLabelFont->installEventFilter(this);
	connect(ui.btnBorderLabelFont, SIGNAL(clicked(bool)), this, SLOT(OnSelectBorderLabelFont()));
	connect(ui.btnResetBorderLabelFont, SIGNAL(clicked(bool)), this, SLOT(OnResetBorderLabelFont()));
	connect(ui.chkBorderLabelOnly, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkBorderInsideMaximized, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkShowForRun, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkPinToTray, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));

#ifdef PRODUCT_WINEBOXIE
	// Wineboxie: in the empty line under the box type
	m_pPortableBox = new QCheckBox(tr("Portable box: keep a copy of this box's settings in its folder"));
	m_pPortableBox->setToolTip(tr("The copy is updated whenever the settings change. A box folder carrying one brings its settings along when it is imported, on this or another machine."));
	ui.label_58->hide();
	connect(m_pPortableBox, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));

	// Which Wine the box runs with, and what kind of prefix a new one becomes.
	m_pWineRunner = new QComboBox();
	m_pWineRunner->setToolTip(tr("The Wine installation programs in this box are run with. More are found in ~/.local/share/xanasoft/wineboxie/runners and in the folders named by RunnerPath in the global settings."));
	m_pWineArch = new QComboBox();
	m_pWineArch->addItem(tr("Wine's default"), "");
	m_pWineArch->addItem(tr("64 bit (win64)"), "win64");
	m_pWineArch->addItem(tr("32 bit (win32)"), "win32");
	connect(m_pWineRunner, SIGNAL(currentIndexChanged(int)), this, SLOT(OnGeneralChanged()));
	connect(m_pWineArch, SIGNAL(currentIndexChanged(int)), this, SLOT(OnGeneralChanged()));

	// In the page's own grid, so that the label lines up with the others and the fields with theirs:
	// "Wine:" under "Box Type Preset:", the two fields where the type's field is, and the box under
	// them where the other boxes of the page begin.
	// (on the Wine page since 2026-12-08, see below)
	QWidget* pWineBox = new QWidget();
	QHBoxLayout* pWineLayout = new QHBoxLayout(pWineBox);
	pWineLayout->setContentsMargins(0, 0, 0, 0);
	pWineLayout->addWidget(m_pWineRunner, 1);
	pWineLayout->addWidget(new QLabel(tr("Prefix:")));
	pWineLayout->addWidget(m_pWineArch);

	// The box for "portable" goes under them, where the other boxes of the page begin. The grid has no
	// row left there: the two texts below (what the type is, and the note on the certificate) share
	// one row from now on, and the box takes the row that frees.
	QWidget* pTexts = new QWidget();
	QVBoxLayout* pTextsLayout = new QVBoxLayout(pTexts);
	pTextsLayout->setContentsMargins(0, 0, 0, 0);
	ui.gridLayout_8->removeWidget(ui.lblBoxInfo);
	ui.gridLayout_8->removeWidget(ui.lblSupportCert);
	pTextsLayout->addWidget(ui.lblBoxInfo);
	pTextsLayout->addWidget(ui.lblSupportCert);
	// (with the box for "portable": Wine's own questions when the prefix is made, and where the box is)
	m_pAskMono = new QCheckBox(tr("Let Wine ask about Mono and Gecko when the prefix is made"));
	m_pAskMono->setToolTip(tr("Wine offers to fetch its replacements for the .NET Framework (Mono) and for Internet Explorer's engine (Gecko) in a window of its own while a new prefix is made, and the first program waits for the answer. "
		"Without this the prefix is made without the questions; both can be chosen as components under App Templates."));
	connect(m_pAskMono, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	m_pWineMenus = new QCheckBox(tr("Let Wine add its own menu entries and file types"));
	m_pWineMenus->setToolTip(tr("Wine's menu builder: for each program a box installs it writes an entry into this system's menu and onto the desktop, and registers the program for the file types it opens, "
		"so that a file manager opens them with it. Where Wineboxie puts the boxes' programs into the menu and onto the desktop itself (global settings), "
		"Wine's is turned off in all boxes, its entries being the same ones once more; a box whose programs are to open files from the file manager needs it."));
	connect(m_pWineMenus, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	m_pOpenLinks = new QCheckBox(tr("Open web and mail links outside the box"));
	m_pOpenLinks->setToolTip(tr("A link a program opens - a web page, a mail address - goes to this system's browser or mail program, which runs outside the box. "
		"Without this an isolated box keeps them: nothing is opened, and Messages says what was asked for."));
	connect(m_pOpenLinks, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	QWidget* pBoxes = new QWidget();
	QVBoxLayout* pBoxesLayout = new QVBoxLayout(pBoxes);
	pBoxesLayout->setContentsMargins(0, 0, 0, 0);
	pBoxesLayout->addWidget(m_pPortableBox);

	if (!m_Template) {
		CSandBoxPtr pOwnBox = theAPI->GetBoxByName(m_pBox->GetName());
		QString Folder = pOwnBox ? pOwnBox->GetFileRoot() : QString();
		if (!Folder.isEmpty()) {
			// Where the box is: told, not changed here - that is decided when the box is made.
			QWidget* pFolder = new QWidget();
			QHBoxLayout* pFolderLayout = new QHBoxLayout(pFolder);
			pFolderLayout->setContentsMargins(0, 0, 0, 0);
			QString Shown = Folder;
			if (Shown.startsWith(QDir::homePath() + "/")) Shown = "~" + Shown.mid(QDir::homePath().length());
			QLabel* pPath = new QLabel(tr("Box folder: %1").arg(Shown));
			pPath->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
			pPath->setToolTip(Folder);
			QPushButton* pShow = new QPushButton(tr("Show in File Manager"));
			pShow->setProperty("pending_value_excluded", true);
			connect(pShow, &QPushButton::clicked, this, [Folder]() {
				if (QFileInfo(Folder).isDir())
					QDesktopServices::openUrl(QUrl::fromLocalFile(Folder));
				else
					QMessageBox::information(theGUI, "Wineboxie", tr("The folder is made when the first program is started in the box:\n%1").arg(Folder));
			});
			pFolderLayout->addWidget(pPath, 1);
			pFolderLayout->addWidget(pShow);
			pBoxesLayout->addWidget(pFolder);
		}
	}
	ui.gridLayout_8->addWidget(pBoxes, 10, 1, 1, 13);
	ui.gridLayout_8->addWidget(pTexts, 11, 1, 1, 13);

	// What is Wine's about the box, each where it is looked for. A page is
	// read when it is turned to; it is told apart by itself, not by its
	// number: pages that do not apply are taken out of the tabs later.
	if (!m_Template) {
		auto AddPage = [](QTabWidget* pTabs, QWidget* pPage, const QString& Icon, const QString& Title, const std::function<void()>& Reload) {
			pTabs->addTab(pPage, CSandMan::GetIcon(Icon), Title);
			// these pages write what is changed at once: nothing in them is ever "not yet applied"
			foreach(QWidget* pChild, pPage->findChildren<QWidget*>())
				pChild->setProperty("pending_value_excluded", true);
			QObject::connect(pTabs, &QTabWidget::currentChanged, pPage, [pTabs, pPage, Reload](int Index) { if (pTabs->widget(Index) == pPage) Reload(); });
		};
		// A page of its own, after General Options, for what is Wine's about the box - built the way
		// the window's other pages are (a grid with tabs in it), so that showTab finds what is in it.
		QWidget* pWinePage = new QWidget();
		QGridLayout* pWineGrid = new QGridLayout(pWinePage);
		QTabWidget* pWineTabs = new QTabWidget();
		pWineGrid->addWidget(pWineTabs, 0, 0);
		ui.tabs->insertTab(1, pWinePage, QIcon(BrandAppIcon()), tr("Wine"));
		// first the Wine itself: which one, what kind of prefix, which Windows it plays
		QWidget* pMain = new QWidget();
		QVBoxLayout* pMainLayout = new QVBoxLayout(pMain);
		QLabel* pMainInfo = new QLabel(tr("The Wine the programs of this box run with, and what Windows they see. "
			"More Wines are installed in the global settings, on the Wine page."));
		pMainInfo->setWordWrap(true);
		pMainLayout->addWidget(pMainInfo);
		if (CWineAPI::IsDefaultPrefixBox(m_pBox->GetName())) {
			QLabel* pDefaultInfo = new QLabel(tr("<b>This is Wine's own default prefix, ~/.wine</b>, the one plain \"wine\" uses outside Wineboxie too. "
				"So it runs with the system's Wine, stays an open box, and has no snapshots."));
			pDefaultInfo->setWordWrap(true);
			pMainLayout->addWidget(pDefaultInfo);
		}
		QFormLayout* pMainForm = new QFormLayout();
		pMainForm->addRow(tr("Wine:"), pWineBox);
		m_pWineWindows = new QComboBox();
		m_pWineWindows->addItem(tr("Wine's default"), "");
		const QList<QPair<QString, QString>> Versions = { { "Windows 11", "win11" }, { "Windows 10", "win10" }, { "Windows 8.1", "win81" }, { "Windows 8", "win8" },
			{ "Windows 7", "win7" }, { "Windows Vista", "vista" }, { "Windows XP", "winxp" }, { "Windows 2000", "win2k" }, { "Windows 98", "win98" } };
		for (const auto& V : Versions)
			m_pWineWindows->addItem(V.first, V.second);
		m_pWineWindows->setToolTip(tr("What Windows the box's programs are told they run on. A program of the run menu can have its own (its Settings)."));
		connect(m_pWineWindows, SIGNAL(currentIndexChanged(int)), this, SLOT(OnGeneralChanged()));
		pMainForm->addRow(tr("Windows version:"), m_pWineWindows);
		pMainLayout->addLayout(pMainForm);
		pMainLayout->addWidget(m_pAskMono);
		pMainLayout->addWidget(m_pWineMenus);
		pMainLayout->addWidget(m_pOpenLinks);
		pMainLayout->addStretch(1);
		pWineTabs->addTab(pMain, QIcon(BrandAppIcon()), tr("Wine"));
		// how its programs are shown, and in which language
		CWineDisplayPage* pDisplayPage = m_pWineDisplay = new CWineDisplayPage(m_pBox);
		AddPage(pWineTabs, pDisplayPage, "Desktop", tr("Display and Language"), [pDisplayPage]() { pDisplayPage->Reload(); });
		// Gamescope, MangoHud, GameMode and the like, for the games of the box
		CWineGamingPage* pGamingPage = m_pWineGaming = new CWineGamingPage(m_pBox);
		AddPage(pWineTabs, pGamingPage, "Monitor", tr("Gaming"), [pGamingPage]() { pGamingPage->Reload(); });
		// what its programs are started with
		CWineEnvPage* pEnvPage = m_pWineEnv = new CWineEnvPage(m_pBox);
		AddPage(pWineTabs, pEnvPage, "Advanced", tr("Environment"), [pEnvPage]() { pEnvPage->Reload(); });
		// which version of a library its programs get: Wine's own or the Windows file
		CWineDllPage* pDllPage = m_pWineDlls = new CWineDllPage(m_pBox);
		AddPage(pWineTabs, pDllPage, "Dll", tr("DLL Overrides"), [pDllPage]() { pDllPage->Reload(); });
		// the box's settings of Wine against what is in its prefix - for when something is off
		CWinePresetPage* pPresetPage = new CWinePresetPage(m_pBox->GetName());
		AddPage(pWineTabs, pPresetPage, "RegEdit", tr("Settings in the Prefix"), [pPresetPage]() { pPresetPage->Reload(); });
		// what is changed on them is written with the rest of the options, on OK or Apply
		connect(pDisplayPage, &CWineDisplayPage::Changed, this, &COptionsWindow::OnGeneralChanged);
		connect(pGamingPage, &CWineGamingPage::Changed, this, &COptionsWindow::OnGeneralChanged);
		connect(pEnvPage, &CWineEnvPage::Changed, this, &COptionsWindow::OnGeneralChanged);
		// What is for finding out why a program fails, in one place: the first page of Advanced
		// Options, Debug. Its choices that are environment variables are lines of the page above.
		CWineDebugPage* pDebugPage = m_pWineDebug = new CWineDebugPage(m_pBox, pEnvPage);
		ui.tabsDebug->insertTab(0, pDebugPage, CSandMan::GetIcon("Bug"), tr("Wine Debugging"));
		ui.tabsDebug->setCurrentIndex(0);
		foreach(QWidget* pChild, pDebugPage->findChildren<QWidget*>())
			pChild->setProperty("pending_value_excluded", true);
		connect(pDebugPage, &CWineDebugPage::Changed, this, &COptionsWindow::OnGeneralChanged);
		connect(pDllPage, &CWineDllPage::Changed, this, &COptionsWindow::OnGeneralChanged);
		// App Templates: the setup steps the templates bring, and what became of them.
		CWineSetupPage* pSetupPage = new CWineSetupPage(m_pBox->GetName());
		AddPage(ui.tabsTemplates, pSetupPage, "Software", tr("Setup Steps"), [pSetupPage]() { pSetupPage->Reload(); });
	}
#endif

	connect(ui.cmbDblClick, SIGNAL(currentIndexChanged(int)), this, SLOT(OnActionChanged()));

	connect(ui.chkSecurityMode, SIGNAL(clicked(bool)), this, SLOT(OnSecurityMode()));
	connect(ui.chkLockDown, SIGNAL(clicked(bool)), this, SLOT(OnSecurityMode()));
	connect(ui.chkRestrictDevices, SIGNAL(clicked(bool)), this, SLOT(OnSecurityMode()));

	connect(ui.chkDropRights, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkFakeElevation, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkMsiExemptions, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkACLs, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	
	connect(ui.chkBlockSpooler, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkOpenSpooler, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkPrintToFile, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));

	connect(ui.chkOpenProtectedStorage, SIGNAL(clicked(bool)), this, SLOT(OnPSTChanged()));
	connect(ui.chkOpenCredentials, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
#ifdef INSIDER_BUILD
	connect(ui.chkCloseClipBoard, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
#endif
	//connect(ui.chkBlockCapture, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkProtectPower, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkVmRead, SIGNAL(clicked(bool)), this, SLOT(OnVmRead()));
	connect(ui.chkVmReadNotify, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	//connect(ui.chkOpenSmartCard, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	//connect(ui.chkOpenBluetooth, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));

	ui.cmbVersion->addItem(tr("Version 1"));
	ui.cmbVersion->addItem(tr("Version 2"));

	auto pBoxEx = m_pBox.objectCast<CSandBoxPlus>();
	bool bEmpty = pBoxEx ? pBoxEx->IsEmpty() : true;
	ui.lblWhenEmpty->setVisible(!bEmpty);
	ui.lblScheme->setEnabled(bEmpty);
	ui.cmbVersion->setEnabled(bEmpty);
	ui.chkSeparateUserFolders->setEnabled(bEmpty);
	ui.chkUseVolumeSerialNumbers->setEnabled(bEmpty);

	connect(ui.cmbVersion, SIGNAL(currentIndexChanged(int)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkSeparateUserFolders, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkUseVolumeSerialNumbers, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));

	connect(ui.chkRamBox, SIGNAL(clicked(bool)), this, SLOT(OnDiskChanged()));
	connect(ui.chkEncrypt, SIGNAL(clicked(bool)), this, SLOT(OnDiskChanged()));
	connect(ui.chkForceProtection, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkUserOperation, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkCoverBar, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.btnPassword, SIGNAL(clicked(bool)), this, SLOT(OnSetPassword()));

	bool bImDiskReady = theGUI->IsImDiskReady();
	ui.lblImDisk->setVisible(!bImDiskReady);
	connect(ui.lblImDisk, SIGNAL(linkActivated(const QString&)), theGUI, SLOT(OpenUrl(const QString&)));
	QObject::connect(theGUI->GetAddonManager(), &CAddonManager::AddonInstalled, this, [=] {
		if (!theGUI->GetAddonManager()->GetAddon("ImDisk", CAddonManager::eInstalled).isNull()) {
			ui.lblImDisk->setVisible(false);
			ui.chkRamBox->setEnabled(bEmpty);
			ui.chkEncrypt->setEnabled(bEmpty);
			ui.lblCrypto->setEnabled(true);
		}
	});
	ui.chkRamBox->setEnabled(bImDiskReady && bEmpty);
	ui.chkEncrypt->setEnabled(bImDiskReady && bEmpty);
	ui.lblCrypto->setEnabled(bImDiskReady);

	connect(ui.txtCopyLimit, SIGNAL(textChanged(const QString&)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkCopyLimit, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkCopyPrompt, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkNoCopyWarn, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkDenyWrite, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkNoCopyMsg, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));

	connect(ui.btnAddCopy, SIGNAL(clicked(bool)), this, SLOT(OnAddCopyRule()));
	connect(ui.btnDelCopy, SIGNAL(clicked(bool)), this, SLOT(OnDelCopyRule()));
	connect(ui.treeCopy, SIGNAL(itemDoubleClicked(QTreeWidgetItem*, int)), this, SLOT(OnCopyItemDoubleClicked(QTreeWidgetItem*, int)));
	connect(ui.treeCopy, SIGNAL(itemSelectionChanged()), this, SLOT(OnCopySelectionChanged()));
	connect(ui.treeCopy, SIGNAL(itemChanged(QTreeWidgetItem*, int)), this, SLOT(OnCopyChanged(QTreeWidgetItem*, int)));
	connect(ui.chkShowCopyTmpl, SIGNAL(clicked(bool)), this, SLOT(OnShowCopyTmpl()));

	connect(ui.chkProtectBox, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkAutoEmpty, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.cmbAutoDeleteSnapshot, SIGNAL(currentIndexChanged(int)), this, SLOT(OnGeneralChanged()));

	connect(ui.chkRawDiskRead, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	connect(ui.chkRawDiskNotify, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));
	
	connect(ui.chkAllowEfs, SIGNAL(clicked(bool)), this, SLOT(OnGeneralChanged()));

	connect(ui.btnAddCmd, SIGNAL(clicked(bool)), this, SLOT(OnAddCommand()));
	QMenu* pRunBtnMenu = new QMenu(ui.btnAddCmd);
	pRunBtnMenu->addAction(tr("Browse for Program"), this, SLOT(OnBrowsePath()));
	ui.btnAddCmd->setPopupMode(QToolButton::MenuButtonPopup);
	ui.btnAddCmd->setMenu(pRunBtnMenu);
	connect(ui.btnCmdUp, SIGNAL(clicked(bool)), this, SLOT(OnCommandUp()));
	connect(ui.btnCmdDown, SIGNAL(clicked(bool)), this, SLOT(OnCommandDown()));
	connect(ui.btnDelCmd, SIGNAL(clicked(bool)), this, SLOT(OnDelCommand()));
	connect(ui.treeRun, SIGNAL(itemChanged(QTreeWidgetItem *, int)), this, SLOT(OnRunChanged()));
#ifdef PRODUCT_WINEBOXIE
	// Wineboxie: the settings of one program of the run menu, over the box's
	if (theAPI->GetTarget() == CBoxAPI::eTargetWine && !m_Template) {
		QToolButton* pSettings = new QToolButton();
		pSettings->setText(tr("Settings..."));
		pSettings->setToolTip(tr("What the selected program is started with where it is to differ from the box: Gamescope, MangoHud, its language, its Windows version, Direct3D, ..."));
		pSettings->setSizePolicy(ui.btnCmdUp->sizePolicy());
		pSettings->setMinimumSize(ui.btnCmdUp->minimumSize());
		ui.gridLayout_33->addWidget(pSettings, 2, 1);
		auto Open = [this]() {
			QTreeWidgetItem* pItem = ui.treeRun->currentItem();
			if (!pItem)
				return;
			QVariantMap Entry = pItem->data(0, Qt::UserRole).toMap();
			Entry["Name"] = pItem->text(0);
			Entry["Command"] = pItem->text(1);
			CWineProgramDialog Dialog(Entry, this, theAPI->GetPrefixView(m_pBox->GetName()));
			if (!theGUI->SafeExec(&Dialog))
				return;
			QVariantMap Changed = Dialog.GetEntry();
			pItem->setData(0, Qt::UserRole, Changed);
			pItem->setText(0, Changed.value("Name").toString());
			pItem->setText(1, Changed.value("Command").toString());
			OnRunChanged();
		};
		connect(pSettings, &QToolButton::clicked, this, Open);
		connect(ui.treeRun, &QTreeWidget::itemActivated, this, [Open](QTreeWidgetItem*, int Column) { if (Column != 1) Open(); });
	}
#endif

	connect(ui.txtNotes, SIGNAL(textChanged()), this, SLOT(OnGeneralChanged()));
}

void COptionsWindow::LoadGeneral()
{
	QString BoxNameTitle = ReadTextSafe("BoxNameTitle", "n");
	ui.cmbBoxIndicator->setCurrentIndex(ui.cmbBoxIndicator->findData(BoxNameTitle.toLower()));

#ifdef _WIN32
	QStringList BorderCfg = m_pBox->GetText("BorderColor").split(",");
#elif defined(PRODUCT_WINEBOXIE)
	// where the box says nothing: what is in force for it, so that the page shows what is drawn
	QString BorderText = m_pBox->GetText("BorderColor").trimmed();
	if (BorderText.isEmpty())
		BorderText = theAPI->GetBoxBorder(m_pBox->GetName());
	QStringList BorderCfg = BorderText.split(",");
#endif
	bool borderLabelOnly = false;
	{
		QString rawMode = BorderCfg.size() >= 2 ? BorderCfg[1].toLower() : "on";
		bool borderOutside = rawMode.endsWith("outside");
		if (borderOutside)
			rawMode.chop(7);
		borderLabelOnly = rawMode.endsWith("lbl");
		if (borderLabelOnly)
			borderOutside = false;
		QString baseMode = borderLabelOnly ? rawMode.left(rawMode.length() - 3) : rawMode;
		if (borderOutside)
			baseMode += "outside";
		if (baseMode.isEmpty()) baseMode = "on";
		int idx = ui.cmbBoxBorder->findData(baseMode);
		if (idx < 0) idx = ui.cmbBoxBorder->findData("on");
		ui.cmbBoxBorder->setCurrentIndex(idx);
	}
	SetBoxColor(QColor("#" + BorderCfg[0].mid(5, 2) + BorderCfg[0].mid(3, 2) + BorderCfg[0].mid(1, 2)));
	int BorderWidth = BorderCfg.count() >= 3 ? BorderCfg[2].toInt() : 0;
	if (!BorderWidth) BorderWidth = 6;
	ui.spinBorderWidth->setValue(BorderWidth);
	// Read alpha value (4th parameter) - default to 192 (75% opacity)
	bool alphaOk = false;
	m_BorderAlpha = BorderCfg.count() >= 4 ? BorderCfg[3].toInt(&alphaOk) : 192;
	if (!alphaOk || m_BorderAlpha < 0 || m_BorderAlpha > 255)
		m_BorderAlpha = 192;
	ui.spinBorderAlpha->setValue(m_BorderAlpha);

	QString labelMode = BorderCfg.count() >= 5 ? BorderCfg[4].toLower() : "in";
	int labelModeIndex = ui.cmbBoxBorderText->findData(labelMode);
	if (labelModeIndex < 0)
		labelModeIndex = ui.cmbBoxBorderText->findData("in");
	ui.cmbBoxBorderText->setCurrentIndex(labelModeIndex);
	// Set after cmbBoxBorderText is loaded: OnGeneralChanged (fired by spinners) reads
	// cmbBoxBorderText to decide whether to uncheck, so we must apply this value last.
	ui.chkBorderLabelOnly->setChecked(borderLabelOnly);
	ui.chkBorderInsideMaximized->setChecked(m_pBox->GetBool("BorderInsideMaximized", true));

	// Optional per-label width values (legacy config falls back to border values).
	int labelWidth = BorderCfg.count() >= 6 ? BorderCfg[5].toInt() : BorderWidth;
	if (labelWidth <= 0)
		labelWidth = BorderWidth;
	m_BorderLabelLegacySize = labelWidth;
	QString labelFont = m_pBox->GetText("BorderLabelFont");
	SetBorderLabelFont(labelFont);
	ui.btnBorderLabelFont->setProperty("initialValue", labelFont);
	const SBoxBorderLabelPosition labelPosition = SBoxBorderLabelPosition::Parse(m_pBox->GetText("BorderLabelPosition", "top,50"));
	int edge = ui.cmbBorderLabelPlacement->findData(labelPosition.placement);
	int percent = labelPosition.percent;
	int textStyle = ui.cmbBorderLabelText->findData(labelPosition.text);
	int movement = ui.cmbBorderMovement->findData(labelPosition.movement);
	ui.cmbBorderLabelPlacement->setCurrentIndex(edge);
	ui.spinBorderLabelPercent->setValue(percent);
	ui.cmbBorderLabelText->setCurrentIndex(textStyle);
	ui.cmbBorderMovement->setCurrentIndex(movement);
	ui.cmbBorderLabelPlacement->setProperty("initialValue", ui.cmbBorderLabelPlacement->currentData().toString() + "," + QString::number(percent) + "," +
		ui.cmbBorderLabelText->currentData().toString() + "," + ui.cmbBorderMovement->currentData().toString());
	QComboBox* borderChecks[] = { ui.cmbBorderTaskbar, ui.cmbBorderCapture };
	const char* borderSettings[] = { "BorderExcludeTaskbar", "HideBordersFromCapture" };
	for (int i = 0; i < 2; ++i) {
		QString value = m_pBox->GetText(borderSettings[i]).left(1).toLower();
		int index = borderChecks[i]->findData(value);
		borderChecks[i]->setCurrentIndex(index < 0 ? 0 : index);
		borderChecks[i]->setProperty("initialValue", borderChecks[i]->currentData());
	}

	m_BoxIcon = m_pBox->GetText("BoxIcon");
	m_pUseIcon->setChecked(!m_BoxIcon.isEmpty());
	m_pPickIcon->setEnabled(!m_BoxIcon.isEmpty());
	m_CustomColor = m_pBox->GetBool("CustomColor", false);
	m_pColorReset->setEnabled(m_CustomColor);
	StrPair PathIndex = Split2(m_BoxIcon, ",");
	if (!PathIndex.second.isEmpty() && !PathIndex.second.contains("."))
		ui.btnBoxIcon->setIcon(LoadWindowsIcon(PathIndex.first, PathIndex.second.toInt()));
	else if (!m_BoxIcon.isEmpty())
		ui.btnBoxIcon->setIcon(QPixmap(m_BoxIcon));
	else
		ui.btnBoxIcon->setIcon(QIcon());

	ui.chkShowForRun->setChecked(m_pBox->GetBool("ShowForRunIn", true));
	ui.chkPinToTray->setChecked(m_pBox->GetBool("PinToTray", false));
	if (m_pPortableBox)
		m_pPortableBox->setChecked(m_pBox->GetBool("PortableBox", false));
	if (m_pAskMono)
		m_pAskMono->setChecked(m_pBox->GetBool("PrefixAskMono", false));
	if (m_pOpenLinks)
		m_pOpenLinks->setChecked(m_pBox->GetBool("OpenLinksOutside", false));
#ifdef PRODUCT_WINEBOXIE
	LoadWineMenus();
#endif
	if (m_pWineWindows) {
		// the box's own, not one of a program's ("app.exe,win7")
		QString Version;
		foreach(const QString& Line, m_pBox->GetTextList("WindowsVersion", false))
			if (!Line.contains(',')) Version = Line.trimmed().toLower();
		int Index = m_pWineWindows->findData(Version);
		if (Index < 0 && !Version.isEmpty()) { m_pWineWindows->addItem(Version, Version); Index = m_pWineWindows->count() - 1; }
		m_pWineWindows->setCurrentIndex(Index < 0 ? 0 : Index);
	}
#ifdef PRODUCT_WINEBOXIE
	// the pages of the Wine page read the box when the window opens
	if (m_pWineDisplay) m_pWineDisplay->Reload();
	if (m_pWineGaming) m_pWineGaming->Reload();
	if (m_pWineEnv) m_pWineEnv->Reload();
	if (m_pWineDebug) m_pWineDebug->Reload();
	if (m_pWineDlls) m_pWineDlls->Reload();
#endif
#ifdef PRODUCT_WINEBOXIE
	m_bWineIsolated = m_pBox->GetBool("Isolated", false);
	ui.lblSupportCert->setText(tr("<b>Isolated boxes</b> - every type but the open box - are available to <u>project supporters</u>. "
		"If you are not yet a supporter, please consider <a href=\"https://sandboxie-plus.com/go.php?to=sbie-get-cert\">supporting the project</a> to receive a <a href=\"https://sandboxie-plus.com/go.php?to=sbie-cert\">supporter certificate</a>. Open boxes need none."));
	if (m_pWineRunner)
	{
		// the box's own choice; without one it follows the global setting
		QString Own = m_pBox->GetText("Runner", "", false, true, m_Template);
		CWineAPI::SWineRunner Default = theAPI->GetBoxRunner("GlobalSettings");
		m_pWineRunner->blockSignals(true);
		m_pWineRunner->clear();
		m_pWineRunner->addItem(Default.Wine.isEmpty() ? tr("Default (no Wine found)") : tr("Default (%1)").arg(Default.Name), "");
		bool Known = Own.isEmpty();
		foreach(const CWineAPI::SWineRunner& Runner, theAPI->FindRunners()) {
			m_pWineRunner->addItem(Runner.Name, Runner.Name);
			m_pWineRunner->setItemData(m_pWineRunner->count() - 1, Runner.Path, Qt::ToolTipRole);
			if (Runner.Name.compare(Own, Qt::CaseInsensitive) == 0 || Runner.Path == Own)
				Known = true;
		}
		if (!Known && Own.compare("system", Qt::CaseInsensitive) == 0) {	// the box Default's: the Wine of the system's PATH
			bool bSystem = false;
			foreach(const CWineAPI::SWineRunner& Runner, theAPI->FindRunners())
				bSystem |= Runner.Origin == "system";
			CWineAPI::SWineRunner Used = theAPI->GetBoxRunner(m_pBox->GetName());
			// without a Wine of the system's own, the default one stands in (CWineAPI::GetBoxRunner)
			m_pWineRunner->addItem(bSystem || Used.Wine.isEmpty() ? tr("This system's Wine") : tr("This system's Wine (there is none: %1 for now)").arg(Used.Name), Own);
			m_pWineRunner->setItemData(m_pWineRunner->count() - 1, theAPI->GetBoxRunner(m_pBox->GetName()).Wine, Qt::ToolTipRole);
		}
		else if (!Known) // a folder, or one that is no longer there: kept as it is written
			m_pWineRunner->addItem(theAPI->GetBoxRunner(m_pBox->GetName()).Wine.isEmpty() ? tr("%1 (not found)").arg(Own) : Own, Own);
		int Pos = Own.isEmpty() ? 0 : m_pWineRunner->findData(Own, Qt::UserRole, Qt::MatchFixedString);
		if (Pos == -1) Pos = m_pWineRunner->count() - 1;
		m_pWineRunner->setCurrentIndex(Pos);
		m_pWineRunner->blockSignals(false);

		m_pWineArch->blockSignals(true);
		m_pWineArch->setCurrentIndex(qMax(0, m_pWineArch->findData(m_pBox->GetText("WineArch", "", false, true, m_Template))));
		// What a prefix is, it stays: shown as it is (a prefix of snapshots has it in one of its layers).
		// And Wine's questions about Mono and Gecko come only while it makes one.
		QString Root = m_pBox.objectCast<CSandBox>() ? m_pBox.objectCast<CSandBox>()->GetFileRoot() : QString();
		QStringList Layers({ Root });
		if (CWineAPI::IsLayeredPrefix(Root)) {
			Layers = QStringList({ Root + "/current" });
			foreach(const QString& Snap, QDir(Root + "/snapshots").entryList(QStringList() << "snapshot-*", QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed))
				Layers.append(Root + "/snapshots/" + Snap);
		}
		QString Arch;
		foreach(const QString& Layer, Layers)
			if (Arch.isEmpty()) Arch = CWineAPI::GetPrefixArch(Layer);
		bool bMade = !Root.isEmpty() && (CWineAPI::IsPrefix(Root) || CWineAPI::IsLayeredPrefix(Root));
		if (bMade && !m_Template) {
			if (!Arch.isEmpty())
				m_pWineArch->setCurrentIndex(qMax(0, m_pWineArch->findData(Arch)));
			SetSettingUsable(m_pWineArch, false, tr("The prefix is made: what it is, it stays. A box of the other kind is a new box."));
			if (m_pAskMono)
				SetSettingUsable(m_pAskMono, false, tr("The prefix is made: Wine asks only while it makes one."));
		}
		else
			m_pWineArch->setEnabled(true);
		m_pWineArch->blockSignals(false);

		// the box Default is Wine's own ~/.wine: what plain "wine" uses, so it stays as Wine has it
		if (!m_Template && CWineAPI::IsDefaultPrefixBox(m_pBox->GetName())) {
			QString Why = tr("Fixed for the box Default: it is Wine's own default prefix, ~/.wine, which the system's Wine uses outside Wineboxie too.");
			SetSettingUsable(m_pWineRunner, false, Why);
			SetSettingUsable(m_pWineArch, false, Why);
			if (m_pPortableBox) SetSettingUsable(m_pPortableBox, false, tr("Not for the box Default: ~/.wine is Wine's own prefix, Wineboxie's settings are not put into it."));
			SetSettingUsable(ui.cmbBoxType, false, tr("The box Default is an open box: programs started with plain \"wine\" use ~/.wine too, and would not be confined."));
		}
	}
#endif
	
	ui.chkSecurityMode->setChecked(m_pBox->GetBool("UseSecurityMode", false));
	ui.chkLockDown->setChecked(m_pBox->GetBool("SysCallLockDown", false));
	ui.chkRestrictDevices->setChecked(m_pBox->GetBool("RestrictDevices", false));
		
	ui.chkDropRights->setChecked(m_pBox->GetBool("DropAdminRights", false));
	ui.chkFakeElevation->setChecked(m_pBox->GetBool("FakeAdminRights", false));
	ui.chkMsiExemptions->setChecked(m_pBox->GetBool("MsiInstallerExemptions", false));
	ui.chkACLs->setChecked(m_pBox->GetBool("UseOriginalACLs", false));

	ui.chkBlockSpooler->setChecked(m_pBox->GetBool("ClosePrintSpooler", false));
	ui.chkOpenSpooler->setChecked(m_pBox->GetBool("OpenPrintSpooler", false));
	ui.chkPrintToFile->setChecked(m_pBox->GetBool("AllowSpoolerPrintToFile", false));

	//ui.chkOpenProtectedStorage->setChecked(m_pBox->GetBool("OpenProtectedStorage", false));
	ui.chkOpenProtectedStorage->setChecked(m_BoxTemplates.contains("OpenProtectedStorage"));
	ui.chkOpenCredentials->setChecked(!ui.chkOpenCredentials->isEnabled() || m_pBox->GetBool("OpenCredentials", false));
#ifdef INSIDER_BUILD
	ui.chkCloseClipBoard->setChecked(!m_pBox->GetBool("OpenClipboard", true));
#endif
	//ui.chkBlockCapture->setChecked(m_pBox->GetBool("BlockScreenCapture", false));
	ui.chkProtectPower->setChecked(m_pBox->GetBool("BlockInterferePower", false));
	ui.chkVmReadNotify->setChecked(m_pBox->GetBool("NotifyProcessAccessDenied", false));
	//ui.chkOpenSmartCard->setChecked(m_pBox->GetBool("OpenSmartCard", true));
	//ui.chkOpenBluetooth->setChecked(m_pBox->GetBool("OpenBluetooth", false));

	ui.cmbDblClick->clear();
	ui.cmbDblClick->addItem(tr("Open Box Options"), "!options");
	ui.cmbDblClick->addItem(tr("Browse Content"), "!browse");
	ui.cmbDblClick->addItem(tr("Start File Recovery"), "!recovery");
	ui.cmbDblClick->addItem(tr("Show Run Dialog"), "!run");
	ui.cmbDblClick->insertSeparator(4);

	ui.treeRun->clear();
	foreach(const QString& Value, m_pBox->GetTextList("RunCommand", m_Template))
		AddRunItem(ui.treeRun, GetRunEntry(Value));

	QString Action = m_pBox->GetText("DblClickAction");
	int pos = -1;
	if (Action.isEmpty())
		pos = 0;
	else if (Action.left(1) == "!")
		pos = ui.cmbDblClick->findData(Action);
	else if (!Action.isEmpty()) 
		pos = ui.cmbDblClick->findText(Action);
	ui.cmbDblClick->setCurrentIndex(pos);
	if (pos == -1) ui.cmbDblClick->setCurrentText(Action);


	bool bUseFileDeleteV2Global = theAPI->GetGlobalSettings()->GetBool("UseFileDeleteV2", false);
	bool bUseRegDeleteV2Global = theAPI->GetGlobalSettings()->GetBool("UseRegDeleteV2", false);
	if (m_pBox->GetBool("UseFileDeleteV2", bUseFileDeleteV2Global) && m_pBox->GetBool("UseRegDeleteV2", bUseRegDeleteV2Global))
		ui.cmbVersion->setCurrentIndex(1);
	else if (!m_pBox->GetBool("UseFileDeleteV2", bUseFileDeleteV2Global) && !m_pBox->GetBool("UseRegDeleteV2", bUseRegDeleteV2Global))
		ui.cmbVersion->setCurrentIndex(0);
	else {
		ui.cmbVersion->setEditable(true);
		ui.cmbVersion->lineEdit()->setReadOnly(true);
		ui.cmbVersion->setCurrentText(tr("Indeterminate"));
	}

	ReadGlobalCheck(ui.chkSeparateUserFolders, "SeparateUserFolders", theAPI->GetGlobalSettings()->GetBool("SeparateUserFolders", true));
	ReadGlobalCheck(ui.chkUseVolumeSerialNumbers, "UseVolumeSerialNumbers", theAPI->GetGlobalSettings()->GetBool("UseVolumeSerialNumbers", false));

	ui.chkRamBox->setChecked(m_pBox->GetBool("UseRamDisk", false));
	ui.chkEncrypt->setChecked(m_pBox->GetBool("UseFileImage", false));
	ui.chkForceProtection->setChecked(m_pBox->GetBool("ForceProtectionOnMount", false));
	ui.chkUserOperation->setChecked(m_pBox->GetBool("BlockInterferenceControl", false));
	ui.chkCoverBar->setChecked(m_pBox->GetBool("AllowCoverTaskbar", false));
	if (ui.chkRamBox->isEnabled())
		ui.chkEncrypt->setEnabled(!ui.chkRamBox->isChecked());
	ui.chkForceProtection->setEnabled(ui.chkEncrypt->isEnabled() && ui.chkEncrypt->isChecked());

	auto pBoxEx = m_pBox.objectCast<CSandBoxPlus>();
	if (pBoxEx && QFile::exists(pBoxEx->GetBoxImagePath())) 
	{
		if (!ui.btnPassword->menu()) {
			QMenu* pCryptoMenu = new QMenu();
			pCryptoMenu->addAction(tr("Backup Image Header"), this, SLOT(OnBackupHeader()));
			pCryptoMenu->addAction(tr("Restore Image Header"), this, SLOT(OnRestoreHeader()));
			ui.btnPassword->setPopupMode(QToolButton::MenuButtonPopup);
			ui.btnPassword->setMenu(pCryptoMenu);
		}
		ui.btnPassword->setText(tr("Change Password"));
	}
	ui.btnPassword->setEnabled(!ui.chkRamBox->isChecked() && ui.chkEncrypt->isChecked() && pBoxEx && pBoxEx->GetMountRoot().isEmpty());

	int iLimit = m_pBox->GetNum("CopyLimitKb", 80 * 1024);
	ui.chkCopyLimit->setChecked(iLimit != -1);
	ui.txtCopyLimit->setText(QString::number(iLimit > 0 ? iLimit : 80 * 1024));
	ui.chkCopyPrompt->setChecked(m_pBox->GetBool("PromptForFileMigration", true));
	ui.chkNoCopyWarn->setChecked(!m_pBox->GetBool("CopyLimitSilent", false));
	ui.chkDenyWrite->setChecked(!m_pBox->GetBool("CopyBlockDenyWrite", false));
	ui.chkNoCopyMsg->setChecked(m_pBox->GetBool("NotifyNoCopy", false));
	
	LoadCopyRules();

	if (m_pBox->GetBool("NeverDelete", false))
		ui.chkProtectBox->setCheckState(Qt::Checked);
	else if (m_pBox->GetBool("NeverRemove", false))
		ui.chkProtectBox->setCheckState(Qt::PartiallyChecked);
	else
		ui.chkProtectBox->setCheckState(Qt::Unchecked);
	ui.chkAutoEmpty->setChecked(m_pBox->GetBool("AutoDelete", false));
	QString AutoDeleteSnapshotTarget = m_pBox->GetText("AutoDeleteSnapshotTarget", QString(), true, true, true);
	if (AutoDeleteSnapshotTarget.compare("Current", Qt::CaseInsensitive) == 0)
		AutoDeleteSnapshotTarget = "Current";
	else if (AutoDeleteSnapshotTarget.compare("Default", Qt::CaseInsensitive) == 0)
		AutoDeleteSnapshotTarget = "Default";
	else
		AutoDeleteSnapshotTarget = theConf->GetBool("Options/UseAsyncBoxOps", false) ? "Default" : "Current";
	ui.cmbAutoDeleteSnapshot->setCurrentIndex(ui.cmbAutoDeleteSnapshot->findData(AutoDeleteSnapshotTarget));

	ui.chkRawDiskRead->setChecked(m_pBox->GetBool("AllowRawDiskRead", false));
	ui.chkRawDiskNotify->setChecked(m_pBox->GetBool("NotifyDirectDiskAccess", false));

	ui.chkAllowEfs->setChecked(m_pBox->GetBool("EnableEFS", false));

	QString Note;
	foreach(QString Value, m_pBox->GetTextList("Note", false)) {
		if (!Note.isEmpty())
			Note += "\n";
		if (Value == "_")
			Value = "";
		Note += Value;
	}
	ui.txtNotes->setPlainText(Note);

	OnGeneralChanged();

	m_GeneralChanged = false;
}

void COptionsWindow::SaveGeneral()
{
	QString BoxNameTitle = ui.cmbBoxIndicator->currentData().toString();
	if (BoxNameTitle == "n")
		WriteTextSafe("BoxNameTitle", "");
	else
		WriteTextSafe("BoxNameTitle", BoxNameTitle);

	QStringList BorderCfg;
	BorderCfg.append(QString("#%1%2%3").arg(m_BorderColor.blue(), 2, 16, QChar('0')).arg(m_BorderColor.green(), 2, 16, QChar('0')).arg(m_BorderColor.red(), 2, 16, QChar('0')));
	{
		QString baseMode = ui.cmbBoxBorder->currentData().toString();
		bool borderOutside = baseMode.endsWith("outside");
		if (borderOutside)
			baseMode.chop(7);
		bool labelOnly = ui.chkBorderLabelOnly->isChecked() && baseMode != "off";
		if (labelOnly)
			borderOutside = false;
		if (labelOnly)
			baseMode += "lbl";
		if (borderOutside)
			baseMode += "outside";
		BorderCfg.append(baseMode);
	}
	BorderCfg.append(QString::number(ui.spinBorderWidth->value()));
	BorderCfg.append(QString::number(ui.spinBorderAlpha->value())); // Get alpha from spinner
	BorderCfg.append(ui.cmbBoxBorderText->currentData().toString());
	BorderCfg.append(QString::number(m_BorderLabelLegacySize));
	WriteText("BorderColor", BorderCfg.join(","));
	QString labelFont = ui.btnBorderLabelFont->property("fontValue").toString();
	if (labelFont != ui.btnBorderLabelFont->property("initialValue").toString()) {
		if (labelFont.isEmpty()) {
			SB_STATUS status = m_pBox->DelValue("BorderLabelFont");
			if (!status) throw status;
		} else {
			WriteText("BorderLabelFont", labelFont);
		}
		ui.btnBorderLabelFont->setProperty("initialValue", labelFont);
	}
	QString labelPosition = ui.cmbBorderLabelPlacement->currentData().toString() + "," + QString::number(ui.spinBorderLabelPercent->value()) + "," +
		ui.cmbBorderLabelText->currentData().toString() + "," + ui.cmbBorderMovement->currentData().toString();
	if (labelPosition != ui.cmbBorderLabelPlacement->property("initialValue").toString()) {
		WriteText("BorderLabelPosition", labelPosition);
		ui.cmbBorderLabelPlacement->setProperty("initialValue", labelPosition);
	}
	QComboBox* borderChecks[] = { ui.cmbBorderTaskbar, ui.cmbBorderCapture };
	const char* borderSettings[] = { "BorderExcludeTaskbar", "HideBordersFromCapture" };
	for (int i = 0; i < 2; ++i) {
		QString value = borderChecks[i]->currentData().toString();
		if (value == borderChecks[i]->property("initialValue").toString())
			continue;
		if (value.isEmpty()) {
			SB_STATUS status = m_pBox->DelValue(borderSettings[i]);
			if (!status) throw status;
		} else {
			WriteText(borderSettings[i], value);
		}
		borderChecks[i]->setProperty("initialValue", value);
	}
	WriteAdvancedCheck(ui.chkBorderInsideMaximized, "BorderInsideMaximized", "", "n");

	if(m_pUseIcon->isChecked())
		WriteText("BoxIcon", m_BoxIcon);
	else
		m_pBox->DelValue("BoxIcon");

	if (m_CustomColor)
		WriteText("CustomColor", "y");
	else
		m_pBox->DelValue("CustomColor");

	WriteAdvancedCheck(ui.chkShowForRun, "ShowForRunIn", "", "n");
	WriteAdvancedCheck(ui.chkPinToTray, "PinToTray", "y", "");
	if (m_pPortableBox)
		WriteAdvancedCheck(m_pPortableBox, "PortableBox", "y", "");
	if (m_pAskMono)
		WriteAdvancedCheck(m_pAskMono, "PrefixAskMono", "y", "");
	if (m_pOpenLinks)
		WriteAdvancedCheck(m_pOpenLinks, "OpenLinksOutside", "y", "");
	if (m_pWineWindows) {
		// the box's own line; those of single programs ("app.exe,win7") stay
		QStringList Lines;
		foreach(const QString& Line, m_pBox->GetTextList("WindowsVersion", false))
			if (Line.contains(',')) Lines << Line;
		QString Version = m_pWineWindows->currentData().toString();
		if (!Version.isEmpty()) Lines.prepend(Version);
		m_pBox->UpdateTextList("WindowsVersion", Lines, false);
	}
#ifdef PRODUCT_WINEBOXIE
	if (m_pWineDisplay) m_pWineDisplay->Apply();
	if (m_pWineGaming) m_pWineGaming->Apply();
	if (m_pWineEnv) m_pWineEnv->Apply();
	if (m_pWineDebug) m_pWineDebug->Apply();
	if (m_pWineDlls) m_pWineDlls->Apply();
#endif
	// after the library page, which writes the box's DllOverride lines as a whole
#ifdef PRODUCT_WINEBOXIE
	if (SaveWineMenus() && m_pWineDlls) m_pWineDlls->Reload();
#endif
#ifdef PRODUCT_WINEBOXIE
	WriteText("Isolated", m_bWineIsolated ? "y" : "");
#endif
	if (m_pWineRunner) {
		WriteText("Runner", m_pWineRunner->currentData().toString());
		if (m_pWineArch->isEnabled())
			WriteText("WineArch", m_pWineArch->currentData().toString());
	}

	QString Action = ui.cmbDblClick->currentData().toString();
	if (Action.isEmpty()) Action = ui.cmbDblClick->currentText();
	if (Action == "!options") m_pBox->DelValue("DblClickAction");
	else m_pBox->SetText("DblClickAction", Action);

	WriteAdvancedCheck(ui.chkSecurityMode, "UseSecurityMode", "y", "");
	WriteAdvancedCheck(ui.chkLockDown, "SysCallLockDown", "y", "");
	WriteAdvancedCheck(ui.chkRestrictDevices, "RestrictDevices", "y", "");

	WriteAdvancedCheck(ui.chkDropRights, "DropAdminRights", "y", "");
	WriteAdvancedCheck(ui.chkFakeElevation, "FakeAdminRights", "y", "");
	WriteAdvancedCheck(ui.chkMsiExemptions, "MsiInstallerExemptions", "y", "");
	WriteAdvancedCheck(ui.chkACLs, "UseOriginalACLs", "y", "");

	WriteAdvancedCheck(ui.chkBlockSpooler, "ClosePrintSpooler", "y", "");
	WriteAdvancedCheck(ui.chkOpenSpooler, "OpenPrintSpooler", "y", "");
	WriteAdvancedCheck(ui.chkPrintToFile, "AllowSpoolerPrintToFile", "y", "");

	//WriteAdvancedCheck(ui.chkOpenProtectedStorage, "OpenProtectedStorage", "y", "");
	SetTemplate("OpenProtectedStorage", ui.chkOpenProtectedStorage->isChecked());
	if (ui.chkOpenCredentials->isEnabled())
		WriteAdvancedCheck(ui.chkOpenCredentials, "OpenCredentials", "y", "");
#ifdef INSIDER_BUILD
	WriteAdvancedCheck(ui.chkCloseClipBoard, "OpenClipboard", "n", "");
#endif
	//WriteAdvancedCheck(ui.chkBlockCapture, "BlockScreenCapture", "y", "");
	WriteAdvancedCheck(ui.chkProtectPower, "BlockInterferePower", "y", "");
	WriteAdvancedCheck(ui.chkForceProtection, "ForceProtectionOnMount", "y", "");
	WriteAdvancedCheck(ui.chkUserOperation, "BlockInterferenceControl", "y", "");
	WriteAdvancedCheck(ui.chkCoverBar, "AllowCoverTaskbar", "y", "");
	WriteAdvancedCheck(ui.chkVmReadNotify, "NotifyProcessAccessDenied", "y", "");
	//WriteAdvancedCheck(ui.chkOpenSmartCard, "OpenSmartCard", "", "n");
	//WriteAdvancedCheck(ui.chkOpenBluetooth, "OpenBluetooth", "y", "");


	QStringList RunCommands;
	for (int i = 0; i < ui.treeRun->topLevelItemCount(); i++)
		RunCommands.prepend(MakeRunEntry(ui.treeRun->topLevelItem(i)));

	//WriteTextList("RunCommand", RunCommands);
	m_pBox->DelValue("RunCommand");
	foreach(const QString& Value, RunCommands)
		m_pBox->AppendText("RunCommand", Value);
#ifdef PRODUCT_WINEBOXIE
	SaveProgramDefaults();
#endif


	if (ui.cmbVersion->isEnabled()) 
	{
		if (ui.cmbVersion->currentIndex() == 1) // V2
		{
			m_pBox->SetBool("UseFileDeleteV2", true);
			m_pBox->SetBool("UseRegDeleteV2", true);
		}
		else if (ui.cmbVersion->currentIndex() == 0) // V1
		{
			bool bUseFileDeleteV2Global = theAPI->GetGlobalSettings()->GetBool("UseFileDeleteV2", false);
			if(bUseFileDeleteV2Global)
				m_pBox->SetBool("UseFileDeleteV2", false);
			else
				m_pBox->DelValue("UseFileDeleteV2");

			bool bUseRegDeleteV2Global = theAPI->GetGlobalSettings()->GetBool("UseRegDeleteV2", false);
			if(bUseRegDeleteV2Global)
				m_pBox->SetBool("UseRegDeleteV2", false);
			else
				m_pBox->DelValue("UseRegDeleteV2");
		}

		WriteGlobalCheck(ui.chkSeparateUserFolders, "SeparateUserFolders", true);
		WriteGlobalCheck(ui.chkUseVolumeSerialNumbers, "UseVolumeSerialNumbers", false);

		WriteAdvancedCheck(ui.chkRamBox, "UseRamDisk", "y", "");
		WriteAdvancedCheck(ui.chkEncrypt, "UseFileImage", "y", "");
	}

	int iLimit = ui.chkCopyLimit->isChecked() ? ui.txtCopyLimit->text().toInt() : -1;
	if(iLimit != 80 * 1024)
		WriteText("CopyLimitKb", QString::number(iLimit));
	else
		m_pBox->DelValue("CopyLimitKb");

	WriteAdvancedCheck(ui.chkCopyPrompt, "PromptForFileMigration", "", "n");
	WriteAdvancedCheck(ui.chkNoCopyWarn, "CopyLimitSilent", "", "y");
	WriteAdvancedCheck(ui.chkDenyWrite, "CopyBlockDenyWrite", "", "y");
	WriteAdvancedCheck(ui.chkNoCopyMsg, "NotifyNoCopy", "y", "");

	if (ui.chkProtectBox->checkState() == Qt::Checked) {
		m_pBox->SetText("NeverDelete", "y");
		m_pBox->SetText("NeverRemove", "y");
	}
	else if (ui.chkProtectBox->checkState() == Qt::PartiallyChecked) {
		m_pBox->DelValue("NeverDelete");
		m_pBox->SetText("NeverRemove", "y");
	}
	else {
		m_pBox->DelValue("NeverDelete");
		m_pBox->DelValue("NeverRemove");
	}
	WriteAdvancedCheck(ui.chkAutoEmpty, "AutoDelete", "y", "");
	WriteText("AutoDeleteSnapshotTarget", ui.cmbAutoDeleteSnapshot->currentData().toString());

	WriteAdvancedCheck(ui.chkRawDiskRead, "AllowRawDiskRead", "y", "");
	WriteAdvancedCheck(ui.chkRawDiskNotify, "NotifyDirectDiskAccess", "y", "");

	WriteAdvancedCheck(ui.chkAllowEfs, "EnableEFS", "y", "");

	m_pBox->DelValue("Note");
	QString Note = ui.txtNotes->toPlainText();
	if (!Note.isEmpty()) {
		foreach(QString Value, Note.split("\n")) {
			if (Value == "")
				Value = "_";
			m_pBox->AppendText("Note", Value);
		}
	}

	m_GeneralChanged = false;
}

// copy
void COptionsWindow::LoadCopyRules()
{
	ui.treeCopy->clear();

	foreach(const QString & Value, m_pBox->GetTextList("CopyAlways", m_Template))
		ParseAndAddCopyRule(Value, eCopyAlways);
	foreach(const QString & Value, m_pBox->GetTextList("DontCopy", m_Template))
		ParseAndAddCopyRule(Value, eDontCopy);
	foreach(const QString & Value, m_pBox->GetTextList("CopyEmpty", m_Template))
		ParseAndAddCopyRule(Value, eCopyEmpty);
	foreach(const QString & Value, m_pBox->GetTextList("CopyNewer", m_Template))
		ParseAndAddCopyRule(Value, eCopyNewer);

	foreach(const QString & Value, m_pBox->GetTextList("CopyAlwaysDisabled", m_Template))
		ParseAndAddCopyRule(Value, eCopyAlways, true);
	foreach(const QString & Value, m_pBox->GetTextList("DontCopyDisabled", m_Template))
		ParseAndAddCopyRule(Value, eDontCopy, true);
	foreach(const QString & Value, m_pBox->GetTextList("CopyEmptyDisabled", m_Template))
		ParseAndAddCopyRule(Value, eCopyEmpty, true);
	foreach(const QString & Value, m_pBox->GetTextList("CopyNewerDisabled", m_Template))
		ParseAndAddCopyRule(Value, eCopyNewer, true);

	LoadCopyRulesTmpl();

	m_CopyRulesChanged = false;
}

void COptionsWindow::LoadCopyRulesTmpl(bool bUpdate)
{
	if (ui.chkShowCopyTmpl->isChecked())
	{
		foreach(const QString & Template, m_pBox->GetTemplates())
		{
			foreach(const QString & Value, m_pBox->GetTextListTmpl("CopyAlways", Template))
				ParseAndAddCopyRule(Value, eCopyAlways, false, Template);
			foreach(const QString & Value, m_pBox->GetTextListTmpl("DontCopy", Template))
				ParseAndAddCopyRule(Value, eDontCopy, false, Template);
			foreach(const QString & Value, m_pBox->GetTextListTmpl("CopyEmpty", Template))
				ParseAndAddCopyRule(Value, eCopyEmpty, false, Template);
			foreach(const QString & Value, m_pBox->GetTextListTmpl("CopyNewer", Template))
				ParseAndAddCopyRule(Value, eCopyNewer, false, Template);
		}
	}
	else if (bUpdate)
	{
		for (int i = 0; i < ui.treeCopy->topLevelItemCount(); )
		{
			QTreeWidgetItem* pItem = ui.treeCopy->topLevelItem(i);
			int Type = pItem->data(0, Qt::UserRole).toInt();
			if (Type == -1) {
				delete pItem;
				continue; // entry from template
			}
			i++;
		}
	}
}

QString COptionsWindow::GetCopyActionStr(ECopyAction Action)
{
	switch (Action)
	{
	case eCopyAlways:	return tr("Always copy");
	case eDontCopy:		return tr("Don't copy");
	case eCopyEmpty:	return tr("Copy empty");
	case eCopyNewer:	return tr("Copy newer");
	}
	return "";
}

void COptionsWindow::ParseAndAddCopyRule(const QString& Value, ECopyAction Action, bool disabled, const QString& Template)
{
	QTreeWidgetItem* pItem = new QTreeWidgetItem();

	pItem->setText(0, GetCopyActionStr(Action));
	pItem->setData(0, Qt::UserRole, Template.isEmpty() ? (int)Action : -1);
	if (!Template.isEmpty())
		pItem->setData(0, CopyHelpActionRole, (int)Action);

	QString Program;
	QString Pattern;
	QStringList Values = Value.split(",");
	if (Values.size() >= 2) {
		Program = Values[0];
		Pattern = Values[1];
	}
	else 
		Pattern = Values[0];

	// todo this block is also used by access move this to an own function
	pItem->setData(1, Qt::UserRole, Program);
	bool bAll = Program.isEmpty();
	if (bAll)
		Program = tr("All Programs");
	bool Not = Program.left(1) == "!";
	if (Not)
		Program.remove(0, 1);
	if (Program.left(1) == "<")
		Program = tr("Group: %1").arg(Program.mid(1, Program.length() - 2));
	else if (!bAll)
		m_Programs.insert(Program);
	pItem->setText(1, (Not ? "NOT " : "") + Program);

	pItem->setText(2, Pattern);

	if (Template.isEmpty())
		pItem->setCheckState(0, disabled ? Qt::Unchecked : Qt::Checked);
	ui.treeCopy->addTopLevelItem(pItem);
}

void COptionsWindow::SaveCopyRules()
{
	QList<QString> CopyAlways;
	QList<QString> CopyAlwaysDisabled;
	QList<QString> DontCopy;
	QList<QString> DontCopyDisabled;
	QList<QString> CopyEmpty;
	QList<QString> CopyEmptyDisabled;
	QList<QString> CopyNewer;
	QList<QString> CopyNewerDisabled;
	for (int i = 0; i < ui.treeCopy->topLevelItemCount(); i++)
	{
		QTreeWidgetItem* pItem = ui.treeCopy->topLevelItem(i);
		int Type = pItem->data(0, Qt::UserRole).toInt();
		if (Type == -1)
			continue; // entry from template
		ECopyAction Action = (ECopyAction)pItem->data(0, Qt::UserRole).toInt();
		QString Program = pItem->data(1, Qt::UserRole).toString();
		QString Pattern = pItem->text(2);
		
		if (!Program.isEmpty())
			Pattern.prepend(Program + ",");

		if (pItem->checkState(0) == Qt::Checked) {
			switch (Action) {
			case eCopyAlways:	CopyAlways.append(Pattern); break;
			case eDontCopy:		DontCopy.append(Pattern); break;
			case eCopyEmpty:	CopyEmpty.append(Pattern); break;
			case eCopyNewer:	CopyNewer.append(Pattern); break;
			}
		}
		else {
			switch (Action) {
			case eCopyAlways:	CopyAlwaysDisabled.append(Pattern); break;
			case eDontCopy:		DontCopyDisabled.append(Pattern); break;
			case eCopyEmpty:	CopyEmptyDisabled.append(Pattern); break;
			case eCopyNewer:	CopyNewerDisabled.append(Pattern); break;
			}
		}
	}
	WriteTextList("CopyAlways", CopyAlways);
	WriteTextList("CopyAlwaysDisabled", CopyAlwaysDisabled);
	WriteTextList("DontCopy", DontCopy);
	WriteTextList("DontCopyDisabled", DontCopyDisabled);
	WriteTextList("CopyEmpty", CopyEmpty);
	WriteTextList("CopyEmptyDisabled", CopyEmptyDisabled);
	WriteTextList("CopyNewer", CopyNewer);
	WriteTextList("CopyNewerDisabled", CopyNewerDisabled);

	m_CopyRulesChanged = false;
}

void COptionsWindow::OnCopyItemDoubleClicked(QTreeWidgetItem* pItem, int Column)
{
	int Action = pItem->data(0, Qt::UserRole).toInt();
	if (Action == -1) {
		QMessageBox::warning(this, "SandboxiePlus", tr("Template values can not be edited."));
		return;
	}

	QComboBox* pMode = new QComboBox();
	pMode->addItem(tr("Always copy"), (int)eCopyAlways);
	pMode->addItem(tr("Don't copy"), (int)eDontCopy);
	pMode->addItem(tr("Copy empty"), (int)eCopyEmpty);
	pMode->addItem(tr("Copy newer"), (int)eCopyNewer);
	pMode->setCurrentIndex(pMode->findData(pItem->data(0, Qt::UserRole)));
	ui.treeCopy->setItemWidget(pItem, 0, pMode);
	m_pControlHelp->BindCombo(pMode, [pMode](int row) {
		return QStringList{ CopyHelpSetting(pMode->itemData(row).toInt()) };
	});

	QString Program = pItem->data(1, Qt::UserRole).toString();

	// todo: 
	QWidget* pProgram = new QWidget();
	pProgram->setAutoFillBackground(true);
	QHBoxLayout* pLayout = new QHBoxLayout();
	pLayout->setContentsMargins(0, 0, 0, 0);
	pLayout->setSpacing(0);
	pProgram->setLayout(pLayout);
	QToolButton* pNot = new QToolButton(pProgram);
	pNot->setText("!");
	pNot->setCheckable(true);
	if (Program.left(1) == "!") {
		pNot->setChecked(true);
		Program.remove(0, 1);
	}
	pLayout->addWidget(pNot);
	QComboBox* pCombo = new QComboBox(pProgram);
	pCombo->addItem(tr("All Programs"), "");

	for (int i = 0; i < ui.treeGroups->topLevelItemCount(); i++) {
		QTreeWidgetItem* pItem = ui.treeGroups->topLevelItem(i);
		pCombo->addItem(tr("Group: %1").arg(pItem->text(0)), pItem->data(0, Qt::UserRole).toString());
	}

	foreach(const QString & Name, m_Programs)
		pCombo->addItem(Name, Name);

	pCombo->setEditable(true);
	int Index = pCombo->findData(Program);
	pCombo->setCurrentIndex(Index);
	if (Index == -1)
		pCombo->setCurrentText(Program);
	pLayout->addWidget(pCombo);

	ui.treeCopy->setItemWidget(pItem, 1, pProgram);

	QLineEdit* pPattern = new QLineEdit();
	pPattern->setText(pItem->text(2));
	ui.treeCopy->setItemWidget(pItem, 2, pPattern);
}

void COptionsWindow::OnCopyChanged(QTreeWidgetItem* pItem, int Column)
{
	if (Column != 0)
		return;

	m_CopyRulesChanged = true;
	OnOptChanged();
}

void COptionsWindow::CloseCopyEdit(bool bSave)
{
	for (int i = 0; i < ui.treeCopy->topLevelItemCount(); i++)
	{
		QTreeWidgetItem* pItem = ui.treeCopy->topLevelItem(i);
		CloseCopyEdit(pItem, bSave);
	}
}

void COptionsWindow::CloseCopyEdit(QTreeWidgetItem* pItem, bool bSave)
{
	QWidget* pProgram = ui.treeCopy->itemWidget(pItem, 1);
	if (!pProgram)
		return;

	if (bSave)
	{
		QComboBox* pAction = (QComboBox*)ui.treeCopy->itemWidget(pItem, 0);

		QHBoxLayout* pLayout = (QHBoxLayout*)pProgram->layout();
		QToolButton* pNot = (QToolButton*)pLayout->itemAt(0)->widget();
		QComboBox* pCombo = (QComboBox*)pLayout->itemAt(1)->widget();

		QLineEdit* pPattern = (QLineEdit*)ui.treeCopy->itemWidget(pItem, 2);

		QString Program = pCombo->currentText();
		int Index = pCombo->findText(Program);
		if (Index != -1)
			Program = pCombo->itemData(Index, Qt::UserRole).toString();

		pItem->setText(0, pAction->currentText());
		pItem->setData(0, Qt::UserRole, pAction->currentData());

		pItem->setText(1, (pNot->isChecked() ? "NOT " : "") + pCombo->currentText());
		pItem->setData(1, Qt::UserRole, (pNot->isChecked() ? "!" : "") + Program);

		pItem->setText(2, pPattern->text());
		
		m_CopyRulesChanged = true;
		OnOptChanged();
	}

	for (int i = 0; i < 3; i++)
		ui.treeCopy->setItemWidget(pItem, i, NULL);
}

void COptionsWindow::OnAddCopyRule()
{
	ParseAndAddCopyRule("", eCopyAlways);
	
	m_CopyRulesChanged = true;
	OnOptChanged();
}

void COptionsWindow::OnDelCopyRule()
{
	QTreeWidgetItem* pItem = ui.treeCopy->currentItem();
	if (!pItem || pItem->data(0, Qt::UserRole).toInt() == -1)
		return;

	delete pItem;

	m_CopyRulesChanged = true;
	OnOptChanged();
}
//

void COptionsWindow::SetBorderLabelFont(const QString& value)
{
#ifdef _WIN32 // LINUX-TODO: not ported
	ui.btnBorderLabelFont->setProperty("fontValue", value);
	SBoxBorderFont font = CBoxBorder::ParseLabelFont(value);
	ui.lblBorderLabelFont->setToolTip(font.family);
	ui.lblBorderLabelFont->setAccessibleName(font.family);
	UpdateBorderLabelFontName();
	double points = font.pointSize;
	QString error = font.error;
	if (points <= 0 || !error.isEmpty()) {
		HFONT native = CBoxBorder::CreateLabelFont(font, m_BorderLabelLegacySize, 96, &points, &error);
		if (!native) native = CBoxBorder::CreateLabelFont(SBoxBorderFont(), m_BorderLabelLegacySize, 96, &points);
		if (native) DeleteObject(native);
	}
	QSignalBlocker blocker(ui.spinLabelWidth);
	ui.spinLabelWidth->setValue(points > 0 ? points : 1);
	ui.btnBorderLabelFont->setToolTip(tr("Select the font, native style, writing system and point size.") + "\n" +
		(value.isEmpty() ? tr("Default: Segoe UI Bold; legacy sizing") : value) + (error.isEmpty() ? QString() : "\n" + error));
#endif
}

void COptionsWindow::UpdateBorderLabelFontName()
{
	QLabel* label = ui.lblBorderLabelFont;
	int width = qMax(0, label->contentsRect().width() - 2 * label->margin());
	label->setText(label->fontMetrics().elidedText(label->toolTip(), Qt::ElideRight, width));
}

void COptionsWindow::OnSelectBorderLabelFont()
{
	std::function<SB_STATUS(const QString&)> applyFont;
	bool readOnly = m_Template && m_pBox->GetName().mid(9, 6).compare("Local_", Qt::CaseInsensitive) != 0;
	if (!readOnly) applyFont = [this](const QString& value) -> SB_STATUS {
		try { WriteText("BorderLabelFont", value); }
		catch (SB_STATUS status) { return status; }
		SetBorderLabelFont(value);
		ui.btnBorderLabelFont->setProperty("initialValue", value);
		m_PendingChanges.CaptureValueBaseline(ui.spinLabelWidth);
		ui.btnResetBorderLabelFont->setEnabled(ui.btnBorderLabelFont->isEnabled() && !value.isEmpty());
		return SB_OK;
	};
	CBorderFontDialog dialog(CBoxBorder::ParseLabelFont(ui.btnBorderLabelFont->property("fontValue").toString()),
		m_BorderLabelLegacySize, ui.spinLabelWidth->value(), ui.btnBorderLabelFont->property("initialValue").toString(), applyFont, this);
	if (dialog.exec() != QDialog::Accepted) return;
	QString value = CBoxBorder::SerializeLabelFont(dialog.Specification());
	if (value == ui.btnBorderLabelFont->property("fontValue").toString()) return;
	SetBorderLabelFont(value);
	OnGeneralChanged();
}

void COptionsWindow::OnBorderLabelSizeChanged(double points)
{
#ifdef _WIN32 // LINUX-TODO: not ported
	if (m_HoldChange) return;
	QString current = ui.btnBorderLabelFont->property("fontValue").toString();
	SBoxBorderFont font = CBoxBorder::ParseLabelFont(current);
	font.pointSize = points;
	QString error;
	HFONT native = CBoxBorder::CreateLabelFont(font, m_BorderLabelLegacySize, 96, NULL, &error);
	if (!native) {
		SetBorderLabelFont(current);
		QMessageBox::warning(this, tr("Border label font"), error);
		return;
	}
	DeleteObject(native);
	SetBorderLabelFont(CBoxBorder::SerializeLabelFont(font));
	OnGeneralChanged();
#endif
}

void COptionsWindow::OnResetBorderLabelFont()
{
	SetBorderLabelFont(QString());
	OnGeneralChanged();
}

void COptionsWindow::OnGeneralChanged()
{
	// Disable label-only checkbox when border is fully off, or when the label itself is disabled
	// (label-only with no label = nothing to show)
	bool borderActive = ui.cmbBoxBorder->currentData().toString() != "off";
	bool labelEnabled = ui.cmbBoxBorderText->currentData().toString() != "no";
	bool borderOutside = ui.cmbBoxBorder->currentData().toString().endsWith("outside");
	ui.chkBorderLabelOnly->setEnabled(borderActive && labelEnabled);
	ui.chkBorderInsideMaximized->setEnabled(borderActive && (borderOutside || (labelEnabled && ui.cmbBoxBorderText->currentData().toString() == "out")));
	ui.spinBorderWidth->setEnabled(borderActive);
	ui.spinBorderAlpha->setEnabled(borderActive);
	ui.cmbBoxBorderText->setEnabled(borderActive);
	ui.spinLabelWidth->setEnabled(borderActive && labelEnabled);
	ui.btnBorderLabelFont->setEnabled(borderActive && labelEnabled);
	ui.btnResetBorderLabelFont->setEnabled(borderActive && labelEnabled && !ui.btnBorderLabelFont->property("fontValue").toString().isEmpty());
	ui.cmbBorderLabelPlacement->setEnabled(borderActive && labelEnabled);
	ui.spinBorderLabelPercent->setEnabled(borderActive && labelEnabled);
	QString labelEdge = ui.cmbBorderLabelPlacement->currentData().toString();
	ui.cmbBorderLabelText->setEnabled(borderActive && labelEnabled &&
		(labelEdge == "left" || labelEdge == "right" || ui.cmbBorderMovement->currentData().toString() == "adaptive-any"));
	ui.cmbBorderMovement->setEnabled(borderActive && labelEnabled);
	ui.cmbBorderTaskbar->setEnabled(borderActive);
	ui.cmbBorderCapture->setEnabled(borderActive);
	if (!borderActive || !labelEnabled)
		ui.chkBorderLabelOnly->setChecked(false);

	ui.lblCopyLimit->setEnabled(ui.chkCopyLimit->isChecked());
	ui.txtCopyLimit->setEnabled(ui.chkCopyLimit->isChecked());
	ui.lblCopyLimit->setText(tr("kilobytes (%1)").arg(FormatSize(ui.txtCopyLimit->text().toULongLong() * 1024)));
	ui.chkCopyPrompt->setEnabled(ui.chkCopyLimit->isChecked());
	ui.chkNoCopyWarn->setEnabled(ui.chkCopyLimit->isChecked() && !ui.chkCopyPrompt->isChecked());

	ui.chkAutoEmpty->setEnabled(ui.chkProtectBox->checkState() != Qt::Checked);
	ui.lblAutoDeleteSnapshot->setEnabled(ui.chkAutoEmpty->isEnabled() && ui.chkAutoEmpty->isChecked());
	ui.cmbAutoDeleteSnapshot->setEnabled(ui.chkAutoEmpty->isEnabled() && ui.chkAutoEmpty->isChecked());
	ui.btnAutoDeleteSnapshots->setEnabled(ui.cmbAutoDeleteSnapshot->isEnabled() && !m_pBox.objectCast<CSandBox>().isNull());

	ui.chkOpenSpooler->setEnabled(!ui.chkBlockSpooler->isChecked() && !ui.chkNoSecurityIsolation->isChecked());
	ui.chkPrintToFile->setEnabled(!ui.chkBlockSpooler->isChecked() && !ui.chkNoSecurityFiltering->isChecked());

	ui.chkCoverBar->setEnabled(ui.chkUserOperation->isChecked());

	ui.chkOpenCredentials->setEnabled(!ui.chkOpenProtectedStorage->isChecked());
	if (!ui.chkOpenCredentials->isEnabled()) ui.chkOpenCredentials->setChecked(true);

	UpdateBoxSecurity();

	m_GeneralChanged = true;
	OnOptChanged();
}

void COptionsWindow::UpdateBoxSecurity()
{
	ui.chkLockDown->setEnabled(!ui.chkSecurityMode->isChecked());
	ui.chkRestrictDevices->setEnabled(!ui.chkSecurityMode->isChecked());

	if (!theAPI->IsRunningAsAdmin()) {
		ui.chkDropRights->setEnabled(!ui.chkSecurityMode->isChecked() /*&& !ui.chkNoSecurityIsolation->isChecked() && !theAPI->IsRunningAsAdmin()*/);
	}

	if (ui.chkSecurityMode->isChecked()) {
		ui.chkLockDown->setChecked(true);
		ui.chkRestrictDevices->setChecked(true);

		ui.chkDropRights->setChecked(true);
	}

	ui.chkMsiExemptions->setEnabled(!ui.chkDropRights->isChecked());
}

void COptionsWindow::OnSecurityMode()
{
	if (ui.chkSecurityMode->isChecked() || (ui.chkLockDown->isEnabled() && ui.chkLockDown->isChecked()) || (ui.chkRestrictDevices->isEnabled() && ui.chkRestrictDevices->isChecked()))
		CSbieCert::CheckCertificate(this, 0);

	UpdateBoxSecurity();

	if (sender() == ui.chkSecurityMode && !ui.chkSecurityMode->isChecked()) {
		ui.chkLockDown->setChecked(m_pBox->GetBool("SysCallLockDown", false));
		ui.chkRestrictDevices->setChecked(m_pBox->GetBool("RestrictDevices", false));
		
		ui.chkDropRights->setChecked(m_pBox->GetBool("DropAdminRights", false));
	}

	m_GeneralChanged = true;
	OnOptChanged();

	OnAccessChangedEx(); // for rule specificity
}

void COptionsWindow::OnUseIcon(bool bUse)
{
	if (bUse) {
		if (m_BoxIcon.isEmpty()) {
			QString ActionFile = GetActionFile();
			if (!ActionFile.isEmpty()) {
				ui.btnBoxIcon->setIcon(LoadWindowsIcon(ActionFile, 0));
				m_BoxIcon = QString("%1,0").arg(ActionFile);
			}
		}
		if (m_BoxIcon.isEmpty()) {
			if (!OnPickIcon())
				m_pUseIcon->setChecked(false);
		}
	}
	else
		ui.btnBoxIcon->setIcon(QPixmap());

	m_pPickIcon->setEnabled(m_pUseIcon->isChecked());

	m_GeneralChanged = true;
	OnOptChanged();
}

bool COptionsWindow::OnPickIcon()
{
	QString Path;
	quint32 Index = 0;

	StrPair PathIndex = Split2(m_BoxIcon, ",");
	if (!PathIndex.second.isEmpty() && !PathIndex.second.contains(".")) {
		Path = PathIndex.first;
		Index = PathIndex.second.toInt();
	}

#ifndef _WIN32
	// where the box's programs are, when no picture was picked before
	CSandBoxPtr pOwnBox = theAPI->GetBoxByName(m_pBox->GetName());
	if (Path.isEmpty() && pOwnBox && QDir(pOwnBox->GetFileRoot() + "/drive_c").exists())
		Path = pOwnBox->GetFileRoot() + "/drive_c/.";
#endif
	if (!PickWindowsIcon(this, Path, Index))
		return false;

	ui.btnBoxIcon->setIcon(LoadWindowsIcon(Path, Index));
	m_BoxIcon = QString("%1,%2").arg(Path).arg(Index);

	m_GeneralChanged = true;
	OnOptChanged();

	return true;
}

void COptionsWindow::OnPickColor()
{
	QColor color = QColorDialog::getColor(m_BorderColor, this, tr("Select color"));
	if (!color.isValid())
		return;
	m_CustomColor = true;
	m_GeneralChanged = true;
	OnOptChanged();
	SetBoxColor(color);
}

void COptionsWindow::SetBoxColor(const QColor& color)
{
	if (m_BorderColor == color)
		return;
	QRgb qrgb = color.rgba();
	my_rgb rgb = { (double)qRed(qrgb), (double)qGreen(qrgb), (double)qBlue(qrgb) };
	my_hsv hsv = rgb2hsv(rgb);
	m_SliderCustomColor = !m_CustomColor || m_SliderCustomColor;
	m_pColorSlider->setValue((int)hsv.h);
	m_SliderCustomColor = false;
	m_BorderColor = color;
	m_pColorReset->setEnabled(m_CustomColor);
	UpdateBoxColor();
}

void COptionsWindow::OnColorSlider(int value)
{
	my_hsv hsv = { (double)value, 1, 255 };
	my_rgb rgb = hsv2rgb(hsv);
	m_CustomColor = !m_SliderCustomColor || m_CustomColor;
	m_GeneralChanged = true;
	OnOptChanged();
	SetBoxColor(qRgb(rgb.r, rgb.g, rgb.b));
}

void COptionsWindow::OnColorReset()
{
	m_CustomColor = false;
	SetBoxColor(theGUI->GetBoxColor(ui.cmbBoxType->currentData().toInt()));
	m_GeneralChanged = true;
	OnOptChanged();
}

void COptionsWindow::UpdateBoxColor()
{
	ui.btnBorderColor->setStyleSheet("background-color: " + m_BorderColor.name());
	if (theConf->GetBool("Options/ColorBoxIcons", false) && !m_pUseIcon->isChecked())
		ui.btnBoxIcon->setIcon(theGUI->GetColorIcon(m_BorderColor, true));
}

QString COptionsWindow::GetActionFile()
{
	QString Action = ui.cmbDblClick->currentData().toString();
	if (Action.isEmpty()) Action = ui.cmbDblClick->currentText();
	if (!Action.isEmpty() && Action.left(1) != "!") {
		auto pBoxEx = m_pBox.objectCast<CSandBoxPlus>();
		if (pBoxEx) {
			QString Path = pBoxEx->GetCommandFile(Action);
			ui.btnBoxIcon->setIcon(LoadWindowsIcon(Path, 0));
			return Path;
		}
	}
	return QString();
}

void COptionsWindow::OnActionChanged()
{
	if (m_HoldChange)
		return;

	QString ActionFile = GetActionFile();
	if (!ActionFile.isEmpty()) {
		ui.btnBoxIcon->setIcon(LoadWindowsIcon(ActionFile, 0));
		m_pUseIcon->setChecked(true);
		m_BoxIcon = QString("%1,0").arg(ActionFile);
	}
	else {
		ui.btnBoxIcon->setIcon(QPixmap());
		m_pUseIcon->setChecked(false);
		m_BoxIcon.clear();
	}

	m_GeneralChanged = true;
	OnOptChanged();
}

void COptionsWindow::OnBrowsePath()
{
#ifdef PRODUCT_WINEBOXIE
	// in the dialog, where Browse starts in the box's drive C
	if (theAPI->GetTarget() == CBoxAPI::eTargetWine && !m_Template) {
		AddWineProgram(QString(), QString());
		return;
	}
#endif
	QString Value = QFileDialog::getOpenFileName(this, tr("Select Program"), "", tr("Executables (*.exe *.cmd)")).replace("/", "\\");
	if (Value.isEmpty())
		return;

	QString Name = QInputDialog::getText(this, "Sandboxie-Plus", tr("Please enter a menu title"), QLineEdit::Normal, Split2(Value, "\\", true).second);
	if (Name.isEmpty())
		return;

	auto pBoxEx = m_pBox.objectCast<CSandBoxPlus>();
	
	QVariantMap Entry;
	Entry["Name"] = Name;
	Entry["Command"] = (pBoxEx ? pBoxEx->MakeBoxCommand(Value) : Value);
	AddRunItem(ui.treeRun, Entry);

	m_GeneralChanged = true;
	OnOptChanged();
}

// Wineboxie: a program of the run menu is added with its dialog - name, command, what it is started with
bool COptionsWindow::AddWineProgram(const QString& Command, const QString& Name)
{
#ifdef PRODUCT_WINEBOXIE
	if (theAPI->GetTarget() != CBoxAPI::eTargetWine || m_Template)
		return false;
	QVariantMap Entry;
	Entry["Name"] = Name;
	Entry["Command"] = Command;
	CWineProgramDialog Dialog(Entry, this, theAPI->GetPrefixView(m_pBox->GetName()));
	if (theGUI->SafeExec(&Dialog)) {
		AddRunItem(ui.treeRun, Dialog.GetEntry());
		OnRunChanged();
	}
	return true;
#else
	return false;
#endif
}

void COptionsWindow::OnAddCommand()
{
	if (AddWineProgram(QString(), QString()))
		return;
	QString Value = QInputDialog::getText(this, "Sandboxie-Plus", tr("Please enter a command"), QLineEdit::Normal);
	if (Value.isEmpty())
		return;

	QString Name = QInputDialog::getText(this, "Sandboxie-Plus", tr("Please enter a menu title"), QLineEdit::Normal);
	if (Name.isEmpty())
		return;

	QVariantMap Entry;
	Entry["Name"] = Name;
	Entry["Command"] = Value;
	AddRunItem(ui.treeRun, Entry);

	OnRunChanged();
}

void COptionsWindow::OnCommandUp()
{
	int index = ui.treeRun->indexOfTopLevelItem(ui.treeRun->currentItem());
	if (index > 0) {
		QTreeWidgetItem* pItem = ui.treeRun->takeTopLevelItem(index);
		ui.treeRun->insertTopLevelItem(index - 1, pItem);
		ui.treeRun->setCurrentItem(pItem);
		OnRunChanged();
	}
}

void COptionsWindow::OnCommandDown()
{
	int index = ui.treeRun->indexOfTopLevelItem(ui.treeRun->currentItem());
	if (index < ui.treeRun->topLevelItemCount()-1) {
		QTreeWidgetItem* pItem = ui.treeRun->takeTopLevelItem(index);
		ui.treeRun->insertTopLevelItem(index + 1, pItem);
		ui.treeRun->setCurrentItem(pItem);
		OnRunChanged();
	}
}

void COptionsWindow::OnDelCommand()
{
	QTreeWidgetItem* pItem = ui.treeRun->currentItem();
	if (!pItem)
		return;

	delete pItem;
	OnRunChanged();
}

void COptionsWindow::UpdateBoxType()
{
	bool bPrivacyMode = ui.chkPrivacy->isChecked();
	bool bSecurityMode = ui.chkSecurityMode->isChecked();
	bool bAppBox = ui.chkNoSecurityIsolation->isChecked();

	int BoxType;
	if (bAppBox) 
		BoxType = bPrivacyMode ? (int)CSandBoxPlus::eAppBoxPlus : (int)CSandBoxPlus::eAppBox;
	else if (bSecurityMode) 
		BoxType = bPrivacyMode ? (int)CSandBoxPlus::eHardenedPlus : (int)CSandBoxPlus::eHardened;
	else 
		BoxType = bPrivacyMode ? (int)CSandBoxPlus::eDefaultPlus : (int)CSandBoxPlus::eDefault;
#ifdef PRODUCT_WINEBOXIE
	if (!m_bWineIsolated)
		BoxType = (int)CSandBoxPlus::eOpen;
#endif

	ui.lblBoxInfo->setText(theGUI->GetBoxDescription(BoxType));

	if (!m_pUseIcon->isChecked()) {
		if (theConf->GetBool("Options/ColorBoxIcons", false))
			ui.btnBoxIcon->setIcon(theGUI->GetColorIcon(m_BorderColor, true));
		else
			ui.btnBoxIcon->setIcon(theGUI->GetBoxIcon(BoxType));
	}

#ifdef PRODUCT_WINEBOXIE
	ApplyOpenBox(); // what an open box has no use for, by the type as it is now
#endif

	if (m_HoldBoxType)
		return;

	m_HoldBoxType = true;
	ui.cmbBoxType->setCurrentIndex(ui.cmbBoxType->findData(BoxType));
	m_HoldBoxType = false;
}

void COptionsWindow::OnBoxTypChanged()
{
	if (m_HoldBoxType)
		return;

	int BoxType = ui.cmbBoxType->currentData().toInt();
#ifdef PRODUCT_WINEBOXIE
	m_bWineIsolated = BoxType != CSandBoxPlus::eOpen;
#endif

	switch (BoxType) {
	case CSandBoxPlus::eHardenedPlus:
	case CSandBoxPlus::eHardened:
		ui.chkNoSecurityIsolation->setChecked(false);
		ui.chkNoSecurityFiltering->setChecked(false);
		ui.chkSecurityMode->setChecked(true);
		//ui.chkRestrictServices->setChecked(true);
		ui.chkPrivacy->setChecked(BoxType == CSandBoxPlus::eHardenedPlus);
		//SetTemplate("NoUACProxy", false);
#ifdef _WIN32
		SetTemplate("RpcPortBindingsExt", false);
#endif
		break;
	case CSandBoxPlus::eDefaultPlus:
	case CSandBoxPlus::eDefault:
		ui.chkNoSecurityIsolation->setChecked(false);
		ui.chkNoSecurityFiltering->setChecked(false);
		ui.chkSecurityMode->setChecked(false);
		//ui.chkRestrictServices->setChecked(true);
		ui.chkPrivacy->setChecked(BoxType == CSandBoxPlus::eDefaultPlus);
		//SetTemplate("NoUACProxy", false);
		break;
	case CSandBoxPlus::eAppBoxPlus:
	case CSandBoxPlus::eAppBox:
		ui.chkNoSecurityIsolation->setChecked(true);
		ui.chkSecurityMode->setChecked(false);
		//ui.chkRestrictServices->setChecked(false);
		ui.chkPrivacy->setChecked(BoxType == CSandBoxPlus::eAppBoxPlus);
		//SetTemplate("NoUACProxy", true);
#ifdef _WIN32
		SetTemplate("RpcPortBindingsExt", true);
#endif
		break;
	}

	if (!m_CustomColor)
		SetBoxColor(theGUI->GetBoxColor(BoxType));

	m_GeneralChanged = true;
	m_AccessChanged = true;
	m_AdvancedChanged = true;

	m_HoldBoxType = true;
	UpdateBoxType();
	m_HoldBoxType = false;
	OnOptChanged();
}

void COptionsWindow::OnVmRead()
{
	if (ui.chkVmRead->isChecked())
		SetAccessEntry(eIPC, "", eReadOnly, "$:*");
	else
		DelAccessEntry(eIPC, "", eReadOnly, "$:*");
	OnAdvancedChanged();
}

void COptionsWindow::OnDiskChanged()
{
	if (sender() == ui.chkEncrypt) {
		if (ui.chkEncrypt->isChecked())
			CSbieCert::CheckCertificate(this, 1);
	}

	if (ui.chkRamBox->isChecked()) {
		ui.chkEncrypt->setEnabled(false);
		ui.chkEncrypt->setChecked(false);
		ui.btnPassword->setEnabled(false);
		ui.chkForceProtection->setEnabled(false);
	}
	else {
		ui.chkEncrypt->setEnabled(true);
		auto pBoxEx = m_pBox.objectCast<CSandBoxPlus>();
		ui.btnPassword->setEnabled(ui.chkEncrypt->isChecked() && pBoxEx && pBoxEx->GetMountRoot().isEmpty());
		ui.chkForceProtection->setEnabled(ui.chkEncrypt->isChecked());
	}
	
	ui.chkForceProtection->setEnabled(ui.chkEncrypt->isEnabled() && ui.chkEncrypt->isChecked());

	OnGeneralChanged();
}

bool COptionsWindow::RunImBox(const QStringList& Arguments)
{
#ifdef _WIN32 // Windows only: encrypted box images (hidden here)
	QProcess Process;
	Process.start(theAPI->GetSbiePath() + "\\ImBox.exe", Arguments);
	Process.waitForFinished();
	int ret = Process.exitCode();
	if (ret != ERR_OK) {
		QString Message;
		switch (ret) {
		case ERR_FILE_NOT_OPENED:	Message = tr("The image file does not exist"); break;
		case ERR_WRONG_PASSWORD:    Message = tr("The password is wrong"); break;
		default:                    Message = tr("Unexpected error: %1").arg(ret); break;
		}
		QMessageBox::critical(this, "Sandboxie-Plus", Message);
		return false;
	}
	return true;
#else
	return {};
#endif
}

void COptionsWindow::OnSetPassword()
{
#ifdef _WIN32 // Windows only: encrypted box images (hidden here)
	auto pBoxEx = m_pBox.objectCast<CSandBoxPlus>();
	bool bNew = !QFile::exists(pBoxEx->GetBoxImagePath());
	CBoxImageWindow window(bNew ? CBoxImageWindow::eNew : CBoxImageWindow::eChange, this);
	if (bNew) window.SetImageSize(m_ImageSize);
	if (theGUI->SafeExec(&window) == 1) {
		m_Password = window.GetPassword();
		if (bNew) {
			m_ImageSize = window.GetImageSize();
			OnGeneralChanged();
		}
		else {

			QString NewPassword = window.GetNewPassword();
			QByteArray Buffer;
			Buffer.resize((NewPassword.size() + 1) * sizeof(wchar_t));
			memcpy(Buffer.data(), NewPassword.utf16(), Buffer.size());
			SB_STATUS Status = theAPI->ExecImDisk(pBoxEx->GetBoxImagePath(), m_Password, "new_key", true, &Buffer, SECTION_PARAM_ID_KEY);
			if(Status)
				QMessageBox::information(this, "Sandboxie-Plus", tr("Image Password Changed"));
			else
				QMessageBox::critical(this, "Sandboxie-Plus", tr("Failed to Change Password"));
		}
	}
#endif
}

void COptionsWindow::OnBackupHeader()
{
	auto pBoxEx = m_pBox.objectCast<CSandBoxPlus>();

	QString FileName = QFileDialog::getSaveFileName(theGUI, tr("Backup Image Header for %1").arg(pBoxEx->GetDisplayName()), "", QString("Image Header File (*.hdr)")).replace("/", "\\");

	QStringList Arguments;
	Arguments.append("type=image");
	Arguments.append("image=" + pBoxEx->GetBoxImagePath());
	Arguments.append("backup=" + FileName);

	if (RunImBox(Arguments))
		QMessageBox::information(this, "Sandboxie-Plus", tr("Image Header Backuped"));
}

void COptionsWindow::OnRestoreHeader()
{
	auto pBoxEx = m_pBox.objectCast<CSandBoxPlus>();

	QString FileName = QFileDialog::getOpenFileName(theGUI, tr("Restore Image Header for %1").arg(pBoxEx->GetDisplayName()), "", QString("Image Header File (*.hdr)")).replace("/", "\\");

	QStringList Arguments;
	Arguments.append("type=image");
	Arguments.append("image=" + pBoxEx->GetBoxImagePath());
	Arguments.append("restore=" + FileName);

	if (RunImBox(Arguments))
		QMessageBox::information(this, "Sandboxie-Plus", tr("Image Header Restored"));
}
#ifdef PRODUCT_WINEBOXIE
// What Wine keeps for a program by the name of its .exe, as the run menu's programs say it (their "AppDefaults"):
// the box's WindowsVersion=, DllOverride= and VirtualDesktop= lines for that .exe are made to say the same.
// Only the lines of programs that are in the run menu are touched; others written by hand stay.
void COptionsWindow::SaveProgramDefaults()
{
	if (theAPI->GetTarget() != CBoxAPI::eTargetWine || m_Template)
		return;
	static const QStringList Direct3D = { "d3d8", "d3d9", "d3d10core", "d3d11", "dxgi" };
	QMap<QString, QVariantMap> ByExe;	// lower case
	for (int i = 0; i < ui.treeRun->topLevelItemCount(); i++) {
		QTreeWidgetItem* pItem = ui.treeRun->topLevelItem(i);
		QString Exe = CWineProgramDialog::ExeOf(pItem->text(1));
		if (!Exe.isEmpty())
			ByExe[Exe.toLower()] = pItem->data(0, Qt::UserRole).toMap().value("AppDefaults").toMap(), ByExe[Exe.toLower()]["_Exe"] = Exe;
	}
	if (ByExe.isEmpty())
		return;
	auto Ours = [&](const QString& Value, bool bDll) {
		QString Exe = Value.section(',', 0, 0).trimmed().toLower();
		if (!ByExe.contains(Exe))
			return false;
		return !bDll || Direct3D.contains(Value.section(',', 1, 1).trimmed().toLower());
	};
	QStringList Versions, Dlls, Desktops;
	foreach(const QString& V, m_pBox->GetTextList("WindowsVersion", false)) if (!Ours(V, false)) Versions << V;
	foreach(const QString& V, m_pBox->GetTextList("DllOverride", false)) if (!Ours(V, true)) Dlls << V;
	foreach(const QString& V, m_pBox->GetTextList("VirtualDesktop", false)) if (!Ours(V, false)) Desktops << V;
	foreach(const QVariantMap& D, ByExe) {
		QString Exe = D.value("_Exe").toString();
		if (!D.value("WindowsVersion").toString().isEmpty()) Versions << Exe + "," + D.value("WindowsVersion").toString();
		if (!D.value("VirtualDesktop").toString().isEmpty()) Desktops << Exe + "," + D.value("VirtualDesktop").toString();
		if (!D.value("Direct3D").toString().isEmpty()) {
			foreach(const QString& Dll, Direct3D) Dlls << Exe + "," + Dll + "," + D.value("Direct3D").toString();
		}
	}
	m_pBox->UpdateTextList("WindowsVersion", Versions, false);
	m_pBox->UpdateTextList("DllOverride", Dlls, false);
	m_pBox->UpdateTextList("VirtualDesktop", Desktops, false);
}
#endif

#ifdef PRODUCT_WINEBOXIE
// Wine's menu builder in this box: off in all boxes while Wineboxie makes the entries itself (a line
// of the global settings, CSandMan::SyncWineMenuBuilder); a line of the box's own brings it back.
static bool IsWineMenusLine(const QString& Line)
{
	QStringList Fields = Line.split(',');
	return Fields.size() == 2 && Fields.at(0).trimmed().compare("winemenubuilder.exe", Qt::CaseInsensitive) == 0;
}

static bool WineboxieMakesEntries()
{
	return theConf->GetInt("Options/IntegrateStartMenu", 0) != 0 || theConf->GetInt("Options/IntegrateDesktop", 0) != 0;
}

void COptionsWindow::LoadWineMenus()
{
	if (!m_pWineMenus)
		return;
	bool bOwn = false;
	foreach(const QString& Line, m_pBox->GetTextList("DllOverride", false))
		if (IsWineMenusLine(Line)) bOwn = !Line.section(',', 1).trimmed().isEmpty();
	if (m_Template || !WineboxieMakesEntries()) {
		m_pWineMenus->setChecked(true);
		SetSettingUsable(m_pWineMenus, false, tr("Wineboxie puts no programs into the menu or onto the desktop (global settings, Shell Integration), so Wine's menu builder runs in every box."));
	}
	else {
		m_pWineMenus->setChecked(bOwn);
		SetSettingUsable(m_pWineMenus, true, QString());
	}
}

// true where the box's lines were changed
bool COptionsWindow::SaveWineMenus()
{
	if (!m_pWineMenus || !m_pWineMenus->isEnabled())
		return false;
	QStringList Lines, Old = m_pBox->GetTextList("DllOverride", false);
	foreach(const QString& Line, Old)
		if (!IsWineMenusLine(Line)) Lines.append(Line);
	if (m_pWineMenus->isChecked())
		Lines.append("winemenubuilder.exe,builtin");
	if (Lines == Old)
		return false;
	m_pBox->UpdateTextList("DllOverride", Lines, false);
	return true;
}
#endif
