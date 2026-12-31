#include "stdafx.h"
#include "SettingsWidgets.h"
#include "CheckableMessageBox.h"
#include "NeonEffect.h"

///////////////////////////////////////////////////
// CPathEdit

CPathEdit::CPathEdit(bool bDirs, bool bCombo, QWidget *parent)
 : CTxtEdit(parent) 
{
	m_bDirs = bDirs;

	QHBoxLayout* pLayout = new QHBoxLayout(this);
	pLayout->setContentsMargins(0,0,0,0);
	if (bCombo) {
		m_pCombo = new QComboBox();
		m_pCombo->setEditable(true);
		m_pEdit = m_pCombo->lineEdit();
		pLayout->addWidget(m_pCombo);
	}
	else {
		m_pEdit = new QLineEdit(this);
		pLayout->addWidget(m_pEdit);
	}
	connect(m_pEdit, SIGNAL(textChanged(const QString &)), this, SIGNAL(textChanged(const QString &)));
	QPushButton* pButton = new QPushButton("...");
	pButton->setMaximumWidth(25);
	connect(pButton, SIGNAL(clicked(bool)), this, SLOT(Browse()));
	pLayout->addWidget(pButton);
	m_Filter = tr("Any File (*.*)");
}

void CPathEdit::Browse()
{
	QString FilePath = m_bDirs
		? QFileDialog::getExistingDirectory(this, tr("Select Directory"))
		: QFileDialog::getOpenFileName(0, tr("Browse"), "", m_Filter);
	if (FilePath.isEmpty())
		return;
	if (m_bWinPath)
		FilePath.replace("/", "\\");
	SetText(FilePath);
}

///////////////////////////////////////////////////
//

void FixComboBoxEditing(QComboBox* pBox)
{
	QObject::connect(pBox->lineEdit(), &QLineEdit::textEdited, [pBox](const QString& text){
		if (pBox->currentIndex() != -1) {
			int pos = pBox->lineEdit()->cursorPosition();
			pBox->setCurrentIndex(-1);
			pBox->setCurrentText(text);
			pBox->lineEdit()->setCursorPosition(pos);
		}
	});
}

void SetComboBoxValue(QComboBox* pBox, const QVariant& Value)
{
	int Pos = pBox->findData(Value);
	pBox->setCurrentIndex(Pos);
	if (Pos == -1)
		pBox->setCurrentText(Value.toString());
}

QVariant GetComboBoxValue(QComboBox* pBox)
{
	int Pos = pBox->currentIndex();
	if (Pos != -1)
		return pBox->currentData();
	return pBox->currentText();
}

void AddColoredComboBoxEntry(QComboBox* pBox, const QString& Text, const QColor& Color, const QVariant& Data)
{
	pBox->addItem(Text, Data);
	if(Color.isValid())
		qobject_cast<QStandardItemModel *>(pBox->model())->item(pBox->count() - 1)->setBackground(QBrush(Color));
	else
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
		qobject_cast<QStandardItemModel *>(pBox->model())->item(pBox->count() - 1)->setBackground(pBox->palette().background());
#else
		qobject_cast<QStandardItemModel *>(pBox->model())->item(pBox->count() - 1)->setBackground(pBox->palette().window());
#endif
}

void ColorComboBox(QComboBox* pBox)
{
	auto pLambda = [pBox]() {
		auto pModel = qobject_cast<QStandardItemModel *>(pBox->model());
		if (auto pItem = pModel->item(pBox->currentIndex())) {
			auto pal = pBox->palette();
			pal.setColor(QPalette::Button, pItem->background().color());
			pBox->setPalette(pal);
		}
	};
	QObject::connect(pBox, &QComboBox::currentTextChanged, pLambda);
	pLambda();
}

///////////////////////////////////////////////////
// CProxyEdit

CProxyEdit::CProxyEdit(QWidget *parent)
 : CTxtEdit(parent) 
{
	QHBoxLayout* pLayout = new QHBoxLayout(this);
	pLayout->setContentsMargins(0,0,0,0);

	m_pType = new QComboBox();
	m_pType->addItem(QString("No"));
	m_pType->addItem(QString("http"));
	m_pType->addItem(QString("socks5"));
	connect(m_pType, SIGNAL(activated(int)), this, SLOT(OnType(int)));
	pLayout->addWidget(m_pType);

	m_pEdit = new QLineEdit(this);
	connect(m_pEdit, SIGNAL(textChanged(const QString &)), this, SIGNAL(textChanged(const QString &)));
	pLayout->addWidget(m_pEdit);
}

void CProxyEdit::SetText(const QString& Text)
{
	QUrl Url(Text);
	m_pType->setCurrentText(Url.scheme());
	m_pEdit->setText(Text);
}

void CProxyEdit::OnType(int Index)
{
	if(Index == 0)
		m_pEdit->setEnabled(false);
	else
	{
		m_pEdit->setEnabled(true);
		m_pEdit->setText(m_pType->currentText() + "://");
	}
}

//////////////////////////////////////////////////////////////////////////
// CConfigDialog

CConfigDialog::CConfigDialog(QWidget* parent) 
	: QDialog(parent) 
{
	m_pTabs = NULL;

	m_pStack = NULL;
	m_pTree = NULL;

	m_SearchI = m_SearchJ = m_SearchP = 0;

	m_pSearch = new QLineEdit(this);
	auto pNext = m_pSearch->addAction(style()->standardIcon(QStyle::SP_ArrowDown), QLineEdit::TrailingPosition);
	pNext->setText(tr("Find next (Enter)"));
	pNext->setEnabled(false);
	m_pSearch->setToolTip(pNext->text());
	m_pSearch->setMinimumWidth(m_pSearch->sizeHint().width());

	m_SearchTimer.setSingleShot(true);
	connect(m_pSearch, &QLineEdit::textChanged, this, [this, pNext](const QString& Text) {
		m_SearchI = m_SearchJ = m_SearchP = 0;
		SetSearchHighlight(NULL);
		pNext->setEnabled(!Text.isEmpty());
		if (Text.isEmpty())
			m_SearchTimer.stop();
		else
			m_SearchTimer.start(300);
	});
	connect(&m_SearchTimer, &QTimer::timeout, this, &CConfigDialog::OnSearchOption);
	connect(m_pSearch, &QLineEdit::returnPressed, this, &CConfigDialog::OnSearchOption);
	connect(pNext, &QAction::triggered, this, &CConfigDialog::OnSearchOption);
}

static QTabWidget* GetSubTabs(QWidget* pPage)
{
	QGridLayout* pGrid = qobject_cast<QGridLayout*>(pPage->layout());
	return pGrid && pGrid->count() ? qobject_cast<QTabWidget*>(pGrid->itemAt(0)->widget()) : NULL;
}

QWidget* CConfigDialog::ConvertToTree(QTabWidget* pTabWidget)
{
	QWidget* pAltView = new QWidget(this);
	QGridLayout* pLayout = new QGridLayout(pAltView);
	pLayout->setContentsMargins(0, 0, 0, 0);
	m_pTree = new QTreeWidget();
	m_pTree->setHeaderHidden(true);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
	m_pTree->setMinimumWidth(200.0*(QApplication::desktop()->logicalDpiX()/96.0)); // todo Qt6
#endif
	QStyle* pStyle = QStyleFactory::create("windows"); // show lines
	m_pTree->setStyle(pStyle);
	connect(m_pTree, SIGNAL(itemClicked(QTreeWidgetItem*, int)), this, SLOT(OnItemClicked(QTreeWidgetItem*, int)));
	const bool bSearchFocus = m_pSearch->hasFocus();
	pLayout->addWidget(m_pSearch, 0, 0);
	pLayout->addWidget(m_pTree, 1, 0);
	m_pStack = new QStackedLayout();
	m_pStack->setContentsMargins(0, 0, 0, 0);
	pLayout->addLayout(m_pStack, 0, 1, 2, 1);

	// Moving pages out of a tab widget must not activate the remaining tabs.
	QSignalBlocker BlockTabs(pTabWidget);
	for (int i = 0, k = 0; i < pTabWidget->count(); i++, k++) {
		QTreeWidgetItem* pItem = new QTreeWidgetItem(QStringList() << pTabWidget->tabText(i).replace("&&", "&"));
		m_pTree->addTopLevelItem(pItem);
		//pItem->setData(1, Qt::UserRole, k);
		pItem->setData(1, Qt::UserRole, m_pStack->count());
		pItem->setIcon(0, pTabWidget->tabIcon(i));
		QTabWidget* pSubTabs = GetSubTabs(pTabWidget->widget(i));
		if (!pSubTabs) {
			pItem->setData(0, Qt::UserRole, m_pStack->count());
			m_pStack->addWidget(pTabWidget->widget(i--));
		}
		else {
			//pItem->setData(0, Qt::UserRole, -1);
			//pItem->setFlags(pItem->flags() & ~Qt::ItemIsSelectable);
			pItem->setData(0, Qt::UserRole, m_pStack->count()); // take the first tab for the parent entry
			QSignalBlocker BlockSubTabs(pSubTabs);
			for (int j = 0; j < pSubTabs->count(); j++) {
				QTreeWidgetItem* pSubItem = new QTreeWidgetItem(QStringList() << pSubTabs->tabText(j).replace("&&", "&"));
				pItem->addChild(pSubItem);
				pSubItem->setData(0, Qt::UserRole, m_pStack->count());
				pSubItem->setIcon(0, pSubTabs->tabIcon(j));
				m_pStack->addWidget(pSubTabs->widget(j--));
			}
		}
	}

	m_pTree->expandAll();

	m_pTree->resizeColumnToContents(0);
	//m_pTree->setMinimumWidth(m_pTree->columnWidth(0));
	//m_pTree->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
	//m_pTree->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContents);

	pTabWidget->clear();
	m_pTabs = NULL;
	if (m_LastFound)
		SelectSearchPage();
	if (bSearchFocus)
		QTimer::singleShot(0, m_pSearch, qOverload<>(&QWidget::setFocus));
	return pAltView;
}

void CConfigDialog::OnItemClicked(QTreeWidgetItem* pItem, int Column)
{
	int Index = pItem->data(0, Qt::UserRole).toInt();
	if (Index != -1)
		m_pStack->setCurrentIndex(Index);

	//QTreeWidgetItem* pRootItem = pItem;
	//while (pRootItem->parent()) pRootItem = pRootItem->parent();
	//int RootIndex = pRootItem->data(1, Qt::UserRole).toInt();
	//QWidget* pWidget = m_pStack->widget(RootIndex);
	QWidget* pWidget = m_pStack->widget(Index);
	qDebug() << pWidget->objectName();
	if (m_pCurrentTab != pWidget)
		OnTab(pWidget);
}

template <class T>
bool CConfigDialog__CompareText(T pWidget, const QString& Text)  {
	QString Str = pWidget->text();
	if (!Str.toLower().contains(Text))
		return false;
	//qDebug() << Str;
	return true;
}

QWidget* CConfigDialog__SearchWidget(QWidget* pParent, const QString& Text, int& Pos)
{
	QList<QWidget*> Widgets = pParent->findChildren<QWidget*>();
	for (Pos; Pos < Widgets.count(); Pos++) {
		QWidget* pWidget = Widgets[Pos];
		if (!pWidget->isHidden()) {
			if (QCheckBox* pCheck = qobject_cast<QCheckBox*>(pWidget)) {
				if (CConfigDialog__CompareText(pCheck, Text))
					return pCheck;
			}
			else if (QLabel* pLabel = qobject_cast<QLabel*>(pWidget)) {
				if (CConfigDialog__CompareText(pLabel, Text))
					return pLabel;
			}
		}
	}
	Pos = 0;
	return NULL;
}

QWidget* CConfigDialog__SearchTree(QTreeWidget* pTree, QStackedLayout* pStack, const QString& Text, int& I, int& J, int& Pos)
{
	for (; I < pTree->topLevelItemCount(); I++) {
		QTreeWidgetItem* pItem = pTree->topLevelItem(I);
		if (pItem->childCount() == 0) {
			int Index = pItem->data(0, Qt::UserRole).toInt();
			if (QWidget* pWidget = CConfigDialog__SearchWidget(pStack->widget(Index), Text, Pos))
				return pWidget;
		}
		else {
			for (; J < pItem->childCount(); J++) {
				QTreeWidgetItem* pSubItem = pItem->child(J);
				int Index = pSubItem->data(0, Qt::UserRole).toInt();
				if (QWidget* pWidget = CConfigDialog__SearchWidget(pStack->widget(Index), Text, Pos))
					return pWidget;
			}
			J = 0;
		}
	}
	I = 0;
	return NULL;
}

QWidget* CConfigDialog__SearchTabs(QTabWidget* pTabWidget, const QString& Text, int& I, int& J, int& Pos)
{
	for (; I < pTabWidget->count(); I++) {
		QTabWidget* pSubTabs = GetSubTabs(pTabWidget->widget(I));
		if (!pSubTabs) {
			QWidget* parent = pTabWidget->widget(I);
			if (QWidget* pWidget = CConfigDialog__SearchWidget(parent, Text, Pos))
				return pWidget;
		}
		else {
			for (; J < pSubTabs->count(); J++) {
				QWidget* parent = pSubTabs->widget(J);
				if (QWidget* pWidget = CConfigDialog__SearchWidget(parent, Text, Pos))
					return pWidget;
			}
			J = 0;
		}
	}
	I = 0;
	return NULL;
}

QWidget* CConfigDialog::AddConfigSearch(QTabWidget* pTabs)
{
	m_pTabs = pTabs;
	return m_pSearch;
}

void CConfigDialog::SetSearchEnabled(bool bEnabled)
{
	if (!bEnabled)
		m_SearchTimer.stop();
	m_pSearch->setEnabled(bEnabled);
}

void CConfigDialog::SetSearchHighlight(QWidget* pWidget)
{
	if (m_LastFound)
		m_LastFound->setGraphicsEffect(NULL);
	m_LastFound = pWidget;
	if (pWidget) {
		auto neon = new CNeonEffect(5, 4);
		neon->setGlowColor(Qt::red);
		pWidget->setGraphicsEffect(neon);
	}
}

bool CConfigDialog::SelectSearchPage(bool bAuto)
{
	// Opening a disabled page can prompt for a certificate. Wait for Enter.
	if (m_pTree) {
		QTreeWidgetItem* pItem = m_pTree->topLevelItem(m_SearchI);
		if (pItem && pItem->childCount() > 0)
			pItem = pItem->child(m_SearchJ);
		if (!pItem)
			return false;
		QWidget* pPage = m_pStack->widget(pItem->data(0, Qt::UserRole).toInt());
		if (bAuto && !pPage->isEnabled())
			return false;
		m_pTree->setCurrentItem(pItem, 0);
		OnItemClicked(pItem, 0);
	}
	else {
		QWidget* pPage = m_pTabs->widget(m_SearchI);
		QTabWidget* pSubTabs = GetSubTabs(pPage);
		if (pSubTabs)
			pPage = pSubTabs->widget(m_SearchJ);
		if (bAuto && !pPage->isEnabled())
			return false;
		m_pTabs->setCurrentIndex(m_SearchI);
		if (pSubTabs) pSubTabs->setCurrentIndex(m_SearchJ);
	}
	return true;
}

void CConfigDialog::OnSearchOption()
{
	const bool bAuto = sender() == &m_SearchTimer;
	m_SearchTimer.stop();
	QString Text = m_pSearch->text().toLower();
	if (!m_pSearch->isEnabled() || Text.isEmpty() || (bAuto && !m_pSearch->hasFocus()))
		return;

	QWidget* pWidget = NULL;
	if (m_pTree)
		pWidget = CConfigDialog__SearchTree(m_pTree, m_pStack, Text, m_SearchI, m_SearchJ, m_SearchP);
	else if (m_pTabs)
		pWidget = CConfigDialog__SearchTabs(m_pTabs, Text, m_SearchI, m_SearchJ, m_SearchP);

	if (pWidget && !SelectSearchPage(bAuto))
		return;

	SetSearchHighlight(pWidget);
	if (pWidget)
		m_SearchP++;
	else if (!bAuto)
		QApplication::beep();
}

