// (no precompiled header here: each product's project force-includes its own)
#include "OnlineUpdater.h"
#include "SupportCert.h"
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/OtherFunctions.h"
#include "../MiscHelpers/Common/Settings.h"
#include "../MiscHelpers/Common/CheckableMessageBox.h"
#include "../MiscHelpers/Common/NetworkAccessManager.h"
#include <QApplication>
#include <QMessageBox>
#include <QDesktopServices>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QTimer>
#include <QUrlQuery>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QRandomGenerator>
#include <QNetworkRequest>
#include <QProcess>
#include <QFileInfo>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

#ifdef QT_NO_SSL
#error Qt requires Open SSL support for the updater to work
#endif

// UpdUtil's files and exit codes (UpdUtil\UpdUtil.h, UpdDefines.h)
#define UPDATE_FILE			"update.json"
enum {
	UPD_ERROR_INVALID	= -1,	// invalid parameter
	UPD_ERROR_GET		= -2,	// failed to download update information
	UPD_ERROR_LOAD		= -3,	// failed to load update json file
	UPD_ERROR_DOWNLOAD	= -4,	// failed to download a particular file
	UPD_ERROR_SCAN		= -5,	// failed to scan existing installation
	UPD_ERROR_SIGN		= -6,	// update signature is invalid !!!
	UPD_ERROR_HASH		= -7,	// downloaded file is corrupted
	UPD_ERROR_INTERNAL	= -10,	// internal error, should not happen
};

#ifdef _WIN32
static DWORD GetIdleTime() // in seconds
{
	LASTINPUTINFO lastInPut;
	lastInPut.cbSize = sizeof(lastInPut);
	GetLastInputInfo(&lastInPut);
	return (GetTickCount() - lastInPut.dwTime) / 1000;
}
#else
// Not known here: the user is never taken to be away, so nothing is installed
// unattended - a ready installer is offered (the status label) instead.
static quint32 GetIdleTime() { return 0; }
#endif

#ifdef _WIN32

//
// A program with administrator rights (the UAC prompt): false if it did not
// start, its exit code when waited for.
//
static bool RunAsAdmin(const std::wstring& File, const std::wstring& Params, quint32 uTimeOut = 0, int* pExitCode = nullptr)
{
	SHELLEXECUTEINFOW shex;
	memset(&shex, 0, sizeof(SHELLEXECUTEINFOW));
	shex.cbSize = sizeof(SHELLEXECUTEINFO);
	shex.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOCLOSEPROCESS;
	shex.hwnd = NULL;
	shex.lpFile = File.c_str();
	shex.lpParameters = Params.c_str();
	shex.nShow = SW_SHOWNORMAL;
	shex.lpVerb = L"runas";

	if (!ShellExecuteExW(&shex))
		return false;

	DWORD ExitCode = 0;
	if (uTimeOut) {
		WaitForSingleObject(shex.hProcess, uTimeOut);
		GetExitCodeProcess(shex.hProcess, &ExitCode);
		if (ExitCode == STILL_ACTIVE)
			ExitCode = 0;
	}
	CloseHandle(shex.hProcess);
	if (pExitCode)
		*pExitCode = (int)ExitCode;
	return true;
}
#endif

COnlineUpdater* COnlineUpdater::m_pInstance = nullptr;

COnlineUpdater::COnlineUpdater(QObject* parent) : QObject(parent)
{
	m_pInstance = this;

	m_IgnoredUpdates = theConf->GetStringList("Options/IgnoredUpdates");

	m_RequestManager = NULL;
	m_pUpdaterUtil = NULL;
	m_CheckMode = eInit;
}

COnlineUpdater::~COnlineUpdater()
{
	if (m_pInstance == this)
		m_pInstance = nullptr;
}

void COnlineUpdater::Init()
{
	LoadState();
}

void COnlineUpdater::StartJob(CUpdatesJob* pJob, const QUrl& Url)
{
	if (m_RequestManager == NULL)
		m_RequestManager = new CNetworkAccessManager(30 * 1000, this);

	QNetworkRequest Request = QNetworkRequest(Url);
	//Request.setAttribute(QNetworkRequest::FollowRedirectsAttribute, true);
	Request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	//Request.setRawHeader("Accept-Encoding", "gzip");
	QNetworkReply* pReply = m_RequestManager->get(Request);
	connect(pReply, SIGNAL(finished()), this, SLOT(OnRequestFinished()));
	connect(pReply, SIGNAL(downloadProgress(qint64, qint64)), pJob, SLOT(OnDownloadProgress(qint64, qint64)));

	connect(pJob->m_pProgress.data(), &CUpdaterProgress::Canceled, pReply, &QNetworkReply::abort);
	m_JobQueue.insert(pReply, pJob);
}

void COnlineUpdater::OnRequestFinished()
{
	QNetworkReply* pReply = qobject_cast<QNetworkReply*>(sender());
	CUpdatesJob* pJob = m_JobQueue.take(pReply);
	if (pJob) {
		pJob->Finish(pReply);
		pJob->deleteLater();
	}
	pReply->deleteLater();
}

bool COnlineUpdater::GetSecureValue(const QString& Name, void* pData, int Size) const
{
	QByteArray Value = QByteArray::fromHex(theConf->GetString("Updater/" + Name).toLatin1());
	if (Value.size() != Size)
		return false;
	memcpy(pData, Value.constData(), Size);
	return true;
}

void COnlineUpdater::SetSecureValue(const QString& Name, const void* pData, int Size)
{
	theConf->SetValue("Updater/" + Name, QString::fromLatin1(QByteArray((const char*)pData, Size).toHex()));
}

quint64 COnlineUpdater::GetRandID()
{
	quint64 RandID = 0;
	m_pInstance->GetSecureValue("RandID", &RandID, sizeof(RandID));
	if (!RandID) {
		RandID = QRandomGenerator64::global()->generate();
		m_pInstance->SetSecureValue("RandID", &RandID, sizeof(RandID));
	}
	return RandID;
}

QString COnlineUpdater::GetHashKey()
{
	quint64 RandID = COnlineUpdater::GetRandID();
	quint32 Hash = m_pInstance->UserHash();
	return QString::number(Hash, 16).rightJustified(8, '0').toUpper() + "-" + QString::number(RandID, 16).rightJustified(16, '0').toUpper();
}

QUrl COnlineUpdater::MakeUpdateUrl(const QVariantMap& Params)
{
	COnlineUpdater* pThis = m_pInstance;

	QUrlQuery Query;
	Query.addQueryItem("action", "update");
	Query.addQueryItem("software", pThis->Software());
	//QString Branch = theConf->GetString("Options/ReleaseBranch");
	//if (!Branch.isEmpty())
	//	Query.addQueryItem("branch", Branch);
	if (!pThis->InsiderDate().isEmpty())
		Query.addQueryItem("version", pThis->InsiderDate());
	else
		Query.addQueryItem("version", pThis->Version());
#ifdef _WIN32
	Query.addQueryItem("system", "windows-" + QSysInfo::kernelVersion() + "-" + QSysInfo::currentCpuArchitecture());
#else
	Query.addQueryItem("system", "linux-" + QSysInfo::kernelVersion() + "-" + QSysInfo::currentCpuArchitecture());
#endif
	Query.addQueryItem("language", QLocale::system().name());
#ifdef _DEBUG
	Query.addQueryItem("debug", "1");
#endif

	QString UpdateKey = GetArguments(g_Certificate, u'\n', u':').value("UPDATEKEY");
	Query.addQueryItem("update_key", UpdateKey);

	Query.addQueryItem("hash_key", GetHashKey());

	if (Params.contains("channel"))
		Query.addQueryItem("channel", Params["channel"].toString());
	else {
		QString ReleaseChannel = theConf->GetString("Options/ReleaseChannel", "stable");
		Query.addQueryItem("channel", ReleaseChannel);
	}

	Query.addQueryItem("auto", Params["manual"].toBool() ? "0" : "1");

	if (!Params["manual"].toBool()) {
		int UpdateInterval = theConf->GetInt("Options/UpdateInterval", UPDATE_INTERVAL); // in seconds
		Query.addQueryItem("interval", QString::number(UpdateInterval));
	}

#ifdef _DEBUG
	QString Test = Query.toString();
#endif

	QUrl Url(pThis->ServiceUrl() + "/update.php");
	Url.setQuery(Query);
	return Url;
}

CUpdaterProgressPtr COnlineUpdater::GetUpdates(QObject* receiver, const char* member, const QVariantMap& Params)
{
	QUrl Url = MakeUpdateUrl(Params);

	CUpdatesJob* pJob = new CGetUpdatesJob(Params, this);
	StartJob(pJob, Url);
	QObject::connect(pJob, SIGNAL(UpdateData(const QVariantMap&, const QVariantMap&)), receiver, member, Qt::QueuedConnection);
	return pJob->m_pProgress;
}

void CGetUpdatesJob::Finish(QNetworkReply* pReply)
{
	QVariantMap Data;

	auto err = pReply->error();
	if (err != QNetworkReply::NoError)
	{
		Data["error"] = true;
		Data["errorMsg"] = tr("%1").arg(err);
	}
	else
	{
		QByteArray Reply = pReply->readAll();

		Data = QJsonDocument::fromJson(Reply).toVariant().toMap();

		COnlineUpdater* pUpdater = (COnlineUpdater*)parent();
		pUpdater->HandleReply(Data);

		time_t CurrentDate = QDateTime::currentDateTimeUtc().toSecsSinceEpoch();
		pUpdater->SetSecureValue("LastUpdate", &CurrentDate, sizeof(CurrentDate));

		QString LabelMsg = Data["labelMsg"].toString();
		theConf->SetValue("Updater/LabelMessage", LabelMsg);
	}

	m_pProgress->Finish();

	emit UpdateData(Data, m_Params);
}

QDateTime COnlineUpdater::GetLastUpdateDate()
{
	time_t UpdateDate = 0;
	m_pInstance->GetSecureValue("LastUpdate", &UpdateDate, sizeof(UpdateDate));

	time_t CurrentDate = QDateTime::currentDateTimeUtc().toSecsSinceEpoch();
	if (UpdateDate > CurrentDate) { // can't be in the future
		UpdateDate = 0;
		m_pInstance->SetSecureValue("LastUpdate", &UpdateDate, sizeof(UpdateDate));
	}

	return QDateTime::fromSecsSinceEpoch(UpdateDate);
}

CUpdaterProgressPtr COnlineUpdater::DownloadFile(const QString& Url, QObject* receiver, const char* member, const QVariantMap& Params)
{
	CUpdatesJob* pJob = new CGetFileJob(Params, this);
	StartJob(pJob, Url);
	QObject::connect(pJob, SIGNAL(Download(const QString&, const QVariantMap&)), receiver, member, Qt::QueuedConnection);
	return pJob->m_pProgress;
}

void CGetFileJob::Finish(QNetworkReply* pReply)
{
	m_pProgress->SetProgress(-1);

	if (m_pProgress->IsCanceled()) {
		m_pProgress->Finish();
		return;
	}

	const QString Url = pReply->request().url().toString();
	if (pReply->error() != QNetworkReply::NoError) {
		QString ErrorMessage = tr("Failed to download file from: %1").arg(Url);
		if (!pReply->errorString().isEmpty())
			ErrorMessage += "\n" + pReply->errorString();
		m_pProgress->Finish(ErrorMessage);
		return;
	}

	const qint64 Size = pReply->bytesAvailable();

	QString FilePath = m_Params["path"].toString();
	if (FilePath.isEmpty()) {
		QString Name = pReply->request().url().fileName();
		if (Name.isEmpty())
			Name = "unnamed_download.tmp";
		FilePath = ((COnlineUpdater*)parent())->GetUpdateDir(true) + "/" + Name;
	}

	QFile File(FilePath);
	if (!File.open(QFile::WriteOnly)) {
		const QString ErrorMessage = tr("Failed to download file from: %1").arg(Url)
			+ "\n" + File.errorString();
		m_pProgress->Finish(ErrorMessage);
		return;
	}

	qint64 Written = 0;
	bool WriteOk = true;
	while (pReply->bytesAvailable() > 0) {
		const QByteArray Chunk = pReply->read(4096);
		if (Chunk.isEmpty()) {
			WriteOk = false;
			break;
		}
		const qint64 Result = File.write(Chunk);
		if (Result != Chunk.size()) {
			WriteOk = false;
			break;
		}
		Written += Result;
	}

	if (!File.flush())
		WriteOk = false;

	const QDateTime Date = m_Params["setDate"].toDateTime();
	if (WriteOk && Date.isValid())
		File.setFileTime(Date, QFileDevice::FileModificationTime);

	const qint64 FileSize = File.size();
	File.close();

	if (!WriteOk || Written != Size || FileSize != Size) {
		QFile::remove(FilePath);
		m_pProgress->Finish(tr("Failed to download file from: %1").arg(Url));
		return;
	}

	m_pProgress->Finish();
	emit Download(FilePath, m_Params);
}

CUpdaterProgressPtr COnlineUpdater::GetSupportCert(const QString& Serial, QObject* receiver, const char* member, const QVariantMap& Params)
{
	QString UpdateKey = Params["key"].toString();

	QUrlQuery Query;

	bool bHwId = false;
	if (!Serial.isEmpty()) {
		Query.addQueryItem("SN", Serial);
		if (Serial.length() > 5 && Serial.at(4).toUpper() == 'N')
			bHwId = true;
	}
	else if (CSupportCert::Instance()) // no serial (evaluation, refresh): the server has to be told which product
		Query.addQueryItem("Software", CSupportCert::Instance()->CertSoftware());

	if(!UpdateKey.isEmpty())
		Query.addQueryItem("UpdateKey", UpdateKey);

	Query.addQueryItem("HashKey", GetHashKey());

	if (Serial.isEmpty() && Params.contains("Name")) { // Request eval Key
		Query.addQueryItem("Name", Params["Name"].toString()); // for cert
		Query.addQueryItem("eMail", Params["eMail"].toString());
		bHwId = true;
	}

	if (IsLockRequired()) {
		Query.addQueryItem("LR", "1");
		bHwId = true;
	}

	if (bHwId && CSupportCert::Instance())
		Query.addQueryItem("HwId", CSupportCert::Instance()->GetHwId());

#ifdef _DEBUG
	QString Test = Query.toString();
#endif

	QUrl Url(ServiceUrl() + "/get_cert.php?");
	Url.setQuery(Query);

	CUpdatesJob* pJob = new CGetCertJob(Params, this);
	StartJob(pJob, Url);
	QObject::connect(pJob, SIGNAL(Certificate(const QByteArray&, const QVariantMap&)), receiver, member, Qt::QueuedConnection);
	return pJob->m_pProgress;
}

bool COnlineUpdater::IsLockRequired() const
{
#ifdef _WIN32 // LINUX-TODO: not ported
	if (theConf->GetBool("Debug/LockedRegion", false))
		return true;

	if (g_CertInfo.lock_req)
		return true;

	// the language Windows was installed in (looked up: the products declare ntdll differently)
	typedef LONG(NTAPI* P_NtQueryInstallUILanguage)(LANGID* LanguageId);
	static P_NtQueryInstallUILanguage pNtQueryInstallUILanguage = (P_NtQueryInstallUILanguage)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInstallUILanguage");
	LANGID LangID = 0;
	if (pNtQueryInstallUILanguage && (pNtQueryInstallUILanguage(&LangID) == 0) && (LangID == 0x0804))
		return true;

	if (UiLanguageId() == 0x0804)
		return true;

	return false;
#else
	return {};
#endif
}

void CGetCertJob::Finish(QNetworkReply* pReply)
{
	QByteArray Reply = pReply->readAll();

	m_pProgress->Finish();

	if (Reply.left(1) == "{") { // error

		QVariantMap Data = QJsonDocument::fromJson(Reply).toVariant().toMap();
		Reply.clear();

		m_Params["error"] = Data["errorMsg"].toString();
	}

	emit Certificate(Reply, m_Params);
}

/////////////////////////////////////////////////////////////////////////////////////////////////
// Update Handling
//

void COnlineUpdater::LoadState()
{
	m_CheckMode = eInit;

	int iUpdate = 0;
	QString UpdateStr = ParseVersionStr(theConf->GetString("Updater/PendingUpdate"), &iUpdate);
	if (!IsVersionNewer(UpdateStr) && (UpdateStr != GetCurrentVersion() || iUpdate <= GetCurrentUpdate()))
		theConf->SetValue("Updater/PendingUpdate", ""); // it seems update has been applied

	bool bIsInstallerReady = false;
	QString FilePath = theConf->GetString("Updater/InstallerPath");
	if (!FilePath.isEmpty() && QFile::exists(FilePath)) {
		QString ReleaseStr = ParseVersionStr(theConf->GetString("Updater/InstallerVersion"));
		if (IsVersionNewer(ReleaseStr)) {
			bIsInstallerReady = true;
		}
	}
	QString OnNewRelease = GetOnNewReleaseOption();
	bool bCanRunInstaller = OnNewRelease == "install";

	bool bIsUpdateReady = false;
	if (HasIncrementalUpdates()) {
		QVariantMap Update = QJsonDocument::fromJson(ReadFileAsString(GetUpdateDir() + "/" UPDATE_FILE).toUtf8()).toVariant().toMap();
		if (!Update.isEmpty()) {
			int iUpdate = 0;
			QString UpdateStr = ParseVersionStr(theConf->GetString("Updater/UpdateVersion"), &iUpdate);
			if (IsVersionNewer(UpdateStr) || (UpdateStr == GetCurrentVersion() && iUpdate > GetCurrentUpdate())) {
				if (ScanUpdateFiles(Update) == eNone) // check if this update has already been applied
					theConf->SetValue("Updater/CurrentUpdate", MakeVersionStr(Update)); // cache result
				else
					bIsUpdateReady = true;
			}
		}
	}
	QString OnNewUpdate = GetOnNewUpdateOption();
	bool bCanApplyUpdate = OnNewUpdate == "install";

	if (bIsInstallerReady && bCanRunInstaller)
		m_CheckMode = ePendingInstall;
	else if (bIsUpdateReady && bCanApplyUpdate)
		m_CheckMode = ePendingUpdate;
}

QString COnlineUpdater::GetOnNewUpdateOption() const
{
	if (!HasIncrementalUpdates())
		return "ignore";

	QString OnNewUpdate = theConf->GetString("Options/OnNewUpdate", "ignore");

	QString ReleaseChannel = theConf->GetString("Options/ReleaseChannel", "stable");
	if (ReleaseChannel != "preview" && (!g_CertInfo.active || g_CertInfo.expired)) // without active cert, allow revisions for preview channel
		return "ignore"; // this service requires a valid certificate

	return OnNewUpdate;
}

QString COnlineUpdater::GetOnNewReleaseOption() const
{
	QString OnNewRelease = theConf->GetString("Options/OnNewRelease", "download");

	if (!AllowAutoInstall())
		return OnNewRelease == "ignore" ? "ignore" : "notify"; // it is the user who starts an update

	if (OnNewRelease == "install" || OnNewRelease == "download") {
		QString ReleaseChannel = theConf->GetString("Options/ReleaseChannel", "stable");
		if (ReleaseChannel != "preview" && (!g_CertInfo.active || g_CertInfo.expired)) // without active cert, allow automated updates only for preview channel
			return "notify"; // this service requires a valid certificate
	}

	//if ((g_CertInfo.active && g_CertInfo.expired) && OnNewRelease == "install")
	//	return "download"; // disable auto update on an active but expired personal certificate
	return OnNewRelease;
}

bool COnlineUpdater::ShowCertWarningIfNeeded()
{
	//
	// This function checks if this installation uses a expired personal
	// certificate which is active for the current build
	// in which case it shows a warning that updating to the latest build
	// will deactivate the certificate
	//

	if (!(g_CertInfo.active && g_CertInfo.expired))
		return true;

	QString Message = Text(eCertExpiredUpdate);
	int Ret = QMessageBox(AppName(), Message, QMessageBox::Warning, QMessageBox::Yes, QMessageBox::No | QMessageBox::Escape | QMessageBox::Default, QMessageBox::Cancel, MainWindow()).exec();
	if (Ret == QMessageBox::Cancel) {
		QTimer::singleShot(10, this, [=] {
			theConf->DelValue("Updater/InstallerPath");
			theConf->DelValue("Updater/UpdateVersion");
			emit StateChanged();
		});
	}
	return Ret == QMessageBox::Yes;
}

void COnlineUpdater::Process()
{
	int UpdateInterval = theConf->GetInt("Options/UpdateInterval", UPDATE_INTERVAL); // in seconds
	QDateTime CurretnDate = QDateTime::currentDateTime();
	time_t NextUpdateCheck = theConf->GetUInt64("Options/NextCheckForUpdates", 0);
	if (NextUpdateCheck == 0 || NextUpdateCheck > CurretnDate.addDays(31).toSecsSinceEpoch()) { // no check made yet or invalid value
		NextUpdateCheck = CurretnDate.addSecs(UpdateInterval).toSecsSinceEpoch();
		theConf->SetValue("Options/NextCheckForUpdates", (qint64)NextUpdateCheck);
	}

	int iCheckUpdates = theConf->GetInt("Options/CheckForUpdates", 2);
	if (iCheckUpdates != 0)
	{
		if(CurretnDate.toSecsSinceEpoch() >= NextUpdateCheck)
		{
			if (iCheckUpdates == 2)
			{
				bool bCheck = false;
				iCheckUpdates = CCheckableMessageBox::question(MainWindow(), AppName(), Text(eAskCheck)
					, tr("Don't show this message again."), &bCheck, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::Yes, QMessageBox::Information) == QDialogButtonBox::Ok ? 1 : 0;

				if (bCheck)
					theConf->SetValue("Options/CheckForUpdates", iCheckUpdates);
			}

			if (iCheckUpdates == 0) // no clicked on prompt
				theConf->SetValue("Options/NextCheckForUpdates", CurretnDate.addSecs(UpdateInterval).toSecsSinceEpoch());
			else
			{
				// schedule next check in 12 h in case this one fails
				theConf->SetValue("Options/NextCheckForUpdates", CurretnDate.addSecs(12 * 60 * 60).toSecsSinceEpoch());

				CheckForUpdates(false);
			}
		}
	}

	if (m_CheckMode == ePendingUpdate || m_CheckMode == ePendingInstall)
	{
		// When auto install/apply is active wait for the user to be idle
#ifndef _DEBUG
		if(GetIdleTime() > theConf->GetInt("Options/UpdateIdleTime", 30*60)) // default 30 minutes
#endif
		// and for the product to be ready for it
		if (CanInstallNow())
		{
			if (m_CheckMode == ePendingUpdate)
				ApplyUpdate(eFull, true);
			else if (m_CheckMode == ePendingInstall)
				RunInstaller(true);
			m_CheckMode = eInit;
		}
	}
}

void COnlineUpdater::CheckForUpdates(bool bManual)
{
	if (m_CheckMode == eManual || m_CheckMode == eAuto)
		return; // already in progress

#ifdef _DEBUG
	if (QApplication::keyboardModifiers() & Qt::ControlModifier)
		bManual = false;
#endif

	// clean up old check result
	m_UpdateData.clear();

	m_CheckMode = bManual ? eManual : eAuto;

	QVariantMap Params;
	CUpdaterProgressPtr pProgress = GetUpdates(this, SLOT(OnUpdateData(const QVariantMap&, const QVariantMap&)), Params);
	if (bManual)
		ShowProgress(pProgress, tr("Checking for updates..."));
}

void COnlineUpdater::OnUpdateData(const QVariantMap& Data, const QVariantMap& Params)
{
	if (Data.isEmpty() || Data["error"].toBool()) {
		QString Error = Data.isEmpty() ? tr("server not reachable") : Data["errorMsg"].toString();
		Log(tr("Failed to check for updates, error: %1").arg(Error), m_CheckMode != eManual);
		if (m_CheckMode == eManual)
			QMessageBox::critical(MainWindow(), AppName(), tr("Failed to check for updates, error: %1").arg(Error));
		m_CheckMode = eInit;
		return;
	}

	bool bNothing = true;
	bool bAuto = m_CheckMode != eManual;

	if (HandleUserMessage(Data))
		bNothing = false;

	m_UpdateData = Data;
	m_LastUpdate = QDateTime::currentDateTime();

	bool PendingUpdate = HandleUpdate();
	emit StateChanged();

	if (PendingUpdate) {
		bNothing = false;
	}

	if (HandleExtras(Data, !bAuto))
		bNothing = false;

	if (bAuto) {
		int UpdateInterval = theConf->GetInt("Options/UpdateInterval", UPDATE_INTERVAL); // in seconds
		theConf->SetValue("Options/NextCheckForUpdates", QDateTime::currentDateTime().addSecs(UpdateInterval).toSecsSinceEpoch());
#ifdef _DEBUG
		Log(tr("Update Check completed, no new updates"));
#endif
	}
	else if (bNothing)  {
		QMessageBox::information(MainWindow(), AppName(), Text(eUpToDate));
	}
}

bool COnlineUpdater::HandleUpdate()
{
	QString PendingUpdate;

	QString OnNewRelease = GetOnNewReleaseOption();
	bool bNewRelease = false;
	QVariantMap Release = m_UpdateData["release"].toMap();
	QString ReleaseStr = Release["version"].toString();
	if (IsVersionNewer(ReleaseStr)) {
		if (m_CheckMode == eManual || (OnNewRelease != "ignore" && !m_IgnoredUpdates.contains(ReleaseStr))) {
			PendingUpdate = ReleaseStr;
			bNewRelease = true;
		}
	}

	QString OnNewUpdate = GetOnNewUpdateOption();
	bool bNewUpdate = false;
	QVariantMap Update = m_UpdateData["update"].toMap();
	if (HasIncrementalUpdates())
	{
		QString UpdateStr = Update["version"].toString();
		bool bNewer;
		if ((bNewer = IsVersionNewer(UpdateStr)) || UpdateStr == GetCurrentVersion()) {
			int iUpdate = Update["update"].toInt();
			if (iUpdate) UpdateStr += QChar('a' + (iUpdate - 1));
			if (bNewer || iUpdate > GetCurrentUpdate()) {
				if (ScanUpdateFiles(Update) == eNone) // check if this update has already been applied
					theConf->SetValue("Updater/CurrentUpdate", MakeVersionStr(Update)); // cache result
				else if (OnNewUpdate != "ignore")
				{
					if(PendingUpdate.isEmpty())
						PendingUpdate = UpdateStr;
					if (m_CheckMode == eManual || !m_IgnoredUpdates.contains(UpdateStr)) {
						bNewUpdate = true;
					}
				}
			}
		}
	}

	theConf->SetValue("Updater/PendingUpdate", PendingUpdate);

	//
	// special case: updates allowed be to installed, but releases only allowed to be downloaded
	// solution: apply updates silently, then prompt to install new release, else prioritize installing new releases over updating the existing one
	//

	bool bAllowAuto = g_CertInfo.active && !g_CertInfo.expired; // To use automatic updates a valid certificate is required
	if (!AllowAutoInstall())
		bAllowAuto = true; // the user decides, in AskDownload

	bool bCanRunInstaller = (m_CheckMode == eAuto && OnNewRelease == "install");
	bool bIsInstallerReady = false;
	if (bNewRelease)
	{
		if (theConf->GetString("Updater/InstallerVersion") == MakeVersionStr(Release))
		{
			QString FilePath = theConf->GetString("Updater/InstallerPath");
			bIsInstallerReady = (!FilePath.isEmpty() && QFile::exists(FilePath));
		}

		if (!bIsInstallerReady)
		{
			// clear when not up to date
			theConf->DelValue("Updater/InstallerVersion");

			if ((bCanRunInstaller || (m_CheckMode == eAuto && OnNewRelease == "download")) || AskDownload(Release, bAllowAuto))
			{
				if (DownloadInstaller(Release, m_CheckMode == eManual))
					return true;
			}
		}
	}

	bool bCanApplyUpdate = (m_CheckMode == eAuto && OnNewUpdate == "install");
	if (bNewUpdate)
	{
		if ((!bNewRelease || (bCanApplyUpdate && !bCanRunInstaller)))
		{
			bool bIsUpdateReady = false;
			if (theConf->GetString("Updater/UpdateVersion") == MakeVersionStr(Update))
				bIsUpdateReady = QFile::exists(GetUpdateDir() + "/" UPDATE_FILE);

			if (!bIsUpdateReady)
			{
				// clear when not up to date
				theConf->DelValue("Updater/UpdateVersion");

				if ((bCanApplyUpdate || (m_CheckMode == eAuto && OnNewUpdate == "download")) || AskDownload(Update, true))
				{
					if (DownloadUpdate(Update, eFull, m_CheckMode == eManual))
						return true;
				}
			}
			else if (m_CheckMode == eManual) {
				if (ApplyUpdate(eFull, false))
					return true;
			}
			else if (bCanApplyUpdate)
				m_CheckMode = ePendingUpdate;
		}
	}

	if (bIsInstallerReady)
	{
		if (m_CheckMode == eManual) {
			if (RunInstaller(false))
				return true;
		}
		else if(bCanRunInstaller)
			m_CheckMode = ePendingInstall;
	}

	if (m_CheckMode != ePendingUpdate && m_CheckMode != ePendingInstall)
		m_CheckMode = eInit;

	return bNewRelease || bNewUpdate;
}

bool COnlineUpdater::AskDownload(const QVariantMap& Data, bool bAuto)
{
	QString VersionStr = MakeVersionStr(Data);

	QString UpdateMsg = Data["infoMsg"].toString();
	QString UpdateUrl = Data["infoUrl"].toString();

	QString FullMessage = !UpdateMsg.isEmpty() ? UpdateMsg : Text(eNewVersion).arg(VersionStr);

	QVariantMap Installer = Data["installer"].toMap();
	QString DownloadUrl = Installer["downloadUrl"].toString();

	enum EAction
	{
		eNone = 0,
		eDownload,
		eNotify,
	} Action = eNone;

	if (bAuto && !DownloadUrl.isEmpty()) {
		Action = eDownload;
		FullMessage += tr("<p>Do you want to download the installer?</p>");
	}
	else if (bAuto && Data.contains("files")) {
		Action = eDownload;
		FullMessage += tr("<p>Do you want to download the updates?</p>");
	}
	else if (!UpdateUrl.isEmpty()) {
		Action = eNotify;
		FullMessage += tr("<p>Do you want to go to the <a href=\"%1\">download page</a>?</p>").arg(UpdateUrl);
	}

	CCheckableMessageBox mb(MainWindow());
	mb.setWindowTitle(AppName());
	QIcon ico(AppIcon());
	mb.setIconPixmap(ico.pixmap(64, 64));
	//mb.setTextFormat(Qt::RichText);
	mb.setText(FullMessage);
	mb.setCheckBoxText(tr("Don't show this update anymore."));
	mb.setCheckBoxVisible(m_CheckMode != eManual);

	if (Action != eNone) {
		mb.setStandardButtons(QDialogButtonBox::Yes | QDialogButtonBox::No | QDialogButtonBox::Cancel);
		mb.setDefaultButton(QDialogButtonBox::Yes);
	} else
		mb.setStandardButtons(QDialogButtonBox::Ok);

	mb.exec();

	if (mb.clickedStandardButton() == QDialogButtonBox::Yes)
	{
		if (Action == eDownload)
		{
			m_CheckMode = eManual;
			return true;
		}
		else
			QDesktopServices::openUrl(UpdateUrl);
	}
	else
	{
		if (mb.clickedStandardButton() == QDialogButtonBox::Cancel)
		{
			theConf->SetValue("Updater/PendingUpdate", "");
			emit StateChanged();
		}

		if (mb.isChecked())
			theConf->SetValue("Options/IgnoredUpdates", m_IgnoredUpdates << VersionStr);
	}
	return false;
}

COnlineUpdater::EUpdateScope COnlineUpdater::ScanUpdateFiles(const QVariantMap& Update)
{
	QString AppDir = QApplication::applicationDirPath();

	EUpdateScope Scope = eNone;

	foreach(const QVariant vFile, Update["files"].toList()) {
		QVariantMap File = vFile.toMap();
		QCryptographicHash qHash(QCryptographicHash::Sha256);
		QFile qFile(AppDir + "\\" + File["path"].toString());
		if (qFile.open(QFile::ReadOnly)) {
			qHash.addData(&qFile);
			qFile.close();
		}
		if (qHash.result() == QByteArray::fromHex(File["hash"].toByteArray()))
			continue; // file did not change

		EUpdateScope CurScope = GetFileScope(File["path"].toString());
		if (Scope < CurScope)
			Scope = CurScope;
	}

	return Scope;
}

bool COnlineUpdater::DownloadUpdate(const QVariantMap& Update, EUpdateScope Scope, bool bAndApply)
{
	QJsonDocument doc(QJsonValue::fromVariant(Update).toObject());
	WriteStringToFile(GetUpdateDir(true) + "/" UPDATE_FILE, doc.toJson());

	theConf->DelValue("Updater/UpdateVersion");

	QStringList Params;
	Params.append("update");
	Params.append(Software());
	Params.append("/step:prepare");
	if(Scope == eTmpl)
		Params.append("/scope:tmpl");
	else if(Scope == eMeta)
		Params.append("/scope:meta");
	Params.append("/embedded");
	Params.append("/temp:" + GetUpdateDir().replace("/", "\\"));

	m_pUpdaterUtil = new QProcess(this);
	m_pUpdaterUtil->setProperty("apply", bAndApply);
	m_pUpdaterUtil->setProperty("tmpl", Scope == eTmpl);
	m_pUpdaterUtil->setProperty("version", MakeVersionStr(Update));
	m_pUpdaterUtil->setProgram(QApplication::applicationDirPath() + "/UpdUtil.exe");
	m_pUpdaterUtil->setArguments(Params);
	connect(m_pUpdaterUtil, SIGNAL(finished(int, QProcess::ExitStatus)), this, SLOT(OnPrepareFinished(int, QProcess::ExitStatus)));
	connect(m_pUpdaterUtil, SIGNAL(readyReadStandardOutput()), this, SLOT(OnPrepareOutput()));
	connect(m_pUpdaterUtil, SIGNAL(readyReadStandardError()), this, SLOT(OnPrepareError()));
	m_pUpdaterUtil->start();

	if (m_pUpdaterUtil->state() != QProcess::Running)
		return false;

	m_pUpdateProgress = CUpdaterProgressPtr(new CUpdaterProgress());
	connect(m_pUpdateProgress.data(), &CUpdaterProgress::Canceled, this, [&]() {
		if (m_pUpdaterUtil && m_pUpdaterUtil->state() == QProcess::Running)
				m_pUpdaterUtil->terminate();
	});
	ShowProgress(m_pUpdateProgress, tr("Downloading updates..."));

	return true;
}

void COnlineUpdater::OnPrepareOutput()
{
	QProcess* pProcess = (QProcess*)sender();
	QByteArray Text = pProcess->readAllStandardOutput();
	qDebug() << "UPD-OUT:\t" << Text;

	if (!m_pUpdateProgress.isNull())
		m_pUpdateProgress->SetMessage(Text.trimmed());
}

void COnlineUpdater::OnPrepareError()
{
	QProcess* pProcess = (QProcess*)sender();
	QByteArray Text = pProcess->readAllStandardOutput();
	qDebug() << "UPD-ERR:\t" << Text;
}

QString COnlineUpdater::GetUpdErrorStr(int exitCode)
{
	switch (exitCode)
	{
	case UPD_ERROR_INVALID: return COnlineUpdater::tr("invalid parameter");
	case UPD_ERROR_GET: return COnlineUpdater::tr("failed to download updated information");
	case UPD_ERROR_LOAD: return COnlineUpdater::tr("failed to load updated json file");
	case UPD_ERROR_DOWNLOAD: return COnlineUpdater::tr("failed to download a particular file");
	case UPD_ERROR_SCAN: return COnlineUpdater::tr("failed to scan existing installation");
	case UPD_ERROR_SIGN: return COnlineUpdater::tr("updated signature is invalid !!!");
	case UPD_ERROR_HASH: return COnlineUpdater::tr("downloaded file is corrupted");
	case UPD_ERROR_INTERNAL: return COnlineUpdater::tr("internal error");
	default: return COnlineUpdater::tr("unknown error");
	}
}

void COnlineUpdater::OnPrepareFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
	QProcess* pProcess = (QProcess*)sender();
	if (pProcess != m_pUpdaterUtil) {
		pProcess->deleteLater();
		return;
	}
	bool bAndApply = pProcess->property("apply").toBool();
	bool bTmplOnly = pProcess->property("tmpl").toBool();
	QString VersionStr = pProcess->property("version").toString();

	m_pUpdaterUtil->deleteLater();
	m_pUpdaterUtil = NULL;

	if (m_pUpdateProgress.isNull())
		return; // canceled

	m_pUpdateProgress->Finish();
	m_pUpdateProgress.clear();

	if (exitCode < 0) {
		QMessageBox::critical(MainWindow(), AppName(), tr("Failed to download updates from server, error %1").arg(GetUpdErrorStr(exitCode)));
		return; // failed
	}

	theConf->SetValue("Updater/UpdateVersion", VersionStr);

	if (bAndApply)
		ApplyUpdate(bTmplOnly ? eTmpl : eFull, false);
	else
	{
		HandleUpdate();
		emit StateChanged();
	}
}

bool COnlineUpdater::ApplyUpdate(EUpdateScope Scope, bool bSilent)
{
	if (Scope != eTmpl)
	{
		if (!ShowCertWarningIfNeeded())
			return false;

		if (!bSilent)
		{
			QString Message = Text(eUpdatesReady);
			int Ret = QMessageBox(AppName(), Message, QMessageBox::Information, QMessageBox::Yes | QMessageBox::Default, QMessageBox::No | QMessageBox::Escape, QMessageBox::Cancel, MainWindow()).exec();
			if (Ret == QMessageBox::Cancel) {
				theConf->DelValue("Updater/UpdateVersion");
				emit StateChanged();
			}
			if (Ret != QMessageBox::Yes)
				return false;
		}

		QVariantMap Update = QJsonDocument::fromJson(ReadFileAsString(GetUpdateDir() + "/" UPDATE_FILE).toUtf8()).toVariant().toMap();
		Scope = ScanUpdateFiles(Update);
		if (Scope == eNone)
			return true; // nothing to do
	}

	BeforeInstall(Scope);

	QStringList Params;
	Params.append("update");
	Params.append(Software());
	Params.append("/step:apply");
	if(Scope == eTmpl)
		Params.append("/scope:tmpl");
	else if(Scope == eMeta)
		Params.append("/scope:meta");
	else
		Params.append("/restart");
#ifndef _DEBUG
	Params.append("/embedded");
#else
	Params.append("/pause");
#endif
	Params.append("/temp:" + GetUpdateDir().replace("/", "\\"));
	if (Scope == eFull && !RestartProgram().isEmpty())
		Params.append("/open:" + RestartProgram());

	if (RunUpdater(Params, true, Scope != eFull)) {
		if(bSilent)
			theConf->DelValue("Updater/UpdateVersion");
		AfterUpdate(Scope);
		return true;
	}
	return false;
}

void COnlineUpdater::AfterUpdate(EUpdateScope Scope)
{
	if (Scope == eFull)
		QApplication::quit();
}

bool COnlineUpdater::RunUpdater(const QStringList& Params, bool bSilent, bool Wait, int* pExitCode)
{
	int ExitCode = 0;
	if (!pExitCode)
		pExitCode = &ExitCode;
#ifdef _WIN32 // LINUX-TODO: not ported
	if (bSilent) {
		if (m_pInstance->RunUpdUtil(Params, 2, Wait, pExitCode))
			return true;
		// else fallback to ShellExecuteEx
		if (theConf->GetBool("Options/UpdateNoFallback", false))
			return false;
	}

	std::wstring wFile = QString(QApplication::applicationDirPath() + "/UpdUtil.exe").replace("/", "\\").toStdWString();
	std::wstring wParams;
	foreach(const QString & Param, Params) {
		if (!wParams.empty()) wParams.push_back(L' ');
		wParams += L"\"" + Param.toStdWString() + L"\"";
	}

	if (!RunAsAdmin(wFile, wParams, Wait ? INFINITE : 0, pExitCode))
		return false;
	return true;
#else
	return false;
#endif
}

bool COnlineUpdater::DownloadInstaller(const QVariantMap& Release, bool bAndRun)
{
	if (m_RequestManager == NULL)
		m_RequestManager = new CNetworkAccessManager(30 * 1000, this);

	QVariantMap Installer = Release["installer"].toMap();
	QString DownloadUrl = Installer["downloadUrl"].toString();
	if (DownloadUrl.isEmpty())
		return false;

	// clean up old installer if present
	QString FilePath = theConf->GetString("Updater/InstallerPath");
	if (!FilePath.isEmpty()) {
		QFile::remove(FilePath);
		QFile::remove(FilePath + ".sig");
		theConf->DelValue("Updater/InstallerPath");
	}

	QVariantMap Params;
	Params["run"] = bAndRun;
	Params["version"] = MakeVersionStr(Release);
	Params["signature"] = Installer["signature"];
	CUpdaterProgressPtr pProgress = DownloadFile(DownloadUrl, this, SLOT(OnInstallerDownload(const QString&, const QVariantMap&)), Params);
	CUpdaterProgress* pRaw = pProgress.data();
	connect(pRaw, &CUpdaterProgress::Finished, this, [this, pRaw]() {
		if (!pRaw->GetError().isEmpty()) {
			m_CheckMode = eInit;
			emit StateChanged();
		}
	});
	ShowProgress(pProgress, tr("Downloading installer..."));

	return true;
}

void COnlineUpdater::OnInstallerDownload(const QString& Path, const QVariantMap& Params)
{
	bool bAndRun = Params["run"].toBool();
	QString VersionStr = Params["version"].toString();
	QByteArray Signature = Params["signature"].toByteArray();

	QFile SigFile(Path + ".sig");
	if (SigFile.open(QFile::WriteOnly)) {
		SigFile.write(QByteArray::fromBase64(Signature));
		SigFile.close();
	}

	theConf->SetValue("Updater/InstallerVersion", VersionStr);
	theConf->SetValue("Updater/InstallerPath", Path);

	if (bAndRun) {
		if (!RunInstaller(false)) {
			m_CheckMode = eInit;
			emit StateChanged();
		}
	}
	else
	{
		HandleUpdate();
		emit StateChanged();
	}
}

bool COnlineUpdater::RunInstaller(bool bSilent)
{
	if (!ShowCertWarningIfNeeded())
		return false;

	QString FilePath = theConf->GetString("Updater/InstallerPath");
	if (FilePath.isEmpty() || !QFile::exists(FilePath)) {
		theConf->DelValue("Updater/InstallerPath");
		theConf->DelValue("Updater/InstallerVersion");
		return false;
	}

	if (!bSilent) {
		QString Message = Text(eInstallerReady).arg(FilePath).arg("File:///" + Split2(FilePath, "/", true).first);
		int Ret = QMessageBox(AppName(), Message, QMessageBox::Information, QMessageBox::Yes | QMessageBox::Default, QMessageBox::No | QMessageBox::Escape, QMessageBox::Cancel, MainWindow()).exec();
		if (Ret == QMessageBox::Cancel) {
			QFile::remove(FilePath);
			QFile::remove(FilePath + ".sig");
			theConf->DelValue("Updater/InstallerPath");
			theConf->DelValue("Updater/InstallerVersion");
			emit StateChanged();
		}
		if (Ret != QMessageBox::Yes)
			return false;
	}

	BeforeInstall(eFull);

#ifdef _WIN32
	if (RunInstaller2(FilePath, true)) {
		if (bSilent)
			theConf->DelValue("Updater/InstallerVersion");
		QApplication::quit();
		return true;
	}
	return false;
#else
	return RunSetup(FilePath, bSilent);
#endif
}

#ifndef _WIN32
//
// Linux: the downloaded installer (a .run) is handed to the setup.sh in the
// program's folder, which the installer put there (InstallDir). The script
// knows the product, gets root (pkexec, run0) and runs the Xanasoft setup
// program as UpdUtil's run_setup does on Windows: copy the file where only
// root can write, check its signature (<file>.sig) there, run it silently.
// It waits for the installer, so its exit code is the outcome; the running
// program's files may be replaced meanwhile, and once done the new version is
// started (as this user, never by the root side) and this one quits.
//
// setup.sh --run-setup <file>   exit codes: 0 done, 2 bad arguments, 3 file
// not readable or not copied, 4 signature invalid, 5 the installer failed,
// 126/127 root was refused (pkexec: dismissed/not authorized).
//
bool COnlineUpdater::RunSetup(const QString& FilePath, bool bSilent)
{
	QString Script = InstallDir() + "/setup.sh";
	if (!QFileInfo(Script).isExecutable()) {
		QMessageBox::warning(MainWindow(), AppName(), tr("This copy of %1 was not installed with its installer, so it cannot install the update itself.\n\n"
			"The new installer is here:\n%2\n\nRun it as root, for example:\nsudo sh \"%2\" -- --silent").arg(AppName()).arg(FilePath));
		return false;
	}

	QProcess* pProcess = new QProcess(this);
	pProcess->setProgram(Script);
	pProcess->setArguments(QStringList() << "--run-setup" << FilePath);
	pProcess->setProcessChannelMode(QProcess::ForwardedChannels);

	CUpdaterProgressPtr pProgress = CUpdaterProgressPtr(new CUpdaterProgress());
	connect(pProcess, &QProcess::errorOccurred, this, [this, pProcess, pProgress](QProcess::ProcessError Error) {
		if (Error != QProcess::FailedToStart)
			return;
		pProgress->Finish(pProcess->errorString());
		QMessageBox::critical(MainWindow(), AppName(), tr("Failed to start the installer: %1").arg(pProcess->errorString()));
		pProcess->deleteLater();
		m_CheckMode = eInit;
		emit StateChanged();
	});
	connect(pProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, pProcess, pProgress, FilePath, bSilent](int ExitCode, QProcess::ExitStatus Status) {
		pProcess->deleteLater();
		if (Status == QProcess::NormalExit && ExitCode == 0) {
			pProgress->Finish();
			QFile::remove(FilePath);
			QFile::remove(FilePath + ".sig");
			theConf->DelValue("Updater/InstallerPath");
			theConf->DelValue("Updater/InstallerVersion");
			QProcess::startDetached(QApplication::applicationFilePath(), QStringList());
			QApplication::quit();
			return;
		}

		QString Error;
		if (Status != QProcess::NormalExit)	Error = tr("the setup ended unexpectedly");
		else if (ExitCode == 126 || ExitCode == 127) Error = tr("administrator rights were not granted");
		else if (ExitCode == 4)				Error = tr("the installer's signature is not valid");
		else if (ExitCode == 3)				Error = tr("the installer file could not be read");
		else if (ExitCode == 5)				Error = tr("the installer failed");
		else								Error = tr("error %1").arg(ExitCode);
		pProgress->Finish(Error);
		if (!bSilent || ExitCode == 4)
			QMessageBox::critical(MainWindow(), AppName(), tr("The update was not installed: %1").arg(Error));
		m_CheckMode = eInit;
		emit StateChanged();
	});

	ShowProgress(pProgress, tr("Installing the update..."));
	pProcess->start();
	return true;
}
#endif

bool COnlineUpdater::RunInstaller2(const QString& FilePath, bool bSilent)
{
#ifdef _WIN32 // Linux: RunSetup
	if (bSilent && !m_pInstance->IsPortable())
	{
		QStringList Params;
		Params.append("run_setup");
		Params.append(QString(FilePath).replace("/", "\\"));
#ifndef _DEBUG_
		Params.append("/embedded");
#else
		Params.append("/pause");
#endif

		int ExitCode = 0;
		if (m_pInstance->RunUpdUtil(Params, 1, false, &ExitCode))
			return true;
		// else fallback to ShellExecuteEx
		if (theConf->GetBool("Options/UpdateNoFallback", false))
			return false;
	}

	std::wstring wFile = QString(FilePath).replace("/", "\\").toStdWString();
	std::wstring wParams;
	if(m_pInstance->IsPortable())
		wParams = L"/PORTABLE=1";
#ifndef _DEBUG
	else
		wParams = L"/SILENT";
#endif

	return RunAsAdmin(wFile, wParams);
#else
	return {};
#endif
}

bool COnlineUpdater::HandleUserMessage(const QVariantMap& Data)
{
	QString UserMsg = Data["userMsg"].toString();
	if (!UserMsg.isEmpty())
	{
		QString MsgHash = QCryptographicHash::hash(Data["userMsg"].toByteArray(), QCryptographicHash::Md5).toHex().left(8);
		if (!m_IgnoredUpdates.contains(MsgHash))
		{
			QString FullMessage = UserMsg;
			QString InfoUrl = Data["infoUrl"].toString();
			if (!InfoUrl.isEmpty())
				FullMessage += tr("<p>Do you want to go to the <a href=\"%1\">info page</a>?</p>").arg(InfoUrl);

			CCheckableMessageBox mb(MainWindow());
			mb.setWindowTitle(AppName());

			QByteArray MsgIcon = QByteArray::fromBase64(Data["msgIcon"].toByteArray());
			if (!MsgIcon.isEmpty())
			{
				QPixmap pixmap;
				pixmap.loadFromData(MsgIcon, "PNG");
				mb.setIconPixmap(pixmap);
			}
			else
			{
				QIcon ico(AppIcon());
				mb.setIconPixmap(ico.pixmap(64, 64));
			}

			//mb.setTextFormat(Qt::RichText);
			mb.setText(UserMsg);
			mb.setCheckBoxText(tr("Don't show this announcement in the future."));

			if (!InfoUrl.isEmpty()) {
				mb.setStandardButtons(QDialogButtonBox::Yes | QDialogButtonBox::No);
				mb.setDefaultButton(QDialogButtonBox::Yes);
			}
			else
				mb.setStandardButtons(QDialogButtonBox::Ok);

			mb.exec();

			if (mb.isChecked())
				theConf->SetValue("Options/IgnoredUpdates", m_IgnoredUpdates << MsgHash);

			if (mb.clickedStandardButton() == QDialogButtonBox::Yes)
			{
				QDesktopServices::openUrl(InfoUrl);
			}

			return true;
		}
	}
	return false;
}

QString COnlineUpdater::PendingUpdate()
{
	return theConf->GetString("Updater/PendingUpdate");
}

bool COnlineUpdater::IsInstallerReady()
{
	QString FilePath = theConf->GetString("Updater/InstallerPath");
	return !FilePath.isEmpty() && QFile::exists(FilePath);
}

QString COnlineUpdater::InstallerVersion()
{
	return theConf->GetString("Updater/InstallerVersion");
}

QString COnlineUpdater::UpdateVersion()
{
	return theConf->GetString("Updater/UpdateVersion");
}

QString COnlineUpdater::InstallDir() const
{
	return QApplication::applicationDirPath();
}

QString COnlineUpdater::GetUpdateDir(bool bCreate)
{
	QString TempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
	if (TempDir.right(1) != "/")
		TempDir += "/";
	TempDir += m_pInstance->UpdateDirName();
	// Note: must not end with a /
	if(bCreate)
		QDir().mkpath(TempDir);
	return TempDir;
}

QString COnlineUpdater::MakeVersionStr(const QVariantMap& Data)
{
	QString Str = Data["version"].toString();
	int iUpdate = Data["update"].toInt();
	if (iUpdate) Str += QChar('a' + (iUpdate - 1));
	return Str;
}

QString COnlineUpdater::ParseVersionStr(const QString& Str, int* pUpdate)
{
	int pos = Str.indexOf(QRegularExpression("[a-zA-Z]"));
	if (pos == -1)
		return Str;
	QString Ver = Str.left(pos);
	if (pUpdate) {
		QString Tmp = Str.mid(pos);
		*pUpdate = Tmp[0].toLatin1() - 'a' + 1;
	}
	return Ver;
}

QString COnlineUpdater::GetCurrentVersion()
{
	return m_pInstance->Version();
}

int COnlineUpdater::GetCurrentUpdate()
{
	int iUpdate = 0;
	QString Version = ParseVersionStr(theConf->GetString("Updater/CurrentUpdate", 0), &iUpdate);
	int iBuild = m_pInstance->VersionUpdate();
	if(Version != GetCurrentVersion() || iUpdate < iBuild)
		iUpdate = iBuild;
	return iUpdate;
}

quint32 COnlineUpdater::CurrentVersion()
{
	return VersionToInt(GetCurrentVersion());
}

quint32 COnlineUpdater::VersionToInt(const QString& VersionStr)
{
	quint32 Version = 0;
	QStringList Nums = VersionStr.split(".");
	for (int i = 0, Bits = 24; i < Nums.count() && Bits >= 0; i++, Bits -= 8)
		Version |= (Nums[i].toInt() & 0xFF) << Bits;
	return Version;
}

bool COnlineUpdater::IsVersionNewer(const QString& VersionStr)
{
	if (VersionStr.isEmpty())
		return false;

	QString InsiderDate = m_pInstance->InsiderDate();
	if (!InsiderDate.isEmpty())
	{
		QString sVersion = VersionStr;
		if (sVersion.length() > 4 && sVersion[4] == ' ') sVersion[4] = '0';
		QDateTime VersionDate = QDateTime::fromString(sVersion, "MMM dd yyyy");

		sVersion = InsiderDate;
		if (sVersion.length() > 4 && sVersion[4] == ' ') sVersion[4] = '0';
		QDateTime BuildDate = QDateTime::fromString(sVersion, "MMM dd yyyy");

		return (VersionDate > BuildDate);
	}

	return VersionToInt(VersionStr) > CurrentVersion();
}
