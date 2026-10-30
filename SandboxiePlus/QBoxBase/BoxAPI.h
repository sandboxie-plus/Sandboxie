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
#pragma once

#include "qboxbase_global.h"

// The box's name in a path setting (FileRootPath=...). What Sandboxie writes
// is %SANDBOX%; Wineboxie writes %WINEBOX% and reads both, so that older
// configurations and boxes from Sandboxie keep their folders.
#ifndef PRODUCT_WINEBOXIE
#define BOX_NAME_VAR		"%SANDBOX%"
#else
#define BOX_NAME_VAR		"%WINEBOX%"
#endif
#define BOX_NAME_VAR_RE		"%(SANDBOX|WINEBOX)%"

#include <QThread>
#include <QFileSystemWatcher>
#include <QProcess>
#include <QReadWriteLock>

#include "SbieStatus.h"
#include "SbieTrace.h"

#include "./Sandboxie/SandBox.h"
#include "./Sandboxie/BoxedProcess.h"

//
// CBoxAPI - what every program is written against.
//
// One object of a class derived from this is the program's connection to its
// box system: Sandboxie's driver and service on Windows (CSbieAPI), Wine
// prefixes in Wineboxie (CWineAPI). It owns the boxes and the processes in
// them, reads and writes the ini, and carries out what the box and process
// objects are asked to do - those forward to here.
//
// What means the same everywhere is implemented in this class. What a
// backend has to do itself is virtual and answers "not supported" until the
// backend says otherwise. What only exists with Sandboxie's driver and
// service is not here but in CSbieAPI.
//
// It is a QThread because the Sandboxie backend runs its message loop in it;
// other backends may use it or leave it unstarted.
//

class QBOXBASE_EXPORT CBoxAPI : public QThread
{
	Q_OBJECT
public:
	CBoxAPI(QObject* parent = 0);
	virtual ~CBoxAPI();

	virtual SB_STATUS		Connect(bool takeOver, bool withQueue);
	virtual SB_STATUS		Disconnect();
	virtual bool			IsConnected() const;

	virtual QString			GetVersion();

	virtual SB_STATUS		WatchIni(bool bEnable = true, bool bReLoad = true);

	virtual QString			GetSbiePath() const { return m_SbiePath; }
	virtual QString			GetIniPath() const { return m_IniPath; }

	// Paths as the backend names them, turned into paths a file dialog
	// understands. Sandboxie has NT paths to translate; a backend whose
	// paths are ordinary ones returns them as they are.
	virtual QString			ResolveAbsolutePath(const QString& Path);
	virtual QString			Nt2DosPath(QString NtPath, bool* pOk = NULL) const;
	virtual SB_STATUS		ReloadBoxes(bool bForceUpdate = false);
	static  SB_STATUS		ValidateName(const QString& BoxName);
	virtual QString			MkNewName(QString Name);
	virtual SB_STATUS		CreateBox(const QString& BoxName, bool bReLoad = true);

	virtual SB_STATUS		UpdateProcesses(int iKeep, bool bAllSessions);
	virtual bool			IsProcessListInitialized() const { return true; }

	// m_SandBoxes and m_BoxedProxesses are only modified on the UI thread, under m_BoxesLock;
	// other threads (e.g. the CBoxBorder thread) must only access them through these getters
	virtual QMap<QString, CSandBoxPtr> GetAllBoxes() { QReadLocker Lock(&m_BoxesLock); return m_SandBoxes; }
	virtual QMap<quint32, CBoxedProcessPtr> GetAllProcesses() { QReadLocker Lock(&m_BoxesLock); return m_BoxedProxesses; }

	virtual CSandBoxPtr		GetBoxByProcessId(quint32 ProcessId) const;
	virtual CSandBoxPtr		GetBoxByName(const QString &BoxName) const { QReadLocker Lock(&m_BoxesLock); return m_SandBoxes.value(BoxName.toLower()); }
	virtual CBoxedProcessPtr GetProcessById(quint32 ProcessId) const;

	virtual SB_STATUS		TerminateAll(bool bNoExceptions = false);

	// Where boxes can be put, as values of FileRootPath: the first is where
	// one goes that says nothing, all are offered where a place is chosen.
	virtual QStringList		GetStdBoxLocations() const;
	// What kind of boxes this backend manages; the user interface shows the
	// settings that kind has.
	enum ETarget { eTargetWindows, eTargetWine, eTargetLinux };
	virtual ETarget			GetTarget() const { return eTargetWindows; }

	virtual QString			GetBoxedPath(const QString& BoxName, const QString& Path);
	virtual QString			GetBoxedPath(CSandBox* pBox, const QString& Path, const QString& Snapshot = QString());
	virtual QString			GetRealPath(CSandBox* pBox, const QString& Path);

	//
	// What a box hands on to here, because it depends on how the backend
	// keeps a box on disk: the settings a new box is given, cleaning,
	// snapshots, and the ini file of a box that has its own. CSandBox
	// forwards the function of the same name without "Box". Until a backend
	// implements them, there are no snapshots, cleaning is not supported, and
	// the ini of a box is its section like everybody's.
	//
	virtual void			BoxInitConfig(CSandBox* pBox);
	virtual void	BoxUpdateDetails(CSandBox* pBox);
	virtual void	BoxOpenBox(CSandBox* pBox);
	virtual SB_PROGRESS	BoxCleanBoxFolders(CSandBox* pBox, const QStringList& BoxFolders);
	// what "delete content" removes, and whether there is any of it
	virtual QStringList		BoxGetContentFolders(CSandBox* pBox);
	virtual bool			BoxIsEmpty(CSandBox* pBox);
	virtual bool	BoxIsInitialized(CSandBox* pBox);
	virtual bool	BoxHasSnapshots(CSandBox* pBox);
	virtual QMap<QString, SBoxSnapshot>	BoxGetSnapshots(CSandBox* pBox, QString* pCurrent, QString* pDefault);
	virtual void	BoxSetDefaultSnapshot(CSandBox* pBox, QString Default);
	virtual QString	BoxGetDefaultSnapshot(CSandBox* pBox, QString* pCurrent);
	virtual SB_PROGRESS	BoxTakeSnapshot(CSandBox* pBox, const QString& Name);
	virtual SB_PROGRESS	BoxRemoveSnapshot(CSandBox* pBox, const QString& ID);
	virtual SB_PROGRESS	BoxSelectSnapshot(CSandBox* pBox, const QString& ID);
	virtual SB_STATUS	BoxSetSnapshotInfo(CSandBox* pBox, const QString& ID, const QString& Name, const QString& Description);
	virtual void	BoxCommitIniChanges(CSandBox* pBox);
	virtual SB_STATUS	BoxCommitIniChangesEx(CSandBox* pBox);
	virtual SB_STATUS	BoxSbieIniSet(CSandBox* pBox, const QString& Section, const QString& Setting, const QString& Value, CSbieIni::ESetMode Mode, bool bRefresh);
	virtual QString	BoxSbieIniGetEx(CSandBox* pBox, const QString& Section, const QString& Setting);

	//
	// What the Plus layer of the programs asks the system through the
	// backend.
	//
	// The start menu and desktop shortcuts programs have created in a box.
	virtual QList<SBoxLink>	BoxScanStartMenu(CSandBox* pBox) { return QList<SBoxLink>(); }
	// Copy a folder with everything in it, reporting to pProgress and
	// stopping when it is cancelled.
	virtual SB_STATUS		BoxCopyFolder(const CSbieProgressPtr& pProgress, const QString& SourcePath, const QString& DestinationPath);
	// Run a command line on the host, outside any box, as a box's OnDelete
	// trigger asks for. Null if that is not possible.
	virtual CSbieProgressPtr RunCommand(const QString& Command, bool bHidden) { return CSbieProgressPtr(); }
	// What a file really takes on disk, which for a sparse file is less
	// than its length.
	virtual quint64			GetFileSizeOnDisk(const QString& Path);

	// Config
	virtual SB_STATUS		ReloadConfig(bool ReconfigureDrv = false);
	// Have the backend read the certificate again.
	virtual SB_STATUS		ReloadCert();
	virtual void			CommitIniChanges();
	virtual SB_STATUS		CommitIniChangesEx();
	virtual QString			SbieIniGet(const QString& Section, const QString& Setting, quint32 Index = 0, qint32* ErrCode = NULL, quint32* pType = NULL);
	virtual QString			SbieIniGet2(const QString& Section, const QString& Setting, quint32 Index = 0, bool bWithGlobal = false, bool bNoExpand = true, bool withTemplates = false);
	virtual QString			SbieIniGetEx(const QString& Section, const QString& Setting);
	virtual SB_STATUS		SbieIniSet(const QString& Section, const QString& Setting, const QString& Value, CSbieIni::ESetMode Mode = CSbieIni::eIniUpdate, bool bRefresh = true);
	// For a setting that is kept by the running system and not in the ini
	// file (Sandboxie: in the driver). A backend without such a place writes
	// it like any other.
	virtual SB_STATUS		SbieIniSetDrv(const QString& Section, const QString& Setting, const QString& Value, CSbieIni::ESetMode Mode = CSbieIni::eIniUpdate) { return SbieIniSet(Section, Setting, Value, Mode); }
	virtual bool			IsBox(const QString& BoxName, bool& bIsEnabled);
	virtual QSharedPointer<CSbieIni> GetGlobalSettings() const { return m_pGlobalSection; }
	virtual QSharedPointer<CSbieIni> GetUserSettings() const { return m_pUserSection; }
	virtual QString			GetCurrentUserName() const { return m_UserName; }
	virtual QString			GetCurrentUserSid() const { return m_UserSid; }
	// A password on the configuration. A backend without one is never
	// locked and cannot be.
	virtual bool			IsConfigLocked();
	virtual SB_STATUS		UnlockConfig(const QString& Password);
	virtual SB_STATUS		LockConfig(const QString& NewPassword);
	virtual void			ClearPassword();

	//virtual bool			SvcTest();

	// The certificate state and the like. Sandboxie asks its driver; a backend
	// without one answers itself.
	virtual bool			GetDriverInfo(quint32 InfoClass, void* pBuffer, size_t Size);
	enum EFeatureFlags
	{
		eSbieFeatureWFP			= 0x00000001,
		eSbieFeatureObCB		= 0x00000002,
		eSbieFeaturePMod		= 0x00000004,
		eSbieFeatureAppC		= 0x00000008,
		eSbieFeatureSbiL		= 0x00000010,

		eSbieFeatureARM64		= 0x40000000,
		eSbieFeatureCert		= 0x80000000
	};

	virtual quint32			GetFeatureFlags();
	virtual QString			GetFeatureStr();
	virtual bool			HasProcesses(const QString& BoxName);

	// Forced Processes
	// Forced programs, where a backend can force any.
	virtual SB_STATUS		DisableForceProcess(bool Set, int Seconds = 0);
	virtual bool			AreForceProcessDisabled();
	// Boxes kept in an image file or a ram disk.
	virtual SB_STATUS		ImBoxCreate(CSandBox* pBox, quint64 uSizeKb, const QString& Password = QString());
	virtual SB_STATUS		ImBoxMount(CSandBox* pBox, const QString& Password = QString(), int iProtect = 0, bool bAutoUnmount = false);
	virtual SB_STATUS		ImBoxUnmount(CSandBox* pBox);

	typedef QMultiMap<QString, QString> TDesktopMap;
	// A desktop of its own for a box, where the backend has such a thing.
	virtual SB_STATUS		SwitchToDesktop(const QString& Desktop);
	virtual SB_STATUS		EnableMonitor(bool Enable);
	virtual bool			IsMonitoring();

	virtual const QVector<CTraceEntryPtr>& GetTrace();
	virtual int				GetTraceCount() const { return m_TraceList.count(); }
	virtual void			ClearTrace() { m_TraceList.clear(); QMutexLocker Lock(&m_TraceMutex); m_TraceCache.clear(); }

	// Other
	virtual quint64			QueryProcessInfo(quint32 ProcessId, quint32 InfoClass = 0);
	// What a process uses: memory in bytes (resident, and the part it does
	// not share), processor time in 100 ns units. False if the backend does
	// not tell; the program then asks the system itself, where it can.
	virtual bool			GetProcessResources(quint32 ProcessId, quint64* pWorkingSet, quint64* pPrivateBytes, quint64* pKernelTime, quint64* pUserTime) { return false; }

	// What CBoxedProcess asks the system through the backend: to keep hold of
	// a process, null if that is not possible, and the names of addresses in it.
	virtual QSharedPointer<CBoxedProcessHandle> OpenProcessHandle(quint32 ProcessId) { return QSharedPointer<CBoxedProcessHandle>(); }
	virtual void			ResolveSymbolAsync(quint32 ProcessId, quint64 Address, QObject* receiver, const char* member) {}

	// Which box a process is in, asked of the backend and not of the list
	// kept here.
	//
	// Three outcomes, deliberately not two: a process that is in no box is
	// something else than a failed query. A caller gating access must refuse on
	// anything that is not eNotBoxed, so that a broken query fails closed
	// instead of reading as "not sandboxed".
	enum EBoxedState
	{
		eBoxedUnknown = 0,	// the query itself failed - refuse, do not interpret
		eNotBoxed,			// there is no live sandboxed process with this PID
		eBoxed,				// sandboxed; pBoxName receives the box name
	};
	virtual EBoxedState		QueryProcessBox(quint32 ProcessId, QString* pBoxName = NULL, quint32* pSessionId = NULL) const;
	// The text of one of the backend's numbered messages.
	virtual QString			GetSbieMsgStr(quint32 code, quint32 Lang = 1033);
	enum EStartFlags
	{
		eStartDefault = 0,
		eStartElevated = 1,
		eStartFCP = 2,
		eStartIgnoreBreakout = 4
	};

	virtual SB_RESULT(quint32) RunStart(const QString& BoxName, const QString& Command, EStartFlags Flags = eStartDefault, const QString& WorkingDir = QString(), QProcess* pProcess = NULL);
	// The login session this program runs in, to tell the processes of
	// other sessions apart. A backend that knows only one answers 0.
	virtual quint32			GetSessionID() const;

	// The program that starts other programs in a box, if the backend has
	// one as a file (Sandboxie: Start.exe).
	virtual QString			GetStartPath() const;
	// Small values the backend keeps where a program cannot simply edit
	// them (Sandboxie: under the service's key).
	virtual SB_STATUS		SetSecureParam(const QString& Name, const void* data, size_t size);
	virtual SB_STATUS		GetSecureParam(const QString& Name, void* data, size_t size, quint32* size_out = NULL, bool bVerify = false);
	// Store a data file where the backend keeps its own (the certificate).
	virtual SB_STATUS		SetDatFile(const QString& FileName, const QByteArray& Data);
	enum ESbieQueuedRequests
	{
		ePrintSpooler = -1,
		eInvalidQueuedRequests = 0,
		eFileMigration = 1,
		eInetBlockade = 2,
	};

	struct SWndInfo {
		QString Title;
		QList<quint32> hWnds;
	};

	virtual void			UpdateWindowMap();

	virtual QString			GetProcessTitle(quint32 pid) { return m_WindowMap.value(pid).Title; }
	virtual QList<quint32>	GetProcessWindows(quint32 pid) { return m_WindowMap.value(pid).hWnds; }
	virtual QMap<quint32, SWndInfo> GetWindowMap() const { return m_WindowMap; }

public slots:
signals:
	void					StatusChanged();
	void					ConfigReloaded();
	//void					LogMessage(const QString& Message, bool bNotify = true);
	void					LogSbieMessage(quint32 MsgCode, const QStringList& MsgData, quint32 ProcessId);
	void					ProcessBoxed(quint32 ProcessId, const QString& Path, const QString& Box, quint32 ParentId, const QString& CmdLine);
	void					FileToRecover(const QString& BoxName, const QString& FilePath, const QString& BoxPath, quint32 ProcessId);

	void					BoxAdded(const CSandBoxPtr& pBox);
	void					BoxOpened(const CSandBoxPtr& pBox);
	void					BoxClosed(const CSandBoxPtr& pBox);
	void					BoxRemoved(const CSandBoxPtr& pBox);

	void					NotAuthorized(bool bLoginRequired, bool &bRetry);
	void					QueuedRequest(quint32 ClientPid, quint32 ClientTid, quint32 RequestId, const QVariantMap& Data);

protected slots:
	virtual void			OnIniChanged(const QString &path);
	virtual void			OnReloadConfig();
	virtual CBoxedProcessPtr OnProcessBoxed(quint32 ProcessId, const QString& Path, const QString& Box, quint32 ParentId, const QString& CmdLine);

protected:
	friend class CSandBox;
	friend class CBoxedProcess;

	virtual CSandBox*		NewSandBox(const QString& BoxName, class CBoxAPI* pAPI);
	virtual CBoxedProcess*	NewBoxedProcess(quint32 ProcessId, class CSandBox* pBox);

	virtual QString			GetIniPath(bool* IsHome) const;
	virtual SB_STATUS		TerminateAll(const QString& BoxName);
	virtual SB_STATUS		Terminate(quint32 ProcessId);

	virtual SB_STATUS		SetSuspendedAll(const QString& BoxName, bool bSuspended);
	virtual SB_STATUS		SetSuspended(quint32 ProcessId, bool bSuspended);

	virtual SB_STATUS		RunSandboxed(const QString& BoxName, const QString& Command, QString WrkDir = QString(), quint32 Flags = 0);

	virtual SB_STATUS		UpdateBoxPaths(CSandBox* pSandBox);
	virtual SB_STATUS		UpdateProcessInfo(const CBoxedProcessPtr& pProcess);

	virtual SB_STATUS		GetProcessInfo(quint32 ProcessId, quint32* pParentId = NULL, quint32* pInfo = NULL, bool* pSuspended = NULL, QString* pImagePath = NULL, QString* pCommandLine = NULL, QString* pWorkingDir = NULL);

	virtual void			run();

	QMap<QString, CSandBoxPtr> m_SandBoxes;
	QMap<quint32, CBoxedProcessPtr> m_BoxedProxesses;
	mutable QReadWriteLock	m_BoxesLock; // guards modifications of m_SandBoxes and m_BoxedProxesses

	QMap<quint32, SWndInfo> m_WindowMap;

	mutable QMutex			m_TraceMutex;
	QVector<CTraceEntryPtr>	m_TraceCache;
	QVector<CTraceEntryPtr>	m_TraceList;

	QString					m_SbiePath;
	QString					m_IniPath;
	QFileSystemWatcher		m_IniWatcher;
	bool					m_IniReLoad;
	bool					m_bReloadPending;
	bool					m_bBoxesDirty;

	bool					m_bWithQueue;
	bool					m_bTerminate;

	QSharedPointer<CSbieIni>m_pGlobalSection;
	QSharedPointer<CSbieIni>m_pUserSection;
	QString					m_UserName;
	QString					m_UserSid;

	QString					m_ProgramDataDir;
	QString					m_PublicDir;
	QString					m_UserDir;
};
