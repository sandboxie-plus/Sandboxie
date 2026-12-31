#pragma once

//
// The support reminder of the Xanasoft tools, the same files in each: a
// message, the product's logo and three buttons in random order (Quit,
// Continue - after a count down - and Get Certificate; Enter Certificate in
// place of Continue when the program may not go on without one).
//
// When it is shown and what it says is the product's (CSbieCert::CheckSupport
// for Sandboxie); the title, logo, links and the settings page come from the
// product's CSupportCert.
//

#include <QDialog>

class QPushButton;

class CSupportDialog : public QDialog
{
	Q_OBJECT

public:
	CSupportDialog(const QString& Message, bool NoGo = false, int Wait = 3, QWidget *parent = Q_NULLPTR);
	~CSupportDialog();

	// Shows it (the product's CSupportCert::ExecDialog); false: the user chose to quit.
	static bool			Show(const QString& Message, bool NoGo = false, int Wait = 3);

private slots:
	void				OnButton();

protected:
	void				timerEvent(QTimerEvent* pEvent);
	int					m_uTimerID;

	int					m_CountDown;

private:
	void				UpdateButtons();

	QPushButton*		m_Buttons[3];
};
