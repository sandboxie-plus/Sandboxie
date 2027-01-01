#include "stdafx.h"
#include "SbiePlusAPI.h"
#include "SbieProcess.h"
#include "BoxPlusHost.h"
#include "BoxMonitor.h"
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/OtherFunctions.h"
#include "../MiscHelpers/Common/Settings.h"
#include <QtConcurrent>
#include <QUuid>
#include <QRegularExpression>
#include <QCoreApplication>

//
// What the programs add to a box and to the API object: display names,
// status text, the queue of jobs running on a box, its size, its start menu.
// The same for every backend. What needs the system - finding the shortcuts
// in a box, copying a folder - is asked of the API object; on Windows those
// functions are in SbiePlusAPI_win.cpp.
//


CSbiePlusAPI::CSbiePlusAPI(QObject* parent) : CBackendAPI(parent)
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
	return CBackendAPI::Connect(takeOver, withQueue);
}

SB_STATUS CSbiePlusAPI::Disconnect()
{
	StopStartMenuScans();
	return CBackendAPI::Disconnect();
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

CSandBox* CSbiePlusAPI::NewSandBox(const QString& BoxName, class CBoxAPI* pAPI)
{
	return new CSandBoxPlus(BoxName, pAPI);
}

CBoxedProcess* CSbiePlusAPI::NewBoxedProcess(quint32 ProcessId, class CSandBox* pBox)
{
	return new CSbieProcess(ProcessId, pBox);
}

CBoxedProcessPtr CSbiePlusAPI::OnProcessBoxed(quint32 ProcessId, const QString& Path, const QString& Box, quint32 ParentId, const QString& CmdLine)
{
	CBoxedProcessPtr pProcess = CBackendAPI::OnProcessBoxed(ProcessId, Path, Box, ParentId, CmdLine);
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
	SB_RESULT(quint32) Status = CBackendAPI::RunStart(BoxName, Command, Flags, WorkingDir, pProcess);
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

CSandBoxPlus::CSandBoxPlus(const QString& BoxName, class CBoxAPI* pAPI) : CSandBox(BoxName, pAPI)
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


void CSandBoxPlus::CopyBoxAsync(const CSbieProgressPtr& pProgress, const QString& SrcDir, const QString& DestDir)
{
	SB_STATUS Status = theAPI->BoxCopyFolder(pProgress, SrcDir, DestDir);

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
	if (theHost->IsWFPEnabled()) {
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
		ToolTip += QCoreApplication::translate("CSandMan", "    Alias: %1\n").arg(m_BoxAlias);
	ToolTip += QCoreApplication::translate("CSandMan", "    File root: %1\n").arg(GetFileRoot());
	ToolTip += QCoreApplication::translate("CSandMan", "    Registry root: %1\n").arg(GetRegRoot());
	ToolTip += QCoreApplication::translate("CSandMan", "    IPC root: %1\n").arg(GetIpcRoot());
	if (!GetMountRoot().isEmpty())
		ToolTip += QCoreApplication::translate("CSandMan", "    Disk root: %1\n").arg(GetMountRoot());
	ToolTip += QCoreApplication::translate("CSandMan", "Options:\n    ");
	ToolTip += GetStatusStr().replace(", ", "\n    ");
	return ToolTip;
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
#ifdef _WIN32
		Scan->Paths = pAPI->GetBoxPathContext(this);
#endif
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
#ifdef _WIN32
				const bool SamePaths = Scan->Paths == pAPI->GetBoxPathContext(this);
#else
				const bool SamePaths = true; // a changed box root cancels the scan
#endif
				if (SamePaths) {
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
#ifdef _WIN32
		m_StartMenuScanFuture = QtConcurrent::run(pool.data(), [Scan]() { ScanStartMenuWorker(Scan); });
#else
		// The other backends look through the box on this thread, from here on
		// the result takes the same way as that of a worker.
		Scan->Links.clear();
		foreach (const SBoxLink& Link, pAPI->BoxScanStartMenu(this))
			Scan->Links.insert(Link.SubPath.toLower(), Link);
		Scan->Complete = true;
		m_StartMenuScanFuture = QtConcurrent::run(pool.data(), []() {});
#endif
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

	if (m_bImageFile)
		m_TotalSize = theAPI->GetFileSizeOnDisk(GetBoxImagePath());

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
	if (!GetBool("StripSystemPrivileges", true, true, true)) return true;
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

#ifdef PRODUCT_WINEBOXIE
		// the setup steps of the box's templates
		if (theAPI->IsSetupRunning(m_Name))
			Status.append(tr("Setting up"));
		else if (theAPI->IsSetupIncomplete(m_Name))
			Status.append(tr("Setup incomplete"));
#endif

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
#ifndef _WIN32
	// Linux: in Wineboxie a box is open - a Wine prefix and nothing more - unless it
	// says Isolated=y; in Sandboxie for Linux it is isolated unless it says otherwise
	// (MY_OPEN_BOXES). An isolated one is of one of Sandboxie's types, which
	// here name the level of isolation bubblewrap gives it (see CBubbleAPI).
	if (!GetBool("Isolated", !MY_OPEN_BOXES, true))
		return eOpen;
#endif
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
		if(theHost->IsWFPEnabled())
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
			theHost->CheckResults(QList<SB_STATUS>() << Status);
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
		theHost->CheckResults(QList<SB_STATUS>() << Status, true);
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
