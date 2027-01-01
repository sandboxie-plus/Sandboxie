#pragma once

//
// The supporter certificate of the Xanasoft tools, the same files in each:
// what is installed (g_Certificate, g_CertInfo), applying, checking and
// refreshing it, and the evaluation certificate.
//
// Where the certificate is kept and who checks it (the product's driver,
// service or module), its texts and its hardware id come from the product's
// class derived from this one.
//
// SupportConfig.h is the product's (in its program's folder, which is on the
// include path): SCertInfo, the eCert* types and CERT_IS_TYPE/CERT_IS_INSIDER,
// as the product's certificate checker defines them, and theConf (CSettings,
// the program's settings).
//

#include <QObject>
#include <QByteArray>
#include <QColor>
#include <QString>
#include <QStringList>
#include <functional>
#include "SupportConfig.h"

extern QByteArray g_Certificate;
extern SCertInfo g_CertInfo;

#define EVAL_MAX 3		// for UI only actual limits enforced on server

// Status codes of a certificate check (as the drivers return them)
#define CERT_STATUS_OK					0x00000000L
#define CERT_STATUS_NOT_FOUND			0xC0000225L
#define CERT_STATUS_CONTENT_BLOCKED		0xC0000804L
#define CERT_STATUS_ACCOUNT_RESTRICTION	0xC000006EL	// the certificate is kept

class CSupportCert : public QObject
{
	Q_OBJECT

public:
	CSupportCert(QObject* parent = nullptr);
	virtual ~CSupportCert();

	static CSupportCert* Instance()	{ return m_pInstance; }

	static void			LoadCertificate(QString CertPath = QString());
	static bool			SetCertificate(const QByteArray& Certificate);
	static bool			ApplyCertificate(const QByteArray& Certificate, QWidget* widget);
	static quint32		ReloadCert(QWidget* pWidget);	// the check's status, 0 if valid; then CertUpdated

	static bool			TryRefreshCert(QWidget* parent, QObject* receiver, const char* member);
	static bool			CertRefreshRequired();
	static void			StartEval(QWidget* parent, QObject* receiver, const char* member);

	static QString		GetCertType();
	static QColor		GetCertColor();
	static QString		GetCertLevel();

	//////////////////////////////////////////////////////////////////////
	// The product

	// Texts that name the product or what it calls the certificate.
	enum EText
	{
		// messages
		eNotACertificate,		// "This does not look like a certificate. ..."
		eNotForThisBuild,		// "This certificate is unfortunately not valid for the current build, ..."
		eExpiredButActive,		// "Although this certificate has expired, for the currently installed version plus features remain enabled. ..."
		eExpired,				// "This certificate has unfortunately expired, you need to get a new certificate."
		eEvalApplied,			// "The evaluation certificate has been successfully applied. Enjoy your free trial!"
		eThankYou,				// "Thank you for supporting the development of X."
		eRefreshQuestion,		// "A mandatory security update for your X Supporter Certificate is required. ..."
		eEvalTitle,				// "X - Get EVALUATION Certificate"
		eEvalQuestion,			// "Please enter your email address to receive a free %1-day evaluation certificate, ... %2 ... %3"
		eNotValid,				// "The support certificate is not valid.\nError: %1"
		eBlocked,				// "The certificate you are attempting to use has been blocked, ..."
		// the log
		eLogEvalExpired,		// "The evaluation period has expired!!!"
		eLogNotForThisBuild,	// "The supporter certificate is not valid for this build, please get an updated certificate"
		eLogExpired,			// "The supporter certificate has expired%1, please get an updated certificate"
		eLogStillValid,			// ", but it remains valid for the current build"
		eLogExpiresSoon,		// "The supporter certificate will expire in %1 days, please get an updated certificate"
		// the support page
		ePageTitle,				// the tab: "Sandboxie Support"
		eVersion,				// "X Version: %1"
		eSerialNotOurs,			// "This does not look like a X Serial Number.<br />..."
		eUpgradeKeyNoCert,		// "You are attempting to use a feature Upgrade-Key without having entered a pre-existing supporter certificate. ..."
		eRenewKeyNoCert,		// "You are attempting to use a Renew-Key without having entered a pre-existing supporter certificate. ..."
		ePageExpired,			// "This supporter certificate has expired, please <a href=\"%1\">get an updated certificate</a>."
		ePageExpiredButActive,	// "<br /><font color='red'>For the current build Plus features remain enabled</font>, but ..."
		ePageExpiresSoon,		// "This supporter certificate will <font color='red'>expire in %1 days</font>, please <a href=\"%2\">get an updated certificate</a>."
		ePageEvalUsedUp,		// "<b>You have used %1/%2 evaluation certificates. No more free certificates can be generated.</b>"
		ePageEvalOffer,			// "<b><a href=\"_\">Get a free evaluation certificate</a> and enjoy all premium features for %1 days.</b>"
		ePageEvalTooltip,		// "You can request a free %1-day evaluation certificate up to %2 times per hardware ID."
		ePageSupport,			// lblSupport: why to support the project, with links
		ePageSupportCert,		// lblSupportCert: what a certificate is, with a link
		ePageCertGuide,			// lblCertGuide: "<a href=\"...\">Certificate usage guide</a>"
		ePageSerial,			// lblSerial: "Retrieve/Upgrade/Renew certificate using Serial Number"
		ePageNoCheck,			// chkNoCheck: "In the future, don't notify about certificate expiration"
		ePageRenewUrl,			// the address to renew a certificate at
		ePageInsiderInfo,		// the updater page's lblInsiderInfo (the insider channel), empty: none
		// the updater page
		eUpdPageTitle,			// the tab: "Sandboxie Updater"
		eUpdCheck,				// chkAutoUpdate: "Check periodically for new X versions"
		eUpdCertRequired,		// "Supporter certificate required for access"
		eUpdCertForAuto,		// "Supporter certificate required for automation"
		eUpdDownloadPage,		// the download page when no release says where
		// the support reminder (SupportDialog)
		eReminderTitle,			// "Sandboxie-Plus - Support Reminder"
		eReminderGetCertUrl,	// "Get Certificate": where to get one
	};
	virtual QString		Text(EText Id) const = 0;

	virtual QString		AppName() const = 0;
	virtual int			EvalDays() const = 0;
	virtual QString		CertSoftware() const = 0;		// "Sandboxie-Plus": the SOFTWARE its certificates name (get_cert's Software=)
	virtual QStringList	SerialPrefixes() const = 0;		// "SBIE": the serial numbers it takes start so (the first: the placeholder); none: not checked

	// Where the certificate is kept, and keeping it there.
	virtual QString		CertificatePath() const = 0;
	virtual bool		StoreCertificate(const QByteArray& Certificate) = 0;
	virtual bool		CanApplyCertificate() const { return true; }	// the checker is there (else the page leaves it)
	// The product's checker reads it again: g_CertInfo.State and the status (CERT_STATUS_*, else a reason).
	virtual quint32		VerifyCertificate() = 0;
	virtual QString		StatusText(quint32 Status) const;	// why a certificate is not valid
	virtual QString		GetHwId() const = 0;
	virtual void		OnCertificateLoaded() {}		// after each check (the product's own consequences)

	// The certificate page: the features the certificate unlocks, if the
	// product shows them (lblCertOpt and its tool tip).
	virtual QString		CertOptions(QString* pToolTip) const { return QString(); }
	virtual bool		IsDarkTheme() const { return false; }
	virtual void		OpenUrl(const QString& Url);		// a link on the pages (default: the browser)
	virtual void		AddCertIcon(QWidget* pWidget) {}	// marks an option that needs a certificate

	virtual QString		UserName() const;			// the name an evaluation certificate is issued to

	// The support reminder (SupportDialog), for a product that shows one.
	virtual void		SetupReminderLogo(class QLabel* pLogo) const;	// default: no logo
	virtual bool		IsAlwaysOnTop() const { return false; }
	virtual int			ExecDialog(class QDialog* pDialog);		// default: exec()
	// "Enter Certificate": the settings on the certificate page; OnClosed when they close.
	virtual void		ShowSupportSettings(QWidget* pParent, std::function<void()> OnClosed) {}
	// After that: may the program go on (default: a certificate is active).
	virtual bool		ReminderSatisfied(QWidget* pParent) { return g_CertInfo.active; }

signals:
	void				CertUpdated();

protected:
	static CSupportCert* m_pInstance;
};
