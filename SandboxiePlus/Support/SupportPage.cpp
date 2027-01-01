// (no precompiled header here: each product's project force-includes its own)
#include "SupportPage.h"
#include "SupportCert.h"
#include "OnlineUpdater.h"
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/Settings.h"
#include <QApplication>
#include <QClipboard>
#include <QMessageBox>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QDebug>

//
// The certificate's page of the settings ("Support && Updates"): the
// certificate, the serial, the evaluation certificate. What it says about
// the product comes from the product's CSupportCert.
//

static void ShowError(QWidget* pParent, const QString& Message)
{
	QMessageBox msgBox(pParent);
	msgBox.setTextFormat(Qt::RichText);
	msgBox.setIcon(QMessageBox::Critical);
	msgBox.setWindowTitle(CSupportCert::Instance()->AppName());
	msgBox.setText(Message);
	msgBox.setStandardButtons(QMessageBox::Ok);
	msgBox.exec();
}

CSupportPage::CSupportPage(QWidget* parent)
	: QWidget(parent)
{
	ui.setupUi(this);

	CSupportCert* pCert = CSupportCert::Instance();
	setWindowTitle(pCert->Text(CSupportCert::ePageTitle));
	ui.lblSupport->setText(pCert->Text(CSupportCert::ePageSupport));
	ui.lblSupportCert->setText(pCert->Text(CSupportCert::ePageSupportCert));
	ui.lblCertGuide->setText(pCert->Text(CSupportCert::ePageCertGuide));
	ui.lblSerial->setText(pCert->Text(CSupportCert::ePageSerial));
	ui.chkNoCheck->setText(pCert->Text(CSupportCert::ePageNoCheck));
	if (!pCert->SerialPrefixes().isEmpty())
		ui.txtSerial->setPlaceholderText(pCert->SerialPrefixes().first() + "_-_____-_____-_____-_____");
	else
		ui.txtSerial->setPlaceholderText(QString());

	m_CertChanged = false;
}

// Called where the settings window connected them. The options (the
// certificate, chkNoCheck) report to the window's OnOptChanged, which tracks
// pending changes by the sending widget.
void CSupportPage::ConnectSignals(QObject* pReceiver, const char* pOptChanged)
{
	CSupportCert* pCert = CSupportCert::Instance();

	auto OpenUrl = [pCert](const QString& Url) { pCert->OpenUrl(Url); };
	connect(ui.lblSupport, &QLabel::linkActivated, this, OpenUrl);
	connect(ui.lblSupportCert, &QLabel::linkActivated, this, OpenUrl);
	connect(ui.lblCert, &QLabel::linkActivated, this, OpenUrl);
	connect(ui.lblCertExp, &QLabel::linkActivated, this, OpenUrl);
	connect(ui.lblCertGuide, &QLabel::linkActivated, this, OpenUrl);

	m_CertChanged = false;
	connect(ui.txtCertificate, SIGNAL(textChanged()), this, SLOT(CertChanged()));
	connect(ui.txtCertificate, SIGNAL(textChanged()), pReceiver, pOptChanged);
	ui.txtCertificate->installEventFilter(this);
	connect(ui.txtSerial, SIGNAL(textChanged(const QString&)), this, SLOT(KeyChanged()));
	ui.btnGetCert->setEnabled(false);
	connect(pCert, SIGNAL(CertUpdated()), this, SLOT(UpdateCert()));

	ui.txtCertificate->setPlaceholderText(
		"NAME: User Name\n"
		"DATE: dd.mm.yyyy\n"
		"TYPE: ULTIMATE\n"
		"UPDATEKEY: 00000000000000000000000000000000\n"
		"SIGNATURE: AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=="
	);

	QString fullHwId = pCert->GetHwId();
	if (!fullHwId.isEmpty()) {
		QString clickToR = tr("Click to reveal");
		QString clickToH = tr("Click to hide");

		ui.lblHwId->setText(tr("HwId: <a href=\"show\">[%1]</a>").arg(clickToR));
		ui.lblHwId->setToolTip(clickToR);

		connect(ui.lblHwId, &QLabel::linkActivated, this, [=](const QString& Link) {
			if (Link == "show") {
				ui.lblHwId->setText(tr("HwId: <a href=\"hide\" style=\"text-decoration:none; color:inherit;\">%1</a> <a href=\"copy\">(copy)</a>").arg(fullHwId));
				ui.lblHwId->setToolTip(clickToH);
			}
			else if (Link == "hide") {
				ui.lblHwId->setText(tr("HwId: <a href=\"show\">[%1]</a>").arg(clickToR));
				ui.lblHwId->setToolTip(clickToR);
			}
			else if (Link == "copy") {
				QApplication::clipboard()->setText(fullHwId);
			}
			});
	}
	else
		ui.lblHwId->clear();

	ui.lblVersion->setText(pCert->Text(CSupportCert::eVersion));

	connect(ui.lblEvalCert, SIGNAL(linkActivated(const QString&)), this, SLOT(OnStartEval()));

	connect(ui.btnGetCert, SIGNAL(clicked(bool)), this, SLOT(OnGetCert()));

	connect(ui.chkNoCheck, SIGNAL(stateChanged(int)), pReceiver, pOptChanged);
}

void CSupportPage::LoadSettings()
{
	UpdateCert();

	ui.chkNoCheck->setChecked(theConf->GetBool("Options/NoSupportCheck", false));
	if(ui.chkNoCheck->isCheckable() && !g_CertInfo.expired)
		ui.chkNoCheck->setVisible(false); // hide if not relevant
}

void CSupportPage::SaveSettings()
{
	if(m_CertChanged)
		ApplyCert();

	theConf->SetValue("Options/NoSupportCheck", ui.chkNoCheck->isChecked());
}

void CSupportPage::OnShown()
{
	if (CSupportCert::CertRefreshRequired())
		CSupportCert::TryRefreshCert(this, this, SLOT(OnCertData(const QByteArray&, const QVariantMap&)));
}

bool CSupportPage::eventFilter(QObject *source, QEvent *event)
{
	if (event->type() == QEvent::KeyPress && (((QKeyEvent*)event)->key() == Qt::Key_Enter || ((QKeyEvent*)event)->key() == Qt::Key_Return)
		&& (((QKeyEvent*)event)->modifiers() == Qt::NoModifier || ((QKeyEvent*)event)->modifiers() == Qt::KeypadModifier))
	{
		return true; // cancel event
	}

	if (source == ui.txtCertificate)
	{
		static bool m_bRightButtonPressed = false;

		if (event->type() == QEvent::FocusIn && ui.txtCertificate->property("hidden").toBool())	{
			QSignalBlocker Blocker(ui.txtCertificate);
			ui.txtCertificate->setProperty("hidden", false);
			ui.txtCertificate->setPlainText(g_Certificate);
			ui.txtCertificate->setProperty("modified", false);
		}
		else if (event->type() == QEvent::MouseButtonPress && ((QMouseEvent*)event)->button() == Qt::RightButton) {
			m_bRightButtonPressed = true;
		}
		else if (event->type() == QEvent::FocusOut && !ui.txtCertificate->property("hidden").toBool()) {
			if (!ui.txtCertificate->property("modified").toBool() && !m_bRightButtonPressed) {
				QSignalBlocker Blocker(ui.txtCertificate);
				ui.txtCertificate->setProperty("hidden", true);
				int Pos = g_Certificate.indexOf("HWID:");
				if (Pos == -1)
					Pos = g_Certificate.indexOf("UPDATEKEY:");

				QByteArray truncatedCert = (g_Certificate.left(Pos) + "...");
				int namePos = truncatedCert.indexOf("NAME:");
				int datePos = truncatedCert.indexOf("DATE:");
				if (namePos != -1 && datePos != -1 && datePos > namePos)
					truncatedCert = truncatedCert.mid(0, namePos + 5) + " ...\n" + truncatedCert.mid(datePos);
				ui.txtCertificate->setPlainText(truncatedCert);
			}
		}

		if (event->type() == QEvent::FocusOut) {
			m_bRightButtonPressed = false;
		}
	}

	return QWidget::eventFilter(source, event);
}

void CSupportPage::CertChanged()
{
	m_CertChanged = true;
	QPalette palette = QApplication::palette();
	ui.txtCertificate->setPalette(palette);
	ui.txtCertificate->setProperty("modified", true);
}

void CSupportPage::KeyChanged()
{
	ui.btnGetCert->setEnabled(ui.txtSerial->text().length() > 5);
}

#define GET_DAYS_FROM_SEC(sec) (((sec) + (60*60*24 - 1)) / (60*60*24))

void CSupportPage::UpdateCert()
{
	CSupportCert* pCert = CSupportCert::Instance();

	ui.lblCertExp->setVisible(false);
	ui.lblEvalCert->setVisible(g_Certificate.isEmpty());

	//ui.lblCertLevel->setVisible(!g_Certificate.isEmpty());
	if (!g_Certificate.isEmpty())
	{
		ui.txtCertificate->setProperty("hidden", true);
		int Pos = g_Certificate.indexOf("HWID:");
		if (Pos == -1)
			Pos = g_Certificate.indexOf("UPDATEKEY:");

		QByteArray truncatedCert = (g_Certificate.left(Pos) + "...");
		int namePos = truncatedCert.indexOf("NAME:");
		int datePos = truncatedCert.indexOf("DATE:");
		if (namePos != -1 && datePos != -1 && datePos > namePos)
			truncatedCert = truncatedCert.mid(0, namePos + 5) + " ...\n" + truncatedCert.mid(datePos);
		QSignalBlocker Blocker(ui.txtCertificate);
		ui.txtCertificate->setPlainText(truncatedCert);
		ui.txtCertificate->setProperty("modified", false);
		//ui.lblSupport->setVisible(false);

		QString ReNewUrl = pCert->Text(CSupportCert::ePageRenewUrl);
		if (CERT_IS_TYPE(g_CertInfo, eCertPatreon))
			ReNewUrl = "https://xanasoft.com/get-supporter-certificate/";

		QPalette palette = QApplication::palette();
		if (pCert->IsDarkTheme())
			palette.setColor(QPalette::Text, Qt::black);
		if (g_CertInfo.expired) {
			palette.setColor(QPalette::Base, QColor(255, 255, 192));
			QString infoMsg = pCert->Text(CSupportCert::ePageExpired).arg(ReNewUrl);
			if (g_CertInfo.active) {
				if (g_CertInfo.grace_period)
					infoMsg.append(tr("<br /><font color='red'>Plus features will be disabled in %1 days.</font>").arg(GET_DAYS_FROM_SEC(g_CertInfo.expirers_in_sec + 30*60*60*24)));
				else if (!g_CertInfo.outdated) // must be an expiren medium or large cert on an old build
					infoMsg.append(pCert->Text(CSupportCert::ePageExpiredButActive));
			} else
				infoMsg.append(tr("<br />Plus features are no longer enabled."));
			ui.lblCertExp->setText(infoMsg);
			ui.lblCertExp->setVisible(true);
		}
		else {
			if (g_CertInfo.expirers_in_sec > 0 && g_CertInfo.expirers_in_sec < (60 * 60 * 24 * 30)) {
				ui.lblCertExp->setText(pCert->Text(CSupportCert::ePageExpiresSoon).arg(GET_DAYS_FROM_SEC(g_CertInfo.expirers_in_sec)).arg(ReNewUrl));
				ui.lblCertExp->setVisible(true);
			}
			palette.setColor(QPalette::Base, QColor(192, 255, 192));
		}
		ui.txtCertificate->setPalette(palette);

		QString ExpInfo;
		if(g_CertInfo.expirers_in_sec > 0)
			ExpInfo = tr("Expires in: %1 days").arg(GET_DAYS_FROM_SEC(g_CertInfo.expirers_in_sec));
		else if(g_CertInfo.expirers_in_sec < 0)
			ExpInfo = tr("Expired: %1 days ago").arg(GET_DAYS_FROM_SEC(-g_CertInfo.expirers_in_sec));
		if (CERT_IS_TYPE(g_CertInfo, eCertPatreon))
			ExpInfo += tr("; eligible Patreons can always <a href=\"https://xanasoft.com/get-supporter-certificate/\">obtain an updated certificate</a> from xanasoft.com");
		ui.lblCert->setText(ExpInfo);

		QString ToolTip;
		ui.lblCertOpt->setText(pCert->CertOptions(&ToolTip));
		ui.lblCertOpt->setToolTip(ToolTip);
	}
	else
	{
		ui.lblCert->clear();
		ui.lblCertOpt->clear();

		int EvalCount = theConf->GetInt("User/EvalCount", 0);
		if(EvalCount >= EVAL_MAX)
			ui.lblEvalCert->setText(pCert->Text(CSupportCert::ePageEvalUsedUp).arg(EvalCount).arg(EVAL_MAX));
		else
			ui.lblEvalCert->setText(pCert->Text(CSupportCert::ePageEvalOffer).arg(pCert->EvalDays()));
		ui.lblEvalCert->setToolTip(pCert->Text(CSupportCert::ePageEvalTooltip).arg(pCert->EvalDays()).arg(EVAL_MAX));
	}
}

void CSupportPage::OnGetCert()
{
	CSupportCert* pCert = CSupportCert::Instance();

	QByteArray Certificate;
	if (!ui.txtCertificate->property("hidden").toBool())
		Certificate = ui.txtCertificate->toPlainText().toUtf8();
	else
		Certificate = g_Certificate;
	QString Serial = ui.txtSerial->text();

	QString Message;

	QStringList Prefixes = pCert->SerialPrefixes();
	bool bOurs = Prefixes.isEmpty();
	for (const QString& Prefix : Prefixes) {
		if (Serial.startsWith(Prefix, Qt::CaseInsensitive))
			bOurs = true;
	}
	if (!bOurs) {
		Message = pCert->Text(CSupportCert::eSerialNotOurs);
	}
	else if(Certificate.isEmpty())
	{
		if (Serial.length() > 5 && Serial.at(4).toUpper() == 'U') {
			Message = pCert->Text(CSupportCert::eUpgradeKeyNoCert);
		}

		else if (Serial.length() > 5 && Serial.at(4).toUpper() == 'R') {
			Message = pCert->Text(CSupportCert::eRenewKeyNoCert);
		}

		if (!Message.isEmpty())
			Message += tr("<br /><br /><u>If you have not read the product description and obtained this key by mistake, please contact us via email (provided on our website) to resolve this issue.</u>");
	}

	if (!Message.isEmpty()) {
		ShowError(this, Message);
		return;
	}

	QVariantMap Params;
	if(!Certificate.isEmpty())
		Params["key"] = GetArguments(Certificate, u'\n', u':').value("UPDATEKEY");

	COnlineUpdater* pUpdater = COnlineUpdater::Instance();
	CUpdaterProgressPtr pProgress = pUpdater->GetSupportCert(Serial, this, SLOT(OnCertData(const QByteArray&, const QVariantMap&)), Params);
	pUpdater->ShowProgress(pProgress, tr("Retrieving certificate..."));
}

void CSupportPage::OnStartEval()
{
	CSupportCert::StartEval(this, this, SLOT(OnCertData(const QByteArray&, const QVariantMap&)));
}

void CSupportPage::OnCertData(const QByteArray& Certificate, const QVariantMap& Params)
{
	if (Certificate.isEmpty())
	{
		QString Error = Params["error"].toString();
		qDebug() << Error;
		if (Error == "max eval reached") {
			if (theConf->GetInt("User/EvalCount", 0) < EVAL_MAX)
				theConf->SetValue("User/EvalCount", EVAL_MAX);
		}
		QString Message = tr("Error retrieving certificate: %1").arg(Error.isEmpty() ? tr("Unknown Error (probably a network issue)") : Error);
		ShowError(this, Message);
		return;
	}
	ui.txtCertificate->setProperty("hidden", false);
	ui.txtCertificate->setPlainText(Certificate);
	ApplyCert();
}

void CSupportPage::ApplyCert()
{
	CSupportCert* pCert = CSupportCert::Instance();

	if (!pCert->CanApplyCertificate())
		return;

	if (ui.txtCertificate->property("hidden").toBool())
		return;

	QByteArray Certificate = ui.txtCertificate->toPlainText().toUtf8();
	if (g_Certificate != Certificate) {

		QPalette palette = QApplication::palette();

		if (pCert->IsDarkTheme())
			palette.setColor(QPalette::Text, Qt::black);

		ui.lblCertExp->setVisible(false);

		bool bRet = CSupportCert::ApplyCertificate(Certificate, this);

		if (bRet && CERT_IS_TYPE(g_CertInfo, eCertEvaluation)) {
			int EvalCount = theConf->GetInt("User/EvalCount", 0);
			EvalCount++;
			theConf->SetValue("User/EvalCount", EvalCount);
		}

		if (CSupportCert::CertRefreshRequired())
			CSupportCert::TryRefreshCert(this, this, SLOT(OnCertData(const QByteArray&, const QVariantMap&)));

		if (Certificate.isEmpty())
			palette.setColor(QPalette::Base, Qt::white);
		else if (!bRet)
			palette.setColor(QPalette::Base, QColor(255, 192, 192));
		else
			palette.setColor(QPalette::Base, QColor(192, 255, 192));

		ui.txtCertificate->setPalette(palette);
	}

	m_CertChanged = false;
}
