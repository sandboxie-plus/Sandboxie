#pragma once

#include <QtWidgets/QMainWindow>
#include <QMap>
#include "ui_SettingsWindow.h"
#include "PendingChanges.h"
#include "../../MiscHelpers/Common/SettingsWidgets.h"
#include "SbiePlusAPI.h" // SBIE_HAS_DIAG_EVENTS

void FixTriStateBoxPallete(QWidget* pWidget);

class CSecretCheckBox : public QCheckBox
{
	Q_OBJECT
public:
	CSecretCheckBox(const QString& Text) : QCheckBox(Text)
	{
		setTristate(false);
		m_SecretMode = false;
	}

	bool IsSecretSet() const { return m_SecretMode && this->checkState() == Qt::PartiallyChecked; }

protected:
	void mouseDoubleClickEvent(QMouseEvent* e)
	{
		if (QApplication::keyboardModifiers() & Qt::ControlModifier) {
			setTristate();
			m_SecretMode = true;
		}
	}

	bool m_SecretMode;
};

void AddIconToLabel(QLabel* pLabel, const QPixmap& Pixmap);

//////////////////////////////////////////////////////////////////////////
// CSettingsWindow

class CSettingsWindow : public CConfigDialog
{
	Q_OBJECT

public:
	CSettingsWindow(QWidget *parent = Q_NULLPTR);
	~CSettingsWindow();

	virtual void accept() {}
	virtual void reject();

	static Qt::CheckState IsContextMenu();
	static void AddContextMenu(bool bAlwaysClassic = false);
	static void RemoveContextMenu();
	static bool AddBrowserIcon();

	static bool ApplyCertificate(const QByteArray &Certificate, QWidget* widget);
	static void LoadCertificate(QString CertPath = QString());
	static bool	TryRefreshCert(QWidget* parent, QObject* receiver, const char* member);
	static bool	CertRefreshRequired();

	static QString GetCertType();
	static QColor GetCertColor();
	static QString GetCertLevel();
	static bool ConfirmFileRootPathChange(QWidget* Parent, bool MultipleBoxes);

	static void StartEval(QWidget* parent, QObject* receiver, const char* member);

	void LoadCompletionConsent();
	void SaveCompletionConsent();
	QString localizedCompletionShortcut();
	int ShowConsentDialog(); // Returns: 0=Unchecked, 1=PartiallyChecked(Basic), 2=Checked(Full)

signals:
	void OptionsChanged(bool bRebuildUI = false);
	void Closed();

public slots:
	void ok();
	bool apply();

	void showTab(const QString& Name, bool bExclusive = false, bool bExec = false);

private slots:
	void OnTab();
	void OnCompat();

	void OnAddMessage();
	void OnDelMessage();
	void OnMessageChanged() { m_MessagesChanged = true; OnOptChanged(); }

	void OnRootChanged();

	void OnBrowsePath();
	void OnAddCommand();
	void OnCommandUp();
	void OnCommandDown();
	void OnDelCommand();
	void OnRunChanged() { m_RunChanged = true; OnOptChanged(); }

	void OnOptChanged();
	void RefreshDocumentationLanguages(bool preserveSelection = true);
	void RefreshDocumentationPackages();

	void OnSkipUAC() { m_SkipUACChanged = true; OnOptChanged(); }

	void OnChangeGUI() { m_bRebuildUI = true; OnOptChanged(); }
	void OnFeaturesChanged() { m_FeaturesChanged = true; OnGeneralChanged(); }
	void OnGeneralChanged() { m_GeneralChanged = true; OnOptChanged(); }

	void OnLoadAddon();
	void OnInstallAddon();
	void OnRemoveAddon();

	void OnBrowse();

	void OnRamDiskChange();

	void OnImportBox();
	void OnMakeBox();
	void OnAddRoot();
	void OnRemoveBox();

	void OnImportChanged() { m_ImportChanged = true; OnOptChanged(); }

	void OnProtectionChange();
	void OnSetPassword();

	void OnWarnChanged() { m_WarnProgsChanged = true; OnOptChanged(); }
	void OnAddWarnProg();
	void OnAddWarnFolder();
	void OnDelWarnProg();

	void OnMoTWChange();
	void OnVolumeChanged();
	void UpdateDrives();

	void OnCompatChanged() { m_CompatChanged = true; OnOptChanged(); }
	void OnTemplateClicked(QTreeWidgetItem* pItem, int Column);
	void OnTemplateDoubleClicked(QTreeWidgetItem* pItem, int Column);
	void OnAddCompat();
	void OnDelCompat();
	void OnCheckCompat();

	void OnFilterTemplates()		{ LoadTemplates(); }
	void OnAddTemplates();
	void OnTemplateWizard();
	void OnOpenTemplate();
	void OnDelTemplates();

	void SetIniEdit(bool bEnable);
	void OnEditIni();
	void OnEditorSettings();
	void OnIniValidationToggled(int state);
	void OnTooltipToggled(int state);
	void OnAutoCompletionToggled(int state);
	void OnAutoCompletionModeChanged(int state);
	void OnSaveIni();
	void OnIniChanged();
	void OnCancelEdit();


	void CertChanged();
	void KeyChanged();
	void UpdateCert();
	void OnGetCert();
	void OnCertData(const QByteArray& Certificate, const QVariantMap& Params);
	void ApplyCert();
	void UpdateUpdater();
	void OnStartEval();

	void GetUpdates();
	void OnUpdateData(const QVariantMap& Data, const QVariantMap& Params);
	void OnUpdate(const QString& Channel);

#ifdef SBIE_HAS_DIAG_EVENTS
	void OnDiagChanged();
#endif

	void OnSetTree();

	void OnSelectIniEditFont();
	void OnResetIniEditFont();

	void OnSelectUiFont();
	void OnResetUiFont();

protected:
	void closeEvent(QCloseEvent *e);

	bool eventFilter(QObject *watched, QEvent *e);

	void OnTab(QWidget* pTab);

	void	AddMessageItem(const QString& ID, const QString& Text = QString());

	void	AddWarnEntry(const QString& Name, int type);

	void	ApplyPlatform(); // SettingsPlatform.cpp

	void	LoadSettings();
	void	SaveSettings();

	void	LoadTemplates();
	void	LoadCompat(bool bCheck, bool bResetChanges = false);
	void	UpdateCompatStatus();

	void	LoadIniSection();
	bool	SaveIniSection();
	void    ApplyIniEditFont();

	// Autocompletion support
	void UpdateAutoCompletion();
	void ApplyAutoCompletionMode(int state);

	void	InitSupport();

	bool	m_bRebuildUI;
	bool	m_HoldChange;
	CPendingChanges m_PendingChanges{this, &m_HoldChange, -1, true};
	bool	m_SkipSaveOnToggle; // Skip saving to config when applying reset settings
	bool	m_CompatLoaded;
	QString m_UpdateTemplatesText;
	QString m_NewPassword;
	bool	m_MessagesChanged;
	bool	m_WarnProgsChanged;
	bool    m_VolumeChanged;
	bool	m_CompatChanged;
	bool	m_RunChanged;
	bool	m_SkipUACChanged;
	bool	m_ImportChanged;
	bool	m_ProtectionChanged;
	bool	m_GeneralChanged;
	bool	m_FeaturesChanged;
	bool	m_CertChanged;
	QVariantMap m_UpdateData;
	QString m_OriginalFileRootPath;

private:

	void WriteAdvancedCheck(QCheckBox* pCheck, const QString& Name, const QString& OnValue, const QString& OffValue);
	void WriteText(const QString& Name, const QString& Value);
	void WriteTextList(const QString& Setting, const QStringList& List);

	void BindSettingHelp();
	class CControlHelp* m_pControlHelp = nullptr;
	bool HasPendingSettings() const { return m_SettingsHelpPending || m_DocumentationLanguagePending || m_DocumentationSourcePending; }
	bool m_SettingsHelpPending = false;
	bool m_DocumentationSourcePending = false;
	bool m_IniEditing = false;
	bool m_DocumentationLanguagePending = false;
	bool m_IniHelpPending = false;
	int m_AutoPackageWidth = -1;
	Ui::SettingsWindow ui;

	class CCodeEdit* m_pCodeEdit = nullptr;
	class CIniHighlighter* m_pIniHighlighter = nullptr;

	bool m_IniValidationEnabled = true;
	bool m_AutoCompletionConsent;
	QMap<QComboBox*, int> m_UnresolvedWindowMonitors;
};

QVariantMap GetRunEntry(const QString& sEntry);
void AddRunItem(QTreeWidget* treeRun, const QVariantMap& Entry);
QString MakeRunEntry(QTreeWidgetItem* pItem);
QString MakeRunEntry(const QVariantMap& Entry);

void WindowsMoveFile(const QString& from, const QString& to);

extern quint32 g_FeatureFlags;

extern QByteArray g_Certificate;

#ifdef _WIN32
#include "../../Sandboxie/core/drv/verify.h"
#else
#include "../../QBoxBase/BoxCert.h" // the same, for the other backends
#endif

extern SCertInfo g_CertInfo;

#define EVAL_MAX 3		// for UI only actual limits enforced on server
#define EVAL_DAYS 10	