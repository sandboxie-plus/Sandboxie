#pragma once

#include <QWidget>
#include <QCheckBox>
#include "ui_UpdaterPage.h"

//
// The updater's page of the settings ("Support && Updates"): when and what
// to check, the release channel, what to do with an update, the versions on
// the server, and what else the product keeps up to date.
//

class CUpdaterPage : public QWidget
{
	Q_OBJECT

public:
	CUpdaterPage(QWidget* parent = nullptr);

	void				ConnectSignals(QObject* pReceiver, const char* pOptChanged);
	void				LoadSettings();
	void				SaveSettings();
	void				OnShown();

	// The check box of one of the product's update options (UpdateOptions), by its key.
	QCheckBox*			Option(const QString& Key) const;

	Ui::UpdaterPage		ui;

private slots:
	void				UpdateCert();
	void				UpdateUpdater();
	void				GetUpdates();
	void				OnUpdateData(const QVariantMap& Data, const QVariantMap& Params);
	void				OnUpdate(const QString& Channel);

private:
	QVariantMap			m_UpdateData;
	QList<QCheckBox*>	m_Options;
};
