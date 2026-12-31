#include "stdafx.h"
#include "OptionsWindow.h"
#include "EditorSettingsWindow.h"
#include "SandMan.h"
#include "SettingsWindow.h"
#include "../MiscHelpers/Common/Settings.h"
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/ComboInputDialog.h"
#include "../MiscHelpers/Common/SettingsWidgets.h"
#include "Helpers/WinAdmin.h"
#include "../Wizards/TemplateWizard.h"
#include "Helpers/TabOrder.h"
#include "../MiscHelpers/Common/CodeEdit.h"
#include "Helpers/IniHighlighter.h"
#include "DocumentationWindow.h"
#include <QTabBar>


class NoEditDelegate : public QStyledItemDelegate {
public:
	NoEditDelegate(QObject* parent = 0) : QStyledItemDelegate(parent) {}

	virtual QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem& option, const QModelIndex& index) const {
		return NULL;
	}
};

class QTreeWidgetHacker : public QTreeWidget
{
public:
	friend class ProgramsDelegate;
	//QModelIndex indexFromItem(const QTreeWidgetItem *item, int column = 0) const;
	//QTreeWidgetItem *itemFromIndex(const QModelIndex &index) const;
};


//////////////////////////////////////////////////////////////////////////
// ProgramsDelegate

class ProgramsDelegate : public QStyledItemDelegate {
public:
	ProgramsDelegate(COptionsWindow* pOptions, QTreeWidget* pTree, int Column, QObject* parent = 0) : QStyledItemDelegate(parent) {
		m_pOptions = pOptions; 
		m_pTree = pTree; 
		m_Column = (m_Group = (Column == -2)) ? -1 : Column;
	}

	virtual QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem& option, const QModelIndex& index) const {
		QTreeWidgetItem* pItem = ((QTreeWidgetHacker*)m_pTree)->itemFromIndex(index);
		if (!pItem->data(index.column(), Qt::UserRole).isValid())
			return NULL;

		if(m_Group && !pItem->parent()) // for groups use simple edit
			return QStyledItemDelegate::createEditor(parent, option, index);

		if (m_Column == -1 || pItem->data(m_Column, Qt::UserRole).toInt() == COptionsWindow::eProcess) {
			QComboBox* pBox = new QComboBox(parent);
			pBox->setEditable(true);
			foreach(const QString Group, m_pOptions->GetCurrentGroups()) {
				QString GroupName = Group.mid(1, Group.length() - 2);
				pBox->addItem(tr("Group: %1").arg(GroupName), Group);
			}
			foreach(const QString & Name, m_pOptions->GetPrograms())
				pBox->addItem(Name, Name);

			connect(pBox->lineEdit(), &QLineEdit::textEdited, [pBox](const QString& text){
				/*if (pBox->currentIndex() != -1) {
					int pos = pBox->lineEdit()->cursorPosition();
					pBox->setCurrentIndex(-1);
					pBox->setCurrentText(text);
					pBox->lineEdit()->setCursorPosition(pos);
				}*/
				pBox->setProperty("value", text);
			});
			connect(pBox->lineEdit(), &QLineEdit::returnPressed, [pBox](){
				/*if (pBox->currentIndex() != -1) {
					int pos = pBox->lineEdit()->cursorPosition();
					pBox->setCurrentIndex(-1);
					pBox->setCurrentText(text);
					pBox->lineEdit()->setCursorPosition(pos);
				}*/
				pBox->setProperty("value", pBox->lineEdit()->text());
			});

			connect(pBox, qOverload<int>(&QComboBox::currentIndexChanged), [pBox](int index){
				if (index != -1) {
					QString Program = pBox->itemData(index).toString();
					pBox->setProperty("value", Program);
					pBox->lineEdit()->setReadOnly(Program.left(1) == "<");
				}
			});

			return pBox;
		}
		else if (pItem->data(0, Qt::UserRole).toInt() == COptionsWindow::ePath)
			return QStyledItemDelegate::createEditor(parent, option, index);
		else
			return NULL;
	}

	virtual void setEditorData(QWidget* editor, const QModelIndex& index) const {
		QComboBox* pBox = qobject_cast<QComboBox*>(editor);
		if (pBox) {
			QTreeWidgetItem* pItem = ((QTreeWidgetHacker*)m_pTree)->itemFromIndex(index);
			QString Program = pItem->data(index.column(), Qt::UserRole).toString();

			pBox->setProperty("value", Program);
			pBox->lineEdit()->setReadOnly(Program.left(1) == "<");

			int Index = pBox->findData(Program);
			pBox->setCurrentIndex(Index);
			if (Index == -1)
				pBox->setCurrentText(Program);
		}
		else
			QStyledItemDelegate::setEditorData(editor, index);
	}

	virtual void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const {
		QTreeWidgetItem* pItem = ((QTreeWidgetHacker*)m_pTree)->itemFromIndex(index);

		QComboBox* pBox = qobject_cast<QComboBox*>(editor);
		if (pBox) {
			
			QString Value = pBox->property("value").toString();
			bool prev = m_pTree->blockSignals(true);
			pItem->setText(index.column(), pBox->currentText());
			m_pTree->blockSignals(prev);
			//QString Text = pBox->currentText();
			//QVariant Data = pBox->currentData();
			pItem->setData(index.column(), Qt::UserRole, Value);
		}

		QLineEdit* pEdit = qobject_cast<QLineEdit*>(editor);
		if (pEdit) {
			bool prev = m_pTree->blockSignals(true);
			pItem->setText(index.column(), pEdit->text());
			m_pTree->blockSignals(prev);
			QString Value = pEdit->text();
			if (m_Group) Value = "<" + Value + ">";
			pItem->setData(index.column(), Qt::UserRole, Value);
		}
	}

	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
	{
		QSize size = QStyledItemDelegate::sizeHint(option, index);
		if(size.height() < 20) size.setHeight(20); // ensure enough room for the combo box
		return size;
	}

protected:
	COptionsWindow* m_pOptions;
	QTreeWidget* m_pTree;
	int m_Column;
	bool m_Group;
};


//////////////////////////////////////////////////////////////////////////
// COptionsWindow

COptionsWindow::COptionsWindow(const QSharedPointer<CSbieIni>& pBox, const QString& Name, QWidget *parent)
	: CConfigDialog(parent)
{
	m_pBox = pBox;

	m_Template = pBox->GetName().left(9).compare("Template_", Qt::CaseInsensitive) == 0;
	m_IniReadOnly = /*pBox->GetAPI()->IsConfigLocked() ||*/ (m_Template && pBox->GetName().mid(9, 6).compare("Local_", Qt::CaseInsensitive) != 0);
	
	m_HoldChange = false;
	m_SkipSaveOnToggle = false;

	m_ImageSize = 2ull*1024*1024*1024;

	QSharedPointer<CSandBoxPlus> pBoxPlus = m_pBox.objectCast<CSandBoxPlus>();
	if (!pBoxPlus.isNull())
		m_Programs = pBoxPlus->GetRecentPrograms();
	m_Programs.insert("program.exe");

	Qt::WindowFlags flags = windowFlags();
	flags |= Qt::CustomizeWindowHint;
	//flags &= ~Qt::WindowContextHelpButtonHint;
	//flags &= ~Qt::WindowSystemMenuHint;
	//flags &= ~Qt::WindowMinMaxButtonsHint;
	flags |= Qt::WindowMinimizeButtonHint;
	//flags &= ~Qt::WindowCloseButtonHint;
	setWindowFlags(flags);

	this->setWindowFlag(Qt::WindowStaysOnTopHint, theGUI->IsAlwaysOnTop());

	ui.setupUi(this);
	BindSettingHelp();
	this->setWindowTitle(tr("Sandboxie Plus - '%1' Options").arg(QString(Name).replace("_", " ")));

	ui.tabs->setTabPosition(QTabWidget::West);

	ui.tabs->setCurrentIndex(0);
	ui.tabs->setTabIcon(0, CSandMan::GetIcon("Config"));
	ui.tabs->setTabIcon(1, CSandMan::GetIcon("Security"));
	ui.tabs->setTabIcon(2, CSandMan::GetIcon("Group"));
	ui.tabs->setTabIcon(3, CSandMan::GetIcon("Control"));
	ui.tabs->setTabIcon(4, CSandMan::GetIcon("Stop"));
	ui.tabs->setTabIcon(5, CSandMan::GetIcon("Start"));
	ui.tabs->setTabIcon(6, CSandMan::GetIcon("Ampel"));
	ui.tabs->setTabIcon(7, CSandMan::GetIcon("Network"));
	ui.tabs->setTabIcon(8, CSandMan::GetIcon("Recover"));
	ui.tabs->setTabIcon(9, CSandMan::GetIcon("Settings"));
	ui.tabs->setTabIcon(10, CSandMan::GetIcon("Advanced"));
	ui.tabs->setTabIcon(11, CSandMan::GetIcon("Compatibility"));
	ui.tabs->setTabIcon(12, CSandMan::GetIcon("Editor"));

	ui.tabsGeneral->setCurrentIndex(0);
	ui.tabsGeneral->setTabIcon(0, CSandMan::GetIcon("Box"));
	ui.tabsGeneral->setTabIcon(1, CSandMan::GetIcon("Box"));
	ui.tabsGeneral->setTabIcon(2, CSandMan::GetIcon("Folder"));
	ui.tabsGeneral->setTabIcon(3, CSandMan::GetIcon("Move"));
	ui.tabsGeneral->setTabIcon(4, CSandMan::GetIcon("NoAccess"));
	ui.tabsGeneral->setTabIcon(5, CSandMan::GetIcon("EFence"));
	ui.tabsGeneral->setTabIcon(6, CSandMan::GetIcon("Run"));

	ui.tabsSecurity->setCurrentIndex(0);
	ui.tabsSecurity->setTabIcon(0, CSandMan::GetIcon("Shield7"));
	ui.tabsSecurity->setTabIcon(1, CSandMan::GetIcon("Fence"));
	ui.tabsSecurity->setTabIcon(2, CSandMan::GetIcon("Shield15"));
	ui.tabsSecurity->setTabIcon(3, CSandMan::GetIcon("Job"));
	ui.tabsSecurity->setTabIcon(4, CSandMan::GetIcon("Shield12"));

	ui.tabsForce->setCurrentIndex(0);
	ui.tabsForce->setTabIcon(0, CSandMan::GetIcon("Force"));
	ui.tabsForce->setTabIcon(1, CSandMan::GetIcon("Breakout"));

		
	ui.tabsInternet->setCurrentIndex(0);
	ui.tabsInternet->setTabIcon(0, CSandMan::GetIcon("EthSocket2"));
	ui.tabsInternet->setTabIcon(1, CSandMan::GetIcon("Wall"));
	ui.tabsInternet->setTabIcon(2, CSandMan::GetIcon("DNS"));
	ui.tabsInternet->setTabIcon(3, CSandMan::GetIcon("Proxy"));
	ui.tabsInternet->setTabIcon(4, CSandMan::GetIcon("Network3"));

	ui.tabsAccess->setCurrentIndex(0);
	ui.tabsAccess->setTabIcon(0, CSandMan::GetIcon("Folder"));
	ui.tabsAccess->setTabIcon(1, CSandMan::GetIcon("RegEdit"));
	ui.tabsAccess->setTabIcon(2, CSandMan::GetIcon("Port"));
	ui.tabsAccess->setTabIcon(3, CSandMan::GetIcon("Window"));
	ui.tabsAccess->setTabIcon(4, CSandMan::GetIcon("Objects"));
	//ui.tabsAccess->setTabIcon(0, CSandMan::GetIcon("Rules"));
	ui.tabsAccess->setTabIcon(5, CSandMan::GetIcon("Policy"));

	ui.tabsRecovery->setCurrentIndex(0);
	ui.tabsRecovery->setTabIcon(0, CSandMan::GetIcon("QuickRecovery"));
	ui.tabsRecovery->setTabIcon(1, CSandMan::GetIcon("ImmidiateRecovery"));

	ui.tabsOther->setCurrentIndex(0);
	ui.tabsOther->setTabIcon(0, CSandMan::GetIcon("Presets"));
	ui.tabsOther->setTabIcon(1, CSandMan::GetIcon("Dll"));

	ui.tabsAdvanced->setCurrentIndex(0);
	ui.tabsAdvanced->setTabIcon(0, CSandMan::GetIcon("Presets"));
	ui.tabsAdvanced->setTabIcon(1, CSandMan::GetIcon("Trigger"));
	ui.tabsAdvanced->setTabIcon(2, CSandMan::GetIcon("Shield2"));
	ui.tabsAdvanced->setTabIcon(3, CSandMan::GetIcon("Anon"));
	ui.tabsAdvanced->setTabIcon(4, CSandMan::GetIcon("Users"));
	ui.tabsAdvanced->setTabIcon(5, CSandMan::GetIcon("SetLogging"));
	ui.tabsAdvanced->setTabIcon(6, CSandMan::GetIcon("Bug"));

	ui.tabsTemplates->setCurrentIndex(0);
	ui.tabsTemplates->setTabIcon(0, CSandMan::GetIcon("Template"));
	ui.tabsTemplates->setTabIcon(1, CSandMan::GetIcon("Explore"));
	ui.tabsTemplates->setTabIcon(2, CSandMan::GetIcon("Accessibility"));


	int iViewMode = theConf->GetInt("Options/ViewMode", 1);
	int iOptionLayout = theConf->GetInt("Options/NewConfigLayout", 2);
	if (iOptionLayout == 2)
		iOptionLayout = iViewMode != 2 ? 1 : 0;

	if ((QGuiApplication::queryKeyboardModifiers() & Qt::AltModifier) != 0)
		iOptionLayout = !iOptionLayout;

	QWidget* pDummy = new QWidget(this);
	pDummy->setVisible(false);

	// merge recovery tabs
	QWidget* pWidget3 = new QWidget();
	pWidget3->setLayout(ui.gridLayout_10);
	ui.gridLayout_24->addWidget(pWidget3, 1, 0);
	QWidget* pWidget4 = new QWidget();
	pWidget4->setLayout(ui.gridLayout_56);
	ui.gridLayout_24->addWidget(pWidget4, 2, 0);
	delete ui.tabsRecovery;
	ui.gridLayout_24->setContentsMargins(0, 0, 0, 0);

	// collect file options on a new files tab

	QWidget* pWidget = new QWidget();
	pWidget->setProperty("documentationGuide", ui.tabFile->property("documentationGuide"));
	QGridLayout* pLayout = new QGridLayout(pWidget);

	QTabWidget* pTabWidget = new QTabWidget();
	pLayout->addWidget(pTabWidget, 0, 0);
	ui.tabs->insertTab(1, pWidget, tr("File Options"));
	ui.tabs->setTabIcon(1, CSandMan::GetIcon("Folder"));

	pTabWidget->addTab(ui.tabsGeneral->widget(2), ui.tabsGeneral->tabText(2));
	pTabWidget->setTabIcon(0, CSandMan::GetIcon("Files"));
	pTabWidget->addTab(ui.tabsGeneral->widget(2), ui.tabsGeneral->tabText(2));
	pTabWidget->setTabIcon(1, CSandMan::GetIcon("Move"));
	pTabWidget->addTab(ui.tabs->widget(9), ui.tabs->tabText(9));
	pTabWidget->setTabIcon(2, CSandMan::GetIcon("Recover"));
	//

	// re structure the UI a bit
	if (iOptionLayout == 1)
	{
		// move stop and restrictions to program tab
		ui.tabsForce->addTab(ui.tabs->widget(5), ui.tabs->tabText(5));
		ui.tabsForce->setTabIcon(2, CSandMan::GetIcon("Stop"));
		ui.tabsForce->addTab(ui.tabs->widget(5), ui.tabs->tabText(5));
		ui.tabsForce->setTabIcon(3, CSandMan::GetIcon("Start"));
		ui.gridLayout_19->setContentsMargins(3, 6, 3, 3);

		// move grouping to program tab
		ui.tabsForce->insertTab(0, ui.tabGroups, tr("Grouping"));
		ui.tabsForce->setTabIcon(0, CSandMan::GetIcon("Group"));
		ui.tabsForce->setCurrentIndex(0);
		ui.gridLayout_18->setContentsMargins(3, 6, 3, 3);
	}

	if (iViewMode != 1 && (QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier) == 0)
	{
		if (iOptionLayout == 1) {
			//ui.tabs->removeTab(7); // ini edit
			ui.tabAdvanced->setParent(pDummy); //ui.tabs->removeTab(5); // advanced
			//ui.tabsForce->removeTab(2); // breakout
		}
		else {
			//ui.tabs->removeTab(11); // ini edit
			ui.tabAdvanced->setParent(pDummy); //ui.tabs->removeTab(9); // advanced
			//ui.tabsForce->removeTab(1); // breakout
		}
		ui.tabPrivileges->setParent(pDummy); //ui.tabsSecurity->removeTab(3); // advanced security
		ui.tabIsolation->setParent(pDummy); //ui.tabsSecurity->removeTab(1); // security isolation
		//ui.tabsAccess->removeTab(5); // policy
		ui.treeOptions = NULL;
	}

	// what this kind of box does not have goes out of sight
	ApplyPlatform();

	foreach(QTreeWidget* pTree, this->findChildren<QTreeWidget*>()) {
		if (pTree == ui.treeFolders) continue;
		pTree->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
		pTree->setMinimumHeight(50);
	}

	int size = 16.0;
	AddIconToLabel(ui.lblAppearance, CSandMan::GetIcon("Design").pixmap(size,size));
	AddIconToLabel(ui.lblBorderFrameTitle, CSandMan::GetIcon("Window").pixmap(size,size));
	AddIconToLabel(ui.lblBorderLabelTitle, CSandMan::GetIcon("Font").pixmap(size,size));
	AddIconToLabel(ui.lblBorderBehaviorTitle, CSandMan::GetIcon("Monitor").pixmap(size,size));
	AddIconToLabel(ui.lblBoxType, CSandMan::GetIcon("Maintenance").pixmap(size,size));
	AddIconToLabel(ui.lblNotes, CSandMan::GetIcon("EditIni").pixmap(size,size));
	AddIconToLabel(ui.lblStructure, CSandMan::GetIcon("Structure").pixmap(size,size));
	AddIconToLabel(ui.lblMigration, CSandMan::GetIcon("Move").pixmap(size,size));
	AddIconToLabel(ui.lblDelete, CSandMan::GetIcon("Erase").pixmap(size,size));
	AddIconToLabel(ui.lblRawDisk, CSandMan::GetIcon("Disk").pixmap(size,size));
	AddIconToLabel(ui.lblJob, CSandMan::GetIcon("Job3").pixmap(size,size));
	AddIconToLabel(ui.lblLimit, CSandMan::GetIcon("Job2").pixmap(size,size));
	AddIconToLabel(ui.lblSecurity, CSandMan::GetIcon("Shield5").pixmap(size,size));
	AddIconToLabel(ui.lblElevation, CSandMan::GetIcon("Shield9").pixmap(size,size));
	AddIconToLabel(ui.lblACLs, CSandMan::GetIcon("Ampel").pixmap(size,size));
	AddIconToLabel(ui.lblBoxProtection, CSandMan::GetIcon("BoxConfig").pixmap(size,size));
	AddIconToLabel(ui.lblNetwork, CSandMan::GetIcon("Network").pixmap(size,size));
	AddIconToLabel(ui.lblBind, CSandMan::GetIcon("EthSocket2").pixmap(size,size));
	AddIconToLabel(ui.lblPrinting, CSandMan::GetIcon("Printer").pixmap(size,size));
#ifdef INSIDER_BUILD
	AddIconToLabel(ui.lblClipboard, CSandMan::GetIcon("Clipboard").pixmap(size,size));
#endif
	AddIconToLabel(ui.lblOther, CSandMan::GetIcon("NoAccess").pixmap(size,size));

	AddIconToLabel(ui.lblPorts, CSandMan::GetIcon("Port").pixmap(size,size));

	AddIconToLabel(ui.lblMode, CSandMan::GetIcon("Anon").pixmap(size,size));
	AddIconToLabel(ui.lblPolicy, CSandMan::GetIcon("Policy").pixmap(size,size));

	AddIconToLabel(ui.lblCompatibility, CSandMan::GetIcon("Compatibility").pixmap(size,size));
	//AddIconToLabel(ui.lblComRpc, CSandMan::GetIcon("Objects").pixmap(size,size));

	AddIconToLabel(ui.lblPrivilege, CSandMan::GetIcon("Token").pixmap(size,size));
	AddIconToLabel(ui.lblToken, CSandMan::GetIcon("Sandbox").pixmap(size,size));
	AddIconToLabel(ui.lblIsolation, CSandMan::GetIcon("Fence").pixmap(size,size));
	AddIconToLabel(ui.lblDesktop, CSandMan::GetIcon("Monitor").pixmap(size,size));
	AddIconToLabel(ui.lblAccess, CSandMan::GetIcon("NoAccess").pixmap(size,size));
	AddIconToLabel(ui.lblProtection, CSandMan::GetIcon("EFence").pixmap(size,size));

	AddIconToLabel(ui.lblPrivacyProtection, CSandMan::GetIcon("Anon").pixmap(size,size));
	AddIconToLabel(ui.lblProcessHiding, CSandMan::GetIcon("Cmd").pixmap(size,size));

	AddIconToLabel(ui.lblMonitor, CSandMan::GetIcon("Monitor").pixmap(size,size));
	AddIconToLabel(ui.lblTracing, CSandMan::GetIcon("SetLogging").pixmap(size,size));


	if (theConf->GetBool("Options/AltRowColors", false)) {
		foreach(QTreeWidget* pTree, this->findChildren<QTreeWidget*>()) 
			pTree->setAlternatingRowColors(true);
	}

	// Initialize validation flag from config, fallback to checkbox if not set
	bool defaultValidation = theConf->GetBool("Options/ValidateIniKeys", ui.chkValidateIniKeys->isChecked());
	ui.chkValidateIniKeys->setChecked(defaultValidation);
	m_IniValidationEnabled = defaultValidation;

	int defaultTooltip = theConf->GetInt("Options/EnableIniTooltips", static_cast<int>(CIniHighlighter::GetTooltipMode()));
	ui.chkEnableTooltips->setTristate(true); // Enable tri-state
	ui.chkEnableTooltips->setCheckState(static_cast<Qt::CheckState>(defaultTooltip));
	CIniHighlighter::SetTooltipMode(defaultTooltip); // Initialize the mode

	LoadCompletionConsent();
	int defaultAutoCompletion = theConf->GetInt("Options/EnableAutoCompletion", static_cast<int>(CCodeEdit::GetAutoCompletionMode()));
	if (m_AutoCompletionConsent) { // Consented
		ui.chkEnableAutoCompletion->setTristate(true); // Enable tri-state
		ui.chkEnableAutoCompletion->setCheckState(static_cast<Qt::CheckState>(defaultAutoCompletion));
		CCodeEdit::SetAutoCompletionMode(defaultAutoCompletion); // Initialize the mode
	}
	else {
		CCodeEdit::SetAutoCompletionMode(Qt::Unchecked);
		ui.chkEnableAutoCompletion->setCheckState(Qt::Unchecked);
	}

	// Create initial highlighter and editor
	m_pIniHighlighter = new CIniHighlighter(theGUI->m_DarkTheme, nullptr, m_IniValidationEnabled);
	m_pCodeEdit = new CCodeEdit(m_pIniHighlighter);
	m_pCodeEdit->SetLineNumbersVisible(theConf->GetBool("Options/ShowIniLineNumbers", true));
	m_pCodeEdit->installEventFilter(this);
	ui.txtIniSection->parentWidget()->layout()->replaceWidget(ui.txtIniSection, m_pCodeEdit);
	delete ui.txtIniSection;
	ui.txtIniSection = nullptr;
	connect(m_pCodeEdit, SIGNAL(textChanged()), this, SLOT(OnIniChanged()));

	// Set fuzzy prefix length bounds from settings data
	CCodeEdit::SetMaxFuzzyPrefixLength(CIniHighlighter::getMaxSettingNameLengthOrDefault());
	CCodeEdit::SetMinFuzzyPrefixLength(CIniHighlighter::getMinSettingNameLengthOrDefault());
	// Pass fuzzy matching toggle from config (no UI checkbox required)
	m_pCodeEdit->SetFuzzyMatchingEnabled(theConf->GetBool("Options/EnableFuzzyMatching", false));

	// Show tooltips when navigating with keyboard
	{
		int iniMode = theConf->GetInt("Options/EnableIniTooltips", static_cast<int>(CIniHighlighter::GetTooltipMode()));
		int popupMode = theConf->GetInt("Options/EnablePopupTooltips", iniMode);
		CCodeEdit::SetPopupTooltipsEnabled(popupMode);
	}

	m_pCodeEdit->SetCompletionFilterCallback([](const QString& keyName, const QString& inputKey) -> bool {
		return CIniHighlighter::IsKeyHiddenFromPopup(keyName)
			|| CIniHighlighter::ShouldHideCompletionCandidate(inputKey, keyName, 'p');
	});
	m_pCodeEdit->SetCompletionInsertionCallback([](const QString& candidateKey) -> QString {
		return CIniHighlighter::GetCompletionInsertionText(candidateKey);
	});
	m_pCodeEdit->SetCompletionMatchTextCallback([](const QString& candidateKey) -> QString {
		return CIniHighlighter::GetCompletionMatchText(candidateKey);
	});
	m_pCodeEdit->SetCompletionScoringCallback([](const QStringList& candidates, const QString& inputKey) -> QHash<QString, int> {
		return CIniHighlighter::GetCompletionScores(candidates, inputKey);
	});
	m_pCodeEdit->SetCaseCorrectionCallback([](const QString& wrongKey) -> QString {
		return CIniHighlighter::FindCaseCorrectedKey(wrongKey);
		});
	m_pCodeEdit->SetCaseCorrectionFilterCallback([](const QString& keyName, const QString& inputKey) -> bool {
		return CIniHighlighter::IsKeyHiddenFromContext(keyName, 'c')
			|| CIniHighlighter::ShouldHideCompletionCandidate(inputKey, keyName, 'c');
		});
	const char currentContext = m_Template ? 't' : 's';
	m_pControlHelp->AttachEditor(m_pCodeEdit->GetTextEdit());
	m_pCodeEdit->SetPopupTooltipCallback([currentContext](const QString& keyName) -> QString {
		return CIniHighlighter::GetSettingTooltipForPopup(keyName, QString(), currentContext);
		});
	connect(m_pCodeEdit, SIGNAL(autoCompletionModeChanged(int)), this, SLOT(OnAutoCompletionModeChanged(int)));
	ApplyAutoCompletionMode(static_cast<int>(CCodeEdit::GetAutoCompletionMode()));

	CreateDebug();

	if (m_Template)
	{
		//ui.tabGeneral->setEnabled(false);
		//ui.tabStart->setEnabled(false);
		//ui.tabInternet->setEnabled(false);
		//ui.tabAdvanced->setEnabled(false);
		//ui.tabOther->setEnabled(false);
		//ui.tabTemplates->setEnabled(false);
		//
		//for (int i = 0; i < ui.tabs->count(); i++) 
		//	ui.tabs->setTabEnabled(i, ui.tabs->widget(i)->isEnabled());

		//ui.tabs->setCurrentIndex(ui.tabs->indexOf(ui.tabAccess));

		ui.chkShowGroupTmpl->setEnabled(false);
		ui.chkShowForceTmpl->setEnabled(false);
		ui.chkShowBreakoutTmpl->setEnabled(false);
		ui.chkShowStopTmpl->setEnabled(false);
		ui.chkShowStartTmpl->setEnabled(false);
		ui.chkShowFilesTmpl->setEnabled(false);
		ui.chkShowKeysTmpl->setEnabled(false);
		ui.chkShowIPCTmpl->setEnabled(false);
		ui.chkShowWndTmpl->setEnabled(false);
		ui.chkShowCOMTmpl->setEnabled(false);
		ui.chkShowNetFwTmpl->setEnabled(false);
		ui.chkShowRecoveryTmpl->setEnabled(false);
		ui.chkShowRecIgnoreTmpl->setEnabled(false);
		ui.chkShowTriggersTmpl->setEnabled(false);
		ui.chkShowHiddenProcTmpl->setEnabled(false);
		ui.chkShowHostProcTmpl->setEnabled(false);
		ui.chkShowOptionsTmpl->setEnabled(false);

		//ui.chkWithTemplates->setEnabled(false);
	}

	ui.tabs->setCurrentIndex(m_Template ? ui.tabs->count()-1 : 0);
	if(m_Template)
		OnTab();

	//connect(ui.chkWithTemplates, SIGNAL(clicked(bool)), this, SLOT(OnWithTemplates()));

	m_ConfigDirty = true;

	CreateGeneral();

	// Groups
	connect(ui.btnAddGroup, SIGNAL(clicked(bool)), this, SLOT(OnAddGroup()));
	connect(ui.btnAddProg, SIGNAL(clicked(bool)), this, SLOT(OnAddProg()));
	connect(ui.btnDelProg, SIGNAL(clicked(bool)), this, SLOT(OnDelProg()));
	connect(ui.chkShowGroupTmpl, SIGNAL(clicked(bool)), this, SLOT(OnShowGroupTmpl()));
	ui.treeGroups->setItemDelegateForColumn(0, new ProgramsDelegate(this, ui.treeGroups, -2, this));
	connect(ui.treeGroups, SIGNAL(itemChanged(QTreeWidgetItem *, int)), this, SLOT(OnGroupsChanged(QTreeWidgetItem *, int)));
	//

	// Force
	connect(ui.btnForceProg, SIGNAL(clicked(bool)), this, SLOT(OnForceProg()));
	QMenu* pFileBtnMenu = new QMenu(ui.btnForceProg);
	pFileBtnMenu->addAction(tr("Browse for File"), this, SLOT(OnForceBrowseProg()));
	ui.btnForceProg->setPopupMode(QToolButton::MenuButtonPopup);
	ui.btnForceProg->setMenu(pFileBtnMenu);

	connect(ui.btnForceChild, SIGNAL(clicked(bool)), this, SLOT(OnForceChild()));
	pFileBtnMenu = new QMenu(ui.btnForceChild);
	pFileBtnMenu->addAction(tr("Browse for File"), this, SLOT(OnForceBrowseChild()));
	ui.btnForceChild->setPopupMode(QToolButton::MenuButtonPopup);
	ui.btnForceChild->setMenu(pFileBtnMenu);

	connect(ui.btnForceDir, SIGNAL(clicked(bool)), this, SLOT(OnForceDir()));
	connect(ui.btnDelForce, SIGNAL(clicked(bool)), this, SLOT(OnDelForce()));
	connect(ui.chkShowForceTmpl, SIGNAL(clicked(bool)), this, SLOT(OnShowForceTmpl()));
	//ui.treeForced->setEditTriggers(QAbstractItemView::DoubleClicked);
	ui.treeForced->setItemDelegateForColumn(0, new NoEditDelegate(this));
	ui.treeForced->setItemDelegateForColumn(1, new ProgramsDelegate(this, ui.treeForced, -1, this));
	connect(ui.treeForced, SIGNAL(itemChanged(QTreeWidgetItem *, int)), this, SLOT(OnForcedChanged(QTreeWidgetItem *, int)));
	connect(ui.chkDisableForced, SIGNAL(clicked(bool)), this, SLOT(OnForcedChanged()));

	connect(ui.btnBreakoutProg, SIGNAL(clicked(bool)), this, SLOT(OnBreakoutProg()));
	QMenu* pFileBtnMenu2 = new QMenu(ui.btnBreakoutProg);
	pFileBtnMenu2->addAction(tr("Browse for File"), this, SLOT(OnBreakoutBrowse()));
	ui.btnBreakoutProg->setPopupMode(QToolButton::MenuButtonPopup);
	ui.btnBreakoutProg->setMenu(pFileBtnMenu2);
	connect(ui.btnBreakoutDir, SIGNAL(clicked(bool)), this, SLOT(OnBreakoutDir()));
	connect(ui.btnBreakoutDoc, SIGNAL(clicked(bool)), this, SLOT(OnBreakoutDoc()));
	connect(ui.btnDelBreakout, SIGNAL(clicked(bool)), this, SLOT(OnDelBreakout()));
	connect(ui.chkShowBreakoutTmpl, SIGNAL(clicked(bool)), this, SLOT(OnShowBreakoutTmpl()));
	//ui.treeBreakout->setEditTriggers(QAbstractItemView::DoubleClicked);
	ui.treeBreakout->setItemDelegateForColumn(0, new NoEditDelegate(this));
	ui.treeBreakout->setItemDelegateForColumn(1, new ProgramsDelegate(this, ui.treeBreakout, -1, this));
	connect(ui.treeBreakout, SIGNAL(itemChanged(QTreeWidgetItem *, int)), this, SLOT(OnBreakoutChanged(QTreeWidgetItem *, int)));
	//

	// Stop
	ui.treeStop->setItemDelegateForColumn(1, new ProgramsDelegate(this, ui.treeStop, -1, this));
	InitStop();
	//

	// Start
	connect(ui.radStartAll, SIGNAL(clicked(bool)), this, SLOT(OnRestrictStart()));
	connect(ui.radStartExcept, SIGNAL(clicked(bool)), this, SLOT(OnRestrictStart()));
	connect(ui.radStartSelected, SIGNAL(clicked(bool)), this, SLOT(OnRestrictStart()));
	connect(ui.btnAddStartProg, SIGNAL(clicked(bool)), this, SLOT(OnAddStartProg()));
	connect(ui.btnDelStartProg, SIGNAL(clicked(bool)), this, SLOT(OnDelStartProg()));
	//connect(ui.chkShowStartTmpl, SIGNAL(clicked(bool)), this, SLOT(OnShowStartTmpl()));
	ui.chkShowStartTmpl->setVisible(false); // todo
	connect(ui.chkStartBlockMsg, SIGNAL(clicked(bool)), this, SLOT(OnStartChanged()));
	ui.treeStart->setItemDelegateForColumn(0, new ProgramsDelegate(this, ui.treeStart, -1, this));
	connect(ui.treeStart, SIGNAL(itemChanged(QTreeWidgetItem *, int)), this, SLOT(OnStartChanged(QTreeWidgetItem *, int)));
	connect(ui.chkAlertBeforeStart, SIGNAL(clicked(bool)), this, SLOT(OnStartChanged()));
	//

	CreateNetwork();

	CreateAccess();

	// Recovery
	connect(ui.chkAutoRecovery, SIGNAL(clicked(bool)), this, SLOT(OnRecoveryChanged()));
	connect(ui.chkUseIgnoreForQuick, SIGNAL(clicked(bool)), this, SLOT(OnRecoveryChanged()));
	connect(ui.btnAddRecovery, SIGNAL(clicked(bool)), this, SLOT(OnAddRecFolder()));
	connect(ui.btnDelRecovery, SIGNAL(clicked(bool)), this, SLOT(OnDelRecEntry()));
	connect(ui.btnAddRecIgnore, SIGNAL(clicked(bool)), this, SLOT(OnAddRecIgnore()));
	connect(ui.btnAddRecIgnoreExt, SIGNAL(clicked(bool)), this, SLOT(OnAddRecIgnoreExt()));
	connect(ui.btnDelRecIgnore, SIGNAL(clicked(bool)), this, SLOT(OnDelRecIgnoreEntry()));
	connect(ui.chkShowRecoveryTmpl, SIGNAL(clicked(bool)), this, SLOT(OnShowRecoveryTmpl()));
	connect(ui.chkShowRecIgnoreTmpl, SIGNAL(clicked(bool)), this, SLOT(OnShowRecIgnoreTmpl()));
	//

	CreateAdvanced();

	// Templates
	connect(ui.cmbCategories, SIGNAL(currentIndexChanged(int)), this, SLOT(OnFilterTemplates()));
	connect(ui.txtTemplates, SIGNAL(textChanged(const QString&)), this, SLOT(OnFilterTemplates()));
	//connect(ui.treeTemplates, SIGNAL(itemClicked(QTreeWidgetItem*, int)), this, SLOT(OnTemplateClicked(QTreeWidgetItem*, int)));
	connect(ui.treeTemplates, SIGNAL(itemChanged(QTreeWidgetItem*, int)), this, SLOT(OnTemplateClicked(QTreeWidgetItem*, int)));
	connect(ui.treeTemplates, SIGNAL(itemDoubleClicked(QTreeWidgetItem*, int)), this, SLOT(OnTemplateDoubleClicked(QTreeWidgetItem*, int)));
	connect(ui.btnAddTemplate, SIGNAL(clicked(bool)), this, SLOT(OnAddTemplates()));
	QMenu* pTmplBtnMenu = new QMenu(ui.btnAddTemplate);
	for(int i = 1; i < CTemplateWizard::TmplMax; i++)
		pTmplBtnMenu->addAction(tr("Add %1 Template").arg(CTemplateWizard::GetTemplateLabel((CTemplateWizard::ETemplateType)i)), this, SLOT(OnTemplateWizard()))->setData(i);
	ui.btnAddTemplate->setPopupMode(QToolButton::MenuButtonPopup);
	ui.btnAddTemplate->setMenu(pTmplBtnMenu);
	connect(ui.btnOpenTemplate, SIGNAL(clicked(bool)), this, SLOT(OnOpenTemplate()));
	connect(ui.btnDelTemplate, SIGNAL(clicked(bool)), this, SLOT(OnDelTemplates()));
	connect(ui.chkScreenReaders, SIGNAL(clicked(bool)), this, SLOT(OnScreenReaders()));
	//

	connect(ui.tabs, SIGNAL(currentChanged(int)), this, SLOT(OnTab()));

	// edit
	ApplyIniEditFont();

	connect(ui.btnEditIni, SIGNAL(clicked(bool)), this, SLOT(OnEditIni()));
	connect(ui.chkValidateIniKeys, SIGNAL(stateChanged(int)), this, SLOT(OnIniValidationToggled(int)));
	connect(ui.chkEnableTooltips, SIGNAL(stateChanged(int)), this, SLOT(OnTooltipToggled(int)));
	connect(ui.chkEnableAutoCompletion, SIGNAL(stateChanged(int)), this, SLOT(OnAutoCompletionToggled(int)));
	connect(ui.btnEditorSettings, SIGNAL(clicked(bool)), this, SLOT(OnEditorSettings()));
	connect(ui.btnSaveIni, SIGNAL(clicked(bool)), this, SLOT(OnSaveIni()));
	connect(ui.btnCancelEdit, SIGNAL(clicked(bool)), this, SLOT(OnCancelEdit()));
	//connect(ui.txtIniSection, SIGNAL(textChanged()), this, SLOT(OnIniChanged()));

	connect(ui.buttonBox->button(QDialogButtonBox::Ok), SIGNAL(clicked(bool)), this, SLOT(ok()));
	connect(ui.buttonBox->button(QDialogButtonBox::Apply), SIGNAL(clicked(bool)), this, SLOT(apply()));
	connect(ui.buttonBox, SIGNAL(rejected()), this, SLOT(close()));

	if (!m_IniReadOnly && !CIniHighlighter::ConfirmIniEditing()) {
		m_pCodeEdit->GetTextEdit()->setReadOnly(true);
		ui.btnEditIni->setText(tr("Enable Editing"));
	}
	if (m_IniReadOnly)
	{
		ui.btnEditIni->setEnabled(false);
		m_pCodeEdit->GetTextEdit()->setReadOnly(true);
		ui.buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);
	}

	if (theAPI->IsRunningAsAdmin())
	{
		ui.chkDropRights->setEnabled(false);
		ui.chkFakeElevation->setEnabled(false);
	}
	else
		ui.lblAdmin->setVisible(false);

	LoadConfig();

	m_pCurrentTab = ui.tabGeneral;
	UpdateCurrentTab();

	m_SettingsHelpPending = false;
	ui.buttonBox->button(QDialogButtonBox::Apply)->setEnabled(false);
	
	ui.treeCopy->viewport()->installEventFilter(this);
	ui.treeRun->viewport()->installEventFilter(this);
	ui.treeGroups->viewport()->installEventFilter(this);
	ui.treeForced->viewport()->installEventFilter(this);
	ui.treeBreakout->viewport()->installEventFilter(this);
	ui.treeStop->viewport()->installEventFilter(this);
	ui.treeStart->viewport()->installEventFilter(this);
	ui.treeINet->viewport()->installEventFilter(this);
	ui.treeNetFw->viewport()->installEventFilter(this);
	ui.treeDns->viewport()->installEventFilter(this);
	ui.treeProxy->viewport()->installEventFilter(this);
	ui.treeFiles->viewport()->installEventFilter(this);
	ui.treeKeys->viewport()->installEventFilter(this);
	ui.treeIPC->viewport()->installEventFilter(this);
	ui.treeWnd->viewport()->installEventFilter(this);
	ui.treeCOM->viewport()->installEventFilter(this);
	ui.treeRecovery->viewport()->installEventFilter(this);
	ui.treeRecIgnore->viewport()->installEventFilter(this);
	//ui.treeAccess->viewport()->installEventFilter(this);
	if(ui.treeOptions) ui.treeOptions->viewport()->installEventFilter(this);
	ui.treeTriggers->viewport()->installEventFilter(this);
	ui.treeHideProc->viewport()->installEventFilter(this);
	ui.treeHostProc->viewport()->installEventFilter(this);
	ui.lstUsers->viewport()->installEventFilter(this);
	ui.treeTemplates->viewport()->installEventFilter(this);
	this->installEventFilter(this); // prevent enter from closing the dialog

	restoreGeometry(theConf->GetBlob("OptionsWindow/Window_Geometry"));

	foreach(QTreeWidget * pTree, this->findChildren<QTreeWidget*>()) {
		QByteArray Columns = theConf->GetBlob("OptionsWindow/" + pTree->objectName() + "_Columns");
		if (!Columns.isEmpty()) 
			pTree->header()->restoreState(Columns);
	}
	// Keep Type interactive; compare widths only after the Stop page is laid out.
	ui.treeStop->header()->setStretchLastSection(false);
	ui.treeStop->header()->setSectionResizeMode(0, QHeaderView::Interactive);
	ui.treeStop->header()->setSectionResizeMode(1, QHeaderView::Stretch);
	m_StopTypeWidth = ui.treeStop->columnWidth(0);
	// a layout remembered from before must not bring back what this kind of box does not have
	ApplyPlatformColumns();

	if (theAPI->GetGlobalSettings()->GetBool("EditAdminOnly", false) && !IsAdminUser())
	{
		for (int I = 0; I < ui.tabs->count(); I++) {
			QGridLayout* pGrid = qobject_cast<QGridLayout*>(ui.tabs->widget(I)->layout());
			QTabWidget* pSubTabs = pGrid ? qobject_cast<QTabWidget*>(pGrid->itemAt(0)->widget()) : NULL;
			if (!pSubTabs) {
				ui.tabs->widget(I)->setEnabled(false);
			}
			else {
				for (int J = 0; J < pSubTabs->count(); J++) {
					pSubTabs->widget(J)->setEnabled(false);
				}
			}
		}
	}

	// Observe navigation keys before the tab bars consume them, including the new File Options tabs.
	for (auto* bar : ui.tabs->findChildren<QTabBar*>())
		bar->installEventFilter(m_pControlHelp);

	int iOptionTree = theConf->GetInt("Options/OptionTree", 2);
	if (iOptionTree == 2)
		iOptionTree = iViewMode == 2 ? 1 : 0;

	if (iOptionTree) {
		m_HoldChange = true;
		OnSetTree();
		m_HoldChange = false;
	}
	else {
		//this->setMinimumHeight(390);

		QWidget* pSearch = AddConfigSearch(ui.tabs);
		ui.horizontalLayout->insertWidget(0, pSearch);
		// use this as context, so the deferred call is dropped if the window gets destroyed first
		QTimer::singleShot(0, this, [this]() {
			if (m_pSearch && ui.tabs) // ui.tabs is gone once OnSetTree switched to the tree view
				m_pSearch->setMaximumWidth(ui.tabs->tabBar()->width());
		});

		QAction* pSetTree = new QAction();
		connect(pSetTree, SIGNAL(triggered()), this, SLOT(OnSetTree()));
		pSetTree->setShortcut(QKeySequence("Ctrl+Alt+T"));
		pSetTree->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		this->addAction(pSetTree);
	}
	m_pSearch->setPlaceholderText(tr("Search for options"));
	
	SetTabOrder(this);
}

void COptionsWindow::ApplyIniEditFont()
{
	QFont font; // defaults to application font
	auto fontName = theConf->GetString("UIConfig/IniFont", "").trimmed();
	if (!fontName.isEmpty()) {
		font.fromString(fontName); // ignore fromString() fail
		//ui.txtIniSection->setFont(font);
		m_pCodeEdit->SetFont(font);
	}
}

void COptionsWindow::UpdateAutoCompletion()
{
	if (CCodeEdit::GetAutoCompletionMode() == CCodeEdit::AutoCompletionMode::Disabled || !m_pCodeEdit || !m_pCodeEdit->GetCompleter())
		return;

	// Get completion candidates from the highlighter
	QStringList candidates = CIniHighlighter::GetCompletionCandidates();

	// Update the completion model
	m_pCodeEdit->UpdateCompletionModel(candidates);
}

void COptionsWindow::ApplyAutoCompletionMode(int state)
{
	if (!m_pCodeEdit)
		return;

	if (!m_pCodeEdit->GetCompleter()) {
		QCompleter* completer = new QCompleter(m_pCodeEdit);
		completer->setModelSorting(QCompleter::CaseInsensitivelySortedModel);
		completer->setFilterMode(Qt::MatchContains);
		m_pCodeEdit->SetCompleter(completer);
	}

	if (state == Qt::Unchecked) {
		m_pCodeEdit->HideCompletionPopup();
		return;
	}

	UpdateAutoCompletion();
}

void COptionsWindow::OnAutoCompletionModeChanged(int state)
{
	ApplyAutoCompletionMode(state);
}

void COptionsWindow::OnSetTree()
{
	if (!ui.tabs) return;
	QWidget* pAltView = ConvertToTree(ui.tabs);
	m_pControlHelp->BindNavigationTree(m_pTree, m_pStack);
	ui.verticalLayout->replaceWidget(ui.tabs, pAltView);
	ui.tabs->deleteLater();
	ui.tabs = NULL;
}

void COptionsWindow::OnOptChanged() 
{
	if (m_HoldChange)
		return;
	m_SettingsHelpPending = true;
	m_PendingChanges.Update(sender(), m_pTree);
	ui.buttonBox->button(QDialogButtonBox::Apply)->setEnabled(true);
}

COptionsWindow::~COptionsWindow()
{
	theConf->SetBlob("OptionsWindow/Window_Geometry",saveGeometry());

	foreach(QTreeWidget * pTree, this->findChildren<QTreeWidget*>()) 
		theConf->SetBlob("OptionsWindow/" + pTree->objectName() + "_Columns", pTree->header()->saveState());
}

void COptionsWindow::closeEvent(QCloseEvent *e)
{
	emit Closed();
	this->deleteLater();
}

QString COptionsWindow::AccessHelpSetting(EAccessType type, int mode)
{
	if (mode < 0 || mode >= eMaxAccessMode)
		return QString();
	if (type == eWnd && mode == eIgnoreUIPI)
		mode = eOpen;
	const QString setting = MakeAccessStr(type, (EAccessMode)mode);
	return setting == "Unknown" ? QString() : setting;
}

QString COptionsWindow::CopyHelpSetting(int action)
{
	switch (action) {
	case eCopyAlways: return "CopyAlways";
	case eDontCopy: return "DontCopy";
	case eCopyEmpty: return "CopyEmpty";
	case eCopyNewer: return "CopyNewer";
	default: return QString();
	}
}

QStringList COptionsWindow::InternetHelpTopics(int mode, bool exception) const
{
	if (mode < 0 || mode > 2)
		return QStringList();
	QStringList names;
	if (exception) {
		names.append("ProcessGroup");
		if (mode == 0)
			mode = ui.cmbBlockINet->currentData().toInt();
	}
	if (mode == 1)
		names.append("AllowNetworkAccess");
	else if (mode == 2)
		names.append("ClosedFilePath");
	return names;
}

void COptionsWindow::BindSettingHelp()
{
	const char context = m_Template ? 't' : 's';
	auto* help = new CControlHelp(this, context);
	help->EnableFollowing();
	help->SetPendingCheck([this]() { return m_SettingsHelpPending || m_IniHelpPending; });
	m_pControlHelp = help;
	BindRuleHelp();

	// Keep the existing left-click explanations available alongside full documentation.
	auto bindHelpButton = [this, help, context](QToolButton* button, const QStringList& topics) {
		help->BindTopics(button, topics);
		button->setContextMenuPolicy(Qt::ActionsContextMenu);
		for (const QString& topic : topics) {
			auto* action = new QAction(tr("Open Documentation: %1").arg(topic), button);
			connect(action, &QAction::triggered, this, [topic, context]() {
				theGUI->OpenSettingDocumentation(topic, context);
			});
			button->addAction(action);
		}
	};
	bindHelpButton(ui.btnBorderLabelHelp, { "BorderLabelPosition", "BorderLabelFont" });
	bindHelpButton(ui.btnStopHelp, { "LeaderProcess", "LingerProcess" });
	bindHelpButton(ui.btnLingerHelp, { "LingerLeniency", "LingerExemptWnds" });

	help->Bind(ui.btnBoxIcon, "BoxIcon");
	help->Bind(ui.btnAddCmd, "RunCommand");
	help->Bind(ui.btnAddGroup, "ProcessGroup");
	help->Bind(ui.btnAddProg, "ProcessGroup");
	help->Bind(ui.btnAddTemplate, "Template");
	help->Bind(ui.btnAddUser, "Enabled");
	help->Bind(ui.btnAddProcess, "HideHostProcess");
	help->Bind(ui.btnHostProcessAllow, "DenyHostAccess");
	help->Bind(ui.btnHostProcessDeny, "DenyHostAccess");

	help->Bind(ui.btnForceProg, "ForceProcess");
	help->Bind(ui.btnForceDir, "ForceFolder");
	help->Bind(ui.btnForceChild, "ForceChildren");
	help->Bind(ui.btnBreakoutProg, "BreakoutProcess");
	help->Bind(ui.btnBreakoutDir, "BreakoutFolder");
	help->Bind(ui.btnBreakoutDoc, "BreakoutDocument");
	help->BindTopics(ui.btnAddStartProg, { "ClosedIpcPath", "ProcessGroup" });
	help->BindTopics(ui.btnAddStopProg, { "LeaderProcess", "LingerProcess" });

	help->BindTopics(ui.btnAddCopy, { "CopyAlways", "DontCopy", "CopyEmpty", "CopyNewer" });
	auto bindAccess = [this, help](QToolButton* button, EAccessType type) {
		QStringList topics;
		for (EAccessMode mode : GetAccessModes(type)) {
			const QString setting = AccessHelpSetting(type, mode);
			if (!setting.isEmpty() && !topics.contains(setting))
				topics.append(setting);
		}
		help->BindTopics(button, topics);
	};
	bindAccess(ui.btnAddFile, eFile);
	bindAccess(ui.btnAddKey, eKey);
	bindAccess(ui.btnAddIPC, eIPC);
	bindAccess(ui.btnAddWnd, eWnd);
	bindAccess(ui.btnAddCOM, eCOM);

	help->BindTopics(ui.btnAddINetProg, { "AllowNetworkAccess", "ClosedFilePath", "ProcessGroup" });
	help->Bind(ui.btnAddFwRule, "NetworkAccess");
	help->Bind(ui.btnAddDns, "NetworkDnsFilter");
	help->Bind(ui.btnAddProxy, "NetworkUseProxy");
	help->Bind(ui.btnAddRecovery, "RecoverFolder");
	help->Bind(ui.btnAddRecIgnore, "AutoRecoverIgnore");
	help->Bind(ui.btnAddRecIgnoreExt, "AutoRecoverIgnore");
	help->Bind(ui.btnAddAutoRun, "StartProgram");
	help->Bind(ui.btnAddAutoSvc, "StartService");
	help->Bind(ui.btnAddAutoExec, "AutoExec");
	help->Bind(ui.btnAddRecoveryCmd, "OnFileRecovery");
	help->Bind(ui.btnAddDeleteCmd, "OnBoxDelete");
	help->Bind(ui.btnAddTerminateCmd, "OnBoxTerminate");

	// Lists without a guide offer the relevant settings when no row is targeted.
	help->Bind(ui.treeRun, "RunCommand");
	help->Bind(ui.treeGroups, "ProcessGroup");
	help->Bind(ui.treeTemplates, "Template");
	help->Bind(ui.treeHideProc, "HideHostProcess");
	help->Bind(ui.treeHostProc, "DenyHostAccess");
	help->BindTopics(ui.treeForced, { "ForceProcess", "ForceFolder", "ForceChildren" });
	help->BindTopics(ui.treeBreakout, { "BreakoutProcess", "BreakoutFolder", "BreakoutDocument" });
	help->BindTopics(ui.treeStart, { "ClosedIpcPath", "ProcessGroup" });
	help->BindTopics(ui.treeStop, { "LeaderProcess", "LingerProcess" });
	help->BindTopics(ui.treeInjectDll, { "InjectDll", "InjectDll64", "InjectDllARM64" });

	help->BindTree(ui.treeRun, [](QTreeWidgetItem*) { return "RunCommand"; });
	help->BindTree(ui.treeGroups, [](QTreeWidgetItem*) { return "ProcessGroup"; });
	help->BindTree(ui.treeTemplates, [](QTreeWidgetItem*) { return "Template"; });
	help->BindTreeTopics(ui.treeStart, [](QTreeWidgetItem*) {
		return QStringList{ "ClosedIpcPath", "ProcessGroup" };
	});
	help->BindTree(ui.treeStop, [this](QTreeWidgetItem* item) {
		auto* combo = qobject_cast<QComboBox*>(ui.treeStop->itemWidget(item, 0));
		const QVariant leader = combo && combo->currentIndex() >= 0 ? combo->currentData() : item->data(0, Qt::UserRole + 1);
		return leader.toBool() ? "LeaderProcess" : "LingerProcess";
	});
	help->BindTree(ui.treeCopy, [this](QTreeWidgetItem* item) -> QString {
		auto* combo = qobject_cast<QComboBox*>(ui.treeCopy->itemWidget(item, 0));
		bool ok;
		int action = (combo ? combo->currentData() : item->data(0, Qt::UserRole)).toInt(&ok);
		if (ok && action == -1)
			action = item->data(0, CopyHelpActionRole).toInt(&ok);
		return ok ? CopyHelpSetting(action) : QString();
	});

	help->BindTree(ui.treeNetFw, [](QTreeWidgetItem*) { return "NetworkAccess"; });
	help->BindTree(ui.treeDns, [](QTreeWidgetItem*) { return "NetworkDnsFilter"; });
	help->BindTree(ui.treeProxy, [](QTreeWidgetItem*) { return "NetworkUseProxy"; });
	help->BindTree(ui.treeRecovery, [](QTreeWidgetItem*) { return "RecoverFolder"; });
	help->BindTree(ui.treeRecIgnore, [](QTreeWidgetItem*) { return "AutoRecoverIgnore"; });
	help->BindTree(ui.treeHideProc, [](QTreeWidgetItem*) { return "HideHostProcess"; });
	help->BindTree(ui.treeHostProc, [](QTreeWidgetItem*) { return "DenyHostAccess"; });
	help->Bind(ui.lstUsers, "Enabled");
	help->BindTreeTopics(ui.treeINet, [this](QTreeWidgetItem* item) {
		auto* combo = qobject_cast<QComboBox*>(ui.treeINet->itemWidget(item, 1));
		// An unavailable WFP mode has no corresponding combo selection.
		const QVariant value = combo && combo->currentIndex() >= 0 ? combo->currentData() : item->data(1, Qt::UserRole);
		bool ok;
		const int mode = value.toInt(&ok);
		return ok ? InternetHelpTopics(mode, true) : QStringList();
	});

	help->BindTopics(ui.cmbBoxType, { "UseSecurityMode", "UsePrivacyMode", "NoSecurityIsolation",
		"NoSecurityFiltering", "Template_RpcPortBindingsExt" }, 0, help->BoxPresetGuide());
	help->BindTopics(ui.chkProtectBox, { "NeverDelete", "NeverRemove" });
	help->BindVirtualizationScheme(ui.cmbVersion, ui.lblScheme);
	help->BindTopics(ui.chkCreateToken, { "SandboxieAllGroup", "UseCreateToken" });
	for (auto* button : { ui.radStartAll, ui.radStartSelected, ui.radStartExcept })
		help->BindTopics(button, { "ClosedIpcPath", "ProcessGroup" });
	auto setGuide = [](const QString& path, std::initializer_list<QWidget*> widgets) {
		const QString url = QStringLiteral("sbie://docs/") + path;
		for (QWidget* widget : widgets)
			widget->setProperty("documentationGuide", url);
	};
	if (!m_Template)
		setGuide("PlusContent/SandboxOptions/", { ui.tabGeneral, ui.tabOptions });
	setGuide("Content/BorderColor/", { ui.tabBoxBorder });
	setGuide("PlusContent/SandboxOptions/#file-options", { ui.tabFile });
	setGuide("Content/FileMigrationSettings/", { ui.tabMigration, ui.btnAddCopy });
	setGuide("PlusContent/SandboxOptions/#restrictions", { ui.tabRestrictions });
	setGuide("PlusContent/SandboxOptions/#isolation", { ui.tabOtherRestrictions });
	setGuide("Content/RunCommand/", { ui.tabRun });
	setGuide("PlusContent/SandboxOptions/#security-hardening", { ui.tabHarden });
	setGuide("PlusContent/SandboxOptions/#security-isolation", { ui.tabIsolation });
	setGuide("Content/ConfidentialBox/", { ui.tabPrivate });
	setGuide("Content/JobObjects/", { ui.tabJob });
	setGuide("PlusContent/SandboxOptions/#advanced-security", { ui.tabPrivileges });
	setGuide("Content/ProcessGroup/", { ui.tabGroups });
	setGuide("Content/ProgramForcingControls/", { ui.tabForceProgs });
	setGuide("Content/BreakoutExecution/", { ui.tabBreakout });
	setGuide("Content/ProgramStopSettings/", { ui.tabStop });
	setGuide("PlusContent/SandboxOptions/#start-restrictions", { ui.tabStart });
	setGuide("Content/ResourceAccess/", { ui.tabAccess, ui.tabFiles, ui.tabKeys, ui.tabIPC, ui.tabWnd, ui.tabCOM,
		ui.btnAddFile, ui.btnAddKey, ui.btnAddIPC, ui.btnAddWnd, ui.btnAddCOM });
	setGuide("PlusContent/SandboxOptions/#access-policies", { ui.tabPolicy });
	setGuide("PlusContent/FileRecovery/", { ui.tabRecovery, ui.tabQuickRecovery, ui.tabImmediateRecovery });
	setGuide("PlusContent/Triggers/", { ui.tabTriggers });
	setGuide("PlusContent/ProcessRestrictions/", { ui.tabINet, ui.cmbBlockINet, ui.btnAddINetProg });
	setGuide("PlusContent/WFPSupport/", { ui.tabNetFw });
	setGuide("PlusContent/DNSFilter/", { ui.tabDNS });
	setGuide("PlusContent/ProxySupport/", { ui.tabNetProxy });
	setGuide("PlusContent/SandboxOptions/#network-other", { ui.tabNetConfig });
	setGuide("PlusContent/SandboxOptions/#compatibility", { ui.tabCompat });
	setGuide("PlusContent/SandboxOptions/#dlls-extensions", { ui.tabDlls });
	setGuide("PlusContent/SandboxOptions/#processes", { ui.tabProcesses });
	setGuide("PlusContent/SandboxOptions/#privacy", { ui.tabPrivacy });
	setGuide("Content/UserAccountsSettings/", { ui.tabUsers });
	setGuide("Content/SandboxieTrace/", { ui.tabTracing });
	setGuide("Content/Template/", { ui.tab_11 });
	setGuide("PlusContent/SandboxOptions/#template-folders", { ui.tab_12 });
	setGuide("PlusContent/SandboxOptions/#accessibility", { ui.tab_13 });
	setGuide("Content/SandboxieIni/", { ui.tabEdit });
	help->BindTopics(ui.cmbBlockINet, { "AllowNetworkAccess", "ClosedFilePath", "ProcessGroup" });
	help->BindCombo(ui.cmbBlockINet, [this](int row) {
		return InternetHelpTopics(ui.cmbBlockINet->itemData(row).toInt(), false);
	});

	help->Bind(ui.chkBlockWMI, "Template_BlockAccessWMI");
	help->Bind(ui.chkHideHostApps, "Template_HideInstalledPrograms");
	help->Bind(ui.chkOpenProtectedStorage, "Template_OpenProtectedStorage");
	help->Bind(ui.chkLessConfidential, "Template_LessConfidentialBox");
	help->BindTopics(ui.chkOpenCOM, { "Template_OpenCOM", "Template_BoxedCOM" });
	help->Bind(ui.chkBlockDns, "Template_BlockDNS");
	help->Bind(ui.chkBlockSamba, "Template_BlockPorts");
	help->Bind(ui.chkScreenReaders, "Template_ScreenReader");

	help->Bind(ui.txtNotes, "Note");
	help->Bind(ui.chkShowForRun, "ShowForRunIn");
	help->Bind(ui.cmbDblClick, "DblClickAction");
	help->Bind(ui.chkPinToTray, "PinToTray");
	help->Bind(ui.cmbBoxIndicator, "BoxNameTitle");
	help->Bind(ui.chkBorderInsideMaximized, "BorderInsideMaximized");
	help->Bind(ui.cmbBorderTaskbar, "BorderExcludeTaskbar");
	help->Bind(ui.cmbBorderCapture, "HideBordersFromCapture");
	help->Bind(ui.chkAutoEmpty, "AutoDelete");
	help->Bind(ui.cmbAutoDeleteSnapshot, "AutoDeleteSnapshotTarget");

	help->Bind(ui.chkForceProtection, "ForceProtectionOnMount");
	help->Bind(ui.chkEncrypt, "UseFileImage");
	help->Bind(ui.chkRawDiskNotify, "NotifyDirectDiskAccess");
	help->Bind(ui.chkRawDiskRead, "AllowRawDiskRead");
	help->Bind(ui.chkRamBox, "UseRamDisk");
	help->Bind(ui.chkAllowEfs, "EnableEFS");
	help->Bind(ui.chkCopyPrompt, "PromptForFileMigration");
	help->Bind(ui.chkNoCopyMsg, "NotifyNoCopy");
	help->Bind(ui.chkNoCopyWarn, "CopyLimitSilent");
	help->Bind(ui.chkDenyWrite, "CopyBlockDenyWrite");

	help->Bind(ui.chkBlockSpooler, "ClosePrintSpooler");
	help->Bind(ui.chkOpenSpooler, "OpenPrintSpooler");
	help->Bind(ui.chkPrintToFile, "AllowSpoolerPrintToFile");
	help->Bind(ui.chkOpenCredentials, "OpenCredentials");
	help->Bind(ui.chkCloseClipBoard, "OpenClipboard");
	help->Bind(ui.chkVmReadNotify, "NotifyProcessAccessDenied");
	help->Bind(ui.chkProtectPower, "BlockInterferePower");
	help->Bind(ui.chkUserOperation, "BlockInterferenceControl");
	help->Bind(ui.chkCoverBar, "AllowCoverTaskbar");
	help->Bind(ui.chkBlockCapture, "BlockScreenCapture");
	help->Bind(ui.chkOpenLsaEndpoint, "OpenLsaEndpoint");
	help->Bind(ui.chkOpenSamEndpoint, "OpenSamEndpoint");
	help->Bind(ui.chkOpenDevCMApi, "OpenDevCMApi");
	help->Bind(ui.chkOpenWpadEndpoint, "OpenWPADEndpoint");
	help->Bind(ui.chkRestrictDevices, "RestrictDevices");
	help->Bind(ui.chkMsiExemptions, "MsiInstallerExemptions");

	help->Bind(ui.chkSecurityMode, "UseSecurityMode");
	help->Bind(ui.chkDropRights, "DropAdminRights");
	help->Bind(ui.chkFakeElevation, "FakeAdminRights");
	help->Bind(ui.chkLockDown, "SysCallLockDown");
	help->Bind(ui.chkACLs, "UseOriginalACLs");
#ifdef INSIDER_BUILD
	help->Bind(ui.chkSbieDesktop, "UseSandboxDesktop");
#endif
	help->Bind(ui.chkNoSecurityFiltering, "NoSecurityFiltering");
	help->Bind(ui.chkNoSecurityIsolation, "NoSecurityIsolation");
	help->Bind(ui.chkOpenWndStation, "OpenWndStation");
	help->Bind(ui.chkNotifyProtect, "NotifyBoxProtected");
	help->Bind(ui.chkProtectWindow, "CoverBoxedWindows");
	help->Bind(ui.chkConfidential, "ConfidentialBox");
	help->Bind(ui.chkAdminOnly, "EditAdminOnly");
	help->Bind(ui.chkProtectAdminOnly, "ProtectAdminOnly");

	help->Bind(ui.txtTotalMemory, "TotalMemoryLimit");
	help->Bind(ui.txtTotalNumber, "ProcessNumberLimit");
	help->Bind(ui.txtCpuRateLimit, "CpuRateLimit");
	help->Bind(ui.chkNestedJobs, "AllowBoxedJobs");
	help->Bind(ui.chkAddToJob, "NoAddProcessToJob");
	help->Bind(ui.txtSingleMemory, "ProcessMemoryLimit");
	help->Bind(ui.chkDropConHostIntegrity, "DropConHostIntegrity");
	help->Bind(ui.chkDropPrivileges, "StripSystemPrivileges");
	help->Bind(ui.chkRestrictServices, "RunServicesAsSystem");
	help->Bind(ui.chkNotUntrusted, "NoUntrustedToken");
	help->Bind(ui.chkElevateRpcss, "RunRpcssAsSystem");
	help->Bind(ui.chkProtectSCM, "UnrestrictedSCM");
	help->Bind(ui.chkSbieLogon, "SandboxieLogon");

	help->Bind(ui.chkDisableForced, "DisableForceRules");
	help->Bind(ui.chkLingerLeniency, "LingerLeniency");
	help->Bind(ui.chkNoStopWnd, "LingerExemptWnds");
	help->Bind(ui.chkStartBlockMsg, "NotifyStartRunAccessDenied");
	help->Bind(ui.chkAlertBeforeStart, "AlertBeforeStart");
	help->Bind(ui.chkNoOpenForBox, "DontOpenForBoxed");
	help->Bind(ui.chkCloseForBox, "AlwaysCloseForBoxed");
	help->Bind(ui.chkUseSpecificity, "UseRuleSpecificity");
	help->Bind(ui.chkPrivacy, "UsePrivacyMode");

	help->Bind(ui.chkINetBlockMsg, "NotifyInternetAccessDenied");
	help->Bind(ui.chkINetBlockPrompt, "PromptForInternetAccess");
	help->Bind(ui.chkUseProxyThreads, "UseProxyThreads");
	help->Bind(ui.chkBlockNetParam, "BlockNetParam");
	help->Bind(ui.chkBlockNetShare, "BlockNetworkFiles");
	help->Bind(ui.cmbNIC, "BindAdapter");
	help->Bind(ui.chkAutoRecovery, "AutoRecover");
	help->Bind(ui.chkUseIgnoreForQuick, "UseAutoRecoverIgnoreForQuick");

	help->Bind(ui.chkPreferExternalManifest, "PreferExternalManifest");
	help->Bind(ui.chkRestartOnPCA, "NoRestartOnPCA");
	help->Bind(ui.chkUseSbieWndStation, "UseSbieWndStation");
	help->Bind(ui.chkNoPanic, "ExcludeFromTerminateAll");
	help->Bind(ui.chkForceRestart, "ForceRestartAll");
	help->Bind(ui.chkUseSbieDeskHack, "UseSbieDeskHack");
	help->Bind(ui.chkElevateCreateProcessFix, "ApplyElevateCreateProcessFix");
	help->Bind(ui.chkComTimeout, "RpcMgmtSetComTimeout");
	help->Bind(ui.chkUseElectronDetection, "UseElectronDetection");
	help->Bind(ui.chkHostProtect, "ProtectHostImages");
	help->Bind(ui.chkHostProtectMsg, "NotifyImageLoadDenied");
	help->Bind(ui.chkHideNonSystemProcesses, "HideNonSystemProcesses");
	help->Bind(ui.chkHideOtherBoxes, "HideOtherBoxes");
	help->Bind(ui.chkHideFirmware, "HideFirmwareInfo");
	help->Bind(ui.chkHideSerial, "HideDiskSerialNumber");
	help->Bind(ui.chkHideUID, "RandomRegUID");
	help->Bind(ui.cmbLangID, "CustomLCID");
	help->Bind(ui.chkHideMac, "HideNetworkAdapterMAC");

	help->Bind(ui.chkMonitorAdminOnly, "MonitorAdminOnly");
	help->Bind(ui.chkDisableMonitor, "DisableResourceMonitor");
	help->Bind(ui.chkDnsTrace, "DnsTrace");
	help->Bind(ui.chkHookTrace, "HookTrace");
	help->Bind(ui.chkDbgTrace, "DebugTrace");
	help->Bind(ui.chkErrTrace, "ErrorTrace");
	help->Bind(ui.chkApiTrace, "ApiTrace");

	help->Bind(ui.cmbBoxBorder, "BorderColor");
	help->Bind(ui.spinBorderWidth, "BorderColor");
	help->Bind(ui.spinBorderAlpha, "BorderColor");
	help->Bind(ui.cmbBoxBorderText, "BorderColor");
	help->Bind(ui.chkBorderLabelOnly, "BorderColor");
	help->Bind(ui.spinLabelWidth, "BorderLabelFont");
	help->Bind(ui.cmbBorderLabelPlacement, "BorderLabelPosition");
	help->Bind(ui.spinBorderLabelPercent, "BorderLabelPosition");
	help->Bind(ui.cmbBorderLabelText, "BorderLabelPosition");
	help->Bind(ui.cmbBorderMovement, "BorderLabelPosition");

	help->Bind(ui.chkCopyLimit, "CopyLimitKb");
	help->Bind(ui.txtCopyLimit, "CopyLimitKb");
	help->Bind(ui.chkVmRead, "ReadIpcPath");
	help->Bind(ui.chkNoWindowRename, "NoRenameWinClass");
	help->Bind(ui.txtIPv6, "BindAdapterIP");
	help->Bind(ui.txtIPv4, "BindAdapterIP");
}

bool COptionsWindow::eventFilter(QObject *source, QEvent *event)
{
	if (source == ui.lblBorderLabelFont && (event->type() == QEvent::Resize || event->type() == QEvent::FontChange))
		UpdateBorderLabelFontName();

	auto isTreeViewport = [source](QAbstractItemView* view) {
		return view && source == view->viewport();
	};
	if (isTreeViewport(ui.treeStop) && !m_StopColumnsSized && !m_StopColumnsPending
		&& (event->type() == QEvent::Show || (event->type() == QEvent::Resize && ui.treeStop->isVisible()))) {
		m_StopColumnsPending = true;
		QTimer::singleShot(0, this, [this]() {
			m_StopColumnsPending = false;
			if (!ui.treeStop->viewport()->isVisible() || ui.treeStop->viewport()->size().isEmpty())
				return;
			// Fit narrow or oversized legacy Type columns once; keep later manual resizing.
			m_StopColumnsSized = true;
			const int ProgramWidth = ui.treeStop->columnWidth(1);
			ui.treeStop->resizeColumnToContents(0);
			const int FittedTypeWidth = ui.treeStop->columnWidth(0);
			if (m_StopTypeWidth >= FittedTypeWidth && m_StopTypeWidth <= ProgramWidth)
				ui.treeStop->setColumnWidth(0, m_StopTypeWidth);
		});
	}

	if (event->type() == QEvent::KeyPress && ((QKeyEvent*)event)->key() == Qt::Key_Escape 
		&& ((QKeyEvent*)event)->modifiers() == Qt::NoModifier
		&& source == m_pCodeEdit)
	{
		return true; // cancel event
	}

	if (event->type() == QEvent::KeyPress && ((QKeyEvent*)event)->key() == Qt::Key_Escape 
		&& ((QKeyEvent*)event)->modifiers() == Qt::NoModifier
		&& (source == ui.treeCopy->viewport()
			|| source == ui.treeINet->viewport() || source == ui.treeNetFw->viewport() 
			// || source == ui.treeAccess->viewport()
			|| source == ui.treeFiles->viewport() || source == ui.treeKeys->viewport() || source == ui.treeIPC->viewport() || source == ui.treeWnd->viewport() || source == ui.treeCOM->viewport() 
			|| (ui.treeOptions && source == ui.treeOptions->viewport())))
	{
		CloseCopyEdit(false);
		CloseINetEdit(false);
		CloseNetFwEdit(false);
		CloseAccessEdit(false);
		CloseOptionEdit(false);
        CloseNetProxyEdit(false);
		return true; // cancel event
	}

	if (event->type() == QEvent::KeyPress && (((QKeyEvent*)event)->key() == Qt::Key_Enter || ((QKeyEvent*)event)->key() == Qt::Key_Return) 
		&& (((QKeyEvent*)event)->modifiers() == Qt::NoModifier || ((QKeyEvent*)event)->modifiers() == Qt::KeypadModifier))
	{
		CloseCopyEdit(true);
		CloseINetEdit(true);
		CloseNetFwEdit(true);
		CloseAccessEdit(true);
		CloseOptionEdit(true);
		CloseNetProxyEdit(true);
		return true; // cancel event
	}

	if (event->type() == QEvent::KeyPress && ((QKeyEvent*)event)->key() == Qt::Key_Delete
		&& ((QKeyEvent*)event)->modifiers() == Qt::NoModifier)
	{
		CloseCopyEdit(true);
		CloseINetEdit(true);
		CloseNetFwEdit(true);
		CloseAccessEdit(true);
		CloseOptionEdit(true);
		CloseNetProxyEdit(true);

		if (isTreeViewport(ui.treeCopy))				OnDelCopyRule();
		else if (isTreeViewport(ui.treeRun))			OnDelCommand();
		else if (isTreeViewport(ui.treeGroups))		OnDelProg();
		else if (isTreeViewport(ui.treeForced))		OnDelForce();
		else if (isTreeViewport(ui.treeBreakout))		OnDelBreakout();
		else if (isTreeViewport(ui.treeStop))			OnDelStopProg();
		else if (isTreeViewport(ui.treeStart))		OnDelStartProg();
		else if (isTreeViewport(ui.treeINet))			OnDelINetProg();
		else if (isTreeViewport(ui.treeNetFw))		OnDelNetFwRule();
		else if (isTreeViewport(ui.treeDns))			OnDelDnsFilter();
		else if (isTreeViewport(ui.treeProxy))		OnDelNetProxy();
		else if (isTreeViewport(ui.treeFiles))		OnDelFile();
		else if (isTreeViewport(ui.treeKeys))			OnDelKey();
		else if (isTreeViewport(ui.treeIPC))			OnDelIPC();
		else if (isTreeViewport(ui.treeWnd))			OnDelWnd();
		else if (isTreeViewport(ui.treeCOM))			OnDelCOM();
		else if (isTreeViewport(ui.treeRecovery))		OnDelRecEntry();
		else if (isTreeViewport(ui.treeRecIgnore))	OnDelRecIgnoreEntry();
		else if (ui.treeOptions && isTreeViewport(ui.treeOptions)) OnDelOption();
		else if (isTreeViewport(ui.treeTriggers))		OnDelAuto();
		else if (isTreeViewport(ui.treeHideProc))		OnDelProcess();
		else if (isTreeViewport(ui.treeHostProc))		OnDelHostProcess();
		else if (isTreeViewport(ui.lstUsers))			OnDelUser();
		else if (isTreeViewport(ui.treeTemplates))	OnDelTemplates();
		else return QDialog::eventFilter(source, event);

		return true;
	}
	
	if (source == ui.treeCopy->viewport() && event->type() == QEvent::MouseButtonPress)
	{
		CloseCopyEdit();
	}

	if (source == ui.treeINet->viewport() && event->type() == QEvent::MouseButtonPress)
	{
		CloseINetEdit();
	}

	if (source == ui.treeNetFw->viewport() && event->type() == QEvent::MouseButtonPress)
	{
		CloseNetFwEdit();
	}

    if (source == ui.treeProxy->viewport() && event->type() == QEvent::MouseButtonPress)
	{
		CloseNetProxyEdit();
	}

	if (//source == ui.treeAccess->viewport() 
		(source == ui.treeFiles->viewport() || source == ui.treeKeys->viewport() || source == ui.treeIPC->viewport() || source == ui.treeWnd->viewport() || source == ui.treeCOM->viewport())
		&& event->type() == QEvent::MouseButtonPress)
	{
		CloseAccessEdit();
	}


	if ((ui.treeOptions && source == ui.treeOptions->viewport()) && event->type() == QEvent::MouseButtonPress)
	{
		CloseOptionEdit();
	}

	// Tooltip handling
	if (source == m_pCodeEdit && event->type() == QEvent::ToolTip) {
		// Check if tooltips are completely disabled
		if (CIniHighlighter::GetTooltipMode() == CIniHighlighter::TooltipMode::Disabled)
			return false;
		const char currentContext = m_Template ? 't' : 's';

		QHelpEvent* helpEvent = static_cast<QHelpEvent*>(event);

		// Find the text edit widget inside CCodeEdit
		QTextEdit* pTextEdit = m_pCodeEdit->GetTextEdit();
		if (pTextEdit) {
			// Convert mouse position to text cursor position
			QPoint pos = pTextEdit->viewport()->mapFrom(m_pCodeEdit, helpEvent->pos());
			QTextCursor cursor = pTextEdit->cursorForPosition(pos);

			// Get the current line to check if it's a comment
			QTextBlock block = cursor.block();
			QString currentLine = block.text();

			// Don't show tooltips for comment lines
			if (CIniHighlighter::IsCommentLine(currentLine))
				return false;

			// Custom word selection that includes dots and underscores
			int initialPos = cursor.position() - block.position();
			int startPos = initialPos;
			int endPos = initialPos;

			// Move to start of the word
			while (startPos > 0) {
				QChar c = currentLine[startPos - 1];
				if (c.isLetterOrNumber() || c == '_' || c == '.')
					startPos--;
				else
					break;
			}

			// Move to end of the word
			while (endPos < currentLine.length()) {
				QChar c = currentLine[endPos];
				if (c.isLetterOrNumber() || c == '_' || c == '.')
					endPos++;
				else
					break;
			}

			const int equalsIndex = currentLine.indexOf('=');
			// Only show setting tooltips on the key side of the line.
			if ((equalsIndex < 0 || endPos <= equalsIndex)
				&& CIniHighlighter::IsValidTooltipContext(currentLine.left(endPos))) {
				// Only try to show tooltips if settings are loaded
				if (CIniHighlighter::IsSettingsLoaded()) {
					QString settingName = currentLine.mid(startPos, endPos - startPos);
					if (settingName.endsWith('='))
						settingName.chop(1);
					const QString settingValue = equalsIndex >= 0 ? currentLine.mid(equalsIndex + 1).trimmed() : QString();
					QString tooltipText = CIniHighlighter::GetSettingTooltip(settingName, settingValue, currentContext);
					if (!tooltipText.isEmpty()) {
						QToolTip::showText(helpEvent->globalPos(), tooltipText, pTextEdit);
						return true;
					}
				}
			}
			QToolTip::hideText();
		}
	}

	return QDialog::eventFilter(source, event);
}

//void COptionsWindow::OnWithTemplates()
//{
//	m_Template = ui.chkWithTemplates->isChecked();
//	ui.buttonBox->setEnabled(!m_Template);
//	LoadConfig();
//}

void COptionsWindow::ReadAdvancedCheck(const QString& Name, QCheckBox* pCheck, const QString& Value)
{
	if (!m_DebugOptions.contains(pCheck))
		m_pControlHelp->Bind(pCheck, Name);
	QString Data = m_pBox->GetText(Name);
	if (Data == Value)			pCheck->setCheckState(Qt::Checked);
	else if (Data.isEmpty())	pCheck->setCheckState(Qt::Unchecked);
	else						pCheck->setCheckState(Qt::PartiallyChecked);
}

int COptionsWindow__GetBoolConfig(const QString& Value)
{
	QString temp = Value.left(1).toLower();
	if (temp == "y")
		return 1;
	else if (temp == "n")
		return 0;
	return -1;
}

void COptionsWindow::ReadGlobalCheck(QCheckBox* pCheck, const QString& Setting, bool bDefault)
{
	m_pControlHelp->Bind(pCheck, Setting);
	int iLocal = COptionsWindow__GetBoolConfig(m_pBox->GetText(Setting));
	int iTemplate = COptionsWindow__GetBoolConfig(m_pBox->GetText(Setting, QString(), false, true, true));
	int iGlobal = COptionsWindow__GetBoolConfig(m_pBox->GetText(Setting, QString(), true));

	bool bTemplate = m_pBox->GetBool(Setting, bDefault, true, true);
	if (iLocal != -1) 
		pCheck->setChecked(iLocal == 1);
	else
		pCheck->setChecked(iTemplate != -1 ? iTemplate == 1 : iGlobal != -1 ? iGlobal == 1 : bDefault);
	QStringList Info;
	Info.append(tr("Box: %1").arg(iLocal == 1 ? "y" : "n"));
	if (iTemplate != -1)	Info.append(tr("Template: %1").arg(iTemplate == 1 ? "y" : "n"));
	if (iGlobal != -1)		Info.append(tr("Global: %1").arg(iGlobal == 1 ? "y" : "n"));
	Info.append(tr("Default: %1").arg(bDefault ? "y" : "n"));
	pCheck->setToolTip(Info.join("\r\n"));
}

void COptionsWindow::WriteGlobalCheck(QCheckBox* pCheck, const QString& Setting, bool bDefault)
{
	bool bLocal = pCheck->isChecked();
	bool bPreset = m_pBox->GetBool(Setting, bDefault, true, true);
	SB_STATUS Status;
	if(bPreset == bLocal)
		Status = m_pBox->DelValue(Setting);
	else 
		Status = m_pBox->SetText(Setting, bLocal ? "y" : "n");

	if (!Status)
		throw Status;
}

void COptionsWindow::LoadConfig()
{
	m_ConfigDirty = false;
	m_StartRadioBaselineLoaded = false;

	m_HoldChange = true;
	int iHighlightPendingChanges = theConf->GetInt("Options/HighlightPendingChanges", 2);
	if (iHighlightPendingChanges == 2)
		iHighlightPendingChanges = theConf->GetInt("Options/ViewMode", 1) != 2 ? 1 : 0;
	m_PendingChanges.SetEnabled(iHighlightPendingChanges != 0, m_pTree);

	LoadTemplates();

	LoadGeneral();

	LoadGroups();

	LoadForced();

	LoadStop();

	LoadStart();

	LoadINetAccess();
	LoadNetFwRules();
	LoadWineLists();
	LoadDnsFilter();
	LoadNetProxy();
	LoadNetwork();

	LoadAccessList();

	LoadRecoveryList();

	LoadAdvanced();
	LoadDebug();
	
	UpdateBoxType();

	// Update autocompletion after all settings are loaded
	UpdateAutoCompletion();
	m_PendingChanges.CaptureItemBaselines(m_pTree);
	m_PendingChanges.CaptureCheckboxBaselines();
	m_PendingChanges.CaptureRadioButtonBaselines();
	m_PendingChanges.CaptureValueBaselines();

	m_HoldChange = false;
}

void COptionsWindow::WriteAdvancedCheck(QCheckBox* pCheck, const QString& Name, const QString& Value)
{
	SB_STATUS Status;
	if (pCheck->checkState() == Qt::Checked)		
		Status = m_pBox->SetText(Name, Value);
	else if (pCheck->checkState() == Qt::Unchecked) 
		Status = m_pBox->DelValue(Name);
	
	if (!Status)
		throw Status;
}

void COptionsWindow::WriteAdvancedCheck(QCheckBox* pCheck, const QString& Name, const QString& OnValue, const QString& OffValue)
{
	//if (pCheck->checkState() == Qt::PartiallyChecked)
	//	return;

	if (!pCheck->isEnabled())
		return;

	QString StrValue;
	if (pCheck->checkState() == Qt::Checked)
	{
		if (!OnValue.isEmpty())
			StrValue = OnValue;
	}
	else if (pCheck->checkState() == Qt::Unchecked)
	{
		if (!OffValue.isEmpty())
			StrValue = OffValue;
	}

	QStringList Values = m_pBox->GetTextList(Name, false);
	foreach(const QString & CurValue, Values) {
		if (CurValue.contains(","))
			continue;
		if (!StrValue.isEmpty() && CurValue == StrValue)
			StrValue.clear();
		else
			m_pBox->DelValue(Name, CurValue);
	}

	if (!StrValue.isEmpty()) {
		SB_STATUS Status = m_pBox->AppendText(Name, StrValue);
		if (!Status)
			throw Status;
	}
}

void COptionsWindow::WriteText(const QString& Name, const QString& Value)
{
	SB_STATUS Status = m_pBox->SetText(Name, Value);
	if (!Status)
		throw Status;
}

void COptionsWindow::WriteTextList(const QString& Setting, const QStringList& List)
{
	SB_STATUS Status = m_pBox->UpdateTextList(Setting, List, m_Template);
	if (!Status)
		throw Status;
}

void COptionsWindow::WriteTextSafe(const QString& Name, const QString& Value)
{
	QStringList List = m_pBox->GetTextList(Name, false);

	// clear all non per process (name=program.exe,value) entries 
	for (int i = 0; i < List.count(); i++) {
		if (!List[i].contains(","))
			List.removeAt(i--);
	}

	// Prepend the global entry
	if (!Value.isEmpty()) List.append(Value);

	WriteTextList(Name, List);
}

QString COptionsWindow::ReadTextSafe(const QString& Name, const QString& Default)
{
	QStringList List = m_pBox->GetTextList(Name, false);

	for (int i = 0; i < List.count(); i++) {
		if (!List[i].contains(","))
			return List[i];
	}

	return Default;
}

void COptionsWindow::SaveConfig()
{
	bool UpdatePaths = false;

	m_pBox->SetRefreshOnChange(false);

	try
	{
		if (m_GeneralChanged)
			SaveGeneral();
		if (m_CopyRulesChanged)
			SaveCopyRules();

		if (m_GroupsChanged)
			SaveGroups();

		if (m_ForcedChanged)
			SaveForced();

		if (m_StopChanged)
			SaveStop();

		if (m_StartChanged)
			SaveStart();

		if (m_INetBlockChanged)
			SaveINetAccess();
		if (m_NetFwRulesChanged)
			SaveNetFwRules();
		if (m_DnsFilterChanged)
			SaveDnsFilter();
		if (m_NetProxyChanged)
			SaveNetProxy();
		if (m_WineListsChanged)
			SaveWineLists();
		if (m_NetworkChanged)
			SaveNetwork();

		if (m_AccessChanged) {
			SaveAccessList();
			UpdatePaths = true;
		}

		if (m_RecoveryChanged)
			SaveRecoveryList();

		if (m_AdvancedChanged)
			SaveAdvanced();
		SaveDebug();

		if (m_TemplatesChanged)
			SaveTemplates();

		if (m_FoldersChanged)
			SaveFolders();
	}
	catch (SB_STATUS Status)
	{
		theGUI->CheckResults(QList<SB_STATUS>() << Status, theGUI);
	}

	m_pBox->SetRefreshOnChange(true);
	m_pBox->CommitIniChanges();

	if (UpdatePaths)
		TriggerPathReload();
}

static QString NormalizeFileRootPath(QString Value)
{
	Value = Value.trimmed();
	Value.replace('/', '\\');
	return Value.toCaseFolded();
}

static bool ConfirmFileRootPathChanges(QWidget* Parent, bool Template,
	QStringList NewFileRootPaths, QStringList OldFileRootPaths)
{
	for (QString& Value : NewFileRootPaths)
		Value = NormalizeFileRootPath(Value);
	for (QString& Value : OldFileRootPaths)
		Value = NormalizeFileRootPath(Value);
	return NewFileRootPaths == OldFileRootPaths ||
		CSettingsWindow::ConfirmFileRootPathChange(Parent, Template);
}

static QStringList GetFileRootPathsFromIniSection(const QString& Section)
{
	QStringList FileRootPaths;
	foreach(const QString& Line, SplitStr(Section, "\n")) {
		const int Separator = Line.indexOf('=');
		if (Separator > 0 && Line.left(Separator).trimmed().compare("FileRootPath", Qt::CaseInsensitive) == 0)
			FileRootPaths.append(Line.mid(Separator + 1));
	}
	return FileRootPaths;
}

bool COptionsWindow::apply()
{
	if (m_pBox->GetText("Enabled").isEmpty() && !(m_Template && m_pBox->GetName().mid(9, 6).compare("Local_", Qt::CaseInsensitive) == 0)) {
		QMessageBox::critical(this, "Sandboxie-Plus", tr("This sandbox has been deleted hence configuration can not be saved."));
		return false;
	}

	if (m_IniReadOnly)
		return false;

	if (m_IniEditing && !m_IniHelpPending && !m_SettingsHelpPending) {
		SetIniEdit(false);
		return true;
	}

	if (m_IniHelpPending && !CIniHighlighter::ValidateIniComments(m_pCodeEdit->GetCode(), this))
		return false;

	CloseINetEdit();
	CloseNetFwEdit();
	CloseAccessEdit();
	CloseOptionEdit();
	CloseCopyEdit();
    CloseNetProxyEdit();
	// Commit an active Stop cell editor before checking or saving its value.
	if (ui.treeStop->isAncestorOf(QApplication::focusWidget()))
		ui.buttonBox->setFocus();
	if (!m_IniHelpPending && !ConfirmStopConflicts())
		return false;
	if (!m_IniHelpPending && m_AdvancedChanged) {
		QStringList NewFileRootPaths;
		for (int i = 0; i < ui.treeOptions->topLevelItemCount(); ++i) {
			QTreeWidgetItem* Item = ui.treeOptions->topLevelItem(i);
			if (Item->data(0, Qt::UserRole).toString() == "FileRootPath")
				NewFileRootPaths.append(Item->data(2, Qt::UserRole).toString());
		}
		if (!ConfirmFileRootPathChanges(this, m_Template, NewFileRootPaths,
			m_pBox->GetTextList("FileRootPath", m_Template)))
			return false;
	}

	if (m_IniHelpPending) {
		if (!SaveIniSection())
			return false;
	}
	else
	{
		if (m_GeneralChanged) {
			auto pBoxEx = m_pBox.objectCast<CSandBoxPlus>();
			if (ui.chkEncrypt->isChecked() && !QFile::exists(pBoxEx->GetBoxImagePath())) {
				if (m_Password.isEmpty())
					OnSetPassword();
				if (m_Password.isEmpty())
					return false;
#ifdef _WIN32
				pBoxEx->ImBoxCreate(m_ImageSize / 1024, m_Password);
#endif
			}
		}

		SaveConfig();
	}

	if (m_IniEditing)
		SetIniEdit(false);
	LoadConfig();
	if (m_pCurrentTab == ui.tabEdit)
		LoadIniSection();

	UpdateCurrentTab();
	m_SettingsHelpPending = false;

	//emit OptionsChanged();

	ui.buttonBox->button(QDialogButtonBox::Apply)->setEnabled(false);

#ifdef PRODUCT_WINEBOXIE
	// An isolated box is set up when its first program starts; what is running
	// in it keeps what it was started with. Said here, where the change was
	// made, with the way to put it in force.
	if (!m_Template && theAPI->IsBoxStale(m_pBox->GetName())) {
		QMessageBox Ask(QMessageBox::Question, "Sandboxie-Plus", tr("Programs are running in box %1. They keep the settings the box was started with; the new ones hold once all of them have ended and a program is started again.\n\nEnd the programs of the box now?").arg(m_pBox->GetName()), QMessageBox::NoButton, this);
		QPushButton* pEnd = Ask.addButton(tr("End Them Now"), QMessageBox::AcceptRole);
		Ask.addButton(tr("Later"), QMessageBox::RejectRole);
		Ask.exec();
		if (Ask.clickedButton() == pEnd) {
			CSandBoxPtr pRunning = theAPI->GetBoxByName(m_pBox->GetName());
			SB_STATUS Status = pRunning ? pRunning->TerminateAll() : SB_OK;
			if (Status.IsError())
				theGUI->CheckResults(QList<SB_STATUS>() << Status, this);
		}
	}
#endif

	return true;
}

void COptionsWindow::ok()
{
	if(apply())
		close();
}

void COptionsWindow::reject()
{
	if (m_IniHelpPending
	 || m_GeneralChanged
	 || m_CopyRulesChanged
	 || m_GroupsChanged
	 || m_ForcedChanged
	 || m_StopChanged
	 || m_StartChanged
	// ||  m_RestrictionChanged
	 || m_INetBlockChanged
	 || m_NetFwRulesChanged
	 || m_DnsFilterChanged
	 || m_NetProxyChanged
	 || m_AccessChanged
	 || m_TemplatesChanged
	 || m_FoldersChanged
	 || m_RecoveryChanged
	 || m_AdvancedChanged)
	{
		if (QMessageBox("Sandboxie-Plus", tr("Some changes haven't been saved yet, do you really want to close this options window?")
		, QMessageBox::Warning, QMessageBox::Yes | QMessageBox::Default, QMessageBox::No | QMessageBox::Escape, QMessageBox::NoButton, this).exec() != QMessageBox::Yes)
			return;
	}

	this->close();
}

void COptionsWindow::showTab(const QString& Name)
{
	QWidget* pWidget = this->findChild<QWidget*>("tab" + Name);

	if (ui.tabs) {
		for (int i = 0; i < ui.tabs->count(); i++) {
			QGridLayout* pGrid = qobject_cast<QGridLayout*>(ui.tabs->widget(i)->layout());
			QTabWidget* pSubTabs = pGrid ? qobject_cast<QTabWidget*>(pGrid->itemAt(0)->widget()) : NULL;
			if(ui.tabs->widget(i) == pWidget)
				ui.tabs->setCurrentIndex(i);
			else if(pSubTabs) {
				for (int j = 0; j < pSubTabs->count(); j++) {
					if (pSubTabs->widget(j) == pWidget) {
						ui.tabs->setCurrentIndex(i);
						pSubTabs->setCurrentIndex(j);
					}
				}
			}
		}
	} 
	else
		m_pStack->setCurrentWidget(pWidget);

	CSandMan::SafeShow(this);
}

void COptionsWindow::SetProgramItem(QString Program, QTreeWidgetItem* pItem, int Column, const QString& Suffix, bool bList)
{
	pItem->setData(Column, Qt::UserRole, Program);
	if (Program.left(1) == "<")
		Program = tr("Group: %1").arg(Program.mid(1, Program.length() - 2));
	else if (Program.isEmpty() || Program == "*")
		Program = tr("All Programs");
	else if(bList)
		m_Programs.insert(Program);
	pItem->setText(Column, Program + Suffix);
}

QString COptionsWindow::SelectProgram(bool bOrGroup)
{
	CComboInputDialog progDialog(this);
	progDialog.setText(tr("Enter program:"));
	progDialog.setEditable(true);

	if (bOrGroup)
	{
		foreach(const QString Group, GetCurrentGroups()){
			QString GroupName = Group.mid(1, Group.length() - 2);
			progDialog.addItem(tr("Group: %1").arg(GroupName), Group);
		}
	}

	foreach(const QString & Name, m_Programs)
		progDialog.addItem(Name, Name);

	progDialog.setValue("");

	if (theGUI->SafeExec(&progDialog) != QDialog::Accepted)
		return QString();

	// Note: pressing enter adds the value to the combo list !
	QString Program = progDialog.value(); 
	int Index = progDialog.findValue(Program);
	if (Index != -1 && progDialog.data().isValid())
		Program = progDialog.data().toString();

	return Program;
}

void COptionsWindow::OnTab(QWidget* pTab)
{
	m_pCurrentTab = pTab;

	if (pTab == ui.tabEdit)
	{
		if (!m_IniHelpPending)
			LoadIniSection();
		//ui.txtIniSection->setReadOnly(true);
	}
	else 
	{
		if (m_ConfigDirty)
			LoadConfig();

		UpdateCurrentTab();
	}
}

void COptionsWindow::UpdateCurrentTab()
{
	if (m_pCurrentTab == ui.tabRestrictions || m_pCurrentTab == ui.tabOptions || m_pCurrentTab == ui.tabGeneral) 
	{
		ui.chkVmRead->setChecked(IsAccessEntrySet(eIPC, "", eReadOnly, "$:*"));
	}
	else if (m_pCurrentTab == ui.tabStart || m_pCurrentTab == ui.tabForce)
	{
		if (IsAccessEntrySet(eIPC, "!<StartRunAccess>", eClosed, "*"))
			ui.radStartSelected->setChecked(true);
		else if (IsAccessEntrySet(eIPC, "<StartRunAccess>", eClosed, "*"))
			ui.radStartExcept->setChecked(true);
		else
			ui.radStartAll->setChecked(true);
		ui.treeStart->clear();
		CopyGroupToList("<StartRunAccess>", ui.treeStart);
		CopyGroupToList("<StartRunAccessDisabled>", ui.treeStart, true);

		OnRestrictStart();
		m_PendingChanges.CaptureItemBaselines(m_pTree, ui.treeStart);
		if (!m_StartRadioBaselineLoaded) {
			m_PendingChanges.CaptureRadioButtonBaseline(ui.radStartAll);
			m_PendingChanges.CaptureRadioButtonBaseline(ui.radStartExcept);
			m_PendingChanges.CaptureRadioButtonBaseline(ui.radStartSelected);
			m_StartRadioBaselineLoaded = true;
		}
	}
	else if (m_pCurrentTab == ui.tabInternet || m_pCurrentTab == ui.tabINet || m_pCurrentTab == ui.tabNetConfig)
	{
		if (!m_INetBlockChanged)
			LoadBlockINet();
	}
	else if (m_pCurrentTab == ui.tabDNS || m_pCurrentTab == ui.tabNetProxy)
	{
		if (!m_HoldChange && !m_pCurrentTab->isEnabled())
			CSbieCert::CheckCertificate(this, 2);
	}
	else if (m_pCurrentTab == ui.tabCOM) {
		CheckOpenCOM();
	}
	else if (m_pCurrentTab == ui.tabWnd)
	{
		if (IsAccessEntrySet(eWnd, "", eOpen, "*"))
		{
			ui.chkNoWindowRename->setEnabled(false);
			ui.chkNoWindowRename->setChecked(true);
		}
		else
		{
			ui.chkNoWindowRename->setEnabled(true);
			ui.chkNoWindowRename->setChecked(IsAccessEntrySet(eWnd, "", eNoRename, "*"));
		}
	}
}

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Raw section ini Editor
//

void COptionsWindow::SetIniEdit(bool bEnable)
{
	m_IniEditing = bEnable;
	if (m_pTree) {
		m_pTree->setEnabled(!bEnable);
	}
	else {
		for (int i = 0; i < ui.tabs->count() - 1; i++) {
			bool Enabled = ui.tabs->widget(i)->isEnabled();
			ui.tabs->setTabEnabled(i, !bEnable && Enabled);
			ui.tabs->widget(i)->setEnabled(Enabled);
		}
	}
	ui.btnSaveIni->setEnabled(bEnable);
	ui.btnCancelEdit->setEnabled(bEnable);
	//ui.txtIniSection->setReadOnly(!bEnable);
	ui.btnEditIni->setEnabled(!bEnable && !m_IniReadOnly);
}

void COptionsWindow::OnEditIni()
{
	if (!ui.btnEditIni->isEnabled() || !CIniHighlighter::ConfirmIniEditing(this) || m_IniReadOnly)
		return;

	m_pCodeEdit->GetTextEdit()->setReadOnly(false);
	ui.btnEditIni->setText(tr("Edit ini"));
	SetIniEdit(true);
}

void COptionsWindow::OnIniValidationToggled(int state)
{
	m_HoldChange = true;

	m_IniValidationEnabled = (state == Qt::Checked);
	
	// Only save to config if not in a reset-skip context
	if (!m_SkipSaveOnToggle) {
		theConf->SetValue("Options/ValidateIniKeys", m_IniValidationEnabled);
	}

	if (state == Qt::Unchecked) {
		CIniHighlighter::MarkSettingsDirty();
		CIniHighlighter::MarkUserSettingsDirty();
	}

	if (m_pIniHighlighter) {
		delete m_pIniHighlighter;
		m_pIniHighlighter = nullptr;
	}

	QTextEdit* pTextEdit = m_pCodeEdit->GetTextEdit();
	if (pTextEdit) {
		m_pIniHighlighter = new CIniHighlighter(theGUI->m_DarkTheme, pTextEdit->document(), m_IniValidationEnabled);
		m_pIniHighlighter->rehighlight();
		UpdateAutoCompletion();
	}

	m_HoldChange = false;
}

void COptionsWindow::OnTooltipToggled(int state)
{
	m_HoldChange = true;

	// Only save to config if not in a reset-skip context
	if (!m_SkipSaveOnToggle) {
		theConf->SetValue("Options/EnableIniTooltips", state);
	}

	CIniHighlighter::SetTooltipMode(state);

	{
		int iniMode = theConf->GetInt("Options/EnableIniTooltips", static_cast<int>(CIniHighlighter::GetTooltipMode()));
		int popupMode = theConf->GetInt("Options/EnablePopupTooltips", iniMode);
		CCodeEdit::SetPopupTooltipsEnabled(popupMode);
	}

	if (state == Qt::Unchecked) {
		CIniHighlighter::ClearLanguageCache();
		CIniHighlighter::ClearThemeCache();
	}

	m_HoldChange = false;
}

void COptionsWindow::OnAutoCompletionToggled(int state)
{
	m_HoldChange = true;

	// Show consent dialog if enabling and not yet consented
	if (state != Qt::Unchecked && !m_AutoCompletionConsent) {
		int chosenState = ShowConsentDialog();
		
		if (chosenState == Qt::Unchecked) {
			// Cancel - revert the checkbox and return
			ui.chkEnableAutoCompletion->setCheckState(Qt::Unchecked);
			m_HoldChange = false;
			return;
		}
		
		// Consent was given, update UI and state
		ui.chkEnableAutoCompletion->setEnabled(true);
		ui.chkEnableAutoCompletion->setTristate(true);
		ui.chkEnableAutoCompletion->setCheckState(static_cast<Qt::CheckState>(chosenState));
		state = chosenState;
	}

	// Only save to config if not in a reset-skip context
	if (!m_SkipSaveOnToggle) {
		theConf->SetValue("Options/EnableAutoCompletion", state);
	}

	CCodeEdit::SetAutoCompletionMode(state); // Use static method like tooltip

	m_HoldChange = false;
}

void COptionsWindow::OnEditorSettings()
{
	CEditorSettingsWindow editorWindow(this);
	if (theGUI->SafeExec(&editorWindow) == QDialog::Accepted) {
		// Settings were saved by the dialog, now update the current UI to reflect changes
		bool previousConsent = m_AutoCompletionConsent;
		LoadCompletionConsent();
		bool newConsent = m_AutoCompletionConsent;
		
		// If consent was just granted (changed from false to true), show the consent dialog
		if (!previousConsent && newConsent) {
			int chosenState = ShowConsentDialog();
			
			// Save the chosen autocomplete mode to config
			theConf->SetValue("Options/EnableAutoCompletion", chosenState);
		}
		
		// Update the current checkboxes to reflect the new settings
		// Note: OptionsWindow only has UI checkboxes for 3 settings:
		// - ValidateIniKeys (ui.chkValidateIniKeys)
		// - EnableIniTooltips (ui.chkEnableTooltips)
		// - EnableAutoCompletion (ui.chkEnableAutoCompletion)
		// The remaining preferences are managed only in Editor Settings.
		
		// Block signals while updating checkboxes to prevent toggle handlers from being called prematurely
		ui.chkValidateIniKeys->blockSignals(true);
		ui.chkEnableTooltips->blockSignals(true);
		ui.chkEnableAutoCompletion->blockSignals(true);
		
		// Read current values from config (will be defaults if settings were reset/deleted)
		bool defaultValidation = theConf->GetBool("Options/ValidateIniKeys", true);
		ui.chkValidateIniKeys->setChecked(defaultValidation);
		
		int defaultTooltip = theConf->GetInt("Options/EnableIniTooltips", 1); // 1 = BasicInfo
		ui.chkEnableTooltips->setCheckState(static_cast<Qt::CheckState>(defaultTooltip));
		
		int defaultAutoCompletion = theConf->GetInt("Options/EnableAutoCompletion", 0); // 0 = Disabled
		if (m_AutoCompletionConsent) { // Consented
			ui.chkEnableAutoCompletion->setTristate(true);
			ui.chkEnableAutoCompletion->setCheckState(static_cast<Qt::CheckState>(defaultAutoCompletion));
		}
		else {
			ui.chkEnableAutoCompletion->setTristate(false);
			ui.chkEnableAutoCompletion->setCheckState(Qt::Unchecked);
		}
		
		// Unblock signals before calling toggle handlers manually
		ui.chkValidateIniKeys->blockSignals(false);
		ui.chkEnableTooltips->blockSignals(false);
		ui.chkEnableAutoCompletion->blockSignals(false);
		
		// Apply the settings immediately
		// Set skip flag for reset settings to prevent re-saving them to config
		// For non-reset settings, allow normal save behavior
		
		// ValidateIniKeys
		m_SkipSaveOnToggle = editorWindow.WasValidateIniKeysReset();
		OnIniValidationToggled(defaultValidation ? Qt::Checked : Qt::Unchecked);
		m_SkipSaveOnToggle = false;
		
		// EnableIniTooltips
		m_SkipSaveOnToggle = editorWindow.WasEnableIniTooltipsReset();
		OnTooltipToggled(defaultTooltip);
		m_SkipSaveOnToggle = false;
		
		// EnableAutoCompletion
		m_SkipSaveOnToggle = editorWindow.WasEnableAutoCompletionReset();
		OnAutoCompletionToggled(defaultAutoCompletion);
		m_SkipSaveOnToggle = false;
		
		// Apply settings that don't have UI checkboxes in OptionsWindow
		// These are managed via EditorSettings only
		bool fuzzyEnabled = theConf->GetBool("Options/EnableFuzzyMatching", false);
		m_pCodeEdit->SetFuzzyMatchingEnabled(fuzzyEnabled);
		m_pCodeEdit->SetLineNumbersVisible(theConf->GetBool("Options/ShowIniLineNumbers", true));
		
		// Always update autocompletion list regardless of reset status
		UpdateAutoCompletion();
	}
}

void COptionsWindow::OnSaveIni()
{
	if (m_IniHelpPending && !SaveIniSection())
		return;
	SetIniEdit(false);
	if (m_ConfigDirty) {
		// OK can follow Save without a tab change. Discard confirmed form edits now.
		if (m_SettingsHelpPending)
			LoadConfig();
		m_SettingsHelpPending = false;
		ui.buttonBox->button(QDialogButtonBox::Apply)->setEnabled(false);
	}
}

void COptionsWindow::OnIniChanged()
{
	if (m_HoldChange)
		return;
	if (!m_IniEditing) {
		if (m_pCodeEdit->GetTextEdit()->isReadOnly() || !ui.btnEditIni->isEnabled())
			return;
		SetIniEdit(true);
	}
	m_IniHelpPending = true;
	ui.buttonBox->button(QDialogButtonBox::Apply)->setEnabled(true);
}

void COptionsWindow::OnCancelEdit()
{
	SetIniEdit(false);
	LoadIniSection();
	m_IniHelpPending = false;
	ui.buttonBox->button(QDialogButtonBox::Apply)->setEnabled(m_SettingsHelpPending);
}

void COptionsWindow::LoadIniSection()
{
	QString Section;

	// Note: the service only caches sandboxie.ini not templates.ini, hence for global templates we need to load the section through the driver
	if (m_Template && m_pBox->GetName().mid(9, 6).compare("Local_", Qt::CaseInsensitive) != 0)
	{
		m_Settings = m_pBox->GetIniSection(NULL, m_Template);

		for (QList<CSbieIni::SbieIniValue>::const_iterator I = m_Settings.begin(); I != m_Settings.end(); ++I)
			Section += I->Name + "=" + I->Value + "\n";
	}
	else
		Section = m_pBox->SbieIniGetEx(m_pBox->GetName(), "");

	m_HoldChange = true;
	//ui.txtIniSection->setPlainText(Section);
	m_pCodeEdit->SetCode(Section);
	m_HoldChange = false;
}

bool COptionsWindow::SaveIniSection()
{
	const QString Section = m_pCodeEdit->GetCode();
	if (!CIniHighlighter::ValidateIniComments(Section, this))
		return false;

	QStringList OldFileRootPaths;
	auto pBox = m_pBox.objectCast<CSandBox>();
	if (pBox && pBox->IsPortable()) {
		// The driver injects a portable root that is absent from the raw INI section.
		OldFileRootPaths = GetFileRootPathsFromIniSection(pBox->SbieIniGetEx(pBox->GetName(), ""));
	}
	else
		OldFileRootPaths = m_pBox->GetTextList("FileRootPath", m_Template);

	if (!ConfirmFileRootPathChanges(this, m_Template,
		GetFileRootPathsFromIniSection(Section), OldFileRootPaths))
		return false;
	if (!ConfirmStopConflicts(Section, true))
		return false;

	const bool discardForm = m_SettingsHelpPending;
	if (discardForm
		&& QMessageBox::warning(this, "Sandboxie-Plus",
			tr("Saving the INI section will discard unsaved changes on the other settings pages. Save the INI section and discard those changes?"),
			QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
		return false;

	/*m_pBox->SetRefreshOnChange(false);

	// Note: an incremental update would be more elegant but it would change the entry order in the ini,
	//			hence it's better for the user to fully rebuild the section each time.
	//
	for (QList<QPair<QString, QString>>::const_iterator I = m_Settings.begin(); I != m_Settings.end(); ++I)
		m_pBox->DelValue(I->first, I->second);

	//QList<QPair<QString, QString>> NewSettings;
	//QList<QPair<QString, QString>> OldSettings = m_Settings;

	QStringList Section = SplitStr(ui.txtIniSection->toPlainText(), "\n");
	foreach(const QString& Line, Section)
	{
		if (Line.isEmpty())
			return;
		StrPair Settings = Split2(Line, "=");
		
		//if (!OldSettings.removeOne(Settings))
		//	NewSettings.append(Settings);

		m_pBox->AppendText(Settings.first, Settings.second);
	}

	//for (QList<QPair<QString, QString>>::const_iterator I = OldSettings.begin(); I != OldSettings.end(); ++I)
	//	m_pBox->DelValue(I->first, I->second);
	//
	//for (QList<QPair<QString, QString>>::const_iterator I = NewSettings.begin(); I != NewSettings.end(); ++I)
	//	m_pBox->AppendText(I->first, I->second);

	m_pBox->SetRefreshOnChange(true);
	m_pBox->CommitIniChanges();*/

	//m_pBox->GetAPI()->SbieIniSet(m_pBox->GetName(), "", ui.txtIniSection->toPlainText());
	SB_STATUS Status = m_pBox->SbieIniSet(m_pBox->GetName(), "", Section);
	if (Status.IsError()) {
		theGUI->CheckResults(QList<SB_STATUS>() << Status, this);
		return false;
	}
	if (discardForm) {
		m_Password.clear();
		m_ImageSize = 2ull*1024*1024*1024;
	}
	m_ConfigDirty = true;
	m_IniHelpPending = false;
	return true;
}

#include "OptionsAccess.cpp"
#include "OptionsAdvanced.cpp"
#include "OptionsForce.cpp"
#include "OptionsGeneral.cpp"
#include "OptionsGrouping.cpp"
#include "OptionsNetwork.cpp"
#include "OptionsRecovery.cpp"
#include "OptionsStart.cpp"
#include "OptionsStop.cpp"
#include "OptionsTemplates.cpp"

#ifdef _WIN32
#include <windows.h>
#endif

void COptionsWindow::TriggerPathReload()
{
	//
	// this message makes all boxes reload their path presets
	//

#ifdef _WIN32
	DWORD bsm_app = BSM_APPLICATIONS;
	BroadcastSystemMessage(BSF_POSTMESSAGE, &bsm_app, WM_DEVICECHANGE, 'sb', 0);
#endif
}

// Helper to load/save consent from config
void COptionsWindow::LoadCompletionConsent()
{
	m_AutoCompletionConsent = theConf->GetBool("Options/AutoCompletionConsent", false);
}

void COptionsWindow::SaveCompletionConsent()
{
	theConf->SetValue("Options/AutoCompletionConsent", m_AutoCompletionConsent);
}

QString COptionsWindow::localizedCompletionShortcut()
{
	QKeySequence shortcut = QKeySequence(Qt::CTRL + Qt::Key_Space);
	return shortcut.toString(QKeySequence::NativeText); // Returns the localized shortcut
}

// Show consent dialog and return the chosen autocomplete state
// Returns: Qt::Unchecked (0) if cancelled, Qt::PartiallyChecked (1) for Basic, Qt::Checked (2) for Full
int COptionsWindow::ShowConsentDialog()
{
	QMessageBox consentBox(this);
	consentBox.setWindowTitle(tr("Autocomplete Consent Required"));
	consentBox.setIcon(QMessageBox::Question);
	consentBox.setText(tr("Autocomplete feature requires your consent to proceed."));
	consentBox.setInformativeText(
		tr("If you are unsure about the settings displayed in the autocomplete popup, we strongly recommend consulting the software's documentation or source code before proceeding. Enabling this feature without proper understanding may lead to unintended consequences, for which you will be solely responsible.\n\n"
			"Choose autocomplete mode:\n"
			"%1 Manual: Autocomplete suggestions with %2.\n"
			"%1 While Typing: Autocomplete suggestions while typing.")
		.arg(QChar(0x2022))   // Bullet symbol
		.arg(localizedCompletionShortcut()) // Localized Ctrl+Space
	);

	QPushButton* basicButton = consentBox.addButton(tr("Manual"), QMessageBox::YesRole);
	basicButton->setToolTip(tr("Triggers autocomplete suggestions with %1.").arg(localizedCompletionShortcut()));

	QPushButton* fullButton = consentBox.addButton(tr("While Typing"), QMessageBox::YesRole);
	fullButton->setToolTip(tr("Triggers autocomplete suggestions while typing."));

	QPushButton* cancelButton = consentBox.addButton(tr("Cancel"), QMessageBox::NoRole);
	cancelButton->setToolTip(tr("Keeps autocomplete suggestions disabled."));
	
	consentBox.setDefaultButton(basicButton);
	
	consentBox.exec();
	QAbstractButton* clickedButton = consentBox.clickedButton();
	
	if (clickedButton == basicButton) {
		m_AutoCompletionConsent = true;
		SaveCompletionConsent();
		return Qt::PartiallyChecked; // Basic mode
	}
	else if (clickedButton == fullButton) {
		m_AutoCompletionConsent = true;
		SaveCompletionConsent();
		return Qt::Checked; // Full mode
	}
	else { // Cancel
		m_AutoCompletionConsent = false;
		SaveCompletionConsent();
		return Qt::Unchecked; // Cancelled
	}
}
