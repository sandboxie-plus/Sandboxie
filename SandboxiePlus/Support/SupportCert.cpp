// (no precompiled header here: each product's project force-includes its own)
#include "SupportCert.h"
#include "OnlineUpdater.h"
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/Settings.h"
#include "../MiscHelpers/Common/CheckableMessageBox.h"
#include <QApplication>
#include <QMessageBox>
#include <QInputDialog>
#include <QDesktopServices>
#include <QDialog>
#include <QLabel>
#include <QFile>
#include <QDebug>
#ifndef _WIN32
#include <pwd.h>
#include <unistd.h>
#endif

QByteArray g_Certificate;
SCertInfo g_CertInfo = { 0 };

CSupportCert* CSupportCert::m_pInstance = nullptr;

CSupportCert::CSupportCert(QObject* parent)
	: QObject(parent)
{
	m_pInstance = this;
}

CSupportCert::~CSupportCert()
{
	if (m_pInstance == this)
		m_pInstance = nullptr;
}

void CSupportCert::LoadCertificate(QString CertPath)
{
	QString Path = m_pInstance ? m_pInstance->CertificatePath() : QString(); // none yet at the start (main)
	if (!Path.isEmpty())
		CertPath = Path;

	QFile CertFile(CertPath);
	if (CertFile.open(QFile::ReadOnly)) {
		g_Certificate = CertFile.readAll();
		CertFile.close();
	}
}

bool CSupportCert::SetCertificate(const QByteArray& Certificate)
{
	QByteArray Previous = g_Certificate;
	g_Certificate = Certificate;
	if (m_pInstance->StoreCertificate(Certificate))
		return true;
	g_Certificate = Previous; // not stored: the one there stays
	return false;
}

QString CSupportCert::StatusText(quint32 Status) const
{
	switch (Status)
	{
	case 0xC000000DL: /*STATUS_INVALID_PARAMETER*/
	case 0xC0000079L: /*STATUS_INVALID_SECURITY_DESCR:*/
	case 0xC000A000L: /*STATUS_INVALID_SIGNATURE:*/			return tr("The Certificate Signature is invalid!");
	case 0xC0000024L: /*STATUS_OBJECT_TYPE_MISMATCH:*/		return tr("The Certificate is not suitable for this product.");
	case 0xC0000485L: /*STATUS_FIRMWARE_IMAGE_INVALID:*/	return tr("The Certificate is node locked.");
	default:												return QString("0x%1").arg(Status, 8, 16, QChar('0'));
	}
}

quint32 CSupportCert::ReloadCert(QWidget* pWidget)
{
	quint32 Status = m_pInstance->VerifyCertificate();

	if (Status == CERT_STATUS_OK)
		;
	else if (Status == CERT_STATUS_CONTENT_BLOCKED)
		QMessageBox::critical(pWidget, m_pInstance->AppName(), m_pInstance->Text(eBlocked));
	else if (Status != CERT_STATUS_NOT_FOUND)
		QMessageBox::critical(pWidget, m_pInstance->AppName(), m_pInstance->Text(eNotValid).arg(m_pInstance->StatusText(Status)));

#ifdef _DEBUG
	qDebug() << "g_CertInfo" << g_CertInfo.State;
	qDebug() << "g_CertInfo.active" << g_CertInfo.active;
	qDebug() << "g_CertInfo.expired" << g_CertInfo.expired;
	qDebug() << "g_CertInfo.outdated" << g_CertInfo.outdated;
	qDebug() << "g_CertInfo.grace_period" << g_CertInfo.grace_period;
	qDebug() << "g_CertInfo.type" << GetCertType();
	qDebug() << "g_CertInfo.level" << GetCertLevel();
#endif

	if (g_CertInfo.active)
	{
		// behave as if there would be no certificate at all
		if (theConf->GetBool("Debug/IgnoreCertificate", false))
			g_CertInfo.State = 0;
		else
		{
			// simulate certificate being about to expire in 3 days from now
			if (theConf->GetBool("Debug/CertFakeAboutToExpire", false))
				g_CertInfo.expirers_in_sec = 3 * 24 * 3600;

			// simulate certificate having expired but being in the grace period
			if (theConf->GetBool("Debug/CertFakeGracePeriode", false))
				g_CertInfo.grace_period = 1;

			// simulate a subscription type certificate having expired
			if (theConf->GetBool("Debug/CertFakeOld", false)) {
				g_CertInfo.active = 0;
				g_CertInfo.expired = 1;
			}

			// simulate a perpetual use certificate being outside the update window
			if (theConf->GetBool("Debug/CertFakeExpired", false)) {
				// still valid
				g_CertInfo.expired = 1;
			}

			// simulate a perpetual use certificate being outside the update window
			// and having been applied to a version built after the update window has ended
			if (theConf->GetBool("Debug/CertFakeOutdated", false)) {
				g_CertInfo.active = 0;
				g_CertInfo.expired = 1;
				g_CertInfo.outdated = 1;
			}

			int Type = theConf->GetInt("Debug/CertFakeType", -1);
			if (Type != -1)
				g_CertInfo.type = Type << 2;

			int Level = theConf->GetInt("Debug/CertFakeLevel", -1);
			if (Level != -1)
				g_CertInfo.level = Level;
		}
	}

	m_pInstance->OnCertificateLoaded();

	COnlineUpdater* pUpdater = COnlineUpdater::Instance();
	if (pUpdater)
	{
		if (CERT_IS_TYPE(g_CertInfo, eCertEvaluation))
		{
			if (g_CertInfo.expired)
				pUpdater->Log(m_pInstance->Text(eLogEvalExpired));
		}
		else
		{
			if (g_CertInfo.outdated)
				pUpdater->Log(m_pInstance->Text(eLogNotForThisBuild));
			// outdated always implicates it is no longer valid
			else if (g_CertInfo.expired) // may be still valid for the current and older builds
				pUpdater->Log(m_pInstance->Text(eLogExpired)
					.arg(!g_CertInfo.outdated ? m_pInstance->Text(eLogStillValid) : ""));
			else if (g_CertInfo.expirers_in_sec > 0 && g_CertInfo.expirers_in_sec < (60 * 60 * 24 * 30))
				pUpdater->Log(m_pInstance->Text(eLogExpiresSoon).arg(g_CertInfo.expirers_in_sec / (60 * 60 * 24)));
		}
	}

	emit m_pInstance->CertUpdated();

	return Status;
}

void CSupportCert::OpenUrl(const QString& Url)
{
	QDesktopServices::openUrl(Url);
}

QString CSupportCert::UserName() const
{
#ifdef _WIN32
	QString Name = theConf->GetString("User/Name", QString::fromLocal8Bit(qgetenv("USERNAME")));
#else
	// the user's full name as the system has it (passwd's comment, up to the first comma), else the login: a certificate has to name someone
	QString Name = theConf->GetString("User/Name");
	if (Name.isEmpty()) {
		struct passwd* pw = getpwuid(getuid());
		if (pw && pw->pw_gecos)
			Name = QString::fromLocal8Bit(pw->pw_gecos).section(',', 0, 0).trimmed();
		if (Name.isEmpty())
			Name = QString::fromLocal8Bit(pw && pw->pw_name ? QByteArray(pw->pw_name) : qgetenv("USER"));
	}
#endif
	return Name;
}

void CSupportCert::StartEval(QWidget* parent, QObject* receiver, const char* member)
{
	QString Name = m_pInstance->UserName();

	QString eMail = QInputDialog::getText(parent, m_pInstance->Text(eEvalTitle), m_pInstance->Text(eEvalQuestion)
		.arg(m_pInstance->EvalDays()).arg(Name).arg(EVAL_MAX), QLineEdit::Normal, theConf->GetString("User/eMail"));
	if (eMail.isEmpty()) return;
	theConf->SetValue("User/eMail", eMail);

	QVariantMap Params;
	Params["eMail"] = eMail;
	Params["Name"] = Name;

	COnlineUpdater* pUpdater = COnlineUpdater::Instance();
	CUpdaterProgressPtr pProgress = pUpdater->GetSupportCert("", receiver, member, Params);
	pUpdater->ShowProgress(pProgress, tr("Retrieving certificate..."));
}

QString CSupportCert::GetCertType()
{
	QString CertType;
	if (g_CertInfo.type == eCertContributor)
		CertType = tr("Contributor");
	else if (CERT_IS_TYPE(g_CertInfo, eCertEternal))
		CertType = tr("Eternal");
	else if (g_CertInfo.type == eCertDeveloper)
		CertType = tr("Developer");
	else if (CERT_IS_TYPE(g_CertInfo, eCertBusiness))
		CertType = tr("Business");
	else if (CERT_IS_TYPE(g_CertInfo, eCertPersonal))
		CertType = tr("Personal");
	else if (g_CertInfo.type == eCertGreatPatreon)
		CertType = tr("Great Patreon");
	else if (CERT_IS_TYPE(g_CertInfo, eCertPatreon))
		CertType = tr("Patreon");
	else if (g_CertInfo.type == eCertFamily)
		CertType = tr("Family");
	else if (CERT_IS_TYPE(g_CertInfo, eCertHome))
		CertType = tr("Home");
	else if (CERT_IS_TYPE(g_CertInfo, eCertEvaluation))
		CertType = tr("Evaluation");
	else
		CertType = tr("Type %1").arg(g_CertInfo.type);
	return CertType;
}

QColor CSupportCert::GetCertColor()
{
	if (CERT_IS_TYPE(g_CertInfo, eCertEternal))
		return QColor(135, 0, 255, 255);
	else if (g_CertInfo.type == eCertDeveloper)
		return QColor(255, 215, 0, 255);
	else if (CERT_IS_TYPE(g_CertInfo, eCertBusiness))
		return QColor(211, 0, 0, 255);
	else if (CERT_IS_TYPE(g_CertInfo, eCertPersonal))
		return QColor(38, 127, 0, 255);
	else if (CERT_IS_TYPE(g_CertInfo, eCertPatreon))
		return QColor(38, 127, 0, 255);
	else if (g_CertInfo.type == eCertFamily)
		return QColor(0, 38, 255, 255);
	else if (CERT_IS_TYPE(g_CertInfo, eCertHome))
		return QColor(255, 106, 0, 255);
	else if (CERT_IS_TYPE(g_CertInfo, eCertEvaluation))
		return Qt::gray;
	else
		return Qt::black;
}

QString CSupportCert::GetCertLevel()
{
	QString CertLevel;
	if (g_CertInfo.level == eCertAdvanced)
		CertLevel = tr("Advanced");
	else if (g_CertInfo.level == eCertAdvanced1)
		CertLevel = tr("Advanced (L)");
	else if (g_CertInfo.level == eCertMaxLevel)
		CertLevel = tr("Max Level");
	else if (g_CertInfo.level != eCertStandard && g_CertInfo.level != eCertStandard2)
		CertLevel = tr("Level %1").arg(g_CertInfo.level);
	return CertLevel;
}

bool CSupportCert::ApplyCertificate(const QByteArray &Certificate, QWidget* widget)
{
	QString AppName = m_pInstance->AppName();

	if (!Certificate.isEmpty())
	{
		auto Args = GetArguments(Certificate, '\n', ':');

		bool bLooksOk = true;
		if (Args.value("NAME").isEmpty()) // mandatory
			bLooksOk = false;
		//if (Args.value("UPDATEKEY").isEmpty())
		//	bLooksOk = false;
		if (Args.value("SIGNATURE").isEmpty()) // absolutely mandatory
			bLooksOk = false;

		if (bLooksOk) {
			if (!SetCertificate(Certificate))
				return false; // not stored (the product says why): the one there stays
		}
		else {
			QMessageBox::critical(widget, AppName, m_pInstance->Text(eNotACertificate));
			return false;
		}
		g_Certificate = Certificate;
	}
	else
		SetCertificate("");

	if (Certificate.isEmpty())
		return false;

	quint32 Status = ReloadCert(widget);

	if (Status == CERT_STATUS_OK)
	{
		if (g_CertInfo.expired || g_CertInfo.outdated) {
			if(g_CertInfo.outdated)
				QMessageBox::information(widget, AppName, m_pInstance->Text(eNotForThisBuild));
			else if(g_CertInfo.active && !g_CertInfo.grace_period)
				QMessageBox::information(widget, AppName, m_pInstance->Text(eExpiredButActive));
			else
				QMessageBox::information(widget, AppName, m_pInstance->Text(eExpired));
		}
		else {
			if(CERT_IS_TYPE(g_CertInfo, eCertEvaluation))
				QMessageBox::information(widget, AppName, m_pInstance->Text(eEvalApplied));
			else
			{
				QString Message = m_pInstance->Text(eThankYou);
				if (g_CertInfo.type == eCertEntryPatreon)
					Message += tr("\nThis is a temporary Patreon certificate, valid for 3 months. "
						"Once it nears expiration, you can obtain a new certificate online that will be valid for the full term.");
				QMessageBox::information(widget, AppName, Message);
			}
		}

		return true;
	}
	else
	{
		g_CertInfo.State = 0;
		if (Status != CERT_STATUS_ACCOUNT_RESTRICTION)
			g_Certificate.clear();
		return false;
	}
}

bool CSupportCert::CertRefreshRequired()
{
	if (g_CertInfo.active) {
		if (COnlineUpdater::Instance()->IsLockRequired() && g_CertInfo.type != eCertEternal && g_CertInfo.type != eCertContributor)
		{
			if(!g_CertInfo.locked || g_CertInfo.grace_period)
				return true;
		}
	} else {
		if (g_CertInfo.lock_req && !(g_CertInfo.expired || g_CertInfo.outdated))
			return true;
	}

	return false;
}

bool CSupportCert::TryRefreshCert(QWidget* parent, QObject* receiver, const char* member)
{
	if (theConf->GetInt("Options/AskCertRefresh", -1) != 1)
	{
		bool State = false;
		if(CCheckableMessageBox::question(parent, m_pInstance->AppName(), m_pInstance->Text(eRefreshQuestion)
			, tr("Auto update in future"), &State, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::Yes, QMessageBox::Information) != QDialogButtonBox::Yes)
			return false;

		if (State)
			theConf->SetValue("Options/AskCertRefresh", 1);
	}

	QVariantMap Params;
	Params["key"] = GetArguments(g_Certificate, u'\n', u':').value("UPDATEKEY");

	COnlineUpdater* pUpdater = COnlineUpdater::Instance();
	CUpdaterProgressPtr pProgress = pUpdater->GetSupportCert("", receiver, member, Params);
	pUpdater->ShowProgress(pProgress, tr("Retrieving certificate..."));

	return true;
}

void CSupportCert::SetupReminderLogo(QLabel* pLogo) const
{
	pLogo->setVisible(false);
}

int CSupportCert::ExecDialog(QDialog* pDialog)
{
	return pDialog->exec();
}
