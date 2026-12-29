#include "stdafx.h"
#include "PopUpWindow.h"
#include "../Views/LogAutoScroll.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include <QWindow>
#include <QElapsedTimer>
#include <QTimer>
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/Settings.h"
#include "SbiePlusAPI.h"
#include "RecoveryWindow.h"

bool CPopUpWindow__DarkMode = false;

// The window kept above all others for a while, without taking the keyboard.
#ifdef _WIN32
static void SetTopMost(QWidget* pWidget, bool bTopMost)
{
	SetWindowPos((HWND)pWidget->winId(), bTopMost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
#else
void SetWindowAbove(QWidget* pWidget, bool bAbove); // LinuxHelper.cpp
static void SetTopMost(QWidget* pWidget, bool bTopMost)
{
	SetWindowAbove(pWidget, bTopMost);
}
#endif

CPopUpWindow::CPopUpWindow(QWidget* parent) : QMainWindow(parent)
{
	m_HideAllMessages = false;

	Qt::WindowFlags flags = windowFlags();
	flags |= Qt::CustomizeWindowHint;
	//flags &= ~Qt::WindowContextHelpButtonHint;
	//flags &= ~Qt::WindowSystemMenuHint;
	//flags &= ~Qt::WindowMinMaxButtonsHint;
	flags &= ~Qt::WindowMaximizeButtonHint;
	//flags &= ~Qt::WindowCloseButtonHint;
	setWindowFlags(flags);

	this->setWindowTitle(tr("Sandboxie-Plus Notifications"));

	QWidget* centralWidget = new QWidget();
	ui.setupUi(centralWidget);
	this->setCentralWidget(centralWidget);

	//setWindowFlags(Qt::Tool);

	ui.table->verticalHeader()->hide();
	ui.table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
	ui.table->horizontalHeader()->hide();
	ui.table->setColumnCount(1);
	ui.table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
	ui.table->setVerticalScrollMode(QAbstractItemView::ScrollPerItem);

	m_pAutoScroll = new CLogAutoScroll(ui.table, NULL, true, CSandMan::GetIcon("Down"), true);

	m_pActionCopy = new QAction();
	connect(m_pActionCopy, SIGNAL(triggered(bool)), this, SLOT(OnCopy()));
	m_pActionCopy->setShortcut(QKeySequence::Copy);
	m_pActionCopy->setShortcutContext(Qt::WidgetWithChildrenShortcut);
	this->addAction(m_pActionCopy);

	auto* help = new QAction(ui.table);
	help->setShortcut(QKeySequence(Qt::Key_F1));
	help->setShortcutContext(Qt::WidgetWithChildrenShortcut);
	help->setAutoRepeat(false);
	ui.table->addAction(help);
	connect(help, &QAction::triggered, this, [this]() {
		// A focused row button can belong to a different entry than the selection.
		for (QWidget* widget = QApplication::focusWidget(); widget && widget != ui.table; widget = widget->parentWidget()) {
			if (auto* entry = qobject_cast<CPopUpEntry*>(widget)) {
				if (auto* message = qobject_cast<CPopUpMessage*>(entry))
					theGUI->OpenMessageDocumentation(message->GetContext());
				return;
			}
		}
		const auto selected = ui.table->selectionModel()->selectedIndexes();
		if (selected.size() == 1) {
			if (auto* message = qobject_cast<CPopUpMessage*>(ui.table->cellWidget(selected.first().row(), 0)))
				theGUI->OpenMessageDocumentation(message->GetContext());
		}
	});

	m_iTopMost = 0;
	m_EntryFlushPending = false;
	m_FlushingPendingEntries = false;
#ifdef _WIN32
	SetWindowPos((HWND)this->winId(), 0, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#endif
	
	m_uTimerID = startTimer(1000);

	m_ResetPosition = !restoreGeometry(theConf->GetBlob("PopUpWindow/Window_Geometry"));
}

CPopUpWindow::~CPopUpWindow()
{
	killTimer(m_uTimerID);
	foreach(CPopUpEntry* pPendingEntry, m_PendingEntries)
		delete pPendingEntry;
	m_PendingEntries.clear();

	theConf->SetBlob("PopUpWindow/Window_Geometry", saveGeometry());
}

void CPopUpWindow::AddEntry(CPopUpEntry* pEntry)
{
	CPopUpMessage* pNewMessage = qobject_cast<CPopUpMessage*>(pEntry);
	if (pNewMessage && !m_PendingEntries.isEmpty()) {
		CPopUpMessage* pLastMessage = qobject_cast<CPopUpMessage*>(m_PendingEntries.last());
		if (pLastMessage && pLastMessage->Matches(pNewMessage->GetMessageText(), pNewMessage->GetContext())) {
			pLastMessage->Repeat();
			delete pEntry;
			return;
		}
	}

	m_PendingEntries.append(pEntry);
	SchedulePendingEntriesFlush();
}

void CPopUpWindow::SchedulePendingEntriesFlush()
{
	if (m_EntryFlushPending)
		return;

	m_EntryFlushPending = true;
	QTimer::singleShot(10, this, SLOT(OnFlushPendingEntries()));
}

void CPopUpWindow::OnFlushPendingEntries()
{
	m_EntryFlushPending = false;

	if (m_FlushingPendingEntries)
		return;

	if (m_PendingEntries.isEmpty())
		return;

	m_FlushingPendingEntries = true;

	const bool UpdatesEnabled = ui.table->updatesEnabled();
	const bool ScrollToBottom = m_pAutoScroll->ShouldFollow();
	ui.table->setUpdatesEnabled(false);

	int RowCounter = ui.table->rowCount();
	const qint64 MaxFlushTimeNs = 8 * 1000 * 1000;
	const int MinEntriesPerFlush = 10;
	const int MaxEntriesPerFlush = 100;
	const int MaxCandidateCount = qMin(m_PendingEntries.count(), MaxEntriesPerFlush);
	QElapsedTimer FlushTimer;
	FlushTimer.start();

	ui.table->setRowCount(RowCounter + MaxCandidateCount);

	int ProcessedCount = 0;
	while (ProcessedCount < MaxCandidateCount)
	{
		CPopUpEntry* pEntry = m_PendingEntries.takeFirst();
		int Row = RowCounter + ProcessedCount;
		ui.table->setCellWidget(Row, 0, pEntry);
		ui.table->setRowHeight(Row, qMax(ui.table->verticalHeader()->defaultSectionSize(), pEntry->sizeHint().height()));
		ProcessedCount++;

		if (ProcessedCount >= MaxEntriesPerFlush)
			break;
		if (ProcessedCount >= MinEntriesPerFlush && FlushTimer.nsecsElapsed() >= MaxFlushTimeNs)
			break;
	}

	if (ProcessedCount < MaxCandidateCount)
		ui.table->setRowCount(RowCounter + ProcessedCount);

	ui.table->setUpdatesEnabled(UpdatesEnabled);
	m_pAutoScroll->Follow(ScrollToBottom);

	Show();

	m_FlushingPendingEntries = false;

	if (!m_PendingEntries.isEmpty())
		SchedulePendingEntriesFlush();
}

void CPopUpWindow::RemoveEntry(CPopUpEntry* pEntry)
{
	int PendingIndex = m_PendingEntries.indexOf(pEntry);
	if (PendingIndex != -1) {
		m_PendingEntries.removeAt(PendingIndex);
		pEntry->deleteLater();
		if (ui.table->rowCount() == 0 && m_PendingEntries.isEmpty())
			this->hide();
		return;
	}

	for (int i = 0; i < ui.table->rowCount(); i++)
	{
		CPopUpEntry* pCurEntry = qobject_cast<CPopUpEntry*>(ui.table->cellWidget(i, 0));
		if (pCurEntry && pCurEntry == pEntry) {
			ui.table->removeRow(i--);
			break;
		}
	}

	if (ui.table->rowCount() == 0 && m_PendingEntries.isEmpty())
		this->hide();
}

void CPopUpWindow::Show()
{
	Poke();

	if (this->isVisible())
		return;

	// before it was shown for the first time the window has no handle yet
	QScreen *screen = this->windowHandle() ? this->windowHandle()->screen() : QGuiApplication::primaryScreen();
	QRect scrRect = screen->availableGeometry();

	if (!m_ResetPosition)
	{
		QRect wndRect = this->frameGeometry();
		if (wndRect.bottom() > scrRect.height() || wndRect.right() > scrRect.width() || wndRect.top() < 0 || wndRect.left() < 0)
			m_ResetPosition = true;
	}

	if (m_ResetPosition)
	{
		m_ResetPosition = false;

		this->resize(600, 200);
		this->move(scrRect.width() - 600 - 20, scrRect.height() - 200 - 50);
	}

	CSandMan::SafeShow(this);
#ifndef _WIN32
	// a window that is not on the screen cannot be told to stay above: now it is
	if (m_iTopMost > 0)
		SetTopMost(this, true);
#endif
}

void CPopUpWindow::Poke()
{
	if (!this->isVisible() || m_iTopMost <= -5) {
		SetTopMost(this, true);
		m_iTopMost = 5;
	}
}

void CPopUpWindow::closeEvent(QCloseEvent *e)
{
	foreach(CPopUpEntry* pPendingEntry, m_PendingEntries)
	{
		CPopUpPrompt* pEntry = qobject_cast<CPopUpPrompt*>(pPendingEntry);
		if (pEntry)
			SendPromptResult(pEntry, 0);
	}
	foreach(CPopUpEntry* pPendingEntry, m_PendingEntries)
		delete pPendingEntry;
	m_PendingEntries.clear();
	m_EntryFlushPending = false;
	m_FlushingPendingEntries = false;

	for (int i = 0; i < ui.table->rowCount(); i++)
	{
		CPopUpPrompt* pEntry = qobject_cast<CPopUpPrompt*>(ui.table->cellWidget(i, 0));
		if (pEntry)
			SendPromptResult(pEntry, 0);
	}

	ui.table->clear();
	ui.table->setRowCount(0);

	e->ignore();

	this->hide();
}

void CPopUpWindow::timerEvent(QTimerEvent* pEvent)
{
	if (pEvent->timerId() != m_uTimerID)
		return;

	if (m_iTopMost > 0)
	{
		QWidget *topMostWindow = nullptr;
		for (QWidget *widget : QApplication::topLevelWidgets()) {
			if (widget->isVisible() && widget->isActiveWindow()) {
				topMostWindow = widget;
				break;
			}
		}

		if(topMostWindow && (topMostWindow->inherits("CCheckableMessageBox") || topMostWindow->inherits("QMessageBox")))
		{
			m_iTopMost = 0;
			SetTopMost(this, false);

			SetTopMost(topMostWindow, true);
			SetTopMost(topMostWindow, false);
		}
	}

	if (m_iTopMost > -5 && (--m_iTopMost == 0)) 
	{
		SetTopMost(this, false);
	}
}

void CPopUpWindow::AddLogMessage(const CSandMan::SSbieMsg& context, const CBoxedProcessPtr& pProcess)
{
	const quint32 MsgCode = context.MsgCode;
	const QStringList& MsgData = context.MsgData;
	if (IsMessageHidden(MsgCode, MsgData))
		return;

	// Service messages may identify the sandbox by registry root rather than PID.
	QString Message = theGUI->FormatSbieMessage(MsgCode, MsgData, context.ProcessName);

	CPopUpMessage* pExistingEntry = FindMessageEntry(Message, context);
	if (pExistingEntry) {
		pExistingEntry->Repeat();
		return;
	}

	const int MaxPopupMessages = 1000;
	while (CountPopupMessages() >= MaxPopupMessages) {
		if (!RemoveOldestPopupMessage())
			break;
	}

	CPopUpMessage* pEntry = new CPopUpMessage(Message, context, this);
	QObject::connect(pEntry, SIGNAL(Dismiss()), this, SLOT(OnDismissMessage()));
	QObject::connect(pEntry, SIGNAL(Hide()), this, SLOT(OnHideMessage()));
	AddEntry(pEntry);

	if ((MsgCode & 0xFFFF) == 1319) // Blocked spooler print to file
	{
		if (pProcess.isNull() || pProcess->IsTerminated())
			return;

		QString Message2 = tr("Do you want to allow the print spooler to write outside the sandbox for %1 (%2)?").arg(pProcess->GetProcessName()).arg(pProcess->GetProcessId());

		QVariantMap Result;
		Result["id"] = (int)CBoxAPI::ePrintSpooler;

		CPopUpPrompt* pEntry = new CPopUpPrompt(Message2, 0, Result, pProcess, this);
		pEntry->m_pRemember->setVisible(false);
		connect(pEntry, SIGNAL(PromptResult(int)), this, SLOT(OnPromptResult(int)));
		AddEntry(pEntry);
	}

	// 2219 // elevation is disabled

	// 1307 // internet denied

	// 1308 // start/run denied
}

void CPopUpWindow::ReloadHiddenMessages()
{
	QStringList HiddenMessages;
	m_HiddenMessages.clear();

	// Read configuration from Global settings
	if (theAPI->GetGlobalSettings() != NULL)
		HiddenMessages += theAPI->GetGlobalSettings()->GetTextList("SbieCtrl_HideMessage", true);
	// User's settings override Global settings
	if (theAPI->GetUserSettings() != NULL)
		HiddenMessages += theAPI->GetUserSettings()->GetTextList("SbieCtrl_HideMessage", true);
	// If no settings get out
	if (HiddenMessages.size() == 0)
		return;

	foreach(const QString& HiddenMessage, HiddenMessages)
	{
		if (HiddenMessage == "*") {
			m_HideAllMessages = true;
			m_HiddenMessages.clear();
			break;
		}

		StrPair CodeDetail = Split2(HiddenMessage, ",");
		if (CodeDetail.first.left(4) == "SBIE" || CodeDetail.first.left(4) == "SBOX")
			CodeDetail.first = CodeDetail.first.mid(4);
		m_HiddenMessages.insert(CodeDetail.first.toInt(), CodeDetail.second);
	}
}

void CPopUpWindow::OnDismissMessage()
{
	CPopUpEntry* pEntry = qobject_cast<CPopUpEntry*>(sender());
	RemoveEntry(pEntry);
}

void CPopUpWindow::OnHideMessage()
{
	CPopUpMessage* pEntry = qobject_cast<CPopUpMessage*>(sender());
	
	if (QMessageBox("Sandboxie-Plus", theAPI->GetSbieMsgStr(3647, theGUI->m_LanguageId).arg(pEntry->GetMsgId()).arg("")
		, QMessageBox::Question, QMessageBox::Yes | QMessageBox::Default, QMessageBox::No | QMessageBox::Escape, QMessageBox::NoButton, this).exec() != QMessageBox::Yes)
		return;

	m_HiddenMessages.insert(pEntry->GetMsgId(), pEntry->GetMsgData(1));
	if (theAPI->GetUserSettings() != NULL)
		theAPI->GetUserSettings()->AppendText("SbieCtrl_HideMessage", QString("%1,%2").arg(pEntry->GetMsgId()).arg(pEntry->GetMsgData(1)));

	for (int i = 0; i < ui.table->rowCount(); i++)
	{
		CPopUpMessage* pEntry = qobject_cast<CPopUpMessage*>(ui.table->cellWidget(i, 0));
		if (pEntry && IsMessageHidden(pEntry->GetMsgCode(), pEntry->GetMsgData()))
			ui.table->removeRow(i--);
	}
	for (int i = 0; i < m_PendingEntries.count(); i++)
	{
		CPopUpMessage* pEntry = qobject_cast<CPopUpMessage*>(m_PendingEntries[i]);
		if (pEntry && IsMessageHidden(pEntry->GetMsgCode(), pEntry->GetMsgData()))
			m_PendingEntries.takeAt(i--)->deleteLater();
	}

	if (ui.table->rowCount() == 0 && m_PendingEntries.isEmpty())
		this->hide();
}

bool CPopUpWindow::IsMessageHidden(quint32 MsgCode, const QStringList& MsgData)
{
	if (m_HideAllMessages)
		return true;

	foreach(const QString& Details, m_HiddenMessages.values(MsgCode & 0xFFFF))
	{
		if(Details.isEmpty())
			return true;

		QRegularExpression exp("^" + QRegularExpression::escape(Details).replace("\\*",".*").replace("\\?","."));
		if(MsgData.size() >= 2 && exp.match(MsgData[1]).hasMatch())
			return true;
	}
	return false;
}

CPopUpMessage* CPopUpWindow::FindMessageEntry(const QString& Message, const CSandMan::SSbieMsg& context)
{
	const int MaxDuplicateLookupEntries = 200;
	int LookupCount = 0;

	for (int i = m_PendingEntries.count() - 1; i >= 0 && LookupCount < MaxDuplicateLookupEntries; i--, LookupCount++)
	{
		CPopUpMessage* pEntry = qobject_cast<CPopUpMessage*>(m_PendingEntries[i]);
		if (pEntry && pEntry->Matches(Message, context))
			return pEntry;
	}

	for (int i = ui.table->rowCount() - 1; i >= 0 && LookupCount < MaxDuplicateLookupEntries; i--, LookupCount++)
	{
		CPopUpMessage* pEntry = qobject_cast<CPopUpMessage*>(ui.table->cellWidget(i, 0));
		if (pEntry && pEntry->Matches(Message, context))
			return pEntry;
	}

	return NULL;
}

int CPopUpWindow::CountPopupMessages() const
{
	int Count = 0;
	for (int i = 0; i < m_PendingEntries.count(); i++)
	{
		if (qobject_cast<CPopUpMessage*>(m_PendingEntries[i]))
			Count++;
	}

	for (int i = 0; i < ui.table->rowCount(); i++)
	{
		if (qobject_cast<CPopUpMessage*>(ui.table->cellWidget(i, 0)))
			Count++;
	}

	return Count;
}

bool CPopUpWindow::RemoveOldestPopupMessage()
{
	for (int i = 0; i < ui.table->rowCount(); i++)
	{
		if (qobject_cast<CPopUpMessage*>(ui.table->cellWidget(i, 0))) {
			ui.table->removeRow(i);
			return true;
		}
	}

	for (int i = 0; i < m_PendingEntries.count(); i++)
	{
		if (qobject_cast<CPopUpMessage*>(m_PendingEntries[i])) {
			m_PendingEntries.takeAt(i)->deleteLater();
			return true;
		}
	}

	return false;
}

void CPopUpWindow::AddUserPrompt(quint32 RequestId, const QVariantMap& Data, quint32 ProcessId)
{
#ifdef _WIN32 // what Sandboxie's driver asks about (a large file copied in, a program kept from the internet): nothing asks here
	CBoxedProcessPtr pProcess = theAPI->GetProcessById(ProcessId);
	if (pProcess.isNull() || pProcess->IsTerminated())
		return;

	QVariantMap Result;
	Result["id"] = Data["id"];

	int retval = pProcess.objectCast<CSbieProcess>()->GetRememberedAction(Result["id"].toInt());
	if (retval != -1)
	{
		Result["retval"] = retval;
		theAPI->SendQueueRpl(RequestId, Result);
		return;
	}

	QString Message;
	switch (Data["id"].toInt())
	{
	case CBoxAPI::eFileMigration:
		Message = tr("Do you want to allow %4 (%5) to copy a %1 large file into sandbox: %2?\nFile name: %3")
			.arg(FormatSize(Data["fileSize"].toULongLong())).arg(CSandMan::GetBoxDisplayName(pProcess->GetBoxName()))
			.arg(Data["fileName"].toString())
			.arg(pProcess->GetProcessName()).arg(pProcess->GetProcessId());
		break;
	case CBoxAPI::eInetBlockade:
		Message = tr("Do you want to allow %1 (%2) access to the internet?\nFull path: %3")
			.arg(pProcess->GetProcessName()).arg(pProcess->GetProcessId())
			.arg(pProcess->GetFileName());
		break;
	}

	CPopUpPrompt* pEntry = new CPopUpPrompt(Message, RequestId, Result, pProcess, this);
	switch (pEntry->m_Result["id"].toInt())
	{
		case CBoxAPI::eInetBlockade: 
			pEntry->AddAddToList();
			pEntry->m_pRemember->setChecked(true); 
			break;
	}
	connect(pEntry, SIGNAL(PromptResult(int)), this, SLOT(OnPromptResult(int)));
	AddEntry(pEntry);
#endif
}

void CPopUpWindow::OnPromptResult(int retval)
{
	CPopUpPrompt* pEntry = qobject_cast<CPopUpPrompt*>(sender());
	if (retval == -1)
		pEntry->m_pProcess->Terminate();
	else
		SendPromptResult(pEntry, retval);
	RemoveEntry(pEntry);
}

void CPopUpWindow::SendPromptResult(CPopUpPrompt* pEntry, int retval)
{
#ifdef _WIN32 // the answers to the driver's questions, see AddUserPrompt
	if (retval == 1) 
	{
		switch (pEntry->m_Result["id"].toInt())
		{
			case CBoxAPI::ePrintSpooler: 
				theAPI->SetProcessExemption(pEntry->m_pProcess->GetProcessId(), 'splr', true); 
				break;
			case CBoxAPI::eInetBlockade: 
				if (pEntry->m_bAddToList)
					pEntry->m_pProcess.objectCast<CSbieProcess>()->SetInternetAccess(true);
				theAPI->SetProcessExemption(pEntry->m_pProcess->GetProcessId(), 'inet', true);
				break;
		}
	}

	if (pEntry->m_RequestId == 0)
		return;

	pEntry->m_Result["retval"] = retval;
	theAPI->SendQueueRpl(pEntry->m_RequestId, pEntry->m_Result);

	if (pEntry->m_pRemember->isChecked())
		pEntry->m_pProcess.objectCast<CSbieProcess>()->SetRememberedAction(pEntry->m_Result["id"].toInt(), retval);
#endif
}

void CPopUpWindow::AddFileToRecover(const QString& FilePath, QString BoxPath, const CSandBoxPtr& pBox, quint32 ProcessId)
{
	if (CRecoveryWindow::IsFileIgnored(pBox, FilePath, BoxPath))
		return;

	CBoxedProcessPtr pProcess = theAPI->GetProcessById(ProcessId);

#ifndef _WIN32
	// which program wrote a file is not known here: nothing is said about it then
	QString Message = pProcess.isNull() ? tr("%1 is eligible for quick recovery from %2.")
		.arg(FilePath.mid(FilePath.lastIndexOf("/") + 1)).arg(CSandMan::GetBoxDisplayName(pBox)) :
	  tr("%1 is eligible for quick recovery from %2.\nThe file was written by: %3")
#else
	QString Message = tr("%1 is eligible for quick recovery from %2.\nThe file was written by: %3")
#endif
		.arg(FilePath.mid(qMax(FilePath.lastIndexOf("\\"), FilePath.lastIndexOf("/")) + 1)).arg(CSandMan::GetBoxDisplayName(pBox))
		.arg(pProcess.isNull() ? tr("an UNKNOWN process.") : tr("%1 (%2)").arg(pProcess->GetProcessName()).arg(pProcess->GetProcessId()));

	if (BoxPath.isEmpty()) // legacy case, no BoxName, no support for driver serial numbers
		BoxPath = theAPI->GetBoxedPath(pBox->GetName(), FilePath);

	CPopUpRecovery* pEntry = new CPopUpRecovery(Message, FilePath, BoxPath, pBox->GetName(), this);

	QStringList RecoverTargets = theAPI->GetUserSettings()->GetTextList("SbieCtrl_RecoverTarget", true);
	pEntry->m_pTarget->insertItems(pEntry->m_pTarget->count()-1, RecoverTargets);

	connect(pEntry, SIGNAL(Dismiss(int)), this, SLOT(OnDismiss(int)));
	connect(pEntry, SIGNAL(RecoverFile(int)), this, SLOT(OnRecoverFile(int)));
	connect(pEntry, SIGNAL(OpenRecovery()), this, SLOT(OnOpenRecovery()));
	AddEntry(pEntry);
}

void CPopUpWindow::OnDismiss(int iFlag)
{
	CPopUpRecovery* pEntry = qobject_cast<CPopUpRecovery*>(sender());

	if (iFlag == 0)
		RemoveEntry(pEntry);

	if ((iFlag & 0x02) != 0) // disable for this  box
	{
		CSandBoxPtr pBox = theAPI->GetBoxByName(pEntry->m_BoxName);
		if (!pBox.isNull())
			pBox.objectCast<CSandBoxPlus>()->SetSuspendRecovery();
	}
	
	if ((iFlag & 0x01) != 0) // dismiss all from this box
	{
		for (int i = 0; i < ui.table->rowCount(); i++)
		{
			CPopUpRecovery* pCurEntry = qobject_cast<CPopUpRecovery*>(ui.table->cellWidget(i, 0));
			if (pCurEntry && pCurEntry->m_BoxName == pEntry->m_BoxName)
				ui.table->removeRow(i--);
		}
		for (int i = 0; i < m_PendingEntries.count(); i++)
		{
			CPopUpRecovery* pCurEntry = qobject_cast<CPopUpRecovery*>(m_PendingEntries[i]);
			if (pCurEntry && pCurEntry->m_BoxName == pEntry->m_BoxName)
				m_PendingEntries.takeAt(i--)->deleteLater();
		}

		if (ui.table->rowCount() == 0 && m_PendingEntries.isEmpty())
			this->hide();
	}
}

void CPopUpWindow::OnRecoverFile(int Action)
{
	CPopUpRecovery* pEntry = qobject_cast<CPopUpRecovery*>(sender());

	QString RecoveryFolder = pEntry->m_pTarget->currentText();

	if (pEntry->m_pTarget->currentIndex() != 0 || pEntry->m_ListCleared) {
		QStringList RecoverTargets;
		for (int i = 2; i < pEntry->m_pTarget->count() - 1; i++)
			RecoverTargets.append(pEntry->m_pTarget->itemText(i));
		theAPI->GetUserSettings()->UpdateTextList("SbieCtrl_RecoverTarget", RecoverTargets, true);
	}

	QString FileName = pEntry->m_FilePath.mid(pEntry->m_FilePath.lastIndexOf("\\") + 1);
	//QString BoxedFilePath = theAPI->GetBoxedPath(pEntry->m_BoxName, pEntry->m_FilePath); // pEntry->m_BoxPath

	QList<QPair<QString, QString>> FileList;
	FileList.append(qMakePair(pEntry->m_BoxPath, RecoveryFolder + "\\" + FileName));

	SB_PROGRESS Status = theGUI->RecoverFiles(pEntry->m_BoxName, FileList, theGUI, Action);
	if (Status.GetStatus() == OP_ASYNC)
		theGUI->AddAsyncOp(Status.GetValue());
		
	RemoveEntry(pEntry);
}

void CPopUpWindow::OnOpenRecovery()
{
	CPopUpRecovery* pEntry = qobject_cast<CPopUpRecovery*>(sender());

	CSandBoxPtr pBox = theAPI->GetBoxByName(pEntry->m_BoxName);
	if (pBox)
		theGUI->ShowRecovery(pBox);

	// since we opened the recovery dialog, we can dismiss all the notifications for this box
	OnDismiss(0x01);
}

void CPopUpWindow::ShowProgress(quint32 MsgCode, const QStringList& MsgData, quint32 ProcessId)
{
	QString BoxName = MsgData.size() >= 2 ? MsgData[1] : tr("UNKNOWN");
	QString BoxDisplayName = CSandMan::GetBoxDisplayName(BoxName);
	QString FilePath = MsgData.size() >= 3 ? theAPI->Nt2DosPath(MsgData[2]) : tr("UNKNOWN");
	quint64 SizeLeft = MsgData.size() >= 4 ? MsgData[3].toULongLong() : 0;

	if (m_HiddenMessages.contains(0, FilePath))
		return;

	QString Message = tr("Migrating a large file %1 into the sandbox %2, %3 left.\nFull path: %4")
		.arg(FilePath.mid(FilePath.lastIndexOf("\\") + 1)).arg(BoxDisplayName).arg(FormatSize(SizeLeft))
		.arg(FilePath);

	CPopUpProgress* pEntry = NULL;
	for (int i = 0; i < ui.table->rowCount(); i++)
	{
		CPopUpProgress* pCurEntry = qobject_cast<CPopUpProgress*>(ui.table->cellWidget(i, 0));
		if (pCurEntry && pCurEntry->m_ID == FilePath) {
			pEntry = pCurEntry;
			break;
		}
	}
	if (!pEntry)
	{
		for (int i = 0; i < m_PendingEntries.count(); i++)
		{
			CPopUpProgress* pCurEntry = qobject_cast<CPopUpProgress*>(m_PendingEntries[i]);
			if (pCurEntry && pCurEntry->m_ID == FilePath) {
				pEntry = pCurEntry;
				break;
			}
		}
	}

	if (!pEntry)
	{
		pEntry = new CPopUpProgress(Message, FilePath, SizeLeft, this);
		QObject::connect(pEntry, SIGNAL(Dismiss(bool)), this, SLOT(OnDismissProgress(bool)));
		AddEntry(pEntry);
	}
	else
		pEntry->UpdateProgress(Message, SizeLeft);
}

void CPopUpWindow::OnDismissProgress(bool bHide)
{
	CPopUpProgress* pEntry = qobject_cast<CPopUpProgress*>(sender());

	if (bHide)
		m_HiddenMessages.insert(0, pEntry->m_ID);

	RemoveEntry(pEntry);
}

#ifdef SBIE_HAS_DIAG_EVENTS
void CPopUpWindow::ShowDiagPrompt(const CSandBoxPtr& pBox)
{
	QString Message = tr("%1 recorded %2 relevant diagnostic events.\nThis data can help improving sandboxie and aid in its developement.")
		.arg(pBox->GetName()).arg(pBox.objectCast<CSandBoxPlus>()->GetDiagEvents().count());

	for (int i = 0; i < ui.table->rowCount(); i++)
	{
		CPopUpDiagPrompt* pCurEntry = qobject_cast<CPopUpDiagPrompt*>(ui.table->cellWidget(i, 0));
		if (pCurEntry && pCurEntry->m_pBox == pBox) {
			pCurEntry->m_pLabel->setText(Message);
			return;
		}
	}

	CPopUpDiagPrompt* pEntry = new CPopUpDiagPrompt(Message, pBox, this);
	QObject::connect(pEntry, SIGNAL(Dismiss()), this, SLOT(OnDismissMessage()));
	AddEntry(pEntry);
}
#endif

void CPopUpWindow::OnCopy()
{
	QStringList Messages;
	foreach(const QModelIndex& Index, ui.table->selectionModel()->selectedIndexes())
	{
		CPopUpEntry* pCurEntry = qobject_cast<CPopUpEntry*>(ui.table->cellWidget(Index.row(), 0));
		Messages.append(pCurEntry->GetMessageText());
	}
	QApplication::clipboard()->setText(Messages.join("\n"));
}
