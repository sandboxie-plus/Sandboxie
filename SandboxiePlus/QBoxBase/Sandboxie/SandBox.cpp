/*
 *
 * Copyright (c) 2020, David Xanatos
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
#include "stdafx.h"
#include "SandBox.h"
#include "../BoxAPI.h"
#include "../SbieDefs.h"

#ifdef _WIN32
#include <ntstatus.h>
#define WIN32_NO_STATUS
typedef long NTSTATUS;

#include <windows.h>
#include "..\..\Sandboxie\core\drv\api_flags.h"
#endif

//
// A box, as every backend has it: a name, an ini section, paths, the
// processes running in it.
//
// How a box is kept on disk differs: Sandboxie has its registry hive and the
// path files of its snapshots, a Wine box is a prefix. So everything that
// touches the content - cleaning, snapshots, a box with an ini file of its
// own - is handed to the API object, which is the backend. See the Box
// functions of CBoxAPI.
//

CSandBox::CSandBox(const QString& BoxName, class CBoxAPI* pAPI) : CSbieIni(BoxName, pAPI)
{
	//m = new SSandBox;

	m_IsEnabled = true;

	m_PortablePath = GetText("IniLocation", "", false, true, false, true);

	m_ActiveProcessCount = 0;
	m_ActiveProcessDirty = false;

	// what a box of this backend is given when it is first loaded
	m_pAPI->BoxInitConfig(this);
}

CSandBox::~CSandBox()
{
	//delete m;
}

void CSandBox::SetBoxPaths(const QString& FilePath, const QString& RegPath, const QString& IpcPath)
{
	//m_FileNtPath = FilePath;
	//m_FilePath = FilePath.isEmpty() ? QString() : m_pAPI->Nt2DosPath(FilePath);
	m_FilePath = FilePath;
	m_RegPath = RegPath;
	m_IpcPath = IpcPath;
}

void CSandBox::SetFileRoot(const QString& FilePath)
{
	SetText("FileRootPath", FilePath);
	m_pAPI->UpdateBoxPaths(this);
}

SB_STATUS CSandBox::RunStart(const QString& Command, bool Elevated)
{
/*#ifdef _DEBUG
	if ((QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier) != 0)
		return RunSandboxed(Command);
#endif*/
	return m_pAPI->RunStart(m_Name, Command, Elevated ? CBoxAPI::eStartElevated : CBoxAPI::eStartDefault);
}

SB_STATUS CSandBox::RunSandboxed(const QString& Command)
{
	return m_pAPI->RunSandboxed(m_Name, Command);
}

SB_STATUS CSandBox::TerminateAll()
{
	return m_pAPI->TerminateAll(m_Name);
}

SB_STATUS CSandBox::SetSuspendedAll(bool bSuspended)
{
	return m_pAPI->SetSuspendedAll(m_Name, bSuspended);
}

void CSandBox::CloseBox() 
{
	m_FileRePath.clear();
}

bool CSandBox::IsEmpty() const
{
	return m_pAPI->BoxIsEmpty((CSandBox*)this);
}

SB_PROGRESS CSandBox::CleanBox()
{
	if (GetBool("NeverDelete", false))
		return SB_ERR(SB_DeleteProtect);

	if (GetActiveProcessCount() > 0)
		return SB_ERR(SB_DeleteNotEmpty);

	return CleanBoxFolders(m_pAPI->BoxGetContentFolders(this));
}

SB_STATUS CSandBox::RenameBox(const QString& NewName)
{
	if (GetActiveProcessCount() > 0)
		return SB_ERR(SB_RemNotStopped);

	if (NewName.compare(m_Name, Qt::CaseInsensitive) == 0)
		return SB_OK;

	SB_STATUS Status = CBoxAPI::ValidateName(NewName);
	if (Status.IsError())
		return Status;

	if (QDir(m_FilePath).exists()) 
	{	
		// the separator the path was written with: a backslash with Sandboxie
		QString Sep = m_FilePath.contains("\\") ? "\\" : "/";
		QStringList FilePath = m_FilePath.split(Sep);
		if (FilePath.last().isEmpty()) FilePath.removeLast();
		QString Name = FilePath.takeLast();
		if (Name.compare(m_Name, Qt::CaseInsensitive) == 0) 
		{
			//Status = CSandBox__MoveFolder(m_FilePath, FilePath.join(Sep), NewName);
			//if (Status.IsError())
			//	return Status;
			if(!QDir().rename(m_FilePath, FilePath.join(Sep) + Sep + NewName))
				return SB_ERR(SB_FailedMoveDir, QVariantList() << m_FilePath << (FilePath.join(Sep) + Sep + NewName), 0xC0000001 /*STATUS_UNSUCCESSFUL*/);

			QString FileRootPath = GetText("FileRootPath");
			if (!FileRootPath.isEmpty())
				SetText("FileRootPath", FilePath.join(Sep) + Sep + "%SANDBOX%");
		}
	}

	QString OldName = m_Name;
	Status = RenameSection(NewName);
	if (!Status.IsError()) {
		QWriteLocker Lock(&m_pAPI->m_BoxesLock);
		CSandBoxPtr pBox = m_pAPI->m_SandBoxes.take(OldName.toLower());
		if (pBox)m_pAPI->m_SandBoxes.insert(NewName.toLower(), pBox);
	}
	return Status;
}

SB_STATUS CSandBox::RemoveBox()
{
	if (!IsEmpty())
		return SB_ERR(SB_DelNotEmpty);

	return RemoveSection();
}

QString CSandBox::Expand(const QString& Value)
{
	QString Value2 = Value;

	QRegularExpression rx("%([\\{\\}\\-a-zA-Z0-9 ]+)%");
	for (int pos = 0; ; ) {
		auto result = rx.match(Value, pos);
		if (!result.hasMatch())
			break;
		pos = result.capturedStart();
		QString var = result.captured(1);
		QString val;
		if (var.compare("SbieHome", Qt::CaseInsensitive) == 0)
			val = this->m_pAPI->GetSbiePath();
		else if (var.compare("BoxPath", Qt::CaseInsensitive) == 0)
			val = this->GetFileRoot();
		else if (var.compare("BoxName", Qt::CaseInsensitive) == 0)
			val = this->GetName();
		else
			val = m_pAPI->SbieIniGet(this->GetName(), "%" + var + "%", CONF_JUST_EXPAND);
		Value2.replace("%" + var + "%", val);
		pos += result.capturedLength();
	}

	return Value2;
}

SB_STATUS CSandBox::RenameSection(const QString& NewName, bool deleteOld)
{
	if (!m_IsVirtual && !m_PortablePath.isEmpty())
	{
		return SB_ERR(STATUS_NOT_SUPPORTED);
	}
	return CSbieIni::RenameSection(NewName, deleteOld);
}

SB_STATUS CSandBox::RemoveSection()
{
	if (!m_IsVirtual && !m_PortablePath.isEmpty())
	{
		m_pAPI->GetGlobalSettings()->DelValue("ImportBox", m_PortablePath);
		if(!QFile::remove(m_PortablePath))
			return SB_ERR(STATUS_UNSUCCESSFUL);
		return SB_OK;
	}
	return CSbieIni::RemoveSection();
}

QString CSandBox::SbieIniGet(const QString& Section, const QString& Setting, quint32 Index, qint32* ErrCode, quint32* pType) const
{
	return CSbieIni::SbieIniGet(Section, Setting, Index, ErrCode, pType);
}

///////////////////////////////////////////////////////////////////////////////
// Handed to the backend
//

void CSandBox::UpdateDetails()
{
	m_pAPI->BoxUpdateDetails(this);
}

void CSandBox::OpenBox()
{
	m_pAPI->BoxOpenBox(this);
}

SB_PROGRESS CSandBox::CleanBoxFolders(const QStringList& BoxFolders)
{
	return m_pAPI->BoxCleanBoxFolders(this, BoxFolders);
}

bool CSandBox::IsInitialized() const
{
	return m_pAPI->BoxIsInitialized((CSandBox*)this);
}

bool CSandBox::HasSnapshots() const
{
	return m_pAPI->BoxHasSnapshots((CSandBox*)this);
}

QMap<QString, SBoxSnapshot> CSandBox::GetSnapshots(QString* pCurrent, QString* pDefault) const
{
	return m_pAPI->BoxGetSnapshots((CSandBox*)this, pCurrent, pDefault);
}

void CSandBox::SetDefaultSnapshot(QString Default)
{
	m_pAPI->BoxSetDefaultSnapshot(this, Default);
}

QString CSandBox::GetDefaultSnapshot(QString* pCurrent) const
{
	return m_pAPI->BoxGetDefaultSnapshot((CSandBox*)this, pCurrent);
}

SB_PROGRESS CSandBox::TakeSnapshot(const QString& Name)
{
	return m_pAPI->BoxTakeSnapshot(this, Name);
}

SB_PROGRESS CSandBox::RemoveSnapshot(const QString& ID)
{
	return m_pAPI->BoxRemoveSnapshot(this, ID);
}

SB_PROGRESS CSandBox::SelectSnapshot(const QString& ID)
{
	return m_pAPI->BoxSelectSnapshot(this, ID);
}

SB_STATUS CSandBox::SetSnapshotInfo(const QString& ID, const QString& Name, const QString& Description)
{
	return m_pAPI->BoxSetSnapshotInfo(this, ID, Name, Description);
}

void CSandBox::CommitIniChanges()
{
	m_pAPI->BoxCommitIniChanges(this);
}

SB_STATUS CSandBox::CommitIniChangesEx()
{
	return m_pAPI->BoxCommitIniChangesEx(this);
}

SB_STATUS CSandBox::SbieIniSet(const QString& Section, const QString& Setting, const QString& Value, ESetMode Mode, bool bRefresh)
{
	return m_pAPI->BoxSbieIniSet(this, Section, Setting, Value, Mode, bRefresh);
}

QString CSandBox::SbieIniGetEx(const QString& Section, const QString& Setting) const
{
	return m_pAPI->BoxSbieIniGetEx((CSandBox*)this, Section, Setting);
}

SB_STATUS CSandBox::ImBoxCreate(quint64 uSizeKb, const QString& Password)
{
	return m_pAPI->ImBoxCreate(this, uSizeKb, Password);
}

SB_STATUS CSandBox::ImBoxMount(const QString& Password, int iProtect, bool bAutoUnmount)
{
	return m_pAPI->ImBoxMount(this, Password, iProtect, bAutoUnmount);
}

SB_STATUS CSandBox::ImBoxUnmount()
{
	return m_pAPI->ImBoxUnmount(this);
}

SB_STATUS CSandBox::SwitchToDesktop()
{
	if (m_Desktop.isEmpty())
		return SB_OK; // nothign to do
	return m_pAPI->SwitchToDesktop(m_Desktop);
}
