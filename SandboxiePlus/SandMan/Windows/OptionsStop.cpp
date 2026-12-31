#include "stdafx.h"
#include "OptionsWindow.h"
#include "SandMan.h"
#include "SettingsWindow.h"
#include "../MiscHelpers/Common/Settings.h"
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/ComboInputDialog.h"
#include "../MiscHelpers/Common/SettingsWidgets.h"
#include "Helpers/WinAdmin.h"
#include <QPersistentModelIndex>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <wchar.h>


class CStopTypeDelegate : public QStyledItemDelegate
{
	CControlHelp* m_Help;
public:
	CStopTypeDelegate(QObject* parent, CControlHelp* help) : QStyledItemDelegate(parent), m_Help(help) {}

	QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex& index) const override
	{
		if (index.data(Qt::UserRole).toInt() == -1)
			return NULL;
		QComboBox* pBox = new QComboBox(parent);
		pBox->addItem(COptionsWindow::tr("Leader"), true);
		pBox->addItem(COptionsWindow::tr("Lingering"), false);
		m_Help->BindCombo(pBox, [pBox](int row) {
			return QStringList{ pBox->itemData(row).toBool() ? "LeaderProcess" : "LingerProcess" };
		});
		pBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
		pBox->view()->setMinimumWidth(pBox->sizeHint().width());
		pBox->view()->setTextElideMode(Qt::ElideNone);
		return pBox;
	}

	void setEditorData(QWidget* editor, const QModelIndex& index) const override
	{
		QComboBox* pBox = qobject_cast<QComboBox*>(editor);
		SetComboBoxValue(pBox, index.data(Qt::UserRole + 1));
	}

	void updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option, const QModelIndex& index) const override
	{
		QStyledItemDelegate::updateEditorGeometry(editor, option, index);
		QRect Rect = editor->geometry();
		const int Width = qMax(Rect.width(), editor->sizeHint().width());
		if (option.direction == Qt::RightToLeft)
			Rect.setLeft(Rect.right() - Width + 1);
		else
			Rect.setWidth(Width);
		editor->setGeometry(Rect);
	}

	void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override
	{
		QComboBox* pBox = qobject_cast<QComboBox*>(editor);
		const bool leader = pBox->currentData().toBool();
		if (leader == index.data(Qt::UserRole + 1).toBool())
			return;
		const QString Program = index.sibling(index.row(), 1).data(Qt::UserRole).toString();
		for (int row = 0; row < model->rowCount(index.parent()); ++row) {
			const QModelIndex Other = model->index(row, 0, index.parent());
			if (row == index.row() || Other.data(Qt::UserRole).toInt() == -1
				|| Other.data(Qt::UserRole + 1).toBool() != leader)
				continue;
			const QString OtherProgram = Other.sibling(row, 1).data(Qt::UserRole).toString();
			if (_wcsicmp((const wchar_t*)Program.utf16(), (const wchar_t*)OtherProgram.utf16()) == 0) {
				QMessageBox::warning(editor, "Sandboxie-Plus", COptionsWindow::tr(
					"A custom %1 entry already exists for %2. Review the existing entry before changing this type.")
					.arg(pBox->currentText(), Program));
				return;
			}
		}
		const QPersistentModelIndex Item(index);
		model->setData(Item, leader, Qt::UserRole + 1);
		model->setData(Item, pBox->currentText(), Qt::DisplayRole);
	}
};

void COptionsWindow::InitStop()
{
	// Give the translated text its natural width before the trailing spacer expands.
	ui.lblStopPrograms->setWordWrap(false);
	const int DescriptionWidth = ui.lblStopPrograms->sizeHint().width();
	ui.lblStopPrograms->setWordWrap(true);
	ui.lblStopPrograms->setMaximumWidth(DescriptionWidth);

	QMenu* pMenu = new QMenu(ui.btnAddStopProg);
	pMenu->addAction(tr("Leader Program"), this, SLOT(OnAddLeader()));
	pMenu->addAction(tr("Lingering Program"), this, SLOT(OnAddLingering()));
	ui.btnAddStopProg->setMenu(pMenu);
	connect(ui.btnDelStopProg, SIGNAL(clicked(bool)), this, SLOT(OnDelStopProg()));
	connect(ui.chkShowStopTmpl, SIGNAL(clicked(bool)), this, SLOT(OnShowStopTmpl()));
	ui.treeStop->setItemDelegateForColumn(0, new CStopTypeDelegate(this, m_pControlHelp));
	ui.treeStop->header()->setStretchLastSection(false);
	ui.treeStop->header()->setSectionResizeMode(0, QHeaderView::Interactive);
	ui.treeStop->header()->setSectionResizeMode(1, QHeaderView::Stretch);
	ui.treeStop->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::SelectedClicked);
	ui.treeStop->setSortingEnabled(true);
	ui.treeStop->sortByColumn(0, Qt::AscendingOrder);
	connect(ui.treeStop, SIGNAL(itemChanged(QTreeWidgetItem*, int)), this, SLOT(OnStopChanged()));
	connect(ui.treeStop, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* pItem, int) {
		if (pItem && pItem->data(0, Qt::UserRole).toInt() == -1)
			QMessageBox::warning(this, "SandboxiePlus", tr("Template values can not be edited."));
	});
	connect(ui.treeStop, &QTreeWidget::itemSelectionChanged, this, [this]() {
		QTreeWidgetItem* pItem = ui.treeStop->currentItem();
		ui.btnDelStopProg->setEnabled(pItem != NULL);
	});
	ui.btnDelStopProg->setEnabled(false);
	connect(ui.chkNoStopWnd, SIGNAL(clicked(bool)), this, SLOT(OnStopChanged()));
	connect(ui.chkLingerLeniency, SIGNAL(clicked(bool)), this, SLOT(OnStopChanged()));

	for (QToolButton* pButton : { ui.btnStopHelp, ui.btnLingerHelp }) {
		pButton->setIcon(pButton->style()->standardIcon(QStyle::SP_MessageBoxInformation));
		pButton->setToolTip("<qt>" + pButton->toolTip().toHtmlEscaped().replace("\n", "<br/>") + "</qt>");
		connect(pButton, &QToolButton::clicked, this, [pButton]() {
			QToolTip::showText(pButton->mapToGlobal(QPoint(0, pButton->height())), pButton->toolTip(), pButton);
		});
	}
}

void COptionsWindow::LoadStop()
{
	const QSignalBlocker Blocker(ui.treeStop);
	ui.treeStop->clear();
	foreach(const QString& Value, m_pBox->GetTextList("LeaderProcess", m_Template))
		AddStopEntry(Value, true);
	foreach(const QString& Value, m_pBox->GetTextList("LeaderProcessDisabled", m_Template))
		AddStopEntry(Value, true, true);
	foreach(const QString& Value, m_pBox->GetTextList("LingerProcess", m_Template))
		AddStopEntry(Value, false);
	foreach(const QString& Value, m_pBox->GetTextList("LingerProcessDisabled", m_Template))
		AddStopEntry(Value, false, true);
	LoadStopTmpl();

	ui.chkNoStopWnd->setChecked(m_pBox->GetBool("LingerExemptWnds", true));
	ui.chkLingerLeniency->setChecked(m_pBox->GetBool("LingerLeniency", true));
	m_StopChanged = false;
}

void COptionsWindow::LoadStopTmpl(bool bUpdate)
{
	const QSignalBlocker Blocker(ui.treeStop);
	if (bUpdate) {
		for (int i = 0; i < ui.treeStop->topLevelItemCount(); ) {
			QTreeWidgetItem* pItem = ui.treeStop->topLevelItem(i);
			if (pItem->data(0, Qt::UserRole).toInt() == -1)
				delete pItem;
			else
				++i;
		}
	}
	if (ui.chkShowStopTmpl->isChecked()) {
		foreach(const QString& Template, m_pBox->GetTemplates()) {
			foreach(const QString& Value, m_pBox->GetTextListTmpl("LeaderProcess", Template))
				AddStopEntry(Value, true, false, Template);
			foreach(const QString& Value, m_pBox->GetTextListTmpl("LingerProcess", Template))
				AddStopEntry(Value, false, false, Template);
		}
	}
	QTreeWidgetItem* pItem = ui.treeStop->currentItem();
	ui.btnDelStopProg->setEnabled(pItem != NULL);
}

void COptionsWindow::AddStopEntry(const QString& Name, bool leader, bool disabled, const QString& Template)
{
	QTreeWidgetItem* pItem = new QTreeWidgetItem();
	// Keep source, role and raw program separate so type edits cannot alter inherited rules.
	pItem->setData(0, Qt::UserRole, Template.isEmpty() ? 0 : -1);
	pItem->setData(0, Qt::UserRole + 1, leader);
	pItem->setText(0, leader ? tr("Leader") : tr("Lingering"));
	pItem->setCheckState(0, disabled ? Qt::Unchecked : Qt::Checked);
	SetProgramItem(Name, pItem, 1, Template.isEmpty() ? "" : " (" + Template + ")");
	pItem->setData(1, Qt::UserRole + 1, Template);
	if (Template.isEmpty())
		pItem->setFlags(pItem->flags() | Qt::ItemIsEditable);
	else
		pItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
	ui.treeStop->addTopLevelItem(pItem);
}

void COptionsWindow::SaveStop()
{
	QStringList LeaderProcess, LeaderProcessDisabled, LingerProcess, LingerProcessDisabled;
	for (int i = 0; i < ui.treeStop->topLevelItemCount(); ++i) {
		QTreeWidgetItem* pItem = ui.treeStop->topLevelItem(i);
		if (pItem->data(0, Qt::UserRole).toInt() == -1)
			continue;
		const bool leader = pItem->data(0, Qt::UserRole + 1).toBool();
		const bool enabled = pItem->checkState(0) == Qt::Checked;
		QStringList& List = leader ? (enabled ? LeaderProcess : LeaderProcessDisabled)
			: (enabled ? LingerProcess : LingerProcessDisabled);
		List.append(pItem->data(1, Qt::UserRole).toString());
	}
	WriteTextList("LeaderProcess", LeaderProcess);
	WriteTextList("LeaderProcessDisabled", LeaderProcessDisabled);
	WriteTextList("LingerProcess", LingerProcess);
	WriteTextList("LingerProcessDisabled", LingerProcessDisabled);
	WriteAdvancedCheck(ui.chkNoStopWnd, "LingerExemptWnds", "", "n");
	WriteAdvancedCheck(ui.chkLingerLeniency, "LingerLeniency", "", "n");
	m_StopChanged = false;
}

void COptionsWindow::OnAddLingering()
{
	QString Value = SelectProgram();
	if (Value.isEmpty())
		return;
	AddStopEntry(Value, false);
	OnStopChanged();
}

void COptionsWindow::OnAddLeader()
{
	QString Value = SelectProgram();
	if (Value.isEmpty())
		return;
	AddStopEntry(Value, true);
	OnStopChanged();
}

void COptionsWindow::OnDelStopProg()
{
	QTreeWidgetItem* pItem = ui.treeStop->currentItem();
	if (!pItem)
		return;
	const bool inherited = pItem->data(0, Qt::UserRole).toInt() == -1;
	DeleteAccessEntry(pItem, 0);
	if (!inherited)
		OnStopChanged();
}

bool COptionsWindow::ConfirmStopConflicts(const QString& Section, bool FromIni)
{
	if (!FromIni && !m_StopChanged && !m_TemplatesChanged && !m_GeneralChanged && !m_AccessChanged)
		return true;

	QString ReadError;
	auto readList = [&](const QString& Setting, const QString& Template = QString(), bool FromTemplate = false) {
		if (!ReadError.isEmpty())
			return QStringList();
		qint32 Status = 0;
		const QStringList Values = FromTemplate
			? m_pBox->GetTextListTmpl(Setting, Template, &Status)
			: m_pBox->GetTextList(Setting, false, false, false, &Status);
		if (Status != 0)
			ReadError = tr("Could not read %1 from %2 (error 0x%3).")
				.arg(Setting, FromTemplate ? Template : m_pBox->GetName(), QString::number((quint32)Status, 16));
		return Values;
	};
	QStringList Leaders, Lingers, Templates;
	const QStringList SavedLeaders = readList("LeaderProcess");
	const QStringList SavedLingers = readList("LingerProcess");
	const QStringList SavedTemplates = readList("Template");
	if (FromIni) {
		foreach(const QString& Line, SplitStr(Section, "\n")) {
			const int Separator = Line.indexOf('=');
			if (Separator <= 0)
				continue;
			const QString Key = Line.left(Separator).trimmed();
			const QString Value = Line.mid(Separator + 1).trimmed();
			if (Key.compare("LeaderProcess", Qt::CaseInsensitive) == 0)
				Leaders.append(Value);
			else if (Key.compare("LingerProcess", Qt::CaseInsensitive) == 0)
				Lingers.append(Value);
			else if (Key.compare("Template", Qt::CaseInsensitive) == 0)
				Templates.append(Value);
		}
		if (ReadError.isEmpty() && Leaders == SavedLeaders && Lingers == SavedLingers && Templates == SavedTemplates)
			return true;
	}
	else {
		Templates = m_BoxTemplates;
		auto setTemplate = [&](const QString& Name, bool Enabled) {
			if (!Enabled)
				Templates.removeAll(Name);
			else if (!Templates.contains(Name))
				Templates.append(Name);
		};
		// These checkbox selections are otherwise applied only during SaveConfig.
		if (m_GeneralChanged)
			setTemplate("OpenProtectedStorage", ui.chkOpenProtectedStorage->isChecked());
		if (m_AccessChanged) {
			setTemplate("BlockAccessWMI", ui.chkBlockWMI->isChecked());
			setTemplate("HideInstalledPrograms", ui.chkHideHostApps->isChecked());
		}
		if (ReadError.isEmpty() && !m_StopChanged && Templates == SavedTemplates)
			return true;
		for (int i = 0; i < ui.treeStop->topLevelItemCount(); ++i) {
			QTreeWidgetItem* pItem = ui.treeStop->topLevelItem(i);
			if (pItem->data(0, Qt::UserRole).toInt() == -1 || pItem->checkState(0) != Qt::Checked)
				continue;
			QStringList& List = pItem->data(0, Qt::UserRole + 1).toBool() ? Leaders : Lingers;
			List.append(pItem->data(1, Qt::UserRole).toString());
		}
	}

	if (!m_Template) {
		// Global rules already include global and default-template contributions.
		if (ReadError.isEmpty()) {
			const auto GlobalSettings = m_pBox->GetAPI()->GetGlobalSettings();
			qint32 Status = 0;
			QString Setting = "LeaderProcess";
			Leaders.append(GlobalSettings->GetTextList(Setting, true, false, false, &Status));
			if (Status == 0) {
				Setting = "LingerProcess";
				Lingers.append(GlobalSettings->GetTextList(Setting, true, false, false, &Status));
			}
			if (Status != 0)
				ReadError = tr("Could not read %1 from %2 (error 0x%3).")
					.arg(Setting, "GlobalSettings", QString::number((quint32)Status, 16));
		}
		QSet<QString> Seen;
		for (int i = 0; i < Templates.size() && ReadError.isEmpty(); ++i) {
			const QString Name = Templates[i];
			// Repeated template rules cannot change an overlap.
			if (Seen.contains(Name.toLower()))
				continue;
			Seen.insert(Name.toLower());
			Leaders.append(readList("LeaderProcess", Name, true));
			Lingers.append(readList("LingerProcess", Name, true));
			Templates.append(readList("Template", Name, true));
		}
	}
	auto containsName = [](const QStringList& List, const QString& Name) {
		foreach(const QString& Value, List) {
			if (_wcsicmp((const wchar_t*)Value.utf16(), (const wchar_t*)Name.utf16()) == 0)
				return true;
		}
		return false;
	};
	QStringList Conflicts;
	foreach(const QString& Name, Leaders) {
		if (containsName(Lingers, Name) && !containsName(Conflicts, Name))
			Conflicts.append(Name);
	}
	if (Conflicts.isEmpty() && ReadError.isEmpty())
		return true;

	QString Text;
	if (!Conflicts.isEmpty()) {
		Text = tr("The following programs are enabled as both Leader and Lingering:\n\n%1\n\n"
			"Neither role overrides the other. Lingering cleanup may terminate a running leader program.")
			.arg(Conflicts.join("\n"));
		if (!m_Template)
			Text += "\n\n" + tr("This check includes the selected templates and global rules, even when template entries are hidden.");
	}
	if (!ReadError.isEmpty()) {
		if (!Text.isEmpty())
			Text += "\n\n";
		Text += tr("Unable to check all Stop Behaviour rules:\n\n%1").arg(ReadError);
	}
	if (m_Template)
		Text += "\n\n" + tr("This check covers this template only, not other rules in sandboxes that use it.");

	QMessageBox Message(QMessageBox::Warning, tr("Stop Behaviour"), Text, QMessageBox::NoButton, this);
	Message.setTextFormat(Qt::PlainText);
	QPushButton* pReview = Message.addButton(tr("Review entries"), QMessageBox::RejectRole);
	QPushButton* pSave = Message.addButton(tr("Save anyway"), QMessageBox::AcceptRole);
	Message.setDefaultButton(pReview);
	Message.setEscapeButton(pReview);
	Message.exec();
	if (Message.clickedButton() == pSave)
		return true;
	if (!FromIni) {
		showTab("Stop");
		ui.treeStop->setFocus();
	}
	return false;
}
