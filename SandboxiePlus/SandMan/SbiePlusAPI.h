#pragma once

#include "BoxBackend.h"
#include <QColor>
#include <atomic>
#include "BoxJob.h"
#include <QThreadPool>
#include <QFuture>

struct SStartMenuScan;

// The per-box list of diagnostic events. The feature that acts on it -
// the diagnostic monitor, the prompt it raises and the report it offers -
// is not finished and is not in the public tree, so everything that reads
// the list is compiled only where this is defined. Comment it out to build
// SandMan the way the public/Next tree ships it.
#define SBIE_HAS_DIAG_EVENTS 1

class CSandBoxPlus;

enum ESbieExMsgCodes
{
	SBX_FirstError = SB_LastError,
	SBX_7zNotReady,
	SBX_7zCreateFailed,
	SBX_7zOpenFailed,
	SBX_7zExtractFailed,
	SBX_FailedCopyDir,
	SBX_NotBoxArchive
};

class CSbiePlusAPI : public CBackendAPI
{
	Q_OBJECT
public:
	CSbiePlusAPI(QObject* parent);
	virtual ~CSbiePlusAPI();

	SB_STATUS				Connect(bool takeOver, bool withQueue) override;
	SB_STATUS				Disconnect() override;
	void					StopStartMenuScans();

	virtual bool			IsRunningAsAdmin();

	virtual bool			IsBusy() const { return m_JobCount > 0; }
	QString					MkNewGuidName();
	static bool				IsGuidBoxName(const QString& Name);

	virtual void			StopMonitor();

	virtual SB_RESULT(quint32) RunStart(const QString& BoxName, const QString& Command, EStartFlags Flags = eStartDefault, const QString& WorkingDir = QString(), QProcess* pProcess = NULL);
	virtual bool			IsStarting(qint64 pid) const { return m_PendingStarts.contains(pid); }

	virtual void			FillTraceLog(int count = 1000000) {
		QStringList LogData("Test this is a test");
		int div1 = count / 10;
		int div2 = count / 100;
		for (int i = 0; i < count; i++) {
			m_TraceList.append(CTraceEntryPtr(new CTraceEntry(0, 0x1234 | (i/div1), 0x5678 | (i/div2), 0x0000000C, LogData)));
		}
	}

#ifdef _WIN32
	// Sandboxie's answers to what the shared code asks of the API object,
	// in SbiePlusAPI_win.cpp.
	virtual SB_STATUS		BoxCopyFolder(const CSbieProgressPtr& pProgress, const QString& SourcePath, const QString& DestinationPath);
	virtual quint64			GetFileSizeOnDisk(const QString& Path);
	virtual CSbieProgressPtr RunCommand(const QString& Command, bool bHidden);
#endif

private slots:
	virtual void			OnStartFinished();
	virtual void			SbieIniSetSection(const QString& Section, const QString& Value) { SbieIniSet(Section, "", Value); }

signals:
	void					BoxCleaned(CSandBoxPlus* pBoxEx);

protected:
	friend class CSandBoxPlus;
	friend class CNewBoxWizard;

	virtual CSandBox*		NewSandBox(const QString& BoxName, class CBoxAPI* pAPI) override;
	virtual CBoxedProcess*	NewBoxedProcess(quint32 ProcessId, class CSandBox* pBox) override;

	virtual SB_STATUS		UpdateBoxPaths(CSandBox* pSandBox) { return CBackendAPI::UpdateBoxPaths(pSandBox); }

	virtual CBoxedProcessPtr OnProcessBoxed(quint32 ProcessId, const QString& Path, const QString& Box, quint32 ParentId, const QString& CmdLine);

	int						m_JobCount;

	friend class CSandBoxPlus;
	class CBoxMonitor*		m_BoxMonitor;

	QScopedPointer<QThreadPool> m_StartMenuPool;
	bool						m_StartMenuStopping = true;
	QSet<qint64>			m_PendingStarts;
};

///////////////////////////////////////////////////////////////////////////////
// CSandBoxPlus
//

class CSandBoxPlus : public CSandBox
{
	Q_OBJECT
public:
	CSandBoxPlus(const QString& BoxName, class CBoxAPI* pAPI);
	virtual ~CSandBoxPlus();

	enum EDisplayNameContext
	{
		eDisplayNormal,
		eDisplayCompact
	};

	virtual QString			GetDisplayName(EDisplayNameContext Context = eDisplayNormal) const;
	static QString			FormatDisplayName(const QString& BoxName, const QString& BoxAlias, int DisplayMode, EDisplayNameContext Context = eDisplayNormal);
	virtual QString			GetBoxToolTip() const;

	SB_PROGRESS				CopyBox(const QString& DestDir);

	virtual void			UpdateDetails();

	virtual void			ScanStartMenu();
	quint64					RequestStartMenuRefresh();

	virtual void			SetBoxPaths(const QString& FilePath, const QString& RegPath, const QString& IpcPath);

	virtual void			OpenBox();
	virtual void			CloseBox();

	virtual SB_PROGRESS		CleanBox()							{ BeginModifyingBox(); SB_PROGRESS Status = CSandBox::CleanBox(); ConnectEndSlot(Status); return Status; }
	virtual SB_STATUS		RenameBox(const QString& NewName);
	virtual SB_STATUS		RemoveBox();
	virtual SB_PROGRESS		TakeSnapshot(const QString& Name)	{ BeginModifyingBox(); SB_PROGRESS Status = CSandBox::TakeSnapshot(Name); ConnectEndSlot(Status); return Status; }
	virtual SB_PROGRESS		RemoveSnapshot(const QString& ID)	{ BeginModifyingBox(); SB_PROGRESS Status = CSandBox::RemoveSnapshot(ID); ConnectEndSlot(Status); return Status; }
	virtual SB_PROGRESS		SelectSnapshot(const QString& ID)	{ BeginModifyingBox(); SB_PROGRESS Status = CSandBox::SelectSnapshot(ID); ConnectEndSlot(Status); return Status; }

#ifdef _WIN32
	virtual SB_STATUS		ImBoxMount(const QString& Password = QString(), int iProtect = 0, bool bAutoUnmount = false) { BeginModifyingBox(); SB_STATUS Status = CSandBox::ImBoxMount(Password, iProtect, bAutoUnmount); ConnectEndSlot(Status); return Status; }
	virtual SB_STATUS		ImBoxUnmount()						{ BeginModifyingBox(); SB_STATUS Status = CSandBox::ImBoxUnmount(); if(!Status.IsError()) m_Mount.clear(); ConnectEndSlot(Status); return Status; }
#endif

	virtual bool			IsEmpty() const;

	virtual QString			GetStatusStr() const;

	virtual QString			GetBoxImagePath() const				{ return m_FilePath + ".box"; }

	virtual void			SetINetBlock(bool bEnable);
	virtual bool			IsINetBlocked() const				{ return m_bINetBlocked; }

	virtual void			SetAllowShares(bool bEnable);
	virtual bool			HasSharesAccess() const				{ return m_bSharesAllowed; }

	virtual void			SetDropRights(bool bEnable);
	virtual bool			IsDropRights() const				{ return m_bDropRights; }

	virtual bool			UseRamDisk() const					{ return m_bRamDisk; }
	virtual bool			UseImageFile() const				{ return m_bImageFile; }

	virtual bool			IsUnsecureDebugging() const			{ return m_iUnsecureDebugging != 0; }

	virtual void			BlockProgram(const QString& ProgName);
	virtual void			SetInternetAccess(const QString& ProgName, bool bSet);
	virtual bool			HasInternetAccess(const QString& ProgName);
	virtual void			SetForcedProgram(const QString& ProgName, bool bSet);
	virtual bool			IsForcedProgram(const QString& ProgName);
	virtual void			SetLingeringProgram(const QString& ProgName, bool bSet);
	virtual int				IsLingeringProgram(const QString& ProgName);
	virtual void			SetLeaderProgram(const QString& ProgName, bool bSet);
	virtual int				IsLeaderProgram(const QString& ProgName);

	virtual bool			IsEmptyCached() const { return m_IsEmpty; }

	virtual void			UpdateSize(bool bReset = true);
	virtual quint64			GetSize() const						{ if(m_TotalSize == -1) return 0; return m_TotalSize; }
	virtual void			SetSize(quint64 Size);				//{ m_TotalSize = Size; }
	virtual bool			IsSizePending() const;

	virtual bool			IsRecoverySuspended() const			{ return m_SuspendRecovery; }
	virtual void			SetSuspendRecovery(bool bSet = true) { m_SuspendRecovery = bSet; }

	virtual QString			MakeBoxCommand(const QString& FileName);
	virtual QString			GetCommandFile(const QString& Command, QString* Arguments = NULL);
	virtual QString			GetFullCommand(const QString& Command);

	const QSet<QString>&	GetRecentPrograms()					{ return m_RecentPrograms; }

	enum EBoxTypes
	{
		eHardenedPlus,
		eHardened,
		eDefaultPlus,
		eDefault,
		eAppBoxPlus,
		eAppBox,

		eInsecure,
		eOpen,

		ePrivatePlus,
		ePrivate,

		eUnknown
	};

	EBoxTypes				GetType() const { return m_BoxType; }
	bool					IsAutoDelete() const { return m_BoxDel; }
	bool					IsForceDisabled() const { return m_NoForce; }
	QRgb					GetColor() const { return m_BoxColor; }
	
	class COptionsWindow*	m_pOptionsWnd;
	class CRecoveryWindow*	m_pRecoveryWnd;

	bool					IsBoxBusy(bool IncludeSizeScan = true) const { return (IncludeSizeScan && IsSizePending()) || !m_JobQueue.isEmpty(); }
	SB_STATUS				DeleteContentAsync(bool DeleteSnapshots = true, bool UseCurrentSnapshot = false);

	typedef SBoxLink SLink;

	QList<SLink>			GetStartMenu() const { return m_StartMenu.values(); }
	bool					IsStartMenuReady() const { return m_StartMenuReady; }

#ifdef SBIE_HAS_DIAG_EVENTS
	struct SDiagEvent
	{
		QString ProcessName;
		quint32 EventId;
		QStringList EventData;
	};

	void					AddDiagEvent(const CBoxedProcessPtr& pProcess, quint32 EventId, const QStringList& Data) {
								m_DiagEvents.append(SDiagEvent{pProcess ? pProcess->GetProcessName() : QString(), EventId, Data}); }
	bool					HasDiagEvents()		{ return !m_DiagEvents.isEmpty(); }
	QList<SDiagEvent>		GetDiagEvents()		{ return m_DiagEvents; }
	void					ClearDiagEvents()	{ m_DiagEvents.clear(); }
#endif

signals:
	void					AboutToBeModified();
	void					StartMenuChanged();
	void					StartMenuScanFinished(quint64 Request, bool Success);

public slots:
	void					OnAsyncFinished();
	void					OnAsyncMessage(const QString& Text);
	void					OnAsyncProgress(int Progress);
	void					OnCancelAsync();

protected slots:
	virtual	void			BeginModifyingBox();
	virtual	void			EndModifyingBox();

protected:
	friend class CSbiePlusAPI;

#ifdef _WIN32
	struct SFoundLink {
		QString Snapshot;
		QString LinkPath;
		QString RealPath;
		QString SubPath;
	};
#endif

	virtual void			ConnectEndSlot(const SB_PROGRESS& Status);

	virtual bool			CheckUnsecureConfig() const;
	EBoxTypes				GetTypeImpl() const;

	virtual bool			TestProgramGroup(const QString& Group, const QString& ProgName);
	virtual void			EditProgramGroup(const QString& Group, const QString& ProgName, bool bSet);

	void					AddJobToQueue(CBoxJob* pJob);
	void					StartNextJob();

	static void				CopyBoxAsync(const CSbieProgressPtr& pProgress, const QString& SrcDir, const QString& DestDir);

	QList<QSharedPointer<CBoxJob>> m_JobQueue;

	bool					m_bINetBlocked;
	bool					m_bINetExceptions;
	bool					m_bSharesAllowed;
	bool					m_bDropRights;

	bool					m_bRamDisk;
	bool					m_bImageFile;

	bool					m_bSecurityEnhanced;
	bool					m_bPrivacyEnhanced;
	bool					m_bApplicationCompartment;
	int						m_iUnsecureDebugging;
	bool					m_bEncryptedAndConfidential;
	bool					m_bRootAccessOpen;

	quint64					m_TotalSize;

	bool					m_SuspendRecovery;
	bool					m_IsEmpty;
	QString					m_StatusStr;

	QSet<QString>			m_RecentPrograms;

	QMap<QString, SLink>	m_StartMenu;
#ifdef _WIN32
	static void				ScanStartMenuWorker(const QSharedPointer<SStartMenuScan>& Scan);
	static bool				IsFileDeleted(const QString& RealPath, const QString& Snapshot, const QStringList& SnapshotList, const QMap<QString, QList<QString>>& DeletedPaths);
#endif
	void					CancelStartMenuScan(bool Wait);
	QSharedPointer<SStartMenuScan> m_StartMenuScan;
	QFuture<void>			m_StartMenuScanFuture;
	quint64					m_StartMenuGeneration = 0;
	quint64					m_StartMenuRefreshRequest = 0;
	int						m_StartMenuModificationCount = 0;
	bool						m_StartMenuScanPending = false;
	bool						m_StartMenuScanScheduled = false;
	bool						m_StartMenuReady = false;

	EBoxTypes				m_BoxType;
	bool					m_BoxDel;
	bool					m_NoForce;
	QRgb					m_BoxColor;
	QString					m_BoxAlias;
	int						m_BoxAliasDisplayMode;

#ifdef SBIE_HAS_DIAG_EVENTS
	QList<SDiagEvent>		m_DiagEvents;
#endif
};

// One scan of a box's start menu, shared by the box and the thread doing it.
struct SStartMenuScan
{
	std::atomic_bool Cancelled{false};
	quint64 Generation = 0;
	quint64 Request = 0;
#ifdef _WIN32
	CSbieAPI::SBoxPathContext Paths;
#endif
	QMap<QString, CSandBoxPlus::SLink> Links;
	bool Complete = false;
};

#ifdef _WIN32
///////////////////////////////////////////////////////////////////////////////
// CSbieTemplatesEx
//

class CSbieTemplatesEx : public CSbieTemplates
{
	Q_OBJECT
public:
	CSbieTemplatesEx(class CSbieAPI* pAPI, QObject* paretn = 0) 
		:CSbieTemplates(pAPI, paretn) {}

	virtual void Reset();

	QList<QVariantMap> GetUpdates();

	bool CheckUpdates(const QString& Value);

protected:
	void    CollectUpdates();

	QList<QVariantMap> m_Updates;
};
#endif
