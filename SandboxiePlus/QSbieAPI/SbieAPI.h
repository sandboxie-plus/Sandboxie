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

#include <QThread>
#include <QFileSystemWatcher>

#include "qsbieapi_global.h"

// The box, the process, the ini section and the interface this class implements
#include "../QBoxBase/BoxAPI.h"

//
// CSbieAPI - Sandboxie's driver and service behind CBoxAPI.
//
// What is the same for every backend - the lists of boxes and processes, the
// signals, the enums - is inherited from CBoxAPI.
//

class QSBIEAPI_EXPORT CSbieAPI : public CBoxAPI
{
	Q_OBJECT
protected:
	struct SDrive
	{
		QString Letter;
		QString NtPath;
		enum EType
		{
			EVolume = 0,
			EShare
		} Type;
		QString Aux;
		bool operator==(const SDrive& Other) const {
			return Letter == Other.Letter && NtPath == Other.NtPath && Type == Other.Type && Aux == Other.Aux;
		}
	};

public:
	CSbieAPI(QObject* parent = 0);
	virtual ~CSbieAPI();

	static bool				IsSbieCtrlRunning();
	static bool				TerminateSbieCtrl();

	virtual SB_STATUS		Connect(bool takeOver, bool withQueue) override;
	virtual SB_STATUS		Disconnect() override;
	virtual bool			IsConnected() const override;
	static  bool			IsWow64();

	virtual QString			GetVersion() override;

	virtual SB_STATUS		TakeOver();

	virtual QString			ResolveAbsolutePath(const QString& Path) override;

	virtual void			UpdateDriveLetters();
	virtual QString			Nt2DosPath(QString NtPath, bool* pOk = NULL) const override;
	static quint32			GetVolumeSN(const wchar_t* path, std::wstring* pLabel = NULL);

	virtual SB_STATUS		UpdateProcesses(int iKeep, bool bAllSessions) override;
	virtual bool			IsProcessListInitialized() const override;

	using CBoxAPI::TerminateAll;
	using CBoxAPI::GetIniPath;

	virtual SB_STATUS		SetProcessExemption(quint32 process_id, quint32 action_id, bool NewState);
	virtual bool			GetProcessExemption(quint32 process_id, quint32 action_id);

	// Value-only path inputs for workers; capture on the box/API owning thread.
	struct SBoxPathContext
	{

		QMap<QString, SDrive> Drives;
		QString FileRoot, UserDir, ProgramDataDir, PublicDir;
		bool SeparateUserFolders = true;
		bool UseVolumeSerialNumbers = false;
		bool operator==(const SBoxPathContext& Other) const {
			return FileRoot == Other.FileRoot && UserDir == Other.UserDir
				&& ProgramDataDir == Other.ProgramDataDir && PublicDir == Other.PublicDir
				&& SeparateUserFolders == Other.SeparateUserFolders
				&& UseVolumeSerialNumbers == Other.UseVolumeSerialNumbers && Drives == Other.Drives;
		}

	};
	SBoxPathContext			GetBoxPathContext(CSandBox* pBox) const;
	static QString			Nt2DosPath(const SBoxPathContext& Context, QString NtPath, bool* pOk = NULL);
	static QString			GetBoxedPath(const SBoxPathContext& Context, const QString& Path, const QString& Snapshot = QString());
	static QString			GetRealPath(const SBoxPathContext& Context, const QString& Path);

	using CBoxAPI::GetBoxedPath;
	virtual QString			GetBoxedPath(CSandBox* pBox, const QString& Path, const QString& Snapshot = QString()) override;
	virtual QString			GetRealPath(CSandBox* pBox, const QString& Path) override;

	// What a box hands on to its API object, in Sandboxie/SandBox.cpp
	virtual void			BoxInitConfig(CSandBox* pBox) override;
	virtual void			BoxUpdateDetails(CSandBox* pBox) override;
	virtual void			BoxOpenBox(CSandBox* pBox) override;
	virtual SB_PROGRESS		BoxCleanBoxFolders(CSandBox* pBox, const QStringList& BoxFolders) override;
	virtual bool			BoxIsInitialized(CSandBox* pBox) override;
	virtual bool			BoxHasSnapshots(CSandBox* pBox) override;
	virtual QMap<QString, SBoxSnapshot> BoxGetSnapshots(CSandBox* pBox, QString* pCurrent, QString* pDefault) override;
	// The same by path, for workers which must not touch the box
	static QMap<QString, SBoxSnapshot> GetSnapshots(const QString& FileRoot, QString* pCurrent, QString* pDefault = NULL);
	virtual void			BoxSetDefaultSnapshot(CSandBox* pBox, QString Default) override;
	virtual QString			BoxGetDefaultSnapshot(CSandBox* pBox, QString* pCurrent) override;
	virtual SB_PROGRESS		BoxTakeSnapshot(CSandBox* pBox, const QString& Name) override;
	virtual SB_PROGRESS		BoxRemoveSnapshot(CSandBox* pBox, const QString& ID) override;
	virtual SB_PROGRESS		BoxSelectSnapshot(CSandBox* pBox, const QString& ID) override;
	virtual SB_STATUS		BoxSetSnapshotInfo(CSandBox* pBox, const QString& ID, const QString& Name, const QString& Description) override;
	virtual void			BoxCommitIniChanges(CSandBox* pBox) override;
	virtual SB_STATUS	BoxCommitIniChangesEx(CSandBox* pBox) override;
	virtual SB_STATUS		BoxSbieIniSet(CSandBox* pBox, const QString& Section, const QString& Setting, const QString& Value, CSbieIni::ESetMode Mode, bool bRefresh) override;
	virtual QString			BoxSbieIniGetEx(CSandBox* pBox, const QString& Section, const QString& Setting) override;

	virtual QSharedPointer<CBoxedProcessHandle> OpenProcessHandle(quint32 ProcessId) override;
	virtual void			ResolveSymbolAsync(quint32 ProcessId, quint64 Address, QObject* receiver, const char* member) override;

	// Config
	virtual SB_STATUS		ReloadConfig(bool ReconfigureDrv = false) override;
	virtual SB_STATUS		ReloadCert() override;
	virtual QString			SbieIniGet(const QString& Section, const QString& Setting, quint32 Index = 0, qint32* ErrCode = NULL, quint32* pType = NULL) override;
	virtual QString			SbieIniGetEx(const QString& Section, const QString& Setting) override;
	virtual SB_STATUS		SbieIniSet(const QString& Section, const QString& Setting, const QString& Value, CSbieIni::ESetMode Mode = CSbieIni::eIniUpdate, bool bRefresh = true) override;
	virtual SB_STATUS		SbieIniSetDrv(const QString& Section, const QString& Setting, const QString& Value, CSbieIni::ESetMode Mode = CSbieIni::eIniUpdate) override;
	virtual bool			IsBox(const QString& BoxName, bool& bIsEnabled) override;
	virtual bool			IsConfigLocked() override;
	virtual SB_STATUS		UnlockConfig(const QString& Password) override;
	virtual SB_STATUS		LockConfig(const QString& NewPassword) override;
	virtual void			ClearPassword() override;

	virtual SB_RESULT(QByteArray) RC4Crypt(const QByteArray& Data);

	//virtual bool			SvcTest();

	virtual bool			GetDriverInfo(quint32 InfoClass, void* pBuffer, size_t Size) override;

	virtual quint32			GetFeatureFlags() override;
	virtual QString			GetFeatureStr() override;
	virtual int				IsDyndataActive();

	virtual bool			HasProcesses(const QString& BoxName) override;

	// Forced Processes
	virtual SB_STATUS		DisableForceProcess(bool Set, int Seconds = 0) override;
	virtual bool			AreForceProcessDisabled() override;

	// Mount Manager
	virtual SB_STATUS		ImBoxCreate(CSandBox* pBox, quint64 uSizeKb, const QString& Password = QString()) override;
	virtual SB_STATUS		ImBoxMount(CSandBox* pBox, const QString& Password = QString(), int iProtect = 0, bool bAutoUnmount = false) override;
	virtual SB_STATUS		ImBoxUnmount(CSandBox* pBox) override;
	virtual SB_RESULT(QStringList) ImBoxEnum();
	virtual SB_RESULT(QVariantMap) ImBoxQuery(const QString& Root = QString());
	//virtual SB_STATUS		ImBoxUpdate(  // todo
	virtual SB_STATUS		ExecImDisk(const QString& ImageFile, const QString& Password, const QString& Command, bool bWrite, QByteArray* pBuffer, quint16 uId);

	// Desktop Manager
	virtual SB_RESULT(TDesktopMap) EnumBoxDesktops();
	virtual SB_STATUS		SwitchToDesktop(const QString& Desktop) override;
	static QString			GetCurrentDesktopName();
	static bool				IsCurrentDesktopActive();
	static QString			GetNameFromDesktopName(const QString& Desktop);

	// Monitor
	virtual SB_STATUS		EnableMonitor(bool Enable) override;
	virtual bool			IsMonitoring() override;

	virtual const QVector<CTraceEntryPtr>& GetTrace() override;

	// Other
	virtual quint64			QueryProcessInfo(quint32 ProcessId, quint32 InfoClass = 0) override;

	// Driver-authoritative box membership for an arbitrary PID - no cache.
	//
	// Three outcomes, deliberately not two: the driver answers STATUS_INVALID_CID
	// for a PID it has no live sandboxed process for, which is indistinguishable
	// from a failed query unless they are reported separately. A caller gating
	// access must refuse on anything that is not eNotBoxed, so that a broken
	// query fails closed instead of reading as "not sandboxed".
	virtual EBoxedState		QueryProcessBox(quint32 ProcessId, QString* pBoxName = NULL, quint32* pSessionId = NULL) const override;

	virtual QString			GetSbieMsgStr(quint32 code, quint32 Lang = 1033) override;

	virtual SB_RESULT(quint32) RunStart(const QString& BoxName, const QString& Command, EStartFlags Flags = eStartDefault, const QString& WorkingDir = QString(), QProcess* pProcess = NULL) override;
	virtual QString			GetStartPath() const override;

	virtual quint32			GetSessionID() const override;

	virtual SB_STATUS		SetSecureParam(const QString& Name, const void* data, size_t size) override;
	virtual SB_STATUS		GetSecureParam(const QString& Name, void* data, size_t size, quint32* size_out = NULL, bool bVerify = false) override;

	virtual bool			TestSignature(const QByteArray& Data, const QByteArray& Signature);

	virtual SB_STATUS		SetDatFile(const QString& FileName, const QByteArray& Data) override;
	//virtual SB_RESULT(QByteArray) GetDatFile(const QString& FileName);

	void					LoadEventLog();

	virtual SB_RESULT(int)	RunUpdateUtility(const QStringList& Params, quint32 Elevate = 0, bool Wait = false);

	virtual void			UpdateWindowMap() override;

public slots:
	virtual void			SendQueueRpl(quint32 RequestId, const QVariantMap& Result);

#ifdef SANDBOXIE_DESKTOP
	// flags: bit0 = compress (GUI_PRINT_FLAG_COMPRESS), bit1 = shared memory (GUI_PRINT_FLAG_SHAREDMEM)
	virtual QByteArray		PrintDesktop(const QString& BoxName, quint32 width = -1, quint32 height = -1, quint32 flags = 0x2);
	virtual QByteArray		PrintWindowById(const QString& BoxName, quint64 hwnd, quint32 flags = 0x2, quint32 bgColor = 0);
	virtual bool			WindowCommand(const QString& BoxName, quint64 hwnd, quint32 flags, qint32 x = 0, qint32 y = 0, qint32 w = 0, qint32 h = 0);
	virtual bool			DesktopAction(const QString& BoxName, quint32 msg, quint64 wParam, quint64 lParam);
#endif

protected slots:
	virtual void			OnReloadConfig() override;
	virtual CBoxedProcessPtr OnProcessBoxed(quint32 ProcessId, const QString& Path, const QString& Box, quint32 ParentId, const QString& CmdLine) override;

protected:
	virtual SB_STATUS		ReloadConf(quint32 flags, quint32 SessionId = -1);

	virtual QString			GetSbieHome() const;
	virtual QString			GetIniPath(bool* IsHome) const override;
	virtual QString			GetUserSection(QString* pUserName = NULL, bool* pIsAdmin = NULL) const;

	virtual bool			GetQueueReq();
	virtual bool			GetLog();
	virtual bool			GetMonitor();

	virtual SB_STATUS		TerminateAll(const QString& BoxName) override;
	virtual SB_STATUS		Terminate(quint32 ProcessId) override;

	virtual SB_STATUS		SetSuspendedAll(const QString& BoxName, bool bSuspended) override;
	virtual SB_STATUS		SetSuspended(quint32 ProcessId, bool bSuspended) override;

	virtual SB_STATUS		RunSandboxed(const QString& BoxName, const QString& Command, QString WrkDir = QString(), quint32 Flags = 0) override;

	virtual SB_STATUS		UpdateBoxPaths(CSandBox* pSandBox) override;
	virtual SB_STATUS		UpdateProcessInfo(const CBoxedProcessPtr& pProcess) override;

	virtual SB_STATUS		GetProcessInfo(quint32 ProcessId, quint32* pParentId = NULL, quint32* pInfo = NULL, bool* pSuspended = NULL, QString* pImagePath = NULL, QString* pCommandLine = NULL, QString* pWorkingDir = NULL) override;

	virtual void			GetUserPaths();

	virtual QString			GetDeviceMap();
	virtual QByteArray		MakeEnvironment(bool AddDeviceMap);

	virtual SB_STATUS		StartQueue(const wchar_t* QueueName) const;
	virtual SB_STATUS		SendQueueReq(const wchar_t* QueueName, void* DataPtr, quint32 DataLen, quint32* pRequestId, void** pEventHandle) const;
	virtual SB_STATUS		GetQueueRpl(const wchar_t* QueueName, quint32 RequestId, void** pDataPtr, quint32* pDataLen) const;

	virtual void			run() override;

	mutable QReadWriteLock	m_DriveLettersMutex;
	QMap<QString, SDrive>	m_DriveLetters;

public:
	
	struct SScopedVoid {
		~SScopedVoid()					{ if (ptr) free(ptr); }

		inline void Assign(void* p, size_t s) { Q_ASSERT(!ptr); ptr = p; size = s; }

		inline size_t Size()			{return size;}

	protected:
		SScopedVoid(void* p) : ptr(p), size(0) {}
		void* ptr;
		size_t size;
	};

	template <typename T>
	struct SScoped : public SScopedVoid {
		SScoped(void* p = NULL) : SScopedVoid(p) {}

		inline T* Detache()				{T* p = ptr; ptr = NULL; return p;}
		inline T* Value()				{return (T*)ptr;}
		inline T* operator->() const	{return (T*)ptr;}
		inline T& operator*() const     {return *((T*)ptr);}
		inline operator T*() const		{return (T*)ptr;}

	private:
		SScoped(const SScoped& other)	{} // copying is explicitly forbidden
		SScoped<T>& operator=(T* p)	{return *this;}
		SScoped<T>& operator=(const SScoped<T>& other)	{return *this;}
	};

private:
	mutable QMutex			m_ThreadMutex;
	mutable QWaitCondition	m_ThreadWait;

	SB_STATUS CallServer(void* req, SScopedVoid* prpl) const;
#ifdef SANDBOXIE_DESKTOP
	SB_STATUS CallGuiProxy(void* req, size_t req_len, SScopedVoid* prpl) const;
	QByteArray DecodeFrameReply(void* rplData, int rplSize);
#endif
	SB_STATUS SbieIniSet(void *RequestBuf, void *pPasswordWithinRequestBuf, const QString& SectionName, const QString& SettingName);
	struct SSbieAPI* m;
};
