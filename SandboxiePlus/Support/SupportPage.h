#pragma once

#include <QWidget>
#include "ui_SupportPage.h"

//
// The certificate's page of the settings ("Support && Updates"): the
// certificate, the serial, the evaluation certificate. What it says about the
// product comes from the product's CSupportCert.
//

class CSupportPage : public QWidget
{
	Q_OBJECT

public:
	CSupportPage(QWidget* parent = nullptr);

	void				ConnectSignals(QObject* pReceiver, const char* pOptChanged);
	void				LoadSettings();
	void				SaveSettings();
	void				OnShown();

	Ui::SupportPage		ui;

private slots:
	void				CertChanged();
	void				KeyChanged();
	void				UpdateCert();
	void				OnGetCert();
	void				OnStartEval();
	void				OnCertData(const QByteArray& Certificate, const QVariantMap& Params);
	void				ApplyCert();

protected:
	bool				eventFilter(QObject *watched, QEvent *e) override;

	bool				m_CertChanged;
};
