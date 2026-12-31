#include "SupportDialog.h"
#include "SupportCert.h"
#include <QPushButton>
#include <QLabel>
#include <QBoxLayout>
#include <QGridLayout>
#include <QTimerEvent>
#ifdef _WIN32
#include <Windows.h>
#endif

bool CSupportDialog::Show(const QString& Message, bool NoGo, int Wait)
{
	CSupportCert* pCert = CSupportCert::Instance();
	CSupportDialog dialog(Message, NoGo, Wait);
	int ret = pCert ? pCert->ExecDialog(&dialog) : dialog.exec();
	return ret != QDialog::Rejected;
}

CSupportDialog::CSupportDialog(const QString& Message, bool NoGo, int Wait, QWidget *parent)
	: QDialog(parent)
{
	CSupportCert* pCert = CSupportCert::Instance();

	Qt::WindowFlags flags = windowFlags();
	flags |= Qt::CustomizeWindowHint;
	flags &= ~Qt::WindowContextHelpButtonHint;
	setWindowFlags(flags);

#ifdef _WIN32
	SetForegroundWindow((HWND)QWidget::winId());
#else
	activateWindow();
	raise();
#endif

	this->setWindowFlag(Qt::WindowStaysOnTopHint, pCert && pCert->IsAlwaysOnTop());

	this->setWindowTitle(pCert ? pCert->Text(CSupportCert::eReminderTitle) : QString());

	this->resize(420, 300);
	QVBoxLayout* verticalLayout = new QVBoxLayout(this);
	QGridLayout* gridLayout = new QGridLayout();

	QHBoxLayout* horizontalLayout = new QHBoxLayout();
	m_Buttons[0] = new QPushButton(this);
	horizontalLayout->addWidget(m_Buttons[0]);
	m_Buttons[1] = new QPushButton(this);
	horizontalLayout->addWidget(m_Buttons[1]);
	m_Buttons[2] = new QPushButton(this);
	horizontalLayout->addWidget(m_Buttons[2]);
	gridLayout->addLayout(horizontalLayout, 2, 0, 1, 1);

	QLabel* label = new QLabel(this);
	QSizePolicy sizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
	sizePolicy.setHorizontalStretch(0);
	sizePolicy.setVerticalStretch(0);
	sizePolicy.setHeightForWidth(label->sizePolicy().hasHeightForWidth());
	label->setSizePolicy(sizePolicy);
	label->setAlignment(Qt::AlignCenter);
	label->setWordWrap(true);
	label->setText(Message);
	connect(label, &QLabel::linkActivated, this, [](const QString& Url) {
		if (CSupportCert* pCert = CSupportCert::Instance())
			pCert->OpenUrl(Url);
	});
	gridLayout->addWidget(label, 1, 0, 1, 1);

	QLabel* logo = new QLabel(this);
	logo->setFrameShape(QFrame::StyledPanel);
	logo->setFrameShadow(QFrame::Plain);
	logo->setAlignment(Qt::AlignCenter);
	if (pCert)
		pCert->SetupReminderLogo(logo);
	gridLayout->addWidget(logo, 0, 0, 1, 1);

	verticalLayout->addLayout(gridLayout);


	for (int s = rand() % 3,  i = 0; i < 3; i++)
	{
		QPushButton* pButton = m_Buttons[(s + i) % 3];
		pButton->setAutoDefault(false);
		pButton->setProperty("Action", (i == 1 && NoGo) ? 3 : i);
		connect(pButton, SIGNAL(clicked(bool)), this, SLOT(OnButton()));
	}

	m_CountDown = NoGo ? 0 : Wait;

	UpdateButtons();

	m_uTimerID = startTimer(1000);
}

CSupportDialog::~CSupportDialog()
{
	killTimer(m_uTimerID);
}

void CSupportDialog::timerEvent(QTimerEvent* pEvent)
{
	if (pEvent->timerId() != m_uTimerID)
		return;

	if (m_CountDown >= 0)
		UpdateButtons();
}

void CSupportDialog::UpdateButtons()
{
	if (m_CountDown-- > 0)
		m_Buttons[1]->setText(tr("%1").arg(m_CountDown + 1));
	else
	{
		for (int i = 0; i < 3; i++) {
			QPushButton* pButton = m_Buttons[i];
			switch (pButton->property("Action").toInt()) {
			case 0:	pButton->setText(tr("Quit")); break;
			case 1:	pButton->setText(tr("Continue")); break;
			case 2: pButton->setText(tr("Get Certificate")); break;
			case 3: pButton->setText(tr("Enter Certificate")); break;
			}
		}
	}
}

void CSupportDialog::OnButton()
{
	CSupportCert* pCert = CSupportCert::Instance();
	int Action = ((QPushButton*)sender())->property("Action").toInt();

	if (Action == 3) {
		// the product's settings, on the certificate page; done when it has one
		if (pCert) {
			pCert->ShowSupportSettings(this, [this, pCert]() {
				if (pCert->ReminderSatisfied(this))
					accept();
			});
		}
	}
	else if (Action == 2) {
		if (pCert)
			pCert->OpenUrl(pCert->Text(CSupportCert::eReminderGetCertUrl));
	}
	else if (Action == 1)
		accept();
	else
		reject();
}
