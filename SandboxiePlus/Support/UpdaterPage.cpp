// (no precompiled header here: each product's project force-includes its own)
#include "UpdaterPage.h"
#include "OnlineUpdater.h"
#include "SupportCert.h"
#include "../MiscHelpers/Common/Settings.h"
#include <QStandardItemModel>
#include <QDesktopServices>

//
// The updater's page of the settings ("Support && Updates"): when and what
// to check, the release channel, what to do with an update, the versions on
// the server. What the product does not have (incremental updates, the
// insider channel, installing by itself) is not shown.
//

static int Chk2Int(Qt::CheckState state)
{
	switch (state) {
	case Qt::Unchecked: return 0;
	case Qt::Checked: return 1;
	default:
	case Qt::PartiallyChecked: return 2;
	}
}

static Qt::CheckState Int2Chk(int state)
{
	switch (state) {
	case 0: return Qt::Unchecked;
	case 1: return Qt::Checked;
	default:
	case 2: return Qt::PartiallyChecked;
	}
}

CUpdaterPage::CUpdaterPage(QWidget* parent)
	: QWidget(parent)
{
	ui.setupUi(this);

	COnlineUpdater* pUpdater = COnlineUpdater::Instance();
	CSupportCert* pCert = CSupportCert::Instance();

	setWindowTitle(pCert->Text(CSupportCert::eUpdPageTitle));
	ui.chkAutoUpdate->setText(pCert->Text(CSupportCert::eUpdCheck));

	ui.cmbInterval->addItem(tr("Every Day"), 1 * 24 * 60 * 60);
	ui.cmbInterval->addItem(tr("Every Week"), 7 * 24 * 60 * 60);
	ui.cmbInterval->addItem(tr("Every 2 Weeks"), 14 * 24 * 60 * 60);
	ui.cmbInterval->addItem(tr("Every 30 days"), 30 * 24 * 60 * 60);

	ui.cmbUpdate->addItem(tr("Ignore"), "ignore");
	ui.cmbUpdate->addItem(tr("Notify"), "notify");
	ui.cmbUpdate->addItem(tr("Download & Notify"), "download");
	ui.cmbUpdate->addItem(tr("Download & Install"), "install");

	if (pUpdater->AllowAutoInstall()) {
		//ui.cmbRelease->addItem(tr("Ignore"), "ignore");
		ui.cmbRelease->addItem(tr("Notify"), "notify");
		ui.cmbRelease->addItem(tr("Download & Notify"), "download");
		ui.cmbRelease->addItem(tr("Download & Install"), "install");
	} else { // it is the user who starts an update
		ui.cmbRelease->addItem(tr("Ignore"), "ignore");
		ui.cmbRelease->addItem(tr("Notify"), "notify");
	}

	// incremental updates (UpdUtil update): not every product has them
	if (!pUpdater->HasIncrementalUpdates()) {
		ui.label_27->setVisible(false);
		ui.cmbUpdate->setVisible(false);
		ui.lblRevision->setVisible(false);
	}

	// the insider channel: not every product has it
	QString InsiderInfo = pCert->Text(CSupportCert::ePageInsiderInfo);
	if (InsiderInfo.isEmpty()) {
		ui.radInsider->setVisible(false);
		ui.lblInsider->setVisible(false);
		ui.lblInsiderInfo->setVisible(false);
	} else
		ui.lblInsiderInfo->setText(InsiderInfo);

	// what else the product keeps up to date, in the rows below the release
	QGridLayout* pLayout = ui.gridLayout_37;
	int Row = 9;
	foreach(const COnlineUpdater::SUpdateOption& Option, pUpdater->UpdateOptions()) {
		QCheckBox* pCheck = new QCheckBox(Option.Text);
		pCheck->setTristate(true);
		pCheck->setProperty("key", Option.Key);
		pCheck->setProperty("default", Option.Default);
		pCheck->setProperty("needsCert", Option.bNeedsCert);
		pLayout->addWidget(pCheck, Row++, 1, 1, 6);
		m_Options.append(pCheck);

		if (Option.bNeedsCert && !g_CertInfo.active)
			pCert->AddCertIcon(pCheck);
	}

	connect(pCert, SIGNAL(CertUpdated()), this, SLOT(UpdateCert()));
}

QCheckBox* CUpdaterPage::Option(const QString& Key) const
{
	foreach(QCheckBox* pCheck, m_Options) {
		if (pCheck->property("key").toString() == Key)
			return pCheck;
	}
	return nullptr;
}

// Called where the settings window connected them. The options report to the
// window's OnOptChanged, which tracks pending changes by the sending widget.
void CUpdaterPage::ConnectSignals(QObject* pReceiver, const char* pOptChanged)
{
	CSupportCert* pCert = CSupportCert::Instance();
	connect(ui.lblInsiderInfo, &QLabel::linkActivated, this, [pCert](const QString& Url) { pCert->OpenUrl(Url); });

	connect(ui.lblCurrent, SIGNAL(linkActivated(const QString&)), this, SLOT(OnUpdate(const QString&)));
	connect(ui.lblStable, SIGNAL(linkActivated(const QString&)), this, SLOT(OnUpdate(const QString&)));
	connect(ui.lblPreview, SIGNAL(linkActivated(const QString&)), this, SLOT(OnUpdate(const QString&)));
	connect(ui.lblInsider, SIGNAL(linkActivated(const QString&)), this, SLOT(OnUpdate(const QString&)));

	connect(ui.chkAutoUpdate, SIGNAL(toggled(bool)), this, SLOT(UpdateUpdater()));
	connect(ui.chkAutoUpdate, SIGNAL(toggled(bool)), pReceiver, pOptChanged);

	connect(ui.cmbInterval, SIGNAL(currentIndexChanged(int)), pReceiver, pOptChanged);

	connect(ui.radStable, SIGNAL(toggled(bool)), this, SLOT(UpdateUpdater()));
	connect(ui.radStable, SIGNAL(toggled(bool)), pReceiver, pOptChanged);
	connect(ui.radPreview, SIGNAL(toggled(bool)), this, SLOT(UpdateUpdater()));
	connect(ui.radPreview, SIGNAL(toggled(bool)), pReceiver, pOptChanged);
	connect(ui.radInsider, SIGNAL(toggled(bool)), this, SLOT(UpdateUpdater()));
	connect(ui.radInsider, SIGNAL(toggled(bool)), pReceiver, pOptChanged);

	connect(ui.cmbUpdate, SIGNAL(currentIndexChanged(int)), pReceiver, pOptChanged);
	connect(ui.cmbRelease, SIGNAL(currentIndexChanged(int)), pReceiver, pOptChanged);

	foreach(QCheckBox* pCheck, m_Options)
		connect(pCheck, SIGNAL(toggled(bool)), pReceiver, pOptChanged);
}

void CUpdaterPage::LoadSettings()
{
	UpdateCert();

	ui.chkAutoUpdate->setCheckState(Int2Chk(theConf->GetInt("Options/CheckForUpdates", 2)));

	int UpdateInterval = theConf->GetInt("Options/UpdateInterval", UPDATE_INTERVAL);
	int pos = ui.cmbInterval->findData(UpdateInterval);
	if (pos == -1)
		ui.cmbInterval->setCurrentText(QString::number(UpdateInterval));
	else
		ui.cmbInterval->setCurrentIndex(pos);

	QString ReleaseChannel = theConf->GetString("Options/ReleaseChannel", "stable");
	ui.radStable->setChecked(ReleaseChannel == "stable");
	ui.radPreview->setChecked(ReleaseChannel == "preview");
	ui.radInsider->setChecked(ReleaseChannel == "insider");

	UpdateUpdater();

	ui.cmbUpdate->setCurrentIndex(ui.cmbUpdate->findData(theConf->GetString("Options/OnNewUpdate", "ignore")));
	int iRelease = ui.cmbRelease->findData(theConf->GetString("Options/OnNewRelease", "download"));
	ui.cmbRelease->setCurrentIndex(iRelease != -1 ? iRelease : ui.cmbRelease->findData("notify"));

	foreach(QCheckBox* pCheck, m_Options) {
		// (GetInt caches by the literal key: these are not literals)
		pCheck->setCheckState(Int2Chk(theConf->GetValue(pCheck->property("key").toString(), pCheck->property("default").toInt()).toInt()));
		if (pCheck->property("needsCert").toBool())
			pCheck->setEnabled(g_CertInfo.active && !g_CertInfo.expired);
	}
}

void CUpdaterPage::SaveSettings()
{
	theConf->SetValue("Options/CheckForUpdates", Chk2Int(ui.chkAutoUpdate->checkState()));

	int UpdateInterval = ui.cmbInterval->currentData().toInt();
	if (!UpdateInterval)
		UpdateInterval = ui.cmbInterval->currentText().toInt();
	if (!UpdateInterval)
		UpdateInterval = UPDATE_INTERVAL;
	theConf->SetValue("Options/UpdateInterval", UpdateInterval);

	QString ReleaseChannel;
	if (ui.radStable->isChecked())
		ReleaseChannel = "stable";
	else if (ui.radPreview->isChecked())
		ReleaseChannel = "preview";
	else if (ui.radInsider->isChecked())
		ReleaseChannel = "insider";
	if(!ReleaseChannel.isEmpty()) theConf->SetValue("Options/ReleaseChannel", ReleaseChannel);

	if (COnlineUpdater::Instance()->HasIncrementalUpdates())
		theConf->SetValue("Options/OnNewUpdate", ui.cmbUpdate->currentData());
	theConf->SetValue("Options/OnNewRelease", ui.cmbRelease->currentData());

	foreach(QCheckBox* pCheck, m_Options)
		theConf->SetValue(pCheck->property("key").toString(), Chk2Int(pCheck->checkState()));
}

void CUpdaterPage::OnShown()
{
	if (ui.lblCurrent->text().isEmpty()) {
		if (ui.chkAutoUpdate->checkState())
			GetUpdates();
		else
			ui.lblCurrent->setText(tr("<a href=\"check\">Check Now</a>"));
	}
}

// The insider channel goes with the certificate.
void CUpdaterPage::UpdateCert()
{
	ui.radInsider->setEnabled(CERT_IS_INSIDER(g_CertInfo));
}

void CUpdaterPage::UpdateUpdater()
{
	CSupportCert* pCert = CSupportCert::Instance();
	bool bAutoInstall = COnlineUpdater::Instance()->AllowAutoInstall();

	bool bOk = (g_CertInfo.active && !g_CertInfo.expired);
	if (!ui.chkAutoUpdate->isChecked())
	{
		ui.cmbInterval->setEnabled(false);
		ui.cmbUpdate->setEnabled(false);
		ui.cmbRelease->setEnabled(false);
		ui.lblRevision->setText(QString());
		ui.lblRelease->setText(QString());
	}
	else
	{
		ui.cmbInterval->setEnabled(true);

		bool bAllowAuto;
		if (ui.radStable->isChecked() && !bOk) {
			ui.cmbUpdate->setEnabled(false);
			ui.cmbUpdate->setCurrentIndex(ui.cmbUpdate->findData("ignore"));

			ui.lblRevision->setText(pCert->Text(CSupportCert::eUpdCertRequired));
			bAllowAuto = false;
		} else {
			ui.cmbUpdate->setEnabled(true);

			ui.lblRevision->setText(QString());
			bAllowAuto = true;
		}

		ui.cmbRelease->setEnabled(true);
		if (bAutoInstall) {
			QStandardItemModel* model = qobject_cast<QStandardItemModel*>(ui.cmbRelease->model());
			for (int i = 1; i < ui.cmbRelease->count(); i++) {
				QStandardItem* item = model->item(i);
				item->setFlags(bAllowAuto ? (item->flags() | Qt::ItemIsEnabled) : (item->flags() & ~Qt::ItemIsEnabled));
			}
		}

		if(!bAllowAuto && bAutoInstall)
			ui.lblRelease->setText(pCert->Text(CSupportCert::eUpdCertForAuto));
		else
			ui.lblRelease->setText(QString());
	}
}

void CUpdaterPage::GetUpdates()
{
	QVariantMap Params;
	Params["channel"] = "all";
	COnlineUpdater::Instance()->GetUpdates(this, SLOT(OnUpdateData(const QVariantMap&, const QVariantMap&)), Params);
}

static QString MkVersion(const QString& Name, const QVariantMap& Releases)
{
	QVariantMap Release = Releases[Name].toMap();
	QString Version = Release.value("version").toString();
	//if (Release["build"].type() != QVariant::Invalid)
	int iUpdate = Release["update"].toInt();
	if(iUpdate) Version += QChar('a' + (iUpdate - 1));
	return QString("<a href=\"%1\">%2</a>").arg(Name, Version);
}

void CUpdaterPage::OnUpdateData(const QVariantMap& Data, const QVariantMap& Params)
{
	if (Data.isEmpty() || Data["error"].toBool())
		return;

	m_UpdateData = Data;
	QVariantMap Releases = m_UpdateData["releases"].toMap();
	ui.lblCurrent->setText(tr("%1 (Current)").arg(COnlineUpdater::Instance()->DisplayVersion()));
	ui.lblStable->setText(MkVersion("stable", Releases));
	ui.lblPreview->setText(MkVersion("preview", Releases));
	if(ui.radInsider->isEnabled())
		ui.lblInsider->setText(MkVersion("insider", Releases));
}

void CUpdaterPage::OnUpdate(const QString& Channel)
{
	if (Channel == "check") {
		GetUpdates();
		return;
	}

	QVariantMap Releases = m_UpdateData["releases"].toMap();
	QVariantMap Release = Releases[Channel].toMap();

	QString VersionStr = Release["version"].toString();
	if (VersionStr.isEmpty())
		return;

	QString InfoUrl = Release["infoUrl"].toString();
	if (InfoUrl.isEmpty())
		InfoUrl = CSupportCert::Instance()->Text(CSupportCert::eUpdDownloadPage);
	QDesktopServices::openUrl(InfoUrl);
}
