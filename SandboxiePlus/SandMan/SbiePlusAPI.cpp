#include "stdafx.h"
#include "SbiePlusAPI.h"
#include "SbieProcess.h"
#include "SandMan.h"
#include "..\MiscHelpers\Common\Common.h"

#include <ntstatus.h>
#define WIN32_NO_STATUS
typedef long NTSTATUS;

#include <windows.h>
#include <Shlobj_core.h>

#include "BoxMonitor.h"
#include "..\MiscHelpers\Common\OtherFunctions.h"
#include "../QSbieAPI/SbieUtils.h"
#include "../MiscHelpers/Archive/Archive.h"
#include <QtConcurrent>
#include <QUuid>
#include <QRegularExpression>
#include <atomic>
#include "Helpers/WinHelper.h"

#include "..\..\Sandboxie\common\win32_ntddk.h"

#include "../QSbieAPI/Helpers/NtIO.h"

struct SStartMenuScan
{
	std::atomic_bool Cancelled{false};
	quint64 Generation = 0;
	quint64 Request = 0;
	CSbieAPI::SBoxPathContext Paths;
	QMap<QString, CSandBoxPlus::SLink> Links;
	bool Complete = false;
};

CSbiePlusAPI::CSbiePlusAPI(QObject* parent) : CSbieAPI(parent)
{
	m_BoxMonitor = new CBoxMonitor();

	m_JobCount = 0;
}

CSbiePlusAPI::~CSbiePlusAPI()
{
	StopStartMenuScans();
	delete m_BoxMonitor;
}

SB_STATUS CSbiePlusAPI::Connect(bool takeOver, bool withQueue)
{
	if (!m_StartMenuPool) {
		m_StartMenuPool.reset(new QThreadPool());
		m_StartMenuPool->setMaxThreadCount(2);
	}
	m_StartMenuStopping = false;
	return CSbieAPI::Connect(takeOver, withQueue);
}

SB_STATUS CSbiePlusAPI::Disconnect()
{
	StopStartMenuScans();
	return CSbieAPI::Disconnect();
}

void CSbiePlusAPI::StopStartMenuScans()
{
	m_StartMenuStopping = true;
	// Cancel queued work too, before waiting for any individual scan.
	foreach (const CSandBoxPtr& pBox, GetAllBoxes()) {
		auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
		if (pBoxEx) pBoxEx->CancelStartMenuScan(false);
	}
	foreach (const CSandBoxPtr& pBox, GetAllBoxes()) {
		auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
		if (pBoxEx) pBoxEx->CancelStartMenuScan(true);
	}
	if (m_StartMenuPool)
		m_StartMenuPool->waitForDone();
	m_StartMenuPool.reset();
}

bool CSbiePlusAPI::IsGuidBoxName(const QString& Name)
{
	static const QRegularExpression GuidPattern(
		"\\A(?:[0-9A-Fa-f]{32}|[0-9A-Fa-f]{8}(?:-[0-9A-Fa-f]{4}){3}-[0-9A-Fa-f]{12})\\z");
	QString Value = Name.trimmed();
	if (Value.startsWith('{') && Value.endsWith('}'))
		Value = Value.mid(1, Value.length() - 2);
	return GuidPattern.match(Value).hasMatch();
}

QString CSbiePlusAPI::MkNewGuidName()
{
	QString Name;
	do {
		Name = QUuid::createUuid().toString(QUuid::WithoutBraces).replace("-", "");
	} while (!GetBoxByName(Name).isNull());
	return Name;
}

CSandBox* CSbiePlusAPI::NewSandBox(const QString& BoxName, class CSbieAPI* pAPI)
{
	return new CSandBoxPlus(BoxName, pAPI);
}

CBoxedProcess* CSbiePlusAPI::NewBoxedProcess(quint32 ProcessId, class CSandBox* pBox)
{
	return new CSbieProcess(ProcessId, pBox);
}

CBoxedProcessPtr CSbiePlusAPI::OnProcessBoxed(quint32 ProcessId, const QString& Path, const QString& Box, quint32 ParentId, const QString& CmdLine)
{
	CBoxedProcessPtr pProcess = CSbieAPI::OnProcessBoxed(ProcessId, Path, Box, ParentId, CmdLine);
	if (!pProcess.isNull() && pProcess->GetFileName().indexOf(theAPI->GetSbiePath(), 0, Qt::CaseInsensitive) != 0) {
		CSbieProcess* pSbieProcess = qobject_cast<CSbieProcess*>(pProcess.data());
		CSandBoxPlus* pBox = pSbieProcess ? pSbieProcess->GetBox() : NULL;
		if (pBox)
			pBox->m_RecentPrograms.insert(pProcess->GetProcessName());
	}
	return pProcess;
}

bool CSbiePlusAPI::IsRunningAsAdmin()
{
	if (m_UserSid.left(9) != "S-1-5-21-")
		return false;
	if (m_UserSid.right(4) != "-500")
		return false;
	return true;
}

void CSbiePlusAPI::StopMonitor()
{
	m_BoxMonitor->Stop();
}

SB_RESULT(quint32) CSbiePlusAPI::RunStart(const QString& BoxName, const QString& Command, EStartFlags Flags, const QString& WorkingDir,QProcess* pProcess)
{
	if (!pProcess)
		pProcess = new QProcess(this);
	SB_RESULT(quint32) Status = CSbieAPI::RunStart(BoxName, Command, Flags, WorkingDir, pProcess);
	if (pProcess->parent() == this) {
		if (!Status.IsError()) {
			connect(pProcess, SIGNAL(finished(int, QProcess::ExitStatus)), this, SLOT(OnStartFinished()));
			m_PendingStarts.insert(pProcess->processId());
			return Status;
		}
		delete pProcess;
	}
	return Status;
}

void CSbiePlusAPI::OnStartFinished()
{
	QProcess* pProcess = (QProcess*)sender();
	m_PendingStarts.remove(pProcess->processId());
	pProcess->deleteLater();
}

///////////////////////////////////////////////////////////////////////////////
// CSandBoxPlus
//

CSandBoxPlus::CSandBoxPlus(const QString& BoxName, class CSbieAPI* pAPI) : CSandBox(BoxName, pAPI)
{
	m_bINetBlocked = false;
	m_bINetExceptions = false;
	m_bSharesAllowed = false;
	m_bDropRights = false;
	
	m_bRamDisk = false;
	m_bImageFile = false;

	m_bSecurityEnhanced = false;
	m_bPrivacyEnhanced = false;
	m_bApplicationCompartment = false;
	m_iUnsecureDebugging = 0;
	m_bEncryptedAndConfidential = false;
	m_bRootAccessOpen = false;

	m_TotalSize = theConf->GetValue("SizeCache/" + m_Name, -1).toLongLong();

	m_SuspendRecovery = false;
	m_IsEmpty = false;

	m_pOptionsWnd = NULL;
	m_pRecoveryWnd = NULL;

	m_BoxType = eDefault;
	m_BoxDel = false;
	m_NoForce = false;
	m_BoxColor = QColor(Qt::yellow).rgb();
	m_BoxAliasDisplayMode = 0;
}

CSandBoxPlus::~CSandBoxPlus()
{
	CancelStartMenuScan(true);
}

SB_STATUS CSandBoxPlus_CopyFolder(const CSbieProgressPtr& pProgress, const QString& SourcePath, const QString& DestinationPath)
{
	SNtObject src_dir(L"\\??\\" + SourcePath.toStdWString());
	SNtObject dest_dir(L"\\??\\" + DestinationPath.toStdWString());
	NTSTATUS status = NtIo_CopyFolder(&src_dir.attr, &dest_dir.attr, [](const WCHAR* info, void* param) {
		CSbieProgress* pProgress = (CSbieProgress*)param;
		pProgress->ShowMessage(CSandBox::tr("Copying folder: %1").arg(QString::fromWCharArray(info)));
		return !pProgress->IsCanceled();
	}, pProgress.data());
	if (!NT_SUCCESS(status) && status != STATUS_OBJECT_NAME_NOT_FOUND && status != STATUS_OBJECT_PATH_NOT_FOUND)
		return SB_ERR((ESbieMsgCodes)SBX_FailedCopyDir, QVariantList() << SourcePath << DestinationPath, status);
	return SB_OK;
}

void CSandBoxPlus::CopyBoxAsync(const CSbieProgressPtr& pProgress, const QString& SrcDir, const QString& DestDir)
{
	SB_STATUS Status = CSandBoxPlus_CopyFolder(pProgress, SrcDir, DestDir);

	pProgress->Finish(Status);
}

SB_PROGRESS CSandBoxPlus::CopyBox(const QString& DestDir)
{
	if (theAPI->HasProcesses(m_Name))
		return SB_ERR(SB_SnapIsRunning); // todo

	if (!IsInitialized())
		return SB_OK; // nothing to do

	CSbieProgressPtr pProgress = CSbieProgressPtr(new CSbieProgress());
	QtConcurrent::run(CSandBoxPlus::CopyBoxAsync, pProgress, GetFileRoot(), DestDir);
	return SB_PROGRESS(OP_ASYNC, pProgress);
}

void CSandBoxPlus::UpdateDetails()
{
	m_bINetBlocked = false;
	foreach(const QString& Entry, GetTextList("ClosedFilePath", false)) {
		if (Entry == "!<InternetAccess>,InternetAccessDevices") {
			m_bINetBlocked = true;
			break;
		}
	}
	if (theGUI->IsWFPEnabled()) {
		foreach(const QString & Entry, GetTextList("AllowNetworkAccess", false)) {
			if (Entry == "!<InternetAccess>,n") {
				m_bINetBlocked = true;
				break;
			}
		}
	}
	if (m_bINetBlocked) {
		foreach(const QString& Entry, GetTextList("ProcessGroup", true)) {
			StrPair NameList = Split2(Entry, ",");
			if (NameList.first == "<InternetAccess>" && !NameList.second.isEmpty()) {
				m_bINetExceptions = true;
				break;
			}
		}
	}

	m_bSharesAllowed = GetBool("BlockNetworkFiles", true) == false;

	m_bDropRights = GetBool("DropAdminRights", false);

	m_bRamDisk = GetBool("UseRamDisk", false);
	m_bImageFile = GetBool("UseFileImage", false);

	QStringList DenyHostAccess = GetTextList("DenyHostAccess", true, false, true);
	//bool bIsPrivate = DenyHostAccess.contains("y", Qt::CaseInsensitive) || DenyHostAccess.contains("yes", Qt::CaseInsensitive)
	//	|| DenyHostAccess.contains("*,y", Qt::CaseInsensitive) || DenyHostAccess.contains("*,yes", Qt::CaseInsensitive);
	m_bEncryptedAndConfidential = m_bImageFile && GetBool("ConfidentialBox", false, true, true); // && bIsPrivate;

	m_bRootAccessOpen = false;
	foreach(const QString& Setting, QString("OpenFilePath|OpenKeyPath|OpenPipePath|OpenConfPath").split("|")) {
		foreach(const QString& Entry, GetTextList(Setting, false)) {
			if (Entry == "*" || Entry == "\\") {
				m_bRootAccessOpen = true;
				break;
			}
		}
	}

	if (CheckUnsecureConfig())
		m_iUnsecureDebugging = 1;
	else if(/*GetBool("ExposeBoxedSystem", false) || */GetBool("UnrestrictedSCM", false) /*|| GetBool("RunServicesAsSystem", false)*/)
		m_iUnsecureDebugging = 2;
	else
		m_iUnsecureDebugging = 0;

	//GetBool("SandboxieLogon", false)

	m_bSecurityEnhanced = m_iUnsecureDebugging == 0 && (GetBool("UseSecurityMode", false));
	m_bApplicationCompartment = GetBool("NoSecurityIsolation", false);
	m_bPrivacyEnhanced = !m_bRootAccessOpen && (m_iUnsecureDebugging != 1 || m_bApplicationCompartment) && (GetBool("UsePrivacyMode", false)); // app compartments are inhenrently insecure

	CSandBox::UpdateDetails();

	m_BoxType = GetTypeImpl();

	m_BoxDel = GetBool("AutoDelete", false);
	m_NoForce = GetBool("DisableForceRules", false);

	QStringList BorderCfg = GetText("BorderColor").split(",");
	m_BoxColor = QColor("#" + BorderCfg[0].mid(5, 2) + BorderCfg[0].mid(3, 2) + BorderCfg[0].mid(1, 2)).rgb();

	m_BoxAlias = GetText("BoxAlias").trimmed();
	m_BoxAliasDisplayMode = m_pAPI->GetGlobalSettings()->GetNum("BoxAliasDisplayMode", 2);
	if (m_BoxAliasDisplayMode < 0 || m_BoxAliasDisplayMode > 2)
		m_BoxAliasDisplayMode = 2;
}

QString CSandBoxPlus::GetDisplayName(EDisplayNameContext Context) const
{
	return FormatDisplayName(GetName(), m_BoxAlias, m_BoxAliasDisplayMode, Context);
}

QString CSandBoxPlus::FormatDisplayName(const QString& BoxName, const QString& BoxAlias, int DisplayMode, EDisplayNameContext Context)
{
	if (DisplayMode < 0 || DisplayMode > 2)
		DisplayMode = 2;
	QString DisplayBoxName = QString(BoxName).replace("_", " ");
	QString Alias = BoxAlias.trimmed();
	if (DisplayMode == 1 || Alias.isEmpty())
		return DisplayBoxName;
	if (DisplayMode == 2 && Context == eDisplayNormal
	 && Alias.compare(BoxName, Qt::CaseInsensitive) != 0)
		return QString("%1 (%2)").arg(Alias, BoxName);
	return Alias;
}

QString CSandBoxPlus::GetBoxToolTip() const
{
	QString ToolTip = GetName() + "\n";
	if (!m_BoxAlias.isEmpty()
	 && m_BoxAlias.compare(GetName(), Qt::CaseInsensitive) != 0)
		ToolTip += CSandMan::tr("    Alias: %1\n").arg(m_BoxAlias);
	ToolTip += CSandMan::tr("    File root: %1\n").arg(GetFileRoot());
	ToolTip += CSandMan::tr("    Registry root: %1\n").arg(GetRegRoot());
	ToolTip += CSandMan::tr("    IPC root: %1\n").arg(GetIpcRoot());
	if (!GetMountRoot().isEmpty())
		ToolTip += CSandMan::tr("    Disk root: %1\n").arg(GetMountRoot());
	ToolTip += CSandMan::tr("Options:\n    ");
	ToolTip += GetStatusStr().replace(", ", "\n    ");
	return ToolTip;
}

bool CSandBoxPlus::IsFileDeleted(const QString& RealPath, const QString& Snapshot, const QStringList& SnapshotList, const QMap<QString, QList<QString>>& DeletedPaths)
{
	int NextIndex = SnapshotList.indexOf(Snapshot) - 1;
	if (NextIndex < 0) return false; // no newer snapshot

	QString NewerSnapshot = SnapshotList.at(NextIndex);

	foreach(const QString &DeletedPath, DeletedPaths[NewerSnapshot]) {
		int len = DeletedPath.length();
		if (RealPath.length() >= len && RealPath.left(len).compare(DeletedPath, Qt::CaseInsensitive) == 0) {
			if (RealPath.length() == len || RealPath[len] == '\\')
				return true;
		}
	}

	return IsFileDeleted(RealPath, NewerSnapshot, SnapshotList, DeletedPaths);
}

static bool CSandBoxPlus__ReadDeletedPaths(const QString& PathsFile, QList<QString>& Deleted, const SStartMenuScan& Scan)
{
	QFile File(PathsFile);
	if (!File.open(QFile::ReadOnly))
		return !File.exists();
	QByteArray Data;
	while (!File.atEnd()) {
		if (Scan.Cancelled.load()) return false;
		QByteArray Part = File.read(64 * 1024);
		if (File.error() != QFile::NoError) return false;
		Data.append(Part);
	}
	File.close();
	QString Text = QString::fromWCharArray((const wchar_t*)Data.constData(), Data.size() / sizeof(wchar_t));
	QTextStream in(&Text);
	while (!in.atEnd()) {
		if (Scan.Cancelled.load()) return false;
		QStringList Line = in.readLine().split("|");
		if (Line.length() < 2 || Line[1] != "1")
			continue; // not a delete entry
		Deleted.append(CSbieAPI::Nt2DosPath(Scan.Paths, Line[0]));
	}
	return !Scan.Cancelled.load();
}

quint64 CSandBoxPlus::RequestStartMenuRefresh()
{
	auto pAPI = static_cast<CSbiePlusAPI*>(m_pAPI);
	if (!pAPI || pAPI->m_StartMenuStopping || !pAPI->IsConnected()
		|| m_StartMenuModificationCount || m_FilePath.isEmpty() || !theConf->GetBool("Options/ScanStartMenu", true))
		return 0;
	// A running scan predates this request; only its coalesced successor can satisfy it.
	const quint64 Request = ++m_StartMenuRefreshRequest;
	ScanStartMenu();
	return Request;
}

void CSandBoxPlus::ScanStartMenu()
{
	QPointer<CSbiePlusAPI> pAPI = static_cast<CSbiePlusAPI*>(m_pAPI);
	if (!pAPI || pAPI->m_StartMenuStopping || !pAPI->IsConnected()
		|| m_FilePath.isEmpty() || !theConf->GetBool("Options/ScanStartMenu", true)) {
		emit StartMenuScanFinished(m_StartMenuRefreshRequest, false);
		return;
	}
	m_StartMenuScanPending = true;
	if (m_StartMenuModificationCount || m_StartMenuScan || m_StartMenuScanScheduled)
		return;
	m_StartMenuScanScheduled = true;
	// Let synchronous close handlers enter modification mode before opening files.
	QTimer::singleShot(0, this, [this, pAPI]() {
		m_StartMenuScanScheduled = false;
		if (!pAPI || pAPI->m_StartMenuStopping || !pAPI->IsConnected()
			|| !m_StartMenuScanPending || m_StartMenuModificationCount || m_StartMenuScan
			|| m_FilePath.isEmpty() || !theConf->GetBool("Options/ScanStartMenu", true)) {
			emit StartMenuScanFinished(m_StartMenuRefreshRequest, false);
			return;
		}
		QPointer<QThreadPool> pool = pAPI->m_StartMenuPool.data();
		if (!pool) {
			emit StartMenuScanFinished(m_StartMenuRefreshRequest, false);
			return;
		}
		m_StartMenuScanPending = false;
		QSharedPointer<SStartMenuScan> Scan(new SStartMenuScan);
		Scan->Generation = m_StartMenuGeneration;
		Scan->Request = m_StartMenuRefreshRequest;
		Scan->Paths = pAPI->GetBoxPathContext(this);
		Scan->Links = m_StartMenu;
		m_StartMenuScan = Scan;
		auto watcher = new QFutureWatcher<void>(this);
		connect(watcher, &QFutureWatcher<void>::finished, watcher, &QObject::deleteLater);
		connect(watcher, &QFutureWatcher<void>::finished, this, [this, Scan, pool, pAPI]() {
			if (m_StartMenuScan != Scan) return;
			m_StartMenuScan.clear();
			m_StartMenuScanFuture = QFuture<void>();
			QPointer<CSandBoxPlus> guard(this);
			bool Success = false;
			bool Retry = false;
			if (pool && pAPI && pAPI->IsConnected() && !pAPI->m_StartMenuStopping
				&& Scan->Complete && !Scan->Cancelled.load() && Scan->Generation == m_StartMenuGeneration
				&& theConf->GetBool("Options/ScanStartMenu", true)) {
				if (Scan->Paths == pAPI->GetBoxPathContext(this)) {
					const bool Changed = !m_StartMenuReady || m_StartMenu != Scan->Links;
					m_StartMenu = Scan->Links;
					m_StartMenuReady = true;
					Success = true;
					if (Changed) emit StartMenuChanged();
				} else {
					// Settings or drive mappings may change without changing the box root.
					m_StartMenuReady = false;
					m_StartMenuScanPending = true;
					Retry = true;
				}
			}
			if (!guard) return;
			// Unchanged results and terminal failures also release menu loading states.
			if (!Retry) emit StartMenuScanFinished(Scan->Request, Success);
			if (guard && m_StartMenuScanPending) ScanStartMenu();
		});
		m_StartMenuScanFuture = QtConcurrent::run(pool.data(), [Scan]() { ScanStartMenuWorker(Scan); });
		watcher->setFuture(m_StartMenuScanFuture);
	});
}

void CSandBoxPlus::CancelStartMenuScan(bool Wait)
{
	++m_StartMenuGeneration;
	m_StartMenuScanPending = false;
	m_StartMenuReady = false;
	if (m_StartMenuScan) m_StartMenuScan->Cancelled.store(true);
	if (Wait && m_StartMenuScan) {
		// Existing synchronous modification APIs require all scan handles closed first.
		// The worker uses only owned values and never waits for GUI completion.
		m_StartMenuScanFuture.waitForFinished();
		m_StartMenuScan.clear();
		m_StartMenuScanFuture = QFuture<void>();
	}
	emit StartMenuScanFinished(m_StartMenuRefreshRequest, false);
}

void CSandBoxPlus::ScanStartMenuWorker(const QSharedPointer<SStartMenuScan>& Scan)
{
	if (Scan->Cancelled.load()) return;
	const HRESULT ComStatus = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	if (FAILED(ComStatus)) return;
	struct SComScope { ~SComScope() { CoUninitialize(); } } ComScope;
	const CSbieAPI::SBoxPathContext& Paths = Scan->Paths;
	QMap<QString, SLink>& Links = Scan->Links;
	QStringList SnapshotList;
	SnapshotList.append("");

	QString CurSnapshot;
	QMap<QString, SBoxSnapshot> Snapshots = CSandBox::GetSnapshots(Paths.FileRoot, &CurSnapshot);
	while(!CurSnapshot.isEmpty()) {
		if (Scan->Cancelled.load() || SnapshotList.contains(CurSnapshot)) return;
		SnapshotList.append(CurSnapshot);
		CurSnapshot = Snapshots[CurSnapshot].Parent;
	}

	QMap<QString, QList<QString>> DeletedPaths;
	foreach (const QString& Snapshot, SnapshotList)
	{
		if (Scan->Cancelled.load()) return;
		QString PathsBase = Paths.FileRoot;
		if (!Snapshot.isEmpty())
			PathsBase += "\\snapshot-" + Snapshot;

		QList<QString> Deleted;
		if (!CSandBoxPlus__ReadDeletedPaths(PathsBase + "\\FilePaths.dat", Deleted, *Scan)) return;
		DeletedPaths[Snapshot] = Deleted;
	}

	QMap<QString, SFoundLink> FoundLinks;

	int csidls[] = { CSIDL_DESKTOPDIRECTORY, CSIDL_COMMON_DESKTOPDIRECTORY, CSIDL_STARTMENU, CSIDL_COMMON_STARTMENU };
	for (int i = 0; i < ARRAYSIZE(csidls); i++)
	{
		if (Scan->Cancelled.load()) return;
		WCHAR path[2048];
		if (SHGetFolderPathW(NULL, csidls[i], NULL, SHGFP_TYPE_CURRENT, path) != S_OK)
			continue;

		foreach (const QString& Snapshot, SnapshotList)
		{
			QString BoxPath = CSbieAPI::GetBoxedPath(Paths, QString::fromWCharArray(path), Snapshot);
			QStringList	Files = ListDir(BoxPath, QStringList() << "*.lnk" << "*.url", i >= 2, &Scan->Cancelled); // no subdir scan for desktop as people like to put junk there
			foreach(QString File, Files)
			{
				if (Scan->Cancelled.load()) return;
				QString RealPath = CSbieAPI::GetRealPath(Paths, BoxPath + "\\" + QString(File).replace("/", "\\"));

				// we scan the snapshots newest to oldest
				if (FoundLinks.contains(RealPath.toLower())) 
					continue;
				
				// check if the shortcut file is marked deleted
				if (IsFileDeleted(RealPath, Snapshot, SnapshotList, DeletedPaths))
					continue;

				SFoundLink FoundLink;
				FoundLink.Snapshot = Snapshot;
				FoundLink.LinkPath = BoxPath + "\\" + QString(File).replace("/", "\\");
				FoundLink.RealPath = RealPath;
				FoundLink.SubPath = (i >= 2 ? "" : "Desktop/") + File;
				FoundLinks.insert(FoundLink.RealPath.toLower(), FoundLink);
			}
		}
	}


	auto OldStartMenu = ListToSet(Links.keys());

	foreach (const SFoundLink& FoundLink, FoundLinks) {

		OldStartMenu.remove(FoundLink.SubPath.toLower());

		if (Scan->Cancelled.load()) return;
		SLink* pLink = NULL;

		StrPair PathName = Split2(FoundLink.SubPath, "/", true);
		StrPair NameExt = Split2(PathName.second, ".", true);
		if (NameExt.second.toLower() == "lnk") 
		{
			QVariantMap Link = ResolveShortcut(FoundLink.LinkPath);
			if (!Link.contains("Path"))
				continue;

			pLink = &Links[FoundLink.SubPath.toLower()];
			pLink->Folder = PathName.first;
			pLink->Name = NameExt.first;

			pLink->Target = Link["Path"].toString();
			if(pLink->Target.mid(1,2) != ":\\")
				pLink->Url = true;
			pLink->Arguments = Link["Arguments"].toString();
			pLink->Icon = Link["IconPath"].toString();
			pLink->IconIndex = Link["IconIndex"].toInt();
			pLink->WorkDir = Link["WorkingDir"].toString();	
		}
		else if (NameExt.second.toLower() == "url") 
		{
			std::wstring urlFile = FoundLink.LinkPath.toStdWString();

			auto ReadIni = [&urlFile](const wchar_t* Section, const wchar_t* Key) {
				wchar_t strBuffer[0x1000];
				DWORD Read = GetPrivateProfileStringW(Section, Key, L"", strBuffer, ARRSIZE(strBuffer), urlFile.c_str());
				return QString::fromWCharArray(strBuffer, Read);
			};

			QString Url = ReadIni(L"InternetShortcut", L"URL");
			if (Url.isEmpty())
				continue;

			pLink = &Links[FoundLink.SubPath.toLower()];
			pLink->Folder = PathName.first;
			pLink->Name = NameExt.first;

			pLink->Url = true;
			pLink->Target = Url;
			//pLink->Arguments = ;
			pLink->Icon = ReadIni(L"InternetShortcut", L"IconFile");
			pLink->IconIndex = ReadIni(L"InternetShortcut", L"IconIndex").toInt();
			if (pLink->Icon.isEmpty())
				pLink->IconIndex = -1;
			//pLink->WorkDir = ;
		}

		if (pLink) {
			if (!pLink->Url && !pLink->Target.isEmpty() && !QFile::exists(pLink->Target) && !pLink->Target.startsWith(Paths.FileRoot, Qt::CaseInsensitive))
				pLink->Target = CSbieAPI::GetBoxedPath(Paths, pLink->Target, FoundLink.Snapshot);
			if (!pLink->WorkDir.isEmpty() && !QFile::exists(pLink->WorkDir) && !pLink->WorkDir.startsWith(Paths.FileRoot, Qt::CaseInsensitive))
				pLink->WorkDir = CSbieAPI::GetBoxedPath(Paths, pLink->WorkDir, FoundLink.Snapshot);
			if (!pLink->Icon.isEmpty() && !QFile::exists(pLink->Icon) && !pLink->Icon.startsWith(Paths.FileRoot, Qt::CaseInsensitive))
				pLink->Icon = CSbieAPI::GetBoxedPath(Paths, pLink->Icon, FoundLink.Snapshot);
		}
	}

	foreach(const QString &Path, OldStartMenu)
		Links.remove(Path);
	
	Scan->Complete = !Scan->Cancelled.load();
}

void CSandBoxPlus::SetBoxPaths(const QString& FilePath, const QString& RegPath, const QString& IpcPath)
{
	//bool bPathChanged = (FilePath != m_FileNtPath);
	bool bPathChanged = (FilePath != m_FilePath);
	if (bPathChanged) CancelStartMenuScan(false);

	if (bPathChanged && !m_FilePath.isEmpty())
		((CSbiePlusAPI*)theAPI)->m_BoxMonitor->RemoveBox(this);

	CSandBox::SetBoxPaths(FilePath, RegPath, IpcPath);

	if (m_FilePath.isEmpty()) {
		m_IsEmpty = true;
		return;
	}

	if(bPathChanged)
		UpdateSize(false);

	if (theConf->GetBool("Options/ScanStartMenu", true))
		ScanStartMenu();
}

void CSandBoxPlus::UpdateSize(bool bReset)
{
	if(bReset)
		m_TotalSize = -1;

	m_bImageFile = GetBool("UseFileImage", false);

	m_IsEmpty = IsEmpty();

	if (m_bImageFile) {
		LARGE_INTEGER liSparseFileCompressedSize;
		liSparseFileCompressedSize.LowPart = GetCompressedFileSizeW(GetBoxImagePath().toStdWString().c_str(), (LPDWORD)&liSparseFileCompressedSize.HighPart);
		m_TotalSize = liSparseFileCompressedSize.QuadPart;
	}

	if (m_bImageFile && m_Mount.isEmpty())
		return;

	if(theConf->GetBool("Options/WatchBoxSize", false) && m_TotalSize == -1)
		((CSbiePlusAPI*)theAPI)->m_BoxMonitor->ScanBox(this);
}

void CSandBoxPlus::SetSize(quint64 Size)
{ 
	m_TotalSize = Size; 
	theConf->SetValue("SizeCache/" + m_Name, Size);
}

bool CSandBoxPlus::IsSizePending() const
{
	return ((CSbiePlusAPI*)theAPI)->m_BoxMonitor->IsScanPending(this);
}

void CSandBoxPlus::OpenBox()
{
	CancelStartMenuScan(false);
	CSandBox::OpenBox();

	m_IsEmpty = false;
	
	if (theConf->GetBool("Options/WatchBoxSize", false))
		((CSbiePlusAPI*)theAPI)->m_BoxMonitor->WatchBox(this);
}

void CSandBoxPlus::CloseBox()
{
	CSandBox::CloseBox();

	m_SuspendRecovery = false;

	((CSbiePlusAPI*)theAPI)->m_BoxMonitor->CloseBox(this);

	if (theConf->GetBool("Options/ScanStartMenu", true))
		ScanStartMenu();
}

SB_STATUS CSandBoxPlus::RenameBox(const QString& NewName)
{
	if (GetBool("IsShadow")) {
		CancelStartMenuScan(true);
		return RenameSection(NewName);
	}

	BeginModifyingBox(); 

	QString OldBoxImagePath = GetBoxImagePath();

	SB_STATUS Status = CSandBox::RenameBox(NewName); 

	if (!Status.IsError() && QFile::exists(OldBoxImagePath)) {

		((CSbiePlusAPI*)m_pAPI)->UpdateBoxPaths(this);

		if(!QFile::rename(OldBoxImagePath, GetBoxImagePath()))
			Status = SB_ERR(SB_FailedMoveImage, QVariantList() <<OldBoxImagePath << GetBoxImagePath(), 0xC0000001 /*STATUS_UNSUCCESSFUL*/);
	}

	ConnectEndSlot(Status); 

	return Status; 
}

SB_STATUS CSandBoxPlus::RemoveBox()
{
	CancelStartMenuScan(true);
	if (GetBool("IsShadow"))
		return RemoveSection();

	return CSandBox::RemoveBox();
}

void CSandBoxPlus::ConnectEndSlot(const SB_PROGRESS& Status)
{
	CSbieProgressPtr pProgress = Status.GetValue();
	if (!pProgress.isNull())
		connect(pProgress.data(), SIGNAL(Finished()), this, SLOT(EndModifyingBox()));
	else
		EndModifyingBox();
}

void CSandBoxPlus::BeginModifyingBox()
{
	++m_StartMenuModificationCount;
	CancelStartMenuScan(true);
	//
	// before altering the box structure or deleting it
	// we need to ensure that sandman will not hold any open handles on the files/folders inside
	//

	((CSbiePlusAPI*)theAPI)->m_BoxMonitor->RemoveBox(this);
	
	emit AboutToBeModified();
}

void CSandBoxPlus::EndModifyingBox()
{
	if (m_StartMenuModificationCount) --m_StartMenuModificationCount;
	UpdateSize();
	if (theConf->GetBool("Options/ScanStartMenu", true))
		ScanStartMenu();
}

bool CSandBoxPlus::IsEmpty() const
{
	if (!CSandBox::IsEmpty())
		return false;
	if(m_bImageFile && QFile::exists(GetBoxImagePath()))
		return false;
	return true;
}

bool CSandBoxPlus::CheckUnsecureConfig() const
{
	//if (GetBool("UnsafeTemplate", false, true, true)) return true;
	if (GetBool("OriginalToken", false, true, true)) return true;
	if (GetBool("ReplicateToken", false, true, true)) return true; // same access as original but rebuild from scratch
	if (GetBool("OpenAllSysCalls", false, true, true)) return true;
	//if (GetBool("OpenToken", false, true, true)) return true; // not present
		if(GetBool("UnrestrictedToken", false, true, true)) return true;
			if (GetBool("KeepTokenIntegrity", false, true, true)) return true;
			if (GetBool("UnstrippedToken", false, true, true)) return true;
				if (GetBool("KeepUserGroup", false, true, true)) return true;
			if (!GetBool("AnonymousLogon", true, true, true)) return true;
		if(GetBool("UnfilteredToken", false, true, true)) return true;
	if (GetBool("DisableFileFilter", false, true, true)) return true;
	if (GetBool("DisableKeyFilter", false, true, true)) return true;
	if (GetBool("DisableObjectFilter", false, true, true)) return true;
	if (GetBool("StripSystemPrivileges", false, true, true)) return true;
	return false;
}

QString CSandBoxPlus::GetStatusStr() const
{
	QString StatusStr;
	if (!m_IsEnabled)
		StatusStr = tr("Disabled");
	else if (!m_StatusStr.isEmpty())
		StatusStr = m_StatusStr;
	else
	{
		QStringList Status;

		//if (m_IsEmpty)
		//	Status.append(tr("Empty"));

		if (m_bRootAccessOpen)
			Status.append(tr("OPEN Root Access"));
		else if (m_bApplicationCompartment)
			Status.append(tr("Application Compartment"));
		else if (m_iUnsecureDebugging == 1)
			Status.append(tr("NOT SECURE"));
		else if (m_iUnsecureDebugging == 2)
			Status.append(tr("Reduced Isolation"));
		else if (m_bSecurityEnhanced)
			Status.append(tr("Enhanced Isolation"));

		if (m_bPrivacyEnhanced)
			Status.append(tr("Privacy Enhanced"));

		if (m_bINetBlocked) {
			if (m_bINetExceptions)
				Status.append(tr("No INet (with Exceptions)"));
			else
				Status.append(tr("No INet"));
		}
		if (m_bSharesAllowed)
			Status.append(tr("Net Share"));
		if (m_bDropRights && !m_bSecurityEnhanced)
			Status.append(tr("No Admin"));

		if (m_BoxDel)
			Status.append(tr("Auto Delete"));

		if (!Status.isEmpty())
			StatusStr = Status.join(", ");
		else
			StatusStr = tr("Normal");
	}

	if(!m_PortablePath.isEmpty())
		StatusStr += tr(" (Portable)");

	if(m_IsVirtual)
		StatusStr += tr(" (Virtual)");

	return StatusStr;
}

CSandBoxPlus::EBoxTypes CSandBoxPlus::GetTypeImpl() const
{
	if (m_bRootAccessOpen)
		return eOpen;

	if (m_bEncryptedAndConfidential)
		return ePrivate;

	if (m_bApplicationCompartment && m_bPrivacyEnhanced)
		return eAppBoxPlus;
	if (m_bApplicationCompartment)
		return eAppBox;

	if (m_iUnsecureDebugging != 0)
		return eInsecure;

	if (m_bSecurityEnhanced && m_bPrivacyEnhanced)
		return eHardenedPlus;
	if (m_bSecurityEnhanced)
		return eHardened;

	if (m_bPrivacyEnhanced)
		return eDefaultPlus;
	return eDefault;
}

void CSandBoxPlus::SetINetBlock(bool bEnable)
{
	if (bEnable) {
		if(theGUI->IsWFPEnabled())
			AppendText("AllowNetworkAccess", "!<InternetAccess>,n");
		else
			AppendText("ClosedFilePath", "!<InternetAccess>,InternetAccessDevices");
	}
	else
	{
		foreach(const QString& Entry, GetTextList("ClosedFilePath", false))
		{
			if (Entry.contains("InternetAccessDevices"))
				DelValue("ClosedFilePath", Entry);
		}
		foreach(const QString& Entry, GetTextList("AllowNetworkAccess", false))
		{
			if (Entry.contains("!<InternetAccess>,n"))
				DelValue("AllowNetworkAccess", Entry);
		}
	}
}

void CSandBoxPlus::SetAllowShares(bool bEnable)
{
	SetBoolSafe("BlockNetworkFiles", !bEnable);
}

void CSandBoxPlus::SetDropRights(bool bEnable)
{
	SetBoolSafe("DropAdminRights", bEnable);
}

QStringList::iterator FindInStrList(QStringList& list, const QString& str)
{
	QStringList::iterator J = list.begin();
	for (; J != list.end(); ++J)
	{
		if (J->compare(str, Qt::CaseInsensitive) == 0)
			break;
	}
	return J;
}

void SetInStrList(QStringList& list, const QString& str, bool bSet)
{
	if (bSet)
		list.append(str);
	else
	{
		for (QStringList::iterator J = list.begin(); J != list.end();)
		{
			if (J->compare(str, Qt::CaseInsensitive) == 0) {
				J = list.erase(J);
				continue;
			}
			++J;
		}
	}
}

bool CSandBoxPlus::TestProgramGroup(const QString& Group, const QString& ProgName)
{
	QStringList ProcessGroups = GetTextList("ProcessGroup", false);
	foreach(const QString & ProcessGroup, ProcessGroups)
	{
		StrPair GroupPaths = Split2(ProcessGroup, ",");
		if (GroupPaths.first.compare(Group, Qt::CaseInsensitive) == 0)
		{
			QStringList Programs = SplitStr(GroupPaths.second, ",");
			return FindInStrList(Programs, ProgName) != Programs.end();
		}
	}
	return false;
}

void CSandBoxPlus::EditProgramGroup(const QString& Group, const QString& ProgName, bool bSet)
{
	QStringList ProcessGroups = GetTextList("ProcessGroup", false);

	QStringList Programs;
	QStringList::iterator I = ProcessGroups.begin();
	for (; I != ProcessGroups.end(); ++I)
	{
		StrPair GroupPaths = Split2(*I, ",");
		if (GroupPaths.first.compare(Group, Qt::CaseInsensitive) == 0)
		{
			Programs = SplitStr(GroupPaths.second, ",");
			break;
		}
	}
	if (I == ProcessGroups.end())
		I = ProcessGroups.insert(I, "");

	SetInStrList(Programs, ProgName, bSet);

	*I = Group + "," + Programs.join(",");

	UpdateTextList("ProcessGroup", ProcessGroups, false);
}

void CSandBoxPlus::BlockProgram(const QString& ProgName)
{
	bool WhiteList = false;
	bool BlackList = false;
	foreach(const QString& Entry, GetTextList("ClosedIpcPath", false))
	{
		StrPair ProgPath = Split2(Entry, ",");
		if (ProgPath.second != "*")
			continue;
		if (ProgPath.first.compare("!<StartRunAccess>", Qt::CaseInsensitive) == 0)
			WhiteList = true;
		else if (ProgPath.first.compare("<StartRunAccess>", Qt::CaseInsensitive) == 0)
			BlackList = true;
		else
			continue;
		break;
	}

	if (!WhiteList && !BlackList)
	{
		BlackList = true;
		AppendText("ClosedIpcPath", "<StartRunAccess>,*");
	}

	EditProgramGroup("<StartRunAccess>", ProgName, !WhiteList);
}

void CSandBoxPlus::SetInternetAccess(const QString& ProgName, bool bSet)
{
	EditProgramGroup("<InternetAccess>", ProgName, bSet);
}

bool CSandBoxPlus::HasInternetAccess(const QString& ProgName)
{
	return TestProgramGroup("<InternetAccess>", ProgName);
}

void CSandBoxPlus::SetForcedProgram(const QString& ProgName, bool bSet)
{
	QStringList Programs = GetTextList("ForceProcess", false);
	SetInStrList(Programs, ProgName, bSet);
	UpdateTextList("ForceProcess", Programs, false);
}

bool CSandBoxPlus::IsForcedProgram(const QString& ProgName)
{
	QStringList Programs = GetTextList("ForceProcess", false);
	return FindInStrList(Programs, ProgName) != Programs.end();
}

void CSandBoxPlus::SetLingeringProgram(const QString& ProgName, bool bSet)
{
	QStringList Programs = GetTextList("LingerProcess", false);
	SetInStrList(Programs, ProgName, bSet);
	UpdateTextList("LingerProcess", Programs, false);
}

int CSandBoxPlus::IsLingeringProgram(const QString& ProgName)
{
	QStringList Programs = GetTextList("LingerProcess", false);
	if (FindInStrList(Programs, ProgName) != Programs.end())
		return 1;
	Programs = GetTextList("LingerProcess", true);
	if (FindInStrList(Programs, ProgName) != Programs.end())
		return 2;
	return 0;
}

void CSandBoxPlus::SetLeaderProgram(const QString& ProgName, bool bSet)
{
	QStringList Programs = GetTextList("LeaderProcess", false);
	SetInStrList(Programs, ProgName, bSet);
	UpdateTextList("LeaderProcess", Programs, false);
}

int	CSandBoxPlus::IsLeaderProgram(const QString& ProgName)
{
	QStringList Programs = GetTextList("LeaderProcess", false);
	return FindInStrList(Programs, ProgName) != Programs.end() ? 1 : 0; 
}

SB_STATUS CSandBoxPlus::DeleteContentAsync(bool DeleteSnapshots, bool UseCurrentSnapshot)
{
	if (GetBool("NeverDelete", false))
		return SB_ERR(SB_DeleteProtect);

	SB_STATUS Status = TerminateAll();
	if (Status.IsError())
		return Status;
	m_ActiveProcessCount = 0; // to ensure CleanBox will be happy

	foreach(const QString& Command, GetTextList("OnBoxDelete", true, false, true)) {
		CBoxJob* pJob = new COnDeleteJob(this, Expand(Command));
		AddJobToQueue(pJob);
	}

	CBoxJob* pJob = new CCleanUpJob(this, DeleteSnapshots, UseCurrentSnapshot);
	AddJobToQueue(pJob);

	return SB_OK;
}

void CSandBoxPlus::AddJobToQueue(CBoxJob* pJob)
{
	theAPI->m_JobCount++;
	m_JobQueue.append(QSharedPointer<CBoxJob>(pJob));
	if (m_JobQueue.count() == 1)
		StartNextJob();
}

void CSandBoxPlus::StartNextJob()
{
next:
	Q_ASSERT(m_JobQueue.count() > 0);
	Q_ASSERT(m_JobQueue.first()->GetProgress().isNull());

	QSharedPointer<CBoxJob> pJob = m_JobQueue.first();
	SB_PROGRESS Status = pJob->Start();
	if (Status.GetStatus() == OP_ASYNC) 
	{
		m_StatusStr = pJob->GetDescription();

		CSbieProgressPtr pProgress = Status.GetValue();
		connect(pProgress.data(), SIGNAL(Message(const QString&)), this, SLOT(OnAsyncMessage(const QString&)));
		connect(pProgress.data(), SIGNAL(Progress(int)), this, SLOT(OnAsyncProgress(int)));
		connect(pProgress.data(), SIGNAL(Finished()), this, SLOT(OnAsyncFinished()));
	}
	else
	{
		m_JobQueue.removeFirst();
		theAPI->m_JobCount--;
		if (Status.IsError()) {
			theAPI->m_JobCount -= m_JobQueue.count();
			m_JobQueue.clear();
			theGUI->CheckResults(QList<SB_STATUS>() << Status, theGUI);
			return;
		}
		if (!m_JobQueue.isEmpty())
			goto next;
	}
}

void CSandBoxPlus::OnAsyncFinished()
{
	Q_ASSERT(m_JobQueue.count() > 0);
	Q_ASSERT(!m_JobQueue.first()->GetProgress().isNull());

	m_StatusStr.clear();

	QSharedPointer<CBoxJob> pJob = m_JobQueue.takeFirst();
	theAPI->m_JobCount--;
	CSbieProgressPtr pProgress = pJob->GetProgress();
	if (pProgress->IsCanceled()) {
		theAPI->m_JobCount -= m_JobQueue.count();
		m_JobQueue.clear();
		return;
	}

	SB_STATUS Status = pProgress->GetStatus();
	if (Status.IsError()) {
		theAPI->m_JobCount -= m_JobQueue.count();
		m_JobQueue.clear();
		theGUI->CheckResults(QList<SB_STATUS>() << Status, theGUI, true);
		return;
	}
	else
		pJob->Finished();

	if (!m_JobQueue.isEmpty())
		StartNextJob();
}

void CSandBoxPlus::OnAsyncMessage(const QString& Text)
{
	m_StatusStr = Text;
}

void CSandBoxPlus::OnAsyncProgress(int Progress)
{
}

void CSandBoxPlus::OnCancelAsync()
{
	if (m_JobQueue.isEmpty())
		return;
	Q_ASSERT(!m_JobQueue.first()->GetProgress().isNull());

	QSharedPointer<CBoxJob> pJob = m_JobQueue.first();
	CSbieProgressPtr pProgress = pJob->GetProgress();
	pProgress->Cancel();
}

QString CSandBoxPlus::MakeBoxCommand(const QString& FileName)
{
	QString BoxFileName = FileName;
	if (!BoxFileName.contains("\""))
		BoxFileName = "\"" + BoxFileName + "\"";
	//if (BoxFileName.indexOf(m_FilePath, Qt::CaseInsensitive) == 0) {
	//	BoxFileName.remove(0, m_FilePath.length());
	//	if (BoxFileName.at(0) != '\\')
	//		BoxFileName.prepend('\\');
	//}
	return BoxFileName.replace(m_FilePath, "%BoxRoot%", Qt::CaseInsensitive);
}

QString CSandBoxPlus::GetCommandFile(const QString& Command, QString* Arguments)
{
	QString Path = Command;
	int End;
	if (Path.left(1) == "\"") {
		End = Path.indexOf("\"", 1);
		if (End != -1) Path = Path.mid(1, End - 1);
	}
	else {
		End = Path.indexOf(" ");
		if (End != -1) Path.truncate(End);
	}
	//if (Path.left(1) == "\\")
	//	Path.prepend(m_FilePath);

	if (Arguments && End != -1) *Arguments = Command.mid(End + 1);

	return Path.replace("%BoxRoot%", m_FilePath, Qt::CaseInsensitive);
}

QString CSandBoxPlus::GetFullCommand(const QString& Command)
{
	QString FullCmd = Command;
	//if(FullCmd.left(1) == "\\")
	//	FullCmd.prepend(m_FilePath);
	//else if(FullCmd.left(2) == "\"\\")
	//	FullCmd.insert(1, m_FilePath);
	return FullCmd.replace("%BoxRoot%", m_FilePath, Qt::CaseInsensitive);
}

///////////////////////////////////////////////////////////////////////////////
// CSbieTemplatesEx
//

//#include <ntstatus.h>
#define WIN32_NO_STATUS
typedef long NTSTATUS;
#include <Windows.h>
//#include <Winternl.h>

#include "..\..\Sandboxie\common\win32_ntddk.h"

#define MAX_KEY_NAME 255
#define MAX_VALUE_NAME 16383
#define MAX_VALUE_DATA 1024000

#include <comdef.h>
#include <wuapi.h>

void CSbieTemplatesEx::CollectUpdates()
{
	if (theConf->GetInt("Options/ScanWindowsUpdates", 1) == 0)
		return;

	theConf->SetValue("Options/ScanWindowsUpdates", 2);
	theConf->Sync();

	IUpdateSession* updateSession = NULL;
	IUpdateSearcher* updateSearcher = NULL;
	ISearchResult* searchResult = NULL;
	IUpdateCollection* updates = NULL;
	HRESULT res;

	res = CoInitializeEx(NULL, 0);
	if (FAILED(res)) {
		theGUI->OnLogMessage(tr("Failed to initialize COM"));
		goto cleanup;
	}

	res = CoCreateInstance(CLSID_UpdateSession, NULL, CLSCTX_INPROC_SERVER, IID_IUpdateSession, (LPVOID*)&updateSession);
	if (FAILED(res)) {
		theGUI->OnLogMessage(tr("Failed to create update session"));
		goto cleanup;
	}

	res = updateSession->CreateUpdateSearcher(&updateSearcher);
	if (FAILED(res)) {
		theGUI->OnLogMessage(tr("Failed to create update searcher"));
		goto cleanup;
	}

	res = updateSearcher->put_IncludePotentiallySupersededUpdates(VARIANT_TRUE);
	if (FAILED(res)) {
		theGUI->OnLogMessage(tr("Failed to set search options"));
		goto cleanup;
	}

	{BSTR criteria = SysAllocString(L"IsInstalled=1"); // or IsHidden=1
	res = updateSearcher->Search(criteria, &searchResult);
	SysFreeString(criteria); }
	if (FAILED(res)) {
		theGUI->OnLogMessage(tr("Failed to enumerate installed Windows updates"));
		goto cleanup;
	}

	res = searchResult->get_Updates(&updates);
	if (FAILED(res)) {
		theGUI->OnLogMessage(tr("Failed to retrieve update list from search result"));
		goto cleanup;
	}

	LONG updateCount;
	res = updates->get_Count(&updateCount);
	if (FAILED(res)) {
		theGUI->OnLogMessage(tr("Failed to get update count"));
		goto cleanup;
	}


	for (LONG i = 0L; i < updateCount; ++i)
	{
		QVariantMap entry;

		IUpdate* update = NULL;
		res = updates->get_Item(i, &update);
		if (!FAILED(res))
		{
			IStringCollection* updateKBIDs = NULL;
			res = update->get_KBArticleIDs(&updateKBIDs);
			if (SUCCEEDED(res)) {
				LONG kbIDCount;
				res = updateKBIDs->get_Count(&kbIDCount);
				if (SUCCEEDED(res)) {
					QVariantList kb;
					for (LONG j = 0L; j < kbIDCount; ++j) {
						BSTR kbID;
						res = updateKBIDs->get_Item(j, &kbID);
						if (FAILED(res))
							continue;
						kb.append("KB" + QString::fromWCharArray(kbID));
						SysFreeString(kbID);
					}
					entry["kb"] = kb;
				}
				updateKBIDs->Release();
			}

			BSTR updateTitle;
			res = update->get_Title(&updateTitle);
			if (!FAILED(res)) {
				entry["title"] = QString::fromWCharArray(updateTitle);
				SysFreeString(updateTitle);
			}

			update->Release();
		}
		m_Updates.append(entry);
	}

cleanup:
	if (updates != NULL) updates->Release();
	if (searchResult != NULL) searchResult->Release();
	if (updateSearcher != NULL) updateSearcher->Release();
	if (updateSession != NULL) updateSession->Release();

	CoUninitialize();

	theConf->SetValue("Options/ScanWindowsUpdates", 1);
	theConf->Sync();
}

void CSbieTemplatesEx::Reset()
{
	CSbieTemplates::Reset();
	m_Updates.clear();
}

QList<QVariantMap> CSbieTemplatesEx::GetUpdates()
{
	if (m_Updates.isEmpty())
		CollectUpdates();

	return m_Updates;
}

bool CSbieTemplatesEx::CheckUpdates(const QString& value)
{
	if (m_Updates.isEmpty())
		CollectUpdates();

	auto I = std::find_if(m_Updates.begin(), m_Updates.end(), [value](const QVariantMap& cur)->bool {
		return cur["kb"].toStringList().contains(value, Qt::CaseInsensitive);
	});
	bool bRet = (I != m_Updates.end());
	return bRet;
}
