#pragma once

//
// The online updater of the Xanasoft tools (Sandboxie-Plus, MajorPrivacy,
// TaskExplorer), the same files in each. It asks the update service for
// what is new, downloads a release's installer (checked by its signature,
// UpdUtil run_setup) and, where the product has them, incremental updates
// (UpdUtil update), and gets supporter certificates (get_cert.php).
//
// What differs per product comes from the product's class derived from this
// one: its names and texts, its version, how UpdUtil runs with administrator
// rights (the product's service, else a UAC prompt), what else it takes from
// the update service (templates, tweaks, dyndata), and how progress is shown.
//

#include <QObject>
#include <QIcon>
#include <QDateTime>
#include <QVariantMap>
#include <QStringList>
#include <QSharedPointer>
#include <QNetworkReply>
#include <QProcess>

class CNetworkAccessManager;

#define UPDATE_INTERVAL (7 * 24 * 60 * 60)

//
// A running request or download, for the product to show (ShowProgress).
//
class CUpdaterProgress : public QObject
{
	Q_OBJECT
public:
	CUpdaterProgress() {}

	bool				IsCanceled() const		{ return m_Canceled; }
	bool				IsFinished() const		{ return m_Finished; }
	QString				GetError() const		{ return m_Error; }

	void				SetProgress(int Percent)		{ emit Progress(Percent); }
	void				SetMessage(const QString& Text)	{ emit Message(Text); }
	void				Finish(const QString& Error = QString()) { m_Finished = true; m_Error = Error; emit Finished(); }

public slots:
	void				Cancel()				{ m_Canceled = true; emit Canceled(); }

signals:
	void				Progress(int Percent);	// -1: unknown
	void				Message(const QString& Text);
	void				Canceled();
	void				Finished();

private:
	bool				m_Canceled = false;
	bool				m_Finished = false;
	QString				m_Error;
};

typedef QSharedPointer<CUpdaterProgress> CUpdaterProgressPtr;

class CUpdatesJob : public QObject
{
	Q_OBJECT

protected:
	friend class COnlineUpdater;

	CUpdatesJob(const QVariantMap& Params, QObject* parent = nullptr) : QObject(parent)
	{
		m_Params = Params;
		m_pProgress = CUpdaterProgressPtr(new CUpdaterProgress());
	}
	virtual ~CUpdatesJob() {}

	virtual void Finish(QNetworkReply* pReply) = 0;

	QVariantMap			m_Params;
	CUpdaterProgressPtr	m_pProgress;

private slots:
	void OnDownloadProgress(qint64 bytes, qint64 bytesTotal)
	{
		if (bytesTotal != 0 && !m_pProgress.isNull())
			m_pProgress->SetProgress(100 * bytes / bytesTotal);
	}
};

class CGetUpdatesJob : public CUpdatesJob
{
	Q_OBJECT

protected:
	friend class COnlineUpdater;

	CGetUpdatesJob(const QVariantMap& Params, QObject* parent = nullptr) : CUpdatesJob(Params, parent) {}

	virtual void Finish(QNetworkReply* pReply);

signals:
	void				UpdateData(const QVariantMap& Data, const QVariantMap& Params);
};

class CGetFileJob : public CUpdatesJob
{
	Q_OBJECT

protected:
	friend class COnlineUpdater;

	CGetFileJob(const QVariantMap& Params, QObject* parent = nullptr) : CUpdatesJob(Params, parent) {}

	virtual void Finish(QNetworkReply* pReply);

signals:
	void				Download(const QString& Path, const QVariantMap& Params);
};

class CGetCertJob : public CUpdatesJob
{
	Q_OBJECT

protected:
	friend class COnlineUpdater;

	CGetCertJob(const QVariantMap& Params, QObject* parent = nullptr) : CUpdatesJob(Params, parent) {}

	virtual void Finish(QNetworkReply* pReply);

signals:
	void				Certificate(const QByteArray& Certificate, const QVariantMap& Params);
};

class COnlineUpdater : public QObject
{
	Q_OBJECT
public:
	COnlineUpdater(QObject* parent);
	virtual ~COnlineUpdater();

	static COnlineUpdater* Instance()	{ return m_pInstance; }

	// Call once the derived object is complete (the state depends on its answers).
	void				Init();

	CUpdaterProgressPtr	GetUpdates(QObject* receiver, const char* member, const QVariantMap& Params = QVariantMap());
	// The update service's address with this program's question on it (GetUpdates; the
	// product may ask the same question itself, e.g. TaskExplorer's DynData).
	static QUrl			MakeUpdateUrl(const QVariantMap& Params = QVariantMap());
	CUpdaterProgressPtr	DownloadFile(const QString& Url, QObject* receiver, const char* member, const QVariantMap& Params = QVariantMap());
	CUpdaterProgressPtr	GetSupportCert(const QString& Serial, QObject* receiver, const char* member, const QVariantMap& Params = QVariantMap());

	virtual void		Process();

	QVariantMap			GetUpdateData() { return m_UpdateData; }
	QDateTime			GetLastUpdateTime() { return m_LastUpdate; }

	// What is pending, for the program's label (all kept in the settings, Updater/...).
	static QString		PendingUpdate();		// the newer version found, empty if none
	static bool			IsInstallerReady();		// its installer is downloaded
	static QString		InstallerVersion();
	static QString		UpdateVersion();		// a downloaded incremental update, empty if none

	void				CheckForUpdates(bool bManual = false);

	enum EUpdateScope
	{
		eNone = 0,	// No files updated
		eTmpl,		// Only Templates.ini
		eMeta,		// Only Templates.ini and/or translations changed
		eCore,		// Core components Changed
		eFull		// Plus components changed
	};
	bool				DownloadUpdate(const QVariantMap& Update, EUpdateScope Scope, bool bAndApply = false);
	bool				ApplyUpdate(EUpdateScope Scope, bool bSilent);

	bool				DownloadInstaller(const QVariantMap& Release, bool bAndRun = false);
	bool				RunInstaller(bool bSilent);

	static QString		MakeVersionStr(const QVariantMap& Data);
	static QString		ParseVersionStr(const QString& Str, int* pUpdate = NULL);
	static QString		GetCurrentVersion();
	static int			GetCurrentUpdate();
	static bool			IsVersionNewer(const QString& VersionStr);

	static QString		GetUpdateDir(bool bCreate = false);

	static quint32		CurrentVersion();
	static quint32		VersionToInt(const QString& VersionStr);

	static quint64		GetRandID();
	static QDateTime	GetLastUpdateDate();
	static QString		GetHashKey();

	// UpdUtil.exe from the program's folder with administrator rights: the
	// product's service (RunUpdUtil), else a UAC prompt. False if it did not
	// start; its exit code when waited for (UpdUtil's errors are negative).
	static bool			RunUpdater(const QStringList& Params, bool bSilent, bool Wait = false, int* pExitCode = nullptr);
	static QString		GetUpdErrorStr(int exitCode);	// an UpdUtil exit code in words

	//////////////////////////////////////////////////////////////////////
	// The product

	// Texts that name the product or say what it does.
	enum EText
	{
		eAskCheck,			// "Do you want to check if there is a new version of X?"
		eUpToDate,			// "No new updates found, your X is up-to-date. ..."
		eNewVersion,		// "<p>There is a new version of X available.<br />... %1 (the version)"
		eInstallerReady,	// "<p>A new X installer has been downloaded ... %1 (path) %2 (folder url) ... begin the installation? ...</p>"
		eUpdatesReady,		// "<p>Updates for X have been downloaded.</p><p>Do you want to apply these updates? ...</p>" (incremental)
		eCertExpiredUpdate,	// the certificate is expired but active for this build: updating ends that
	};
	virtual QString		Text(EText Id) const = 0;

	virtual QString		AppName() const = 0;			// "Sandboxie-Plus"
	virtual QString		Software() const = 0;			// the update service's name, "sandboxie-plus"
	virtual QString		ServiceUrl() const = 0;			// "https://sandboxie-plus.com": update.php, get_cert.php
	virtual QIcon		AppIcon() const = 0;
	virtual QWidget*	MainWindow() const = 0;			// parent of the messages

	virtual QString		Version() const = 0;			// "1.19.1"
	virtual int			VersionUpdate() const = 0;		// the patch build of the installed release (VERSION_UPD)
	virtual QString		InsiderDate() const { return QString(); }	// an insider build: its __DATE__
	virtual QString		DisplayVersion() const { return Version(); }	// as the program shows it

	// What the updater may do for this product.
	virtual bool		HasIncrementalUpdates() const { return false; }	// "update", file by file (UpdUtil)
	virtual bool		AllowAutoInstall() const { return true; }		// false: it only says there is one

	// Values kept where the user cannot easily change them (default: the settings).
	virtual bool		GetSecureValue(const QString& Name, void* pData, int Size) const;
	virtual void		SetSecureValue(const QString& Name, const void* pData, int Size);
	virtual quint32		UserHash() const { return 0; }	// first part of the hash key

	// UpdUtil by the product's service; false when there is none (the
	// caller then asks for administrator rights itself).
	virtual bool		RunUpdUtil(const QStringList& Params, int Elevate, bool Wait, int* pExitCode) { return false; }
	virtual bool		IsPortable() const { return false; }
	virtual bool		IsLockRequired() const;			// certificates locked to this machine
	virtual quint16		UiLanguageId() const { return 0; }	// the program's language (LANGID)
	virtual QString		UpdateDirName() const { return Software() + "-updater"; }	// in the temp folder
	// Where the program is installed: on Linux its setup.sh (from the installer) runs updates.
	virtual QString		InstallDir() const;

	// Installing: may it run now (automatic), and what to do around it.
	virtual bool		CanInstallNow() const { return true; }
	virtual void		BeforeInstall(EUpdateScope Scope) {}
	virtual void		AfterUpdate(EUpdateScope Scope);	// default: quit (the installer restarts the program)

	// Incremental updates: which part of the product a file is, and the program
	// UpdUtil starts again.
	virtual EUpdateScope GetFileScope(const QString& Path) const { return eFull; }
	virtual QString		RestartProgram() const { return QString(); }

	// The service's answer: what the product takes from it besides updates
	// (in the request's job: HandleReply; after an update check: HandleExtras,
	// true if it showed or started something).
	virtual void		HandleReply(const QVariantMap& Data) {}
	virtual bool		HandleExtras(const QVariantMap& Data, bool bManual) { return false; }

	// What else the updater page offers to keep up to date (a check box each,
	// in the settings: 0 no, 1 yes, 2 ask).
	struct SUpdateOption
	{
		QString			Key;			// "Options/CheckForIssues"
		QString			Text;
		bool			bNeedsCert;		// only with a valid certificate
		int				Default;
	};
	virtual QList<SUpdateOption> UpdateOptions() const { return QList<SUpdateOption>(); }

	// Showing a request in progress, and a line in the product's log.
	virtual void		ShowProgress(const CUpdaterProgressPtr& pProgress, const QString& Message) {}
	virtual void		Log(const QString& Message, bool bNotify = false) {}

signals:
	void				StateChanged();					// the pending update changed (the label)

private slots:
	void				OnRequestFinished();

	void				OnInstallerDownload(const QString& Path, const QVariantMap& Params);

	void				OnUpdateData(const QVariantMap& Data, const QVariantMap& Params);

	void				OnPrepareOutput();
	void				OnPrepareError();
	void				OnPrepareFinished(int exitCode, QProcess::ExitStatus exitStatus);

protected:

	void				StartJob(CUpdatesJob* pJob, const QUrl& Url);

	void				LoadState();

	bool				HandleUserMessage(const QVariantMap& Data);
	bool				HandleUpdate();

	QString				GetOnNewUpdateOption() const;
	QString				GetOnNewReleaseOption() const;
	bool				ShowCertWarningIfNeeded();

	EUpdateScope		ScanUpdateFiles(const QVariantMap& Update);

	bool				AskDownload(const QVariantMap& Update, bool bAuto);

	static bool			RunInstaller2(const QString& FilePath, bool bSilent);
#ifndef _WIN32
	bool				RunSetup(const QString& FilePath, bool bSilent);
#endif

	static COnlineUpdater* m_pInstance;

	CNetworkAccessManager*	m_RequestManager;
	QMap<QNetworkReply*, CUpdatesJob*> m_JobQueue;

	QStringList			m_IgnoredUpdates;
	enum ECHeckMode
	{
		eInit = 0,
		eAuto,
		eManual,
		ePendingUpdate,
		ePendingInstall
	}					m_CheckMode;
	QVariantMap			m_UpdateData;
	QDateTime			m_LastUpdate;

	QProcess*			m_pUpdaterUtil;
	CUpdaterProgressPtr	m_pUpdateProgress;
};
