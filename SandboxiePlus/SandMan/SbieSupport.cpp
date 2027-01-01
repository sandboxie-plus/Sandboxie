#include "stdafx.h"
#include "SbieSupport.h"
#include "SandMan.h"
#include "Brand.h"
#include "../Support/SupportDialog.h"
#include "Windows/SettingsWindow.h"
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/CheckableMessageBox.h"
#include "../../SandboxieTools/UpdUtil/UpdUtil.h"
#include <QCryptographicHash>
#include <map>
#include <mutex>
#ifdef _WIN32
#include <windows.h>
#endif

//
// Sandboxie-Plus in the Support library (..\Support): what the shared
// updater and certificate classes ask the product. The texts are the ones
// Sandboxie-Plus always had; the rest goes to the driver and SbieSvc
// (theAPI), as before.
//

/////////////////////////////////////////////////////////////////////////////////////////////////
// CSbieUpdater
//

CSbieUpdater::CSbieUpdater(QObject* parent)
	: COnlineUpdater(parent)
{
	Init();
}

QString CSbieUpdater::Text(EText Id) const
{
	switch (Id)
	{
	case eAskCheck:			return tr("Do you want to check if there is a new version of Sandboxie-Plus?");
	case eUpToDate:			return tr("No new updates found, your Sandboxie-Plus is up-to-date.\n"
								"\nNote: The update check is often behind the latest GitHub release to ensure that only tested updates are offered.");
	case eNewVersion:		return tr("<p>There is a new version of Sandboxie-Plus available.<br /><font color='red'><b>New version:</b></font> <b>%1</b></p>");
	case eInstallerReady:	return tr("<p>A new Sandboxie-Plus installer has been downloaded to the following location:</p><p><a href=\"%2\">%1</a></p><p>Do you want to begin the installation? If any programs are running sandboxed, they will be terminated.</p>");
	case eUpdatesReady:		return tr("<p>Updates for Sandboxie-Plus have been downloaded.</p><p>Do you want to apply these updates? If any programs are running sandboxed, they will be terminated.</p>");
	case eCertExpiredUpdate: return tr("Your Sandboxie-Plus supporter certificate is expired, however for the current build you are using it remains active, when you update to a newer build exclusive supporter features will be disabled.\n\n"
								"Do you still want to update?");
	}
	return QString();
}

QString CSbieUpdater::Software() const		{ return MY_UPDATE_SOFTWARE; }
QString CSbieUpdater::ServiceUrl() const	{ return "https://" MY_UPDATE_DOMAIN; }
QIcon CSbieUpdater::AppIcon() const			{ return QIcon(BrandAppIcon()); }
QWidget* CSbieUpdater::MainWindow() const	{ return theGUI; }

QString CSbieUpdater::Version() const
{
	return QString::number(VERSION_MJR) + "." + QString::number(VERSION_MIN) + "." + QString::number(VERSION_REV);
}

int CSbieUpdater::VersionUpdate() const
{
	return VERSION_UPD;
}

QString CSbieUpdater::InsiderDate() const
{
#if defined(INSIDER_BUILD) && !defined(_DEBUG)
	return QString(__DATE__);
#else
	return QString();
#endif
}

QString CSbieUpdater::DisplayVersion() const
{
	return theGUI->GetVersion(true);
}

bool CSbieUpdater::GetSecureValue(const QString& Name, void* pData, int Size) const
{
	return !theAPI->GetSecureParam(Name, pData, Size).IsError();
}

void CSbieUpdater::SetSecureValue(const QString& Name, const void* pData, int Size)
{
	theAPI->SetSecureParam(Name, pData, Size);
}

quint32 CSbieUpdater::UserHash() const
{
	return theAPI->GetUserSettings()->GetName().mid(13).toInt(NULL, 16);
}

bool CSbieUpdater::RunUpdUtil(const QStringList& Params, int Elevate, bool Wait, int* pExitCode)
{
#ifdef _WIN32
	SB_RESULT(int) Result = theAPI->RunUpdateUtility(Params, Elevate, Wait);
	if (Result.IsError())
		return false;
	if (pExitCode)
		*pExitCode = Result.GetValue();
	return true;
#else
	return false;
#endif
}

bool CSbieUpdater::IsPortable() const
{
	return theGUI->IsFullyPortable();
}

quint16 CSbieUpdater::UiLanguageId() const
{
	return (quint16)theGUI->m_LanguageId;
}

bool CSbieUpdater::CanInstallNow() const
{
	// wait for no processes running in the boxes
	return theAPI->IsConnected() && theAPI->GetAllProcesses().isEmpty();
}

void CSbieUpdater::BeforeInstall(EUpdateScope Scope)
{
	if (Scope != eMeta)
		theAPI->TerminateAll();
}

void CSbieUpdater::AfterUpdate(EUpdateScope Scope)
{
	if (Scope == eTmpl || Scope == eMeta)
		theAPI->ReloadConfig();
	else if (Scope == eFull)
		QApplication::quit();
	else
		theGUI->ConnectSbie();
}

COnlineUpdater::EUpdateScope CSbieUpdater::GetFileScope(const QString& Path) const
{
#ifdef _WIN32 // LINUX-TODO: not ported
	static const WCHAR CoreFiles[] = SCOPE_CORE_FILES;
	static const WCHAR LangFiles[] = SCOPE_LANG_FILES;
	static const WCHAR TmplFiles[] = SCOPE_TMPL_FILES;

	auto WildMatch = [Path](const WCHAR* pFiles) {
		for (const WCHAR* pFile = pFiles; *pFile; pFile += wcslen(pFile) + 1) {
			QString WC = QRegularExpression::wildcardToRegularExpression(QString::fromWCharArray(pFile));
			QRegularExpression RegExp(WC, QRegularExpression::CaseInsensitiveOption);
			if (RegExp.match(Path).hasMatch())
				return true;
		}
		return false;
	};

	if (WildMatch(CoreFiles))
		return eCore;
	if (WildMatch(TmplFiles) || WildMatch(LangFiles))
		return eMeta;
	// unknown files are handled the same as known Plus files
	return eFull;
#else
	return {};
#endif
}

void CSbieUpdater::HandleReply(const QVariantMap& Data)
{
#ifdef _WIN32 // LINUX-TODO: not ported
	// the certificate block list, signed: kept by the driver
	if (Data.contains("cbl"))
	{
		QVariantMap CertBL = Data["cbl"].toMap();
		QByteArray BlockList0 = CertBL["list"].toByteArray();
		QByteArray BlockListSig0 = QByteArray::fromHex(CertBL["sig"].toByteArray());

		if (theAPI->TestSignature(BlockList0, BlockListSig0))
		{
			std::string BlockList;
			BlockList.resize(qMax(0x10000, BlockList0.size()), 0); // 64 kb should be enough
			static quint32 BlockListLen = 0;
			if (BlockListLen == 0) {
				SB_STATUS Status = theAPI->GetSecureParam("CertBlockList", (void*)BlockList.c_str(), BlockList.size(), &BlockListLen, true);
				//BlockList.resize(BlockListLen);
				if (Status.IsError()) // error
					BlockListLen = 0;
			}

			if (BlockListLen < BlockList0.size())
			{
				theAPI->SetSecureParam("CertBlockList", BlockList0, BlockList0.size());
				theAPI->SetSecureParam("CertBlockListSig", BlockListSig0, BlockListSig0.size());
				BlockListLen = BlockList0.size();
				//BlockList = BlockList0;

				theGUI->ReloadCert();
			}
		}
		else
		{
			Q_ASSERT(0);
		}
	}
#endif
}

QList<COnlineUpdater::SUpdateOption> CSbieUpdater::UpdateOptions() const
{
	QList<SUpdateOption> Options;
	Options.append(SUpdateOption{ "Options/CheckForIssues", tr("Keep Troubleshooting scripts up to date"), true, 2 });
	Options.append(SUpdateOption{ "Options/CheckForAddons", tr("Keep add-on list up to date"), false, 2 });
	return Options;
}

void CSbieUpdater::ShowProgress(const CUpdaterProgressPtr& pProgress, const QString& Message)
{
	CSbieProgressPtr pSbieProgress = CSbieProgressPtr(new CSbieProgress());
	connect(pProgress.data(), &CUpdaterProgress::Message, pSbieProgress.data(), &CSbieProgress::ShowMessage);
	connect(pProgress.data(), &CUpdaterProgress::Progress, pSbieProgress.data(), &CSbieProgress::SetProgress);
	CUpdaterProgress* pRaw = pProgress.data();
	connect(pRaw, &CUpdaterProgress::Finished, pSbieProgress.data(), [pRaw, pSbieProgress]() {
		QString Error = pRaw->GetError();
		pSbieProgress->Finish(Error.isEmpty() ? SB_OK : SB_ERR(SB_OtherError, QVariantList() << Error));
	});
	connect(pSbieProgress.data(), &CSbieProgress::Canceled, pRaw, &CUpdaterProgress::Cancel);
	theGUI->AddAsyncOp(pSbieProgress);
	pSbieProgress->ShowMessage(Message);
}

void CSbieUpdater::Log(const QString& Message, bool bNotify)
{
	theGUI->OnLogMessage(Message, bNotify);
}

void CSbieUpdater::Process()
{
	COnlineUpdater::Process();

#ifdef _WIN32 // LINUX-TODO: not ported
	// No update checks, but a certificate: the compatibility templates are kept current all the same
	int iCheckUpdates = theConf->GetInt("Options/CheckForUpdates", 2);
	if (iCheckUpdates == 0 && g_CertInfo.active)
	{
		int UpdateInterval = theConf->GetInt("Options/UpdateInterval", UPDATE_INTERVAL); // in seconds
		QDateTime CurretnDate = QDateTime::currentDateTime();
		time_t NextUpdateCheck = theConf->GetUInt64("Options/NextCheckForUpdates", 0);

		QDateTime LastUpdateDate = COnlineUpdater::GetLastUpdateDate();
		int DaysSinceUpdate = LastUpdateDate.daysTo(CurretnDate);
		if (DaysSinceUpdate > 90 && CurretnDate.toSecsSinceEpoch() >= NextUpdateCheck && m_JobQueue.isEmpty())
		{
			bool bCheck = true;
			if (theConf->GetInt("Options/AutoUpdateTemplates", -1) != 1)
			{
				bool State = false;
				if (CCheckableMessageBox::question(theGUI, "Sandboxie-Plus", tr("To ensure optimal compatibility with your software, Sandboxie needs to update its compatibility templates. Do you want to proceed?")
					, tr("Enable auto template updates"), &State, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::Yes, QMessageBox::Information) == QDialogButtonBox::No)
					bCheck = false;
				if (State)
					theConf->SetValue("Options/AutoUpdateTemplates", 1);
			}
			theConf->SetValue("Options/NextCheckForUpdates", CurretnDate.addSecs(UpdateInterval).toSecsSinceEpoch());
			if (bCheck)
				UpdateTemplates();
		}
	}
#endif
}

void CSbieUpdater::UpdateTemplates()
{
	QVariantMap Params;
	GetUpdates(this, SLOT(OnUpdateDataTmpl(const QVariantMap&, const QVariantMap&)), Params);
}

void CSbieUpdater::OnUpdateDataTmpl(const QVariantMap& Data, const QVariantMap& Params)
{
	QVariantMap Release = Data["release"].toMap();

	QByteArray TemplatesHash;
	foreach(const QVariant vFile, Release["files"].toList()) {
		QVariantMap File = vFile.toMap();
		if (File["path"].toString() == "Templates.ini")
			TemplatesHash = QByteArray::fromHex(File["hash"].toByteArray());
	}
	if (TemplatesHash.isEmpty())
		return; // fine not found

	QCryptographicHash qHash(QCryptographicHash::Sha256);
	QFile qFile(QApplication::applicationDirPath() + "\\Templates.ini");
	if (qFile.open(QFile::ReadOnly)) {
		qHash.addData(&qFile);
		qFile.close();
	}
	if (qHash.result() == TemplatesHash)
		return; // no update

	if (QMessageBox::question(theGUI, "Sandboxie-Plus", tr("There is a new Templates.ini available, do you want to download it?"), QMessageBox::Yes, QMessageBox::No) != QMessageBox::Yes)
		return;

	DownloadUpdate(Release, eTmpl, true);
}

/////////////////////////////////////////////////////////////////////////////////////////////////
// CSbieCert
//

static void InitCertSlot();

QString CSbieCert::Text(EText Id) const
{
	switch (Id)
	{
	case eNotACertificate:		return tr("This does not look like a certificate. Please enter the entire certificate, not just a portion of it.");
	case eNotForThisBuild:		return tr("This certificate is unfortunately not valid for the current build, you need to get a new certificate or downgrade to an earlier build.");
	case eExpiredButActive:		return tr("Although this certificate has expired, for the currently installed version plus features remain enabled. However, you will no longer have access to Sandboxie-Live services, including compatibility updates and the online troubleshooting database.");
	case eExpired:				return tr("This certificate has unfortunately expired, you need to get a new certificate.");
	case eEvalApplied:			return tr("The evaluation certificate has been successfully applied. Enjoy your free trial!");
	case eThankYou:				return tr("Thank you for supporting the development of Sandboxie-Plus.");
	case eRefreshQuestion:		return tr("A mandatory security update for your Sandboxie-Plus Supporter Certificate is required. Would you like to download the updated certificate now?");
	case eEvalTitle:			return tr("Sandboxie-Plus - Get EVALUATION Certificate");
	case eEvalQuestion:			return tr("Please enter your email address to receive a free %1-day evaluation certificate, which will be issued to %2 and locked to the current hardware.\n"
									"You can request up to %3 evaluation certificates for each unique hardware ID.");
	case eNotValid:				return tr("The support certificate is not valid.\nError: %1");
	case eBlocked:				return tr("The certificate you are attempting to use has been blocked, meaning it has been invalidated for cause. Any attempt to use it constitutes a breach of its terms of use!");

	case eLogEvalExpired:		return tr("The evaluation period has expired!!!");
	case eLogNotForThisBuild:	return tr("The supporter certificate is not valid for this build, please get an updated certificate");
	case eLogExpired:			return tr("The supporter certificate has expired%1, please get an updated certificate");
	case eLogStillValid:		return tr(", but it remains valid for the current build");
	case eLogExpiresSoon:		return tr("The supporter certificate will expire in %1 days, please get an updated certificate");

	case ePageTitle:			return tr("Sandboxie Support");
	case eVersion:				return tr("Sandboxie-Plus Version: %1").arg(theGUI->GetVersion());
	case eSerialNotOurs:		return tr("This does not look like a Sandboxie-Plus Serial Number.<br />"
									"If you have attempted to enter the UpdateKey or the Signature from a certificate, "
									"that is not correct, please enter the entire certificate into the text area above instead.");
	case eUpgradeKeyNoCert:		return tr("You are attempting to use a feature Upgrade-Key without having entered a pre-existing supporter certificate. "
									"Please note that this type of key (<b>as it is clearly stated in bold on the website</b>) requires you to have a pre-existing valid supporter certificate; it is useless without one."
									"<br />If you want to use the advanced features, you need to obtain both a standard certificate and the feature upgrade key to unlock advanced functionality.");
	case eRenewKeyNoCert:		return tr("You are attempting to use a Renew-Key without having entered a pre-existing supporter certificate. "
									"Please note that this type of key (<b>as it is clearly stated in bold on the website</b>) requires you to have a pre-existing valid supporter certificate; it is useless without one.");
	case ePageExpired:			return tr("This supporter certificate has expired, please <a href=\"%1\">get an updated certificate</a>.");
	case ePageExpiredButActive:	return tr("<br /><font color='red'>For the current build Plus features remain enabled</font>, but you no longer have access to Sandboxie-Live services, including compatibility updates and the online troubleshooting database.");
	case ePageExpiresSoon:		return tr("This supporter certificate will <font color='red'>expire in %1 days</font>, please <a href=\"%2\">get an updated certificate</a>.");
	case ePageEvalUsedUp:		return tr("<b>You have used %1/%2 evaluation certificates. No more free certificates can be generated.</b>");
	case ePageEvalOffer:		return tr("<b><a href=\"_\">Get a free evaluation certificate</a> and enjoy all premium features for %1 days.</b>");
	case ePageEvalTooltip:		return tr("You can request a free %1-day evaluation certificate up to %2 times per hardware ID.");
	case ePageSupport:			return tr("Keeping Sandboxie up to date with the rolling releases of Windows and compatible with all web browsers is a never-ending endeavor. You can support the development by <a href=\"https://sandboxie-plus.com/go.php?to=sbie-contribute\">directly contributing to the project</a>, showing your support by <a href=\"https://sandboxie-plus.com/go.php?to=sbie-obtain-cert\">purchasing a supporter certificate</a>, becoming a patron by <a href=\"https://sandboxie-plus.com/go.php?to=patreon\">subscribing on Patreon</a>, or through a <a href=\"https://sandboxie-plus.com/go.php?to=donate\">PayPal donation</a>.<br />Your support plays a vital role in the advancement and maintenance of Sandboxie.");
	case ePageSupportCert:		return tr("Supporters of the Sandboxie-Plus project can receive a <a href=\"https://sandboxie-plus.com/go.php?to=sbie-cert\">supporter certificate</a>. It's like a license key but for awesome people using open source software. :-)");
	case ePageCertGuide:		return tr("<a href=\"https://sandboxie-plus.com/go.php?to=sbie-use-cert\">Certificate usage guide</a>");
	case ePageSerial:			return tr("Retrieve/Upgrade/Renew certificate using Serial Number");
	case ePageNoCheck:			return tr("In the future, don't notify about certificate expiration");
	case ePageRenewUrl:			return "https://sandboxie-plus.com/go.php?to=sbie-renew-cert";
	case ePageInsiderInfo:		return tr("More about the <a href=\"https://sandboxie-plus.com/go.php?to=sbie-insider\">Insider Channel</a>");

	case eUpdPageTitle:			return tr("Sandboxie Updater");
	case eUpdCheck:				return tr("Check periodically for new Sandboxie-Plus versions");
	case eUpdCertRequired:		return tr("Supporter certificate required for access");
	case eUpdCertForAuto:		return tr("Supporter certificate required for automation");
	case eUpdDownloadPage:		return "https://sandboxie-plus.com/go.php?to=sbie-get";

	case eReminderTitle:		return tr("Sandboxie-Plus - Support Reminder");
	case eReminderGetCertUrl:	return "https://sandboxie-plus.com/go.php?to=sbie-get-cert";
	}
	return QString();
}

QString CSbieCert::CertificatePath() const
{
#ifdef _WIN32
	if (theAPI && theAPI->IsConnected())
		return theAPI->GetSbiePath() + "\\Certificate.dat";
#elif defined(PRODUCT_WINEBOXIE) || defined(PRODUCT_SANDBOXIE_LINUX)
	// beside the programs, as on Windows (BoxEngine/Cert.h, CertFilePath)
	if (theAPI)
		return theAPI->CertificateFile();
#endif
	return QString();
}

bool CSbieCert::StoreCertificate(const QByteArray& Certificate)
{
	// The same on Linux: SetDatFile writes Certificate.dat beside the programs (through pkexec where
	// they are installed, in a folder of root's) and ReloadCert checks it with BoxEngine/Cert.cpp
	// (QBubbleAPI/BubbleCert.cpp)
	SB_STATUS Status = theAPI->SetDatFile("Certificate.dat", Certificate);
	return Status;
}

bool CSbieCert::CanApplyCertificate() const
{
	return theAPI->IsConnected();
}

quint32 CSbieCert::VerifyCertificate()
{
	SB_STATUS Status = theAPI->ReloadCert();

	theAPI->GetDriverInfo(-1, &g_CertInfo.State, sizeof(g_CertInfo.State));

	if (!Status.IsError())
	{
		quint8 CertBlocked = 0;
		theAPI->GetSecureParam("CertBlocked", &CertBlocked, sizeof(CertBlocked));
		if (CertBlocked) {
			if (g_CertInfo.type == eCertEvaluation)
				g_CertInfo.active = 0; // no eval when cert blocked
			else {
				CertBlocked = 0;
				theAPI->SetSecureParam("CertBlocked", &CertBlocked, sizeof(CertBlocked));
			}
		}
		return CERT_STATUS_OK;
	}

	if (Status.GetStatus() == CERT_STATUS_CONTENT_BLOCKED)
	{
		quint8 CertBlocked = 1;
		theAPI->SetSecureParam("CertBlocked", &CertBlocked, sizeof(CertBlocked));
	}

	return Status.GetStatus();
}

QString CSbieCert::GetHwId() const
{
	// (Linux too: the hardware id is the stand-in, CBubbleAPI::GetDriverInfo(-2))
	wchar_t uuid_str[40];
	if (!theAPI->GetDriverInfo(-2, uuid_str, sizeof(uuid_str)))
		return QString();
	return QString::fromWCharArray(uuid_str);
}

void CSbieCert::OnCertificateLoaded()
{
	if (CERT_IS_TYPE(g_CertInfo, eCertBusiness))
		InitCertSlot();
}

QString CSbieCert::CertOptions(QString* pToolTip) const
{
	QStringList Options;
	if (g_CertInfo.opt_sec) Options.append("SBox");
	else Options.append(QString("<font color='gray'>SBox</font>"));
	if (g_CertInfo.opt_enc) Options.append("EBox");
	else Options.append(QString("<font color='gray'>EBox</font>"));
	if (g_CertInfo.opt_net) Options.append("NetI");
	else Options.append(QString("<font color='gray'>NetI</font>"));
	if (g_CertInfo.opt_desk) Options.append("Desk");
	else Options.append(QString("<font color='gray'>Desk</font>"));

	if (pToolTip) {
		QStringList OptionsEx;
		OptionsEx.append(tr("Security/Privacy Enhanced & App Boxes (SBox): %1").arg(g_CertInfo.opt_sec ? tr("Enabled") : tr("Disabled")));
		OptionsEx.append(tr("Encrypted Sandboxes (EBox): %1").arg(g_CertInfo.opt_enc ? tr("Enabled") : tr("Disabled")));
		OptionsEx.append(tr("Network Interception (NetI): %1").arg(g_CertInfo.opt_net ? tr("Enabled") : tr("Disabled")));
		OptionsEx.append(tr("Sandboxie Desktop (Desk): %1").arg(g_CertInfo.opt_desk ? tr("Enabled") : tr("Disabled")));
		*pToolTip = OptionsEx.join("\n");
	}

	return tr("Options: %1").arg(Options.join(", "));
}

bool CSbieCert::IsDarkTheme() const
{
	return theGUI->m_DarkTheme;
}

void CSbieCert::OpenUrl(const QString& Url)
{
	theGUI->OpenUrl(Url);
}

void COptionsWindow__AddCertIcon(QWidget* pOriginalWidget, bool bAdvanced = false);	// OptionsWindow.cpp

void CSbieCert::AddCertIcon(QWidget* pWidget)
{
	COptionsWindow__AddCertIcon(pWidget);
}

bool CSbieCert::CheckCertificate(QWidget* pWidget, int iType)
{
	QString Message;
	if (iType == 1 || iType == 2)
	{
		if (iType == 1 ? g_CertInfo.opt_enc : g_CertInfo.opt_net)
			return true;

		Message = tr("The selected feature requires an <b>advanced</b> supporter certificate.");
		if (iType == 2 && CERT_IS_TYPE(g_CertInfo, eCertPatreon))
			Message.append(tr("<br />you need to be on the Great Patreon level or higher to unlock this feature."));
		else if (g_CertInfo.active)
			Message.append(tr("<br /><a href=\"https://sandboxie-plus.com/go.php?to=sbie-upgrade-cert\">Upgrade your Certificate</a> to unlock advanced features."));
		else
			Message.append(tr("<br /><a href=\"https://sandboxie-plus.com/go.php?to=sbie-get-cert\">Become a project supporter</a>, and receive a <a href=\"https://sandboxie-plus.com/go.php?to=sbie-cert\">supporter certificate</a>"));
	}
	else
	{
		if (iType == -1 ? g_CertInfo.active : g_CertInfo.opt_sec)
			return true;

		if(iType == 2)
			Message = tr("The selected feature set is only available to project supporters.<br />"
				"<a href=\"https://sandboxie-plus.com/go.php?to=sbie-get-cert\">Become a project supporter</a>, and receive a <a href=\"https://sandboxie-plus.com/go.php?to=sbie-cert\">supporter certificate</a>");
		else
			Message = tr("The selected feature set is only available to project supporters. Processes started in a box with this feature set enabled without a supporter certificate will be terminated after 5 minutes.<br />"
				"<a href=\"https://sandboxie-plus.com/go.php?to=sbie-get-cert\">Become a project supporter</a>, and receive a <a href=\"https://sandboxie-plus.com/go.php?to=sbie-cert\">supporter certificate</a>");
	}

	QMessageBox msgBox(pWidget);
	msgBox.setTextFormat(Qt::RichText);
	msgBox.setIcon(QMessageBox::Information);
	msgBox.setWindowTitle("Sandboxie-Plus");
	msgBox.setText(Message);
	msgBox.setStandardButtons(QMessageBox::Ok);
	msgBox.exec();
	/*msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
	if (msgBox.exec() == QDialogButtonBox::Yes) {
		OpenUrl(QUrl("https://sandboxie-plus.com/go.php?to=sbie-get-cert"));
	}*/

	return false;
}

/////////////////////////////////////////////////////////////////////////////////////////////////
// The seats of a business certificate
//

std::wstring g_SlotName;
#ifdef _WIN32
HANDLE g_MailThread = NULL;
wchar_t g_MyName[MAX_COMPUTERNAME_LENGTH + 1];
#endif
bool g_MailRun = false;
quint64 g_LastSlotScan = 0;
std::map<std::wstring, quint64> g_CertUsers;
std::mutex g_CertUsersLock;
int g_CertAmount = 0;

// The seats of a certificate (AMOUNT): the instances on the network that use
// the same one are counted through a mailslot. Windows only, and by decision,
// not for want of a port (2026-12-07): on Linux a certificate's seats are not
// counted. On Windows it is best effort too, mailslots being deprecated.
// CountSeats() is 0 there and g_CertAmount stays 0, so nothing ever exceeds.
void SlotSend(const std::wstring& message)
{
#ifdef _WIN32 // Windows only, see above SlotSend
	std::wstring strSlotName = L"\\\\*\\mailslot\\" + g_SlotName;
    HANDLE hSlot = CreateFileW(strSlotName.c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ,
        (LPSECURITY_ATTRIBUTES) NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        (HANDLE) NULL);
    if (hSlot == INVALID_HANDLE_VALUE)
    {
		//GetLastError();
		return;
    }

    DWORD cbWritten;
	WriteFile(hSlot, message.c_str(), (DWORD)(message.size() + 1) * sizeof(wchar_t), &cbWritten, NULL);

	CloseHandle(hSlot);
#endif
}

void CleanUpSeats()
{
#ifdef _WIN32 // Windows only, see above SlotSend
	std::lock_guard<std::mutex> lock(g_CertUsersLock);

	for (auto I = g_CertUsers.begin(); I != g_CertUsers.end();) {
		if (I->second + 10 * 1000 < g_LastSlotScan)
			I = g_CertUsers.erase(I);
		else
			++I;
	}
#endif
}

void ScanForSeats()
{
#ifdef _WIN32 // Windows only, see above SlotSend
	if (g_LastSlotScan + 5 * 1000 < GetTickCount64())
		SlotSend(L"?");
#endif
}

int CountSeats()
{
#ifdef _WIN32 // Windows only, see above SlotSend
	std::lock_guard<std::mutex> lock(g_CertUsersLock);
	return g_CertUsers.size();
#else
	return {};
#endif
}

#ifdef _WIN32 // Windows only, see above SlotSend
DWORD WINAPI MailThreadFunc(LPVOID lpParam)
{
	std::wstring strSlotName = L"\\\\.\\mailslot\\" + g_SlotName;
	HANDLE hSlot = CreateMailslotW(strSlotName.c_str(),
        0,                             // no maximum message size
        MAILSLOT_WAIT_FOREVER,         // no time-out for operations
        (LPSECURITY_ATTRIBUTES) NULL); // default security
    if (hSlot == INVALID_HANDLE_VALUE)  {
        //GetLastError()
        return FALSE;
    }

	ScanForSeats();

	int EvalCounter = 0;

	while (g_MailRun)
	{
		DWORD cbMessage;
		DWORD dwMessageCount;
		if(!GetMailslotInfo(hSlot, // mailslot handle
			(LPDWORD)NULL,         // no maximum message size
			&cbMessage,            // size of next message
			&dwMessageCount,       // number of messages
			(LPDWORD)NULL))        // no read time-out
		{
			//GetLastError();
			continue;
		}

		if (cbMessage == MAILSLOT_NO_MESSAGE)
		{
			if (EvalCounter && --EvalCounter == 0) {
				if (CountSeats() > g_CertAmount) {
					QTimer::singleShot(0, theGUI, []() {
						if(!CSbieCert::ShowReminder())
							CSandMan::RequestQuit();
					});
				}
			}

			//printf("Waiting for a message...\n");
			Sleep(100);
			continue;
		}

		DWORD cbRead;
		wchar_t* lpszBuffer = (wchar_t*)GlobalAlloc(GPTR, (cbMessage + 1) * sizeof(wchar_t));
		if (ReadFile(hSlot, lpszBuffer, cbMessage, &cbRead, NULL))
		{
			lpszBuffer[cbRead/sizeof(wchar_t)] = L'\0';
			if (_wcsicmp(lpszBuffer, L"?") == 0)
			{
				if (g_LastSlotScan + 10 * 1000 < GetTickCount64()) {
					CleanUpSeats();
					g_LastSlotScan = GetTickCount64();
					if(g_CertAmount)
						EvalCounter = 30; // 3 sec
				}

				SlotSend(g_MyName);
			}
			else
			{
				std::lock_guard<std::mutex> lock(g_CertUsersLock);
				g_CertUsers[lpszBuffer] = GetTickCount64();
			}
		}
		GlobalFree((HGLOBAL)lpszBuffer);
	}

	return TRUE;
}
#endif

static void InitCertSlot()
{
#ifdef _WIN32 // Windows only, see above SlotSend
	DWORD dwSize = ARRSIZE(g_MyName);
	GetComputerNameW(g_MyName, &dwSize);

	if (g_MailRun) {
		g_MailRun = false;
		if (WaitForSingleObject(g_MailThread, 10 * 1000) != WAIT_OBJECT_0)
			TerminateThread(g_MailThread, -2);
		g_MailThread = NULL;
	}

	auto CertData = GetArguments(g_Certificate, L'\n', L':');
	QString UpdateKey = CertData.value("UPDATEKEY");
	g_SlotName = L"sbie-plus_" + UpdateKey.toStdWString();
	g_CertAmount = CertData.value("AMOUNT").toInt();

	g_MailRun = true;
	g_MailThread = CreateThread(NULL, 0, MailThreadFunc, NULL, 0, NULL);
#endif
}

/////////////////////////////////////////////////////////////////////////////////////////////////
// The support reminder (..\Support\SupportDialog): when it is due and what it says
//

#ifdef _DEBUG
#undef INSIDER_BUILD
#endif

bool CSbieCert::m_ReminderShown = false;

QDateTime CSbieCert::GetInstallationDate()
{
	time_t InstalDate = 0;
	theAPI->GetSecureParam("InstallationDate", &InstalDate, sizeof(InstalDate));

	time_t CurrentDate = QDateTime::currentDateTimeUtc().toSecsSinceEpoch();
	if (InstalDate == 0 || InstalDate > CurrentDate) {
		InstalDate = CurrentDate;
		theAPI->SetSecureParam("InstallationDate", &InstalDate, sizeof(InstalDate));
	}

	return QDateTime::fromSecsSinceEpoch(InstalDate);
}

bool CSbieCert::IsBusinessUse()
{
	if (CERT_IS_TYPE(g_CertInfo, eCertBusiness))
		return true;
    uchar UsageFlags = 0;
	theAPI->GetSecureParam("UsageFlags", &UsageFlags, sizeof(UsageFlags));
	return (UsageFlags & 1) != 0;
}

bool CSbieCert::CheckSupport(bool bOnRun)
{
#ifdef _WIN32 // LINUX-TODO: not ported
	bool NoGo = false;

#ifdef INSIDER_BUILD
	if (g_CertInfo.active) {
		if (!CERT_IS_INSIDER(g_CertInfo)) {
			TArguments args = GetArguments(g_Certificate, L'\n', L':');
			if (args.value("TYPE").contains("PATREON")) {
				if (QMessageBox::question(NULL, "Sandboxie-Plus", tr("This Insider build requires a special certificate of type GREAT_PATREON, PERSONAL-HUGE, or CONTRIBUTOR.\n"
					"If you are a Great Supporter on Patreon already, Sandboxie can check online for an update of your certificate."), QMessageBox::Ok, QMessageBox::Cancel) == QMessageBox::Ok) {
					//theGUI->m_pUpdater->UpdateCert(true);
					if (CERT_IS_INSIDER(g_CertInfo))
						return false;
				}
			}
			else
				QMessageBox::warning(NULL, "Sandboxie-Plus", tr("This Insider build requires a special certificate of type GREAT_PATREON, PERSONAL-HUGE, or CONTRIBUTOR."));
		}
		else
			return false;
	}

	NoGo = true;
#else
	if (g_CertInfo.active)
		return false;

	QDateTime InstallDate = GetInstallationDate();
	bool bOnARM64 = (g_FeatureFlags & CBoxAPI::eSbieFeatureARM64) != 0;

	QDateTime CurretnDate = QDateTime::currentDateTimeUtc();
	int Days = InstallDate.daysTo(CurretnDate);

	quint8 CertBlocked = 0;
	theAPI->GetSecureParam("CertBlocked", &CertBlocked, sizeof(CertBlocked));
	if (CertBlocked)
	{
		QString Message = tr("An attempt was made to use a blocked certificate on this system. This action violates the terms of use for the support certificate. "
			"You must now purchase a valid certificate, as the usage of the free version has been restricted.");

		if (!CSupportDialog::Show(Message, true))
			CSandMan::RequestQuit();
		return true;
	}

	if (Days < 40)
		return false;

	if (IsBusinessUse())
	{
		if (g_CertInfo.expired)
			Days = -g_CertInfo.expirers_in_sec / (24 * 3600);

		NoGo = (Days > 60);

		if (!NoGo && m_ReminderShown && !bOnRun)
			return false;
	}
	else if (!bOnARM64 && !theAPI->GetGlobalSettings()->GetBool("AlwaysShowReminder"))
	{
		// Note: the old sandboxie showed a message after 30 days every 12 hours for 5 seconds

		int Interval = 30 * 24; // in hours

		USHORT ReminderShedule[2 * 11] = {
		//  days,	itnerval,
			730,	     12,
			365,	 1 * 24,
			182,	 5 * 24,
			30,		30 * 24,
			0
		};
		USHORT CurReminderRevision = 1;

		USHORT ReminderRevision = 0;
		theAPI->GetSecureParam("ReminderRevision", &ReminderRevision, sizeof(ReminderRevision));
		if (ReminderRevision < CurReminderRevision) {
			theAPI->SetSecureParam("ReminderShedule", &ReminderShedule, sizeof(ReminderShedule));
			theAPI->SetSecureParam("ReminderRevision", &CurReminderRevision, sizeof(CurReminderRevision));
		}
		else if (ReminderRevision > CurReminderRevision)
			theAPI->GetSecureParam("ReminderShedule", &ReminderShedule, sizeof(ReminderShedule));

		for (USHORT* Cur = ReminderShedule; (ULONG_PTR)Cur < (ULONG_PTR)ReminderShedule + sizeof(ReminderShedule) && *Cur != 0; Cur += 2) {
			if (Days > Cur[0]) {
				if (Cur[1] < Interval) Interval = Cur[1];
				break;
			}
		}

		time_t LastReminder = 0;
		theAPI->GetSecureParam("LastReminder", &LastReminder, sizeof(LastReminder));
		if (LastReminder > 0 && LastReminder < CurretnDate.toSecsSinceEpoch()) {
			if (CurretnDate.toSecsSinceEpoch() - LastReminder < (time_t(Interval) * 3600))
				return false;
		}

#ifndef _DEBUG
		if ((rand() % 5) != 0)
			return false;
#endif
	}
	m_ReminderShown = true;
#endif

	if (!ShowReminder(NoGo))
		CSandMan::RequestQuit();

	return true;
#else
	return {};
#endif
}

bool CSbieCert::ShowReminder(bool NoGo, int Wait)
{
	QDateTime InstallDate = GetInstallationDate();

	int Days = InstallDate.daysTo(QDateTime::currentDateTimeUtc());

	QString Message;

#ifdef INSIDER_BUILD
	if (!CERT_IS_INSIDER(g_CertInfo))
	{
		Message += tr("This is a <a href=\"https://sandboxie-plus.com/go.php?to=sbie-insider\">exclusive Insider build</a> of Sandboxie-Plus it is only available to <a href=\"https://sandboxie-plus.com/go.php?to=patreon\">Patreon Supporters</a> on higher tiers as well as to project contributors and owners of a HUGE supporter certificate.");
	}
	else
#endif
	if (CountSeats() > g_CertAmount)
	{
		Message = tr("The installed supporter certificate allows for <b>%1 seats</b> to be active.<br /><br />").arg(g_CertAmount);

		Message += tr("<b>There seems to be however %1 Sandboxie-Plus instances on your network, <font color='red'>you need to obtain additional <a href=\"https://sandboxie-plus.com/go.php?to=sbie-obtain-cert&tip=more\">support certificates</a></font>.</b><br /><br />").arg(CountSeats());
	}
	else if (IsBusinessUse())
	{
		if (g_CertInfo.expired) {
			Days = -g_CertInfo.expirers_in_sec / (24 * 3600);

			Message = tr("The installed supporter certificate <b>has expired %1 days ago</b> and <a href=\"https://sandboxie-plus.com/go.php?to=sbie-renew-cert\">must be renewed</a>.<br /><br />").arg(Days);
		} else
			Message = tr("<b>You have installed Sandboxie-Plus more than %1 days ago.</b><br /><br />").arg(Days);

		Message += tr("<u>Commercial use of Sandboxie past the evaluation period</u>, requires a valid <a href=\"https://sandboxie-plus.com/go.php?to=sbie-obtain-cert\">support certificate</a>.").arg(Days);
	}
	else
	{
		bool bOnARM64 = (g_FeatureFlags & CBoxAPI::eSbieFeatureARM64) != 0;

		if (g_CertInfo.outdated)
			Message = tr("The installed supporter certificate is <b>outdated</b> and it is <u>not valid for<b> this version</b></u> of Sandboxie-Plus.<br /><br />");
		else if (g_CertInfo.expired)
			Message = tr("The installed supporter certificate is <b>expired</b> and <u>should be renewed</u>.<br /><br />");
		else
			Message = tr("<b>You have been using Sandboxie-Plus for more than %1 days now.</b><br /><br />").arg(Days);

		if (bOnARM64)
			Message += tr("Sandboxie on ARM64 requires a valid supporter certificate for continued use.<br /><br />");
		else
			Message += tr("Personal use of Sandboxie is free of charge on x86/x64, although some functionality is only available to project supporters.<br /><br />");

		if (g_CertInfo.expired)
			Message += tr("Please continue <a href=\"https://sandboxie-plus.com/go.php?to=sbie-renew-cert\">supporting the project</a> "
				"by renewing your <a href=\"https://sandboxie-plus.com/go.php?to=sbie-cert\">supporter certificate</a> and continue using the <b>enhanced functionality</b> in new builds.");
		else
			Message += tr("Sandboxie <u>without</u> a valid supporter certificate will sometimes <b><font color='red'>pause for a few seconds</font></b>. This pause allows you to consider <a href=\"https://sandboxie-plus.com/go.php?to=sbie-obtain-cert\">purchasing a supporter certificate</a> or <a href=\"https://sandboxie-plus.com/go.php?to=sbie-contribute\">earning one by contributing</a> to the project. <br /><br />"
				"A <a href=\"https://sandboxie-plus.com/go.php?to=sbie-cert\">supporter certificate</a> not just removes this reminder, but also enables <b>exclusive enhanced functionality</b> providing better security and compatibility.");
	}

	time_t LastReminder = QDateTime::currentDateTimeUtc().toSecsSinceEpoch();
	theAPI->SetSecureParam("LastReminder", &LastReminder, sizeof(LastReminder));

	return CSupportDialog::Show(Message, NoGo, Wait);
}

void CSbieCert::SetupReminderLogo(QLabel* pLogo) const
{
	pLogo->setStyleSheet("background-image: url(:/Assets/sandboxie-back.png);");
	pLogo->setPixmap(QPixmap::fromImage(QImage(":/Assets/sandboxie-logo.png")));
}

bool CSbieCert::IsAlwaysOnTop() const
{
	return theGUI && theGUI->IsAlwaysOnTop();
}

int CSbieCert::ExecDialog(QDialog* pDialog)
{
	return theGUI ? theGUI->SafeExec(pDialog) : pDialog->exec();
}

void CSbieCert::ShowSupportSettings(QWidget* pParent, std::function<void()> OnClosed)
{
	CSettingsWindow* pSettingsWindow = new CSettingsWindow(pParent);
	pSettingsWindow->showTab("Support", true);
	connect(pSettingsWindow, &CSettingsWindow::Closed, pParent, OnClosed);
}

bool CSbieCert::ReminderSatisfied(QWidget* pParent)
{
#ifdef INSIDER_BUILD
	if (g_CertInfo.active && !CERT_IS_INSIDER(g_CertInfo)) {
		TArguments args = GetArguments(g_Certificate, L'\n', L':');
		if (args.value("TYPE").contains("PATREON")) {
			//theGUI->m_pUpdater->UpdateCert(true);
			if (CERT_IS_INSIDER(g_CertInfo))
				return true;
		}

		QMessageBox::warning(pParent, "Sandboxie-Plus", tr("This Insider build requires a special certificate of type GREAT_PATREON, PERSONAL-HUGE, or CONTRIBUTOR."));
		return false;
	}
#endif
	return g_CertInfo.active;
}
