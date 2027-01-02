#include "stdafx.h"
#include "OptionsWindow.h"
#include "SandMan.h"
#include "SettingsWindow.h"
#include "../MiscHelpers/Common/Settings.h"
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/ComboInputDialog.h"
#include "../MiscHelpers/Common/SettingsWidgets.h"
#include "Helpers/WinAdmin.h"

void COptionsWindow::LoadStart()
{
	ui.chkStartBlockMsg->setEnabled(!ui.radStartAll->isChecked());
	ui.chkStartBlockMsg->setChecked(m_pBox->GetBool("NotifyStartRunAccessDenied", true));
	ui.chkAlertBeforeStart->setChecked(m_pBox->GetBool("AlertBeforeStart", false));
	m_StartChanged = false;
}

void COptionsWindow::SaveStart()
{
	WriteAdvancedCheck(ui.chkStartBlockMsg, "NotifyStartRunAccessDenied", "", "n");
	WriteAdvancedCheck(ui.chkAlertBeforeStart, "AlertBeforeStart", "y", "");
	m_StartChanged = false;
}

void COptionsWindow::OnRestrictStart()
{
	auto SetStartRule = [this](const QString& Program, bool Enable) {
		// An INI can contain both enabled and disabled copies of the same rule.
		QTreeWidgetItem* pItem = GetAccessEntry(eIPC, Program, eClosed, "*", true);
		if (Enable && !pItem) {
			if (QTreeWidgetItem* pDisabled = GetAccessEntry(eIPC, Program, eClosed, "*"))
				pDisabled->setCheckState(0, Qt::Checked);
			else
				SetAccessEntry(eIPC, Program, eClosed, "*");
		}
		else if (!Enable && pItem) {
			do {
				delete pItem;
				pItem = GetAccessEntry(eIPC, Program, eClosed, "*", true);
			} while (pItem);
			OnAccessChanged();
		}
	};
	SetStartRule("!<StartRunAccess>", ui.radStartSelected->isChecked());
	SetStartRule("<StartRunAccess>", ui.radStartExcept->isChecked());

	ui.chkStartBlockMsg->setEnabled(!ui.radStartAll->isChecked());
}

void COptionsWindow::OnAddStartProg()
{
	QString Value = SelectProgram();
	if (Value.isEmpty())
		return;

	QTreeWidgetItem* pItem = new QTreeWidgetItem();
	pItem->setCheckState(0, Qt::Checked);
	SetProgramItem(Value, pItem, 0);
	pItem->setFlags(pItem->flags() | Qt::ItemIsEditable);
	ui.treeStart->addTopLevelItem(pItem);

	AddProgramToGroup(Value, "<StartRunAccess>");

	//m_StartChanged = true;
	//OnOptChanged();
}

void COptionsWindow::OnDelStartProg()
{
	QTreeWidgetItem* pItem = ui.treeStart->currentItem();
	if (!pItem)
		return;

	QString Value = pItem->data(0, Qt::UserRole).toString();

	delete pItem;

	DelProgramFromGroup(Value, "<StartRunAccess>");
	DelProgramFromGroup(Value, "<StartRunAccessDisabled>");

	//m_StartChanged = true;
	//OnOptChanged();
}

void COptionsWindow::OnStartChanged(QTreeWidgetItem* pItem, int Index) 
{ 
	QString Name = pItem->data(0, Qt::UserRole).toString();
	QString NewName = pItem->text(0);
	if (Name != NewName) 
	{
		pItem->setData(0, Qt::UserRole, NewName);

		if (pItem->checkState(0) == Qt::Checked) {
			if (DelProgramFromGroup(Name, "<StartRunAccess>"))
				AddProgramToGroup(NewName, "<StartRunAccess>");
		}
		else {
			if (DelProgramFromGroup(Name, "<StartRunAccessDisabled>"))
				AddProgramToGroup(NewName, "<StartRunAccessDisabled>");
		}
	}
	else if (pItem->checkState(0) == Qt::Checked) {
		if(DelProgramFromGroup(Name, "<StartRunAccessDisabled>"))
			AddProgramToGroup(Name, "<StartRunAccess>");
	}
	else {
		if(DelProgramFromGroup(Name, "<StartRunAccess>"))
			AddProgramToGroup(Name, "<StartRunAccessDisabled>");
	}
	//m_StartChanged = true;  
	//OnOptChanged(); 
}