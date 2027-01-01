#pragma once

//
// Sandboxie-Plus in the Support library (..\Support): its updater and its
// certificate, derived from the shared classes.
//

#include "../version.h" // the product: MY_PRODUCT_NAME_STRING
#include "../Support/OnlineUpdater.h"
#include "../Support/SupportCert.h"

class CSbieUpdater : public COnlineUpdater
{
	Q_OBJECT
public:
	CSbieUpdater(QObject* parent);

	void				Process() override;

	// Templates.ini only (when updates are not checked, but a certificate keeps them current)
	void				UpdateTemplates();

	QString				Text(EText Id) const override;
	QString				AppName() const override { return MY_PRODUCT_NAME_STRING; }	// Sandboxie-Plus, Sandboxie or Wineboxie
	QString				Software() const override;
	QString				ServiceUrl() const override;
	QIcon				AppIcon() const override;
	QWidget*			MainWindow() const override;

	QString				Version() const override;
	int					VersionUpdate() const override;
	QString				InsiderDate() const override;
	QString				DisplayVersion() const override;

#ifdef _WIN32
	bool				HasIncrementalUpdates() const override { return true; }	// UpdUtil
#endif

	bool				GetSecureValue(const QString& Name, void* pData, int Size) const override;
	void				SetSecureValue(const QString& Name, const void* pData, int Size) override;
	quint32				UserHash() const override;

	bool				RunUpdUtil(const QStringList& Params, int Elevate, bool Wait, int* pExitCode) override;
	bool				IsPortable() const override;
	quint16				UiLanguageId() const override;
	QString				UpdateDirName() const override { return "sandboxie-updater"; }

	bool				CanInstallNow() const override;
	void				BeforeInstall(EUpdateScope Scope) override;
	void				AfterUpdate(EUpdateScope Scope) override;

	EUpdateScope		GetFileScope(const QString& Path) const override;
	QString				RestartProgram() const override { return "sandman.exe"; }

	void				HandleReply(const QVariantMap& Data) override;
	QList<SUpdateOption> UpdateOptions() const override;

	void				ShowProgress(const CUpdaterProgressPtr& pProgress, const QString& Message) override;
	void				Log(const QString& Message, bool bNotify = false) override;

private slots:
	void				OnUpdateDataTmpl(const QVariantMap& Data, const QVariantMap& Params);
};

class CSbieCert : public CSupportCert
{
	Q_OBJECT
public:
	CSbieCert(QObject* parent = nullptr) : CSupportCert(parent) {}

	// The features a certificate unlocks: -1 any certificate, 0 SBox, 1 EBox,
	// 2 NetI; a message if not.
	static bool			CheckCertificate(QWidget* pWidget, int iType = 0);

	// The support reminder (..\Support\SupportDialog): when it is due, and what it says.
	static bool			CheckSupport(bool bOnRun = false);	// true: it was shown
	static bool			ShowReminder(bool NoGo = false, int Wait = 3);	// false: the user chose to quit
	static bool			IsBusinessUse();
	static QDateTime	GetInstallationDate();
	static bool			m_ReminderShown;

	QString				Text(EText Id) const override;
	QString				AppName() const override { return MY_PRODUCT_NAME_STRING; }	// Sandboxie-Plus, Sandboxie or Wineboxie
	int					EvalDays() const override { return EVAL_DAYS; }
#if defined(PRODUCT_WINEBOXIE) || defined(PRODUCT_SANDBOXIE_LINUX)
	QString				CertSoftware() const override { return "Sandboxie-Linux"; }	// both Linux products (BoxEngine/Cert.cpp)
#else
	QString				CertSoftware() const override { return "Sandboxie-Plus"; }	// SOFTWARE_NAME (verify.h)
#endif
#if defined(PRODUCT_WINEBOXIE) || defined(PRODUCT_SANDBOXIE_LINUX)
	QStringList			SerialPrefixes() const override { return QStringList() << "SBLX" << "SBIE"; }	// Sandboxie-Plus serials too
#else
	QStringList			SerialPrefixes() const override { return QStringList() << "SBIE"; }
#endif

	QString				CertificatePath() const override;
	bool				StoreCertificate(const QByteArray& Certificate) override;
	bool				CanApplyCertificate() const override;
	quint32				VerifyCertificate() override;
	QString				GetHwId() const override;
	void				OnCertificateLoaded() override;

	QString				CertOptions(QString* pToolTip) const override;
	bool				IsDarkTheme() const override;
	void				OpenUrl(const QString& Url) override;
	void				AddCertIcon(QWidget* pWidget) override;

	void				SetupReminderLogo(class QLabel* pLogo) const override;
	bool				IsAlwaysOnTop() const override;
	int					ExecDialog(class QDialog* pDialog) override;
	void				ShowSupportSettings(QWidget* pParent, std::function<void()> OnClosed) override;
	bool				ReminderSatisfied(QWidget* pParent) override;
};
