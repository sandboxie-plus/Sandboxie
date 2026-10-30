/*
 * 
 * Copyright (c) 2020-2023, David Xanatos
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
#include "BoxAPI.h"
#include "SbieDefs.h"

#ifdef _WIN32
#include <ntstatus.h>
#define WIN32_NO_STATUS
typedef long NTSTATUS;

#include <windows.h>
#include "..\..\Sandboxie\common\win32_ntddk.h"
#include "..\..\Sandboxie\common\defines.h"
#include "..\..\Sandboxie\core\drv\api_flags.h"
#endif

int _SB_STATUS_type = qRegisterMetaType<SB_STATUS>("SB_STATUS");

// What a backend function answers until the backend implements it:
// STATUS_NOT_IMPLEMENTED.
#define BOX_NOT_SUPPORTED ((long)0xC0000002)

CBoxAPI::CBoxAPI(QObject* parent) : QThread(parent)
{
	m_IniReLoad = false;
	m_bReloadPending = false;
	m_bBoxesDirty = false;

	m_bWithQueue = false;
	m_bTerminate = false;

	// Both sections always exist, connected or not; a backend replaces the
	// user section once it knows which one applies.
	m_pGlobalSection = QSharedPointer<CSbieIni>(new CSbieIni("GlobalSettings", this));
	m_pUserSection = QSharedPointer<CSbieIni>(new CSbieIni("UserSettings", this));

	// The backend's constructor connects m_IniWatcher's fileChanged to
	// OnIniChanged, as Sandboxie's always has; doing it here as well would
	// deliver every change twice.
}

CBoxAPI::~CBoxAPI()
{
}

///////////////////////////////////////////////////////////////////////////////
// The same for every backend
//

CSandBox* CBoxAPI::NewSandBox(const QString& BoxName, class CBoxAPI* pAPI)
{
	return new CSandBox(BoxName, pAPI);
}

CBoxedProcess* CBoxAPI::NewBoxedProcess(quint32 ProcessId, class CSandBox* pBox)
{
	return new CBoxedProcess(ProcessId, pBox);
}

SB_STATUS CBoxAPI::WatchIni(bool bEnable, bool bReLoad)
{
	if (bEnable) {
		m_IniWatcher.addPath(m_IniPath);
		m_IniReLoad = bReLoad;
	}
	else
		m_IniWatcher.removePath(m_IniPath);
	return SB_OK;
}

void CBoxAPI::OnIniChanged(const QString &path)
{
	if (!m_bReloadPending)
	{
		m_bReloadPending = true;
		QTimer::singleShot(500, this, SLOT(OnReloadConfig()));
	}
}

SB_STATUS CBoxAPI::ReloadBoxes(bool bForceUpdate)
{
	if (!bForceUpdate && !m_bBoxesDirty && !m_IniWatcher.files().isEmpty())
		return SB_OK;
	m_bBoxesDirty = false;

	QMap<QString, CSandBoxPtr> OldSandBoxes = m_SandBoxes;

	for (int i = 0;;i++)
	{
		QString BoxName = SbieIniGet(QString(), QString(), (i | CONF_GET_NO_EXPAND | CONF_GET_NO_TEMPLS));
		if (BoxName.isNull())
			break;

		//qDebug() << "Box:" << BoxName;
		bool bIsEnabled;
		if (!IsBox(BoxName, bIsEnabled))
			continue;

		CSandBoxPtr pBox = OldSandBoxes.take(BoxName.toLower());
		if (!pBox)
		{
			pBox = CSandBoxPtr(NewSandBox(BoxName, this));
			{
				QWriteLocker Lock(&m_BoxesLock);
				m_SandBoxes.insert(BoxName.toLower(), pBox);
			}
			emit BoxAdded(pBox);
		}
		UpdateBoxPaths(pBox.data());

		pBox->m_IsEnabled = bIsEnabled;

		pBox->UpdateDetails();
	}

	foreach(const QString & BoxName, OldSandBoxes.keys()) {
		CSandBoxPtr pBox;
		{
			QWriteLocker Lock(&m_BoxesLock);
			pBox = m_SandBoxes.take(BoxName);
			// the processes of a removed box hold a raw pointer to it (CBoxedProcess::m_pBox),
			// they must not outlive it in the global process map, else a later lookup by PID
			// (e.g. OnProcessBoxed, GetProcessById) would hand out a process with a dangling box
			for (auto I = pBox->m_ProcessList.begin(); I != pBox->m_ProcessList.end(); ++I) {
				auto J = m_BoxedProxesses.find(I.key());
				if (J != m_BoxedProxesses.end() && J.value() == I.value())
					m_BoxedProxesses.erase(J);
			}
		}
		pBox->SetBoxPaths(QString(), QString(), QString());
		emit BoxRemoved(pBox);
	}

	return SB_OK;
}

void CBoxAPI::CommitIniChanges()
{
	CommitIniChangesEx();
}

SB_STATUS CBoxAPI::BoxCommitIniChangesEx(CSandBox* pBox)
{
	return CommitIniChangesEx();
}

SB_STATUS CBoxAPI::CommitIniChangesEx()
{
	bool bRemoved = m_IniWatcher.removePath(m_IniPath);
			
	SB_STATUS status = SbieIniSet("", "", ""); // commit and refresh

	if (bRemoved) m_IniWatcher.addPath(m_IniPath);

	m_bBoxesDirty = true;
	return status;
}

QString CBoxAPI::SbieIniGet2(const QString& Section, const QString& Setting, quint32 Index, bool bWithGlobal, bool bNoExpand, bool withTemplates)
{
	int flags = (bWithGlobal ? 0 : CONF_GET_NO_GLOBAL);
	if (!withTemplates)
		flags |= CONF_GET_NO_TEMPLS;
	if (bNoExpand)
		flags |= CONF_GET_NO_EXPAND;

	return SbieIniGet(Section, Setting, Index | flags);
}

SB_STATUS CBoxAPI::ValidateName(const QString& BoxName)
{
	if (BoxName.length() > (BOXNAME_COUNT - 2) || BoxName.isEmpty())
		return SB_ERR(SB_NameLenLimit);

	/* invalid file name characters on windows
	  < (less than)
	  > (greater than)
	  : (colon - sometimes works, but is actually NTFS Alternate Data Streams)
	  " (double quote)
	  / (forward slash)
	  \ (backslash)
	  | (vertical bar or pipe)
	  ? (question mark)
	  * (asterisk)
	*/

	QStringList DeviceNames = QStringList() <<
		"aux" << "clock$" << "con" << "nul" << "prn" <<
		"com1" << "com2" << "com3" << "com4" << "com5" << "com6" << "com7" << "com8" << "com9" << "com0" <<
		"lpt1" << "lpt2" << "lpt3" << "lpt4" << "lpt5" << "lpt6" << "lpt7" << "lpt8" << "lpt9" << "lpt0";
	if (DeviceNames.contains(BoxName, Qt::CaseInsensitive))
		return SB_ERR(SB_BadNameDev);

	if(BoxName.compare("GlobalSettings", Qt::CaseInsensitive) == 0)
		return SB_ERR(SB_BadNameDev);
	if(BoxName.left(13).compare("UserSettings_", Qt::CaseInsensitive) == 0)
		return SB_ERR(SB_BadNameDev);

	if (BoxName.contains(QRegularExpression("[^A-Za-z0-9_]")))
	//if (BoxName.contains(QRegularExpression("[ <>:\"/\\\\|?*\\[\\]]")))
		return SB_ERR(SB_BadNameChar);

	return SB_OK;
}

QString CBoxAPI::MkNewName(QString Name)
{
	Name.replace(QRegularExpression("[<>:\"/\\\\|?*\\[\\]]"), "-").replace(" ", "_");
	for (int i=0;; i++) {
		QString NewName = Name;
		if (i > 0) NewName.append("_" + QString::number(i));
		if (m_SandBoxes.contains(NewName.toLower()))
			continue;
		return NewName;
	}
}

SB_STATUS CBoxAPI::CreateBox(const QString& BoxName, bool bReLoad)
{
	SB_STATUS Status = ValidateName(BoxName);
	if(Status.IsError())
		return Status;

	if(m_SandBoxes.contains(BoxName.toLower()))
		return SB_ERR(SB_NameExists);

	Status = SbieIniSet(BoxName, "Enabled", "y");
	if (Status.IsError()) 
		return Status;

	if (bReLoad) {
		ReloadConfig();
		// force: if the driver reload failed m_bBoxesDirty stays false and a plain ReloadBoxes()
		// would skip the update, leaving the just created box missing from m_SandBoxes
		ReloadBoxes(true);
	}
	return Status;
}

CSandBoxPtr CBoxAPI::GetBoxByProcessId(quint32 ProcessId) const
{
	CBoxedProcessPtr pProcess = GetProcessById(ProcessId);
	if (!pProcess || pProcess->IsTerminated())
		return CSandBoxPtr();
	return GetBoxByName(pProcess->GetBoxName());
}

CBoxedProcessPtr CBoxAPI::GetProcessById(quint32 ProcessId) const
{
	QReadLocker Lock(&m_BoxesLock);
	return m_BoxedProxesses.value(ProcessId);
}

SB_STATUS CBoxAPI::TerminateAll(bool bNoExceptions)
{
#ifdef _DEBUG
	qDebug() << "TerminateAll" << bNoExceptions;
#endif
	bool bFailed = false;
	foreach(const CSandBoxPtr& pBox, m_SandBoxes) {
		if (!bNoExceptions && pBox->GetBool("ExcludeFromTerminateAll", false))
			continue;
		if (!pBox->TerminateAll())
			bFailed = true;
	}
	return bFailed ? SB_ERR(SB_FailedKillAll) : SB_OK;
}

QString CBoxAPI::GetBoxedPath(const QString& BoxName, const QString& Path)
{
	CSandBoxPtr pBox = GetBoxByName(BoxName);
	if (!pBox)
		return QString();
	return GetBoxedPath(pBox.data(), Path);
}

CBoxedProcessPtr CBoxAPI::OnProcessBoxed(quint32 ProcessId, const QString& Path, const QString& Box, quint32 ParentId, const QString& CmdLine)
{
	CBoxedProcessPtr pProcess = m_BoxedProxesses.value(ProcessId);
	if (pProcess)
	{
		// the cached entry may be stale: a terminated process whose PID got reused,
		// or a process whose box is no longer listed (its m_pBox would be dangling)
		CSandBoxPtr pOldBox;
		foreach(const CSandBoxPtr& pCurBox, m_SandBoxes) {
			if (pCurBox.data() == pProcess->m_pBox) {
				pOldBox = pCurBox;
				break;
			}
		}
		if (!pOldBox || pProcess->IsTerminated()) {
			if (pOldBox && pOldBox->m_ProcessList.value(ProcessId) == pProcess) {
				pOldBox->m_ProcessList.remove(ProcessId);
				pOldBox->m_ActiveProcessDirty = true;
			}
			{
				QWriteLocker Lock(&m_BoxesLock);
				m_BoxedProxesses.remove(ProcessId);
			}
			pProcess.clear();
		}
	}
	if (!pProcess)
	{
		CSandBoxPtr pBox = GetBoxByName(Box);
		if (!pBox)
			return CBoxedProcessPtr();

		if (pBox->m_ActiveProcessCount == 0) {
			pBox->m_ActiveProcessCount = 1;
			pBox->OpenBox();
			m_bBoxesDirty = true;
			emit BoxOpened(pBox);
		}

		pProcess = CBoxedProcessPtr(NewBoxedProcess(ProcessId, pBox.data()));
		pBox->m_ProcessList.insert(ProcessId, pProcess);
		{
			QWriteLocker Lock(&m_BoxesLock);
			m_BoxedProxesses.insert(ProcessId, pProcess);
		}
		pBox->m_ActiveProcessDirty = true;

		UpdateProcessInfo(pProcess);
		pProcess->InitProcessInfo();
	}

	if(pProcess->m_ImageName.isEmpty())
		pProcess->m_ImageName = Path.mid(Path.lastIndexOf("\\") + 1);
	if (pProcess->m_ParendPID == 0)
		pProcess->m_ParendPID = ParentId;
	if (pProcess->m_ImagePath.isEmpty())
		pProcess->m_ImagePath = Path;
	if (pProcess->m_CommandLine.isEmpty() && !CmdLine.isEmpty())
		pProcess->m_CommandLine = CmdLine;

	return pProcess;
}

const QVector<CTraceEntryPtr>& CBoxAPI::GetTrace()
{
	return m_TraceList;
}

void CBoxAPI::run()
{
}

///////////////////////////////////////////////////////////////////////////////
// For the backend to implement
//

SB_STATUS CBoxAPI::Connect(bool takeOver, bool withQueue)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_STATUS CBoxAPI::Disconnect()
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

bool CBoxAPI::IsConnected() const
{
	return false;
}

QString CBoxAPI::GetVersion()
{
	return QString();
}

SB_STATUS CBoxAPI::UpdateProcesses(int iKeep, bool bAllSessions)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

QString CBoxAPI::GetRealPath(CSandBox* pBox, const QString& Path)
{
	return QString();
}

SB_STATUS CBoxAPI::ReloadConfig(bool ReconfigureDrv)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

QString CBoxAPI::SbieIniGet(const QString& Section, const QString& Setting, quint32 Index, qint32* ErrCode, quint32* pType)
{
	return QString();
}

QString CBoxAPI::SbieIniGetEx(const QString& Section, const QString& Setting)
{
	return QString();
}

SB_STATUS CBoxAPI::SbieIniSet(const QString& Section, const QString& Setting, const QString& Value, CSbieIni::ESetMode Mode, bool bRefresh)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

bool CBoxAPI::IsBox(const QString& BoxName, bool& bIsEnabled)
{
	return false;
}

bool CBoxAPI::HasProcesses(const QString& BoxName)
{
	return false;
}

SB_STATUS CBoxAPI::EnableMonitor(bool Enable)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

bool CBoxAPI::IsMonitoring()
{
	return false;
}

SB_RESULT(quint32) CBoxAPI::RunStart(const QString& BoxName, const QString& Command, EStartFlags Flags, const QString& WorkingDir, QProcess* pProcess)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

void CBoxAPI::UpdateWindowMap()
{
}

void CBoxAPI::OnReloadConfig()
{
}

QString CBoxAPI::GetIniPath(bool* IsHome) const
{
	return QString();
}

SB_STATUS CBoxAPI::Terminate(quint32 ProcessId)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_STATUS CBoxAPI::SetSuspendedAll(const QString& BoxName, bool bSuspended)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_STATUS CBoxAPI::SetSuspended(quint32 ProcessId, bool bSuspended)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_STATUS CBoxAPI::RunSandboxed(const QString& BoxName, const QString& Command, QString WrkDir, quint32 Flags)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_STATUS CBoxAPI::UpdateBoxPaths(CSandBox* pSandBox)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_STATUS CBoxAPI::UpdateProcessInfo(const CBoxedProcessPtr& pProcess)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_STATUS CBoxAPI::GetProcessInfo(quint32 ProcessId, quint32* pParentId, quint32* pInfo, bool* pSuspended, QString* pImagePath, QString* pCommandLine, QString* pWorkingDir)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

quint64 CBoxAPI::QueryProcessInfo(quint32 ProcessId, quint32 InfoClass)
{
	return 0;
}

///////////////////////////////////////////////////////////////////////////////
// What a box hands on, see BoxAPI.h
//

void CBoxAPI::BoxInitConfig(CSandBox* pBox)
{
}

void CBoxAPI::BoxUpdateDetails(CSandBox* pBox)
{
}

void CBoxAPI::BoxOpenBox(CSandBox* pBox)
{
}

SB_PROGRESS CBoxAPI::BoxCleanBoxFolders(CSandBox* pBox, const QStringList& BoxFolders)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

QStringList CBoxAPI::BoxGetContentFolders(CSandBox* pBox)
{
	return QStringList(pBox->GetFileRoot());
}

bool CBoxAPI::BoxIsEmpty(CSandBox* pBox)
{
	return !QFile::exists(pBox->GetFileRoot());
}

bool CBoxAPI::BoxIsInitialized(CSandBox* pBox)
{
	return true;
}

bool CBoxAPI::BoxHasSnapshots(CSandBox* pBox)
{
	return false;
}

QMap<QString, SBoxSnapshot> CBoxAPI::BoxGetSnapshots(CSandBox* pBox, QString* pCurrent, QString* pDefault)
{
	return QMap<QString, SBoxSnapshot>();
}

void CBoxAPI::BoxSetDefaultSnapshot(CSandBox* pBox, QString Default)
{
}

QString CBoxAPI::BoxGetDefaultSnapshot(CSandBox* pBox, QString* pCurrent)
{
	return QString();
}

SB_PROGRESS CBoxAPI::BoxTakeSnapshot(CSandBox* pBox, const QString& Name)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_PROGRESS CBoxAPI::BoxRemoveSnapshot(CSandBox* pBox, const QString& ID)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_PROGRESS CBoxAPI::BoxSelectSnapshot(CSandBox* pBox, const QString& ID)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_STATUS CBoxAPI::BoxSetSnapshotInfo(CSandBox* pBox, const QString& ID, const QString& Name, const QString& Description)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

void CBoxAPI::BoxCommitIniChanges(CSandBox* pBox)
{
	pBox->CSbieIni::CommitIniChanges();
}

SB_STATUS CBoxAPI::BoxSbieIniSet(CSandBox* pBox, const QString& Section, const QString& Setting, const QString& Value, CSbieIni::ESetMode Mode, bool bRefresh)
{
	return pBox->CSbieIni::SbieIniSet(Section, Setting, Value, Mode, bRefresh);
}

QString CBoxAPI::BoxSbieIniGetEx(CSandBox* pBox, const QString& Section, const QString& Setting)
{
	return pBox->CSbieIni::SbieIniGetEx(Section, Setting);
}

///////////////////////////////////////////////////////////////////////////////
// The rest of what a backend implements
//

QString CBoxAPI::GetBoxedPath(CSandBox* pBox, const QString& Path, const QString& Snapshot)
{
	return QString();
}

SB_STATUS CBoxAPI::TerminateAll(const QString& BoxName)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

#ifdef _WIN32
QString CSbieAPI__FormatNtStatus(long nsCode) 
{
	static HMODULE hNtDll = NULL;
	if(!hNtDll)
		hNtDll = GetModuleHandleW(L"ntdll.dll");
	if (hNtDll == NULL)
		return QString();

	WCHAR* ret_str = NULL;
    DWORD dwRes = FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_FROM_HMODULE,
        hNtDll, nsCode >= 0 ? nsCode : RtlNtStatusToDosError(nsCode), MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        (LPTSTR)&ret_str, 0, NULL);

	QString qStr = dwRes > 0 ? QString::fromWCharArray(ret_str) : QString();
    LocalFree(ret_str);
	return qStr;
}
#else
QString CSbieAPI__FormatNtStatus(long nsCode)
{
	return QString("0x%1").arg((quint32)nsCode, 8, 16, QChar('0'));
}
#endif

SB_STATUS CBoxAPI::BoxCopyFolder(const CSbieProgressPtr& pProgress, const QString& SourcePath, const QString& DestinationPath)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

quint64 CBoxAPI::GetFileSizeOnDisk(const QString& Path)
{
	return QFileInfo(Path).size();
}

quint32 CBoxAPI::GetSessionID() const
{
	return 0;
}

bool CBoxAPI::GetDriverInfo(quint32 InfoClass, void* pBuffer, size_t Size)
{
	return false;
}

quint32 CBoxAPI::GetFeatureFlags()
{
	return 0;
}

QString CBoxAPI::GetFeatureStr()
{
	return QString();
}

SB_STATUS CBoxAPI::SetSecureParam(const QString& Name, const void* data, size_t size)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_STATUS CBoxAPI::GetSecureParam(const QString& Name, void* data, size_t size, quint32* size_out, bool bVerify)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

QString CBoxAPI::ResolveAbsolutePath(const QString& Path)
{
	return Path;
}

QString CBoxAPI::Nt2DosPath(QString NtPath, bool* pOk) const
{
	if (pOk) *pOk = true;
	return NtPath;
}

CBoxAPI::EBoxedState CBoxAPI::QueryProcessBox(quint32 ProcessId, QString* pBoxName, quint32* pSessionId) const
{
	// what this object knows itself
	CBoxedProcessPtr pProcess = GetProcessById(ProcessId);
	if (pProcess.isNull())
		return eNotBoxed;
	if (pBoxName) *pBoxName = pProcess->GetBoxName();
	if (pSessionId) *pSessionId = GetSessionID();
	return eBoxed;
}

QString CBoxAPI::GetSbieMsgStr(quint32 code, quint32 Lang)
{
	return QString();
}

bool CBoxAPI::IsConfigLocked()
{
	return false;
}

SB_STATUS CBoxAPI::UnlockConfig(const QString& Password)
{
	return SB_OK;
}

SB_STATUS CBoxAPI::LockConfig(const QString& NewPassword)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

void CBoxAPI::ClearPassword()
{
}

SB_STATUS CBoxAPI::SwitchToDesktop(const QString& Desktop)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

QString CBoxAPI::GetStartPath() const
{
	return QString();
}

SB_STATUS CBoxAPI::ReloadCert()
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_STATUS CBoxAPI::SetDatFile(const QString& FileName, const QByteArray& Data)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_STATUS CBoxAPI::DisableForceProcess(bool Set, int Seconds)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

bool CBoxAPI::AreForceProcessDisabled()
{
	return false;
}

QStringList CBoxAPI::GetStdBoxLocations() const
{
	// Sandboxie's
	return QStringList()
		<< "\\??\\%SystemDrive%\\Sandbox\\%USER%\\%SANDBOX%"
		<< "\\??\\%SystemDrive%\\Sandbox\\%SANDBOX%"
		<< "\\??\\%SystemDrive%\\Users\\%USER%\\Sandbox\\%SANDBOX%";
}

SB_STATUS CBoxAPI::ImBoxCreate(CSandBox* pBox, quint64 uSizeKb, const QString& Password)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_STATUS CBoxAPI::ImBoxMount(CSandBox* pBox, const QString& Password, int iProtect, bool bAutoUnmount)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}

SB_STATUS CBoxAPI::ImBoxUnmount(CSandBox* pBox)
{
	return SB_ERR(BOX_NOT_SUPPORTED);
}
