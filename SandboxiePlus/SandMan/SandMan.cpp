#include "stdafx.h"
#include "SandMan.h"
#include <QHelpEvent>
#include <QToolTip>
#include <QPlainTextEdit>
#include <QClipboard>
#include "Wizards/BoxAssistant.h"

#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/ExitDialog.h"
#include "../MiscHelpers/Common/SortFilterProxyModel.h"
#include "Views/SbieView.h"
#include "../MiscHelpers/Common/CheckableMessageBox.h"
#include <QAbstractItemView>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QVBoxLayout>
#include <QWinEventNotifier>
#include "../MiscHelpers/Common/MultiErrorDialog.h"
#include "../QSbieAPI/SbieUtils.h"
#include "../QSbieAPI/Sandboxie/BoxBorder.h"
#include "../QSbieAPI/Sandboxie/SbieTemplates.h"
#include "Windows/SettingsWindow.h"
#include "Windows/RecoveryWindow.h"
#include <QtConcurrent>
#include "../MiscHelpers/Common/SettingsWidgets.h"
#include "Windows/OptionsWindow.h"
#include "../MiscHelpers/Common/TreeItemModel.h"
#include "../MiscHelpers/Common/ListItemModel.h"
#include "Views/TraceView.h"
#include "Views/LogAutoScroll.h"
#include "Windows/SelectBoxWindow.h"
#include "../UGlobalHotkey/uglobalhotkeys.h"
#include "Wizards/SetupWizard.h"
#include "Helpers/WinAdmin.h"
#include "../MiscHelpers/Common/OtherFunctions.h"
#include "Windows/SupportDialog.h"
#include "../MiscHelpers/Archive/Archive.h"
#include "../MiscHelpers/Archive/ArchiveFS.h"
#include "Views/FileView.h"
#include "OnlineUpdater.h"
#include "../MiscHelpers/Common/NeonEffect.h"
#include <QVariantAnimation>
#include <QSessionManager>
#include "Helpers/FullScreen.h"
#include "Helpers/StorageInfo.h"
#include "Windows/ShellBoxSelector.h"
#include "Helpers/WinHelper.h"
#include "../QSbieAPI/Helpers/DbgHelper.h"
#include "Windows/BoxImageWindow.h"
#include "Boxes/BoxReport.h"
#include "Windows/DocumentationWindow.h"
#include "Helpers/IniHighlighter.h"
#include "Helpers/Documentation.h"
#include "Brand.h"
#include "Mcp/McpServer.h"
#include "Mcp/McpSession.h"
#include "Mcp/McpConnectDialog.h"
#include "Mcp/McpSessionWindow.h"
#include "Mcp/McpOperate.h"
#include "Engine/BoxEngine.h"
#include "BoxTransfer.h"
#include "Engine/ScriptManager.h"
#include "AddonManager.h"
#include "Windows/PopUpWindow.h"
#ifdef PRODUCT_WINEBOXIE
#include "Windows/WineDebuggerDialog.h"
#endif
#include "CustomStyles.h"
#include <QElapsedTimer>
#include <QScreen>

Q_DECLARE_METATYPE(CSandMan::SSbieMsg)

namespace {
enum { MessageContextRole = Qt::UserRole + 2 };

bool CanTroubleshoot(const CSandMan::SSbieMsg& msg)
{
	const quint32 id = msg.MsgCode & 0xFFFF;
	if (!id || !theGUI->GetScripts())
		return false;
	theGUI->GetScripts()->PrepareMessageIssues();
	return !CBoxAssistant::FindMessageIssue(msg.MsgCode).isEmpty();
}

QString MessagePreview(QString text)
{
	return text.replace("\r\n", " ").replace('\n', ' ').replace('\r', ' ')
		.replace(QChar(0x2028), ' ').replace(QChar(0x2029), ' ');
}

#ifndef _DEBUG
QString LinkedPreview(const QString& message, const QString& link, const QString& process)
{
	const int start = process == "System" ? 0 : process.size() + 2;
	return MessagePreview(message.left(start)).toHtmlEscaped()
		+ "<a href=\"" + link.toHtmlEscaped() + "\">" + message.mid(start, 8).toHtmlEscaped()
		+ "</a>" + MessagePreview(message.mid(start + 8)).toHtmlEscaped();
}
#endif

void ShowMessageTip(const QPoint& pos, const QString& text, QWidget* widget)
{
	QToolTip::showText(pos, "<div style=\"white-space:pre-wrap\">" + text.toHtmlEscaped() + "</div>", widget);
}

// Compact only the painted text. Copy and search still use the complete display role.
class CMessageDelegate : public CTreeItemDelegate
{
public:
	QString displayText(const QVariant& value, const QLocale& locale) const override
	{
		return MessagePreview(CTreeItemDelegate::displayText(value, locale));
	}

	bool helpEvent(QHelpEvent* event, QAbstractItemView* view, const QStyleOptionViewItem& option, const QModelIndex& index) override
	{
		if (event->type() == QEvent::ToolTip && index.column() == 1) {
			ShowMessageTip(event->globalPos(), index.data().toString(), view->viewport());
			return true;
		}
		return CTreeItemDelegate::helpEvent(event, view, option, index);
	}
};

class CMessageLabel : public QLabel
{
public:
	QPersistentModelIndex Index;

	bool event(QEvent* event) override
	{
		if (event->type() == QEvent::ToolTip && Index.isValid()) {
			ShowMessageTip(static_cast<QHelpEvent*>(event)->globalPos(), Index.data().toString(), this);
			return true;
		}
		return QLabel::event(event);
	}
};
}

CSbiePlusAPI* theAPI = NULL;

#ifdef _WIN32
#include <wtypes.h>
#endif
#include <QAbstractNativeEventFilter>
#include <QWindow>
#ifdef _WIN32
#include <dbt.h>
#endif

class CNativeEventFilter : public QAbstractNativeEventFilter
{
public:
    virtual bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result)
	{
#ifdef _WIN32
		if (eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG")
		{
			MSG *msg = static_cast<MSG *>(message);

			//if(msg->message != 275 && msg->message != 1025)
			//	qDebug() << msg->message;

			if (msg->message == WM_NOTIFY)
			{
				//return true;
			}
			else if (msg->message == WM_DEVICECHANGE)
			{
				if (msg->wParam == DBT_DEVICEARRIVAL // Drive letter added
				 || msg->wParam == DBT_DEVICEREMOVECOMPLETE) // Drive letter removed
				{
					/*DEV_BROADCAST_HDR* deviceBroadcast = (DEV_BROADCAST_HDR*)msg->lParam;
					if (deviceBroadcast->dbch_devicetype == DBT_DEVTYP_VOLUME) {
					}*/
					if (theGUI)
						theGUI->UpdateDrives();
				}
				/*else if ((msg->wParam & 0xFF80) == 0xAA00 && msg->lParam == 'xobs')
				{
					UCHAR driveNumber = (UCHAR)(msg->wParam & 0x1F);
					if (driveNumber < 26) {
					}
				}
				else if (msg->wParam == DBT_DEVNODES_CHANGED) // hardware changed
				{
				}*/
			}
			else if (msg->message == WM_SETTINGCHANGE)
			{
				if (theGUI && theConf->GetInt("Options/UseDarkTheme", 2) == 2)
					theGUI->UpdateTheme();
			}
			else if (msg->message == WM_ACTIVATE && LOWORD(msg->wParam) != WA_INACTIVE)
			{
				// Qt 6.8 qwindows: activating a window that is blocked by a modal one calls
				// QWindowsWindow::windowsWindowOf(QGuiApplication::modalWindow())->alertWindow()
				// without a null check, so it crashes when the current modal window has no
				// platform window (yet / any more). Qt would only call DefWindowProc for a
				// blocked window, so do just that and keep the message away from it.
				QWindow* pModal = QGuiApplication::modalWindow();
				if (pModal && !pModal->handle()) {
					if (result)
						*result = DefWindowProcW(msg->hwnd, msg->message, msg->wParam, msg->lParam);
					return true;
				}
			}
			else if (msg->message == WM_SHOWWINDOW && msg->wParam)
			{
				QWidget* pWidget = QWidget::find((WId)msg->hwnd);
				if (theGUI && pWidget) {
					if (theConf->GetBool("Options/CoverWindows", false) && pWidget->isWindow()) {
						ProtectWindow((HWND)pWidget->winId(), 0x0);    // Clear
						ProtectWindow((HWND)pWidget->winId());         // Apply protection
					}

					if (pWidget && (pWidget->windowType() | Qt::Dialog) == Qt::Dialog)
						theGUI->UpdateTitleTheme(msg->hwnd);
				}
			}
		}
#endif
		return false;
	}
};

#ifdef _WIN32
HWND MainWndHandle = NULL;
#endif

CSandMan* theGUI = NULL;

extern QString g_PendingMessage;

static int CGetTargetMonitorSetting()
{
	return theConf->GetInt("Options/WindowTargetMonitor", -1);
}

static int CGetNonMainTargetMonitorSetting()
{
	return theConf->GetInt("Options/NonMainWindowTargetMonitor", -1);
}

static int CGetMonitorFallbackSetting()
{
	int fallbackSetting = theConf->GetInt("Options/WindowMonitorFallback", -3);
	if (fallbackSetting != -4 && fallbackSetting != -2 && fallbackSetting != -3 && fallbackSetting != 0)
		fallbackSetting = -3;
	return fallbackSetting;
}

static int CGetRecoveryTargetMonitorSetting()
{
	return theConf->GetInt("Options/RecoveryWindowTargetMonitor", CGetNonMainTargetMonitorSetting());
}

static int CGetNotificationTargetMonitorSetting()
{
	return theConf->GetInt("Options/NotificationWindowTargetMonitor", CGetNonMainTargetMonitorSetting());
}

static int CGetSupportDialogTargetMonitorSetting()
{
	return theConf->GetInt("Options/SupportDialogWindowTargetMonitor", CGetNonMainTargetMonitorSetting());
}

static int CGetDocumentationTargetMonitorSetting()
{
	return theConf->GetInt("Options/DocumentationWindowTargetMonitor", CGetNonMainTargetMonitorSetting());
}

static int CGetWindowsMonitorNumber(const QString& screenName)
{
	int markerPos = screenName.lastIndexOf("DISPLAY", -1, Qt::CaseInsensitive);
	if (markerPos < 0)
		return -1;

	QString tail = screenName.mid(markerPos + 7);
	if (tail.isEmpty())
		return -1;

	int digitCount = 0;
	while (digitCount < tail.length() && tail[digitCount].isDigit())
		digitCount++;
	if (digitCount == 0)
		return -1;
	bool ok = false;
	int number = tail.left(digitCount).toInt(&ok);
	return ok ? number : -1;
}

static QScreen* CGetTargetMonitorBySetting(int monitorSetting, bool fromSetting);

static int CGetDisplayNumberForScreen(QScreen* pScreen)
{
#ifdef _WIN32
	if (!pScreen)
		return -1;

	QRect geometry = pScreen->geometry();
	QPoint center = geometry.center();
	POINT point = { center.x(), center.y() };
	HMONITOR monitor = MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST);
	if (!monitor)
		return -1;

	MONITORINFOEXW monitorInfo;
	memset(&monitorInfo, 0, sizeof(monitorInfo));
	monitorInfo.cbSize = sizeof(monitorInfo);
	if (!GetMonitorInfoW(monitor, &monitorInfo))
		return -1;

	QString deviceName = QString::fromWCharArray(monitorInfo.szDevice);
	return CGetWindowsMonitorNumber(deviceName);
#else
	// screens have no numbers of their own here: the place in Qt's list, from 1
	int Index = QGuiApplication::screens().indexOf(pScreen);
	return Index == -1 ? -1 : Index + 1;
#endif
}

#ifdef _WIN32 // Windows only: monitor handles
static bool CIsMonitorAttachedToDesktop(HMONITOR monitor)
{
	if (!monitor)
		return false;

	MONITORINFOEXW monitorInfo;
	memset(&monitorInfo, 0, sizeof(monitorInfo));
	monitorInfo.cbSize = sizeof(monitorInfo);
	if (!GetMonitorInfoW(monitor, &monitorInfo))
		return false;

	DISPLAY_DEVICEW displayDevice;
	memset(&displayDevice, 0, sizeof(displayDevice));
	displayDevice.cb = sizeof(displayDevice);
	if (!EnumDisplayDevicesW(monitorInfo.szDevice, 0, &displayDevice, 0))
		return false;

	return (displayDevice.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) != 0;
}
#endif

static bool CIsScreenUsable(QScreen* pScreen)
{
#ifdef _WIN32
	if (!pScreen)
		return false;

	QRect geometry = pScreen->geometry();
	if (!geometry.isValid())
		return false;

	QPoint center = geometry.center();
	POINT point = { center.x(), center.y() };
	HMONITOR monitor = MonitorFromPoint(point, MONITOR_DEFAULTTONULL);
	if (!monitor)
		return false;

	return CIsMonitorAttachedToDesktop(monitor);
#else
	return pScreen && pScreen->geometry().isValid() && QGuiApplication::screens().contains(pScreen);
#endif
}

#ifdef _WIN32 // Windows only: monitor handles
static QScreen* CGetScreenFromMonitorHandle(HMONITOR monitor)
{
	if (!monitor)
		return NULL;

	MONITORINFOEXW monitorInfo;
	memset(&monitorInfo, 0, sizeof(monitorInfo));
	monitorInfo.cbSize = sizeof(monitorInfo);
	if (!GetMonitorInfoW(monitor, &monitorInfo))
		return NULL;

	int displayNumber = CGetWindowsMonitorNumber(QString::fromWCharArray(monitorInfo.szDevice));
	if (displayNumber > 0)
		return CGetTargetMonitorBySetting(displayNumber, false);

	QPoint center((monitorInfo.rcMonitor.left + monitorInfo.rcMonitor.right) / 2, (monitorInfo.rcMonitor.top + monitorInfo.rcMonitor.bottom) / 2);
	QScreen* screen = QGuiApplication::screenAt(center);
	if (screen)
		return screen;

	return QGuiApplication::primaryScreen();
}
#endif

static QScreen* CGetActiveScreen()
{
#ifdef _WIN32
	POINT cursorPos;
	if (GetCursorPos(&cursorPos)) {
		HMONITOR monitor = MonitorFromPoint(cursorPos, MONITOR_DEFAULTTONEAREST);
		QScreen* screen = CGetScreenFromMonitorHandle(monitor);
		if (screen)
			return screen;
	}

	HWND foregroundWindow = GetForegroundWindow();
	if (foregroundWindow) {
		HMONITOR monitor = MonitorFromWindow(foregroundWindow, MONITOR_DEFAULTTONULL);
		QScreen* screen = CGetScreenFromMonitorHandle(monitor);
		if (screen)
			return screen;
	}

	return QGuiApplication::primaryScreen();
#else
	// where the pointer is
	QScreen* pScreen = QGuiApplication::screenAt(QCursor::pos());
	return pScreen ? pScreen : QGuiApplication::primaryScreen();
#endif
}

static QScreen* CGetTargetMonitorBySetting(int monitorSetting, bool fromSetting)
{
	if (monitorSetting < 0)
		return NULL;

	if (monitorSetting == 0)
		return QGuiApplication::primaryScreen();

	QList<QScreen*> screens = QGuiApplication::screens();
	bool hasDisplayNumbers = false;
	for (int i = 0; i < screens.count(); i++) {
		int number = CGetDisplayNumberForScreen(screens[i]);
		if (number == monitorSetting)
			return screens[i];
		if (number > 0)
			hasDisplayNumbers = true;
	}

	// Preserve legacy lookup when fallback is disabled. Otherwise only interpret
	// stored values as indices on desktops without Windows display numbers.
	if ((!fromSetting || hasDisplayNumbers) && CGetMonitorFallbackSetting() != -4)
		return NULL;

	int legacyIndex = monitorSetting - 1;
	if (legacyIndex >= 0 && legacyIndex < screens.count())
		return screens[legacyIndex];

	return NULL;
}

static QScreen* CGetMainWindowScreen()
{
	if (!theGUI)
		return QGuiApplication::primaryScreen();

	QRect frame = theGUI->frameGeometry();
	QScreen* pScreen = QGuiApplication::screenAt(frame.center());
	if (!pScreen)
		pScreen = theGUI->screen();
	if (!pScreen)
		pScreen = QGuiApplication::primaryScreen();
	return pScreen;
}

static QScreen* CGetConfiguredFallbackScreen(QWidget* pWidget, QScreen* pSourceScreen, QScreen* pFailedScreen)
{
	int fallbackSetting = CGetMonitorFallbackSetting();
	if (fallbackSetting == -4)
		return pSourceScreen != pFailedScreen && CIsScreenUsable(pSourceScreen) ? pSourceScreen : NULL;

	QScreen* pFallbackScreen = NULL;
	if (fallbackSetting == -2)
		pFallbackScreen = pWidget == theGUI ? pSourceScreen : CGetMainWindowScreen();
	else if (fallbackSetting == 0)
		pFallbackScreen = QGuiApplication::primaryScreen();
	else
		pFallbackScreen = CGetActiveScreen();

	if (pFallbackScreen != pFailedScreen && CIsScreenUsable(pFallbackScreen))
		return pFallbackScreen;

	// Prefer the original screen to moving the window to an arbitrary display.
	if (pSourceScreen != pFailedScreen && pSourceScreen != pFallbackScreen && CIsScreenUsable(pSourceScreen))
		return pSourceScreen;

	for (QScreen* pScreen : QGuiApplication::screens()) {
		if (pScreen != pFailedScreen && pScreen != pFallbackScreen && pScreen != pSourceScreen && CIsScreenUsable(pScreen))
			return pScreen;
	}
	return NULL;
}

static void CApplyConfiguredMonitorPlacement(QWidget* pWidget)
{
	if (!pWidget || !pWidget->isWindow())
		return;

	QRect frame = pWidget->frameGeometry();
	if (!frame.isValid())
		return;

	QScreen* pSourceScreen = QGuiApplication::screenAt(frame.center());
	if (!pSourceScreen)
		pSourceScreen = pWidget->screen();
	if (!pSourceScreen)
		pSourceScreen = QGuiApplication::primaryScreen();
	if (!pSourceScreen)
		return;

	int monitorSetting = -1;
	if (pWidget == theGUI)
		monitorSetting = CGetTargetMonitorSetting();
	else if (qobject_cast<CPopUpWindow*>(pWidget))
		monitorSetting = CGetNotificationTargetMonitorSetting();
	else if (qobject_cast<CSupportDialog*>(pWidget))
		monitorSetting = CGetSupportDialogTargetMonitorSetting();
	else if (qobject_cast<CDocumentationWindow*>(pWidget))
		monitorSetting = CGetDocumentationTargetMonitorSetting();
	else if (qobject_cast<CRecoveryWindow*>(pWidget) || qobject_cast<CRecoveryLogWnd*>(pWidget))
		monitorSetting = CGetRecoveryTargetMonitorSetting();
	else
		monitorSetting = CGetNonMainTargetMonitorSetting();

	if (monitorSetting < 0 && monitorSetting != -2 && monitorSetting != -3) {
		QScreen* currentScreen = pSourceScreen;
		if (currentScreen && CIsScreenUsable(currentScreen))
			return;

		QScreen* fallbackScreen = CGetConfiguredFallbackScreen(pWidget, pSourceScreen, currentScreen);
		if (!fallbackScreen)
			return;

		QRect targetArea = fallbackScreen->availableGeometry();
		int minX = targetArea.left();
		int minY = targetArea.top();
		int maxX = targetArea.left() + qMax(0, targetArea.width() - frame.width());
		int maxY = targetArea.top() + qMax(0, targetArea.height() - frame.height());
		int newX = qBound(minX, frame.left(), maxX);
		int newY = qBound(minY, frame.top(), maxY);
		pWidget->move(newX, newY);
		return;
	}

	QScreen* pTargetScreen = NULL;
	if (monitorSetting == -2) {
		if (pWidget == theGUI)
			return;
		pTargetScreen = CGetMainWindowScreen();
	}
	else if (monitorSetting == -3)
		pTargetScreen = CGetActiveScreen();
	else
		pTargetScreen = CGetTargetMonitorBySetting(monitorSetting, true);

	if (!CIsScreenUsable(pTargetScreen))
		pTargetScreen = CGetConfiguredFallbackScreen(pWidget, pSourceScreen, pTargetScreen);
	if (!pTargetScreen)
		return;

	QRect sourceArea = pSourceScreen->availableGeometry();
	QRect targetArea = pTargetScreen->availableGeometry();

	int relX = frame.left() - sourceArea.left();
	int relY = frame.top() - sourceArea.top();

	int minX = targetArea.left();
	int minY = targetArea.top();
	int maxX = targetArea.left() + qMax(0, targetArea.width() - frame.width());
	int maxY = targetArea.top() + qMax(0, targetArea.height() - frame.height());

	int newX = qBound(minX, targetArea.left() + relX, maxX);
	int newY = qBound(minY, targetArea.top() + relY, maxY);

	pWidget->move(newX, newY);
}

// What the Plus layer needs from the program, handed on to the main window.
#include "BoxPlusHost.h"
class CSandManHost : public CBoxPlusHost
{
public:
	bool IsWFPEnabled() const override { return theGUI && theGUI->IsWFPEnabled(); }
	void CheckResults(const QList<SB_STATUS>& Results, bool bAsync = false) override { if (theGUI) theGUI->CheckResults(Results, theGUI, bAsync); }
	void OnLogMessage(const QString& Message, bool bNotify = false) override { if (theGUI) theGUI->OnLogMessage(Message, bNotify); }
};
static CSandManHost g_SandManHost;
CBoxPlusHost* theHost = &g_SandManHost;

CSandMan::CSandMan(const QString& BoxDesktop, bool bAutoRun, CStartupMessageBuffer& StartupMessages, QWidget *parent)
	: QMainWindow(parent)
{
#if defined(Q_OS_WIN)
	MainWndHandle = (HWND)winId();

	QApplication::instance()->installNativeEventFilter(new CNativeEventFilter);
#endif

	CArchive::Init();

	m_BoxDesktop = BoxDesktop;

	theGUI = this;

	m_DarkTheme = false;

	QDesktopServices::setUrlHandler("http", this, "OpenUrl");
	QDesktopServices::setUrlHandler("https", this, "OpenUrl");
	QDesktopServices::setUrlHandler("sbie", this, "OpenUrl");

	m_StartMenuUpdatePending = false;
	m_MessageLogPlainItemModeUntil = 0;
	m_MessageLogFlushPending = false;
	m_FlushingMessageLog = false;

	m_ThemeUpdatePending = false;
	m_DefaultStyle = QApplication::style()->objectName();
	m_DefaultPalett = QApplication::palette();
	m_DefaultFontSize = QApplication::font().pointSizeF();

	m_DarkPalett.setColor(QPalette::Light, QColor(96, 96, 96));
	m_DarkPalett.setColor(QPalette::Midlight, QColor(64, 64, 64));
	m_DarkPalett.setColor(QPalette::Mid, QColor(48, 48, 48));
	m_DarkPalett.setColor(QPalette::Dark, QColor(53, 53, 53));
	m_DarkPalett.setColor(QPalette::Shadow, QColor(25, 25, 25));
	m_DarkPalett.setColor(QPalette::Window, QColor(53, 53, 53));
	m_DarkPalett.setColor(QPalette::WindowText, Qt::white);
	m_DarkPalett.setColor(QPalette::Base, QColor(25, 25, 25));
	m_DarkPalett.setColor(QPalette::AlternateBase, QColor(53, 53, 53));
	m_DarkPalett.setColor(QPalette::ToolTipBase, QColor(53, 53, 53));
	m_DarkPalett.setColor(QPalette::ToolTipText, Qt::white);
	m_DarkPalett.setColor(QPalette::Text, Qt::white);
	m_DarkPalett.setColor(QPalette::Button, QColor(53, 53, 53));
	m_DarkPalett.setColor(QPalette::ButtonText, Qt::white);
	m_DarkPalett.setColor(QPalette::BrightText, Qt::red);
	m_DarkPalett.setColor(QPalette::Link, QColor(218, 130, 42));
	m_DarkPalett.setColor(QPalette::LinkVisited, QColor(218, 130, 42));
	m_DarkPalett.setColor(QPalette::Highlight, QColor(42, 130, 218));
	m_DarkPalett.setColor(QPalette::HighlightedText, Qt::black);
	m_DarkPalett.setColor(QPalette::PlaceholderText, QColor(96, 96, 96));
	m_DarkPalett.setColor(QPalette::Disabled, QPalette::WindowText, Qt::darkGray);
	m_DarkPalett.setColor(QPalette::Disabled, QPalette::Text, Qt::darkGray);
	m_DarkPalett.setColor(QPalette::Disabled, QPalette::Light, Qt::black);
	m_DarkPalett.setColor(QPalette::Disabled, QPalette::ButtonText, Qt::darkGray);

	LoadLanguage();

	CFinder::m_CaseInsensitiveIcon = GetIcon("CaseSensitive");
	CFinder::m_RegExpStrIcon = GetIcon("RegExp");
	CFinder::m_HighlightIcon = GetIcon("Highlight");

	if (!theConf->IsWritable()) {
		QMessageBox::critical(this, "Sandboxie-Plus", tr("WARNING: Sandboxie-Plus.ini in %1 cannot be written to, settings will not be saved.").arg(theConf->GetConfigDir()));
	}

	m_bOnTop = false;
	m_bExit = false;
	m_LastCheckInternetMs = 0;
	m_bHasInternet = true;

	// Use monotonic ticks so clock changes cannot affect polling intervals.
	// Stagger the initial process and ImBox polls to spread startup work.
	quint64 now = GetCurTick();
	m_LastReloadBoxesMs = now;
	m_LastUpdateProcessesMs = now + 1000;
	m_LastImBoxQueryMs = now + 2000;
	m_LastImageMountRefreshMs = now;
	m_LastForceProcessDisabledMs = 0;
	m_LastMonitoringStatusMs = 0;
	m_bForceProcessDisabledCached = false;
	m_bMonitoringCached = false;

	m_ImDiskReady = true;

	theAPI = new CSbiePlusAPI(this);
	connect(theAPI, SIGNAL(StatusChanged()), this, SLOT(OnStatusChanged()));
#ifdef PRODUCT_WINEBOXIE
	// a snapshot before setup steps install something: off unless turned on; asked about, once or until told not to
	theAPI->m_AskSnapshotBeforeSetup = [this](const QString& BoxName) {
		bool bDontAsk = false;
		auto Ret = CCheckableMessageBox::question(this, "Wineboxie",
			tr("Something is about to be installed into box %1. Take a snapshot of the box first, so that the installation can be gone back on "
				"(Snapshots Manager)?\n\nYes turns this on for all boxes; it can be turned off again in the global settings, on the Wine page.").arg(BoxName),
			tr("Don't ask again"), &bDontAsk, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::No, QMessageBox::Question);
		if (Ret == QDialogButtonBox::Yes) {
			theAPI->GetGlobalSettings()->SetText("SnapshotBeforeSetup", "y");	// and so asked no more
			return true;
		}
		if (bDontAsk)
			theAPI->GetGlobalSettings()->SetText("SnapshotBeforeSetup", "n");
		return false;
	};
#endif

	connect(theAPI, SIGNAL(BoxAdded(const CSandBoxPtr&)), this, SLOT(OnBoxAdded(const CSandBoxPtr&)));
	connect(theAPI, SIGNAL(BoxOpened(const CSandBoxPtr&)), this, SLOT(OnBoxOpened(const CSandBoxPtr&)));
	connect(theAPI, SIGNAL(BoxClosed(const CSandBoxPtr&)), this, SLOT(OnBoxClosed(const CSandBoxPtr&)));
	connect(theAPI, SIGNAL(BoxCleaned(CSandBoxPlus*)), this, SLOT(OnBoxCleaned(CSandBoxPlus*)));

	UpdateDrives();

#ifdef INSIDER_BUILD
	QString appTitle = tr("Sandboxie-Plus Insider [%1]").arg(QString(__DATE__));
#else
	QString appTitle = tr("Sandboxie-Plus v%1").arg(GetVersion());
#endif
	if (IsElevated())
		appTitle.append(tr(" (Administrator)"));

	this->setWindowTitle(appTitle);

	setAcceptDrops(true);

#ifdef _WIN32
	m_pBoxBorder = new CBoxBorder(theAPI, this);
#else
	m_pBoxBorder = NULL;	// LINUX-TODO: no box borders
#endif

#ifdef _WIN32
	m_SbieTemplates = new CSbieTemplatesEx(theAPI, this);
#else
	m_SbieTemplates = NULL;	// templates are found per box, see PLAN 4.3
#endif
	m_pMcpServerImpl = NULL;
	m_pMcpServer = NULL;	// the menu entry: only the full menus have one


	m_bConnectPending = false;
	m_bStopPending = false;


	m_pUpdater = new COnlineUpdater(this);

	m_SbieScripts = new CScriptManager(this);

	m_AddonManager = new CAddonManager(this);


	m_pMainWidget = new QWidget(this);

	m_pMenuBar = menuBar();
	connect(m_pMenuBar, SIGNAL(hovered(QAction*)), this, SLOT(OnMenuHover(QAction*)));

	QWidget* pMenuWidget = new QWidget(this);
	m_pMenuLayout = new QHBoxLayout(pMenuWidget);
	m_pMenuLayout->setContentsMargins(0, 0, 0, 0);
	//m_pMenuLayout->addWidget(m_pMenuBar);
	m_pMenuLayout->setMenuBar(m_pMenuBar);
	//m_pMenuLayout->addWidget(m_pLabel);
	//m_pMenuLayout->addStretch(10);
	setMenuWidget(pMenuWidget);

	CreateUI();
	setCentralWidget(m_pMainWidget);

	m_iRefreshTick = 0;

	m_pSummaryInfo = new QLabel();
	m_pSummaryInfo->setProperty("documentationBackgroundGuide", property("documentationBackgroundGuide"));
	m_pSummaryInfo->setContentsMargins(4, 0, 8, 0);
	statusBar()->addPermanentWidget(m_pSummaryInfo, 1); // stretch=1 -> left-aligned summary

	m_pTraceInfo = new QLabel();
	m_pDisabledForce = new QLabel();
	m_pDisabledRecovery = new QLabel();
	m_pDisabledMessages = new QLabel();
	m_pRamDiskInfo = NULL;
	statusBar()->addPermanentWidget(m_pTraceInfo);
	statusBar()->addPermanentWidget(m_pDisabledForce);
	statusBar()->addPermanentWidget(m_pDisabledRecovery);
	statusBar()->addPermanentWidget(m_pDisabledMessages);
	OnDisablePopUp(); // update statusbar



	m_pHotkeyManager = new UGlobalHotkeys(this);
	connect(m_pHotkeyManager, SIGNAL(activated(size_t)), SLOT(OnHotKey(size_t)));
	SetupHotKeys();

	m_BoxColors[CSandBoxPlus::eHardenedPlus] = qRgb(238,35,4);
	m_BoxColors[CSandBoxPlus::eHardened] = qRgb(247,125,2);
	m_BoxColors[CSandBoxPlus::eDefaultPlus] = qRgb(1,133,248);
	m_BoxColors[CSandBoxPlus::eDefault] = qRgb(246,246,2);
	m_BoxColors[CSandBoxPlus::eAppBoxPlus] = qRgb(3,232,232);
	m_BoxColors[CSandBoxPlus::eAppBox] = qRgb(0,253,0);
	m_BoxColors[CSandBoxPlus::eInsecure] = qRgb(244,3,244);
	m_BoxColors[CSandBoxPlus::eOpen] = qRgb(255,255,255);
	m_BoxColors[CSandBoxPlus::ePrivate] = qRgb(56,56,56);

	CreateTrayIcon(bAutoRun);

	LoadState();

	m_pProgressDialog = new CProgressDialog("");
	m_pProgressDialog->setWindowTitle("Sandboxie-Plus");
	m_pProgressDialog->setWindowModality(Qt::ApplicationModal);
	connect(m_pProgressDialog, SIGNAL(Cancel()), this, SLOT(OnCancelAsync()));
	m_pProgressModal = false;

	m_pPopUpWindow = new CPopUpWindow();

	bool bAlwaysOnTop = theConf->GetBool("Options/AlwaysOnTop", false);
	this->setWindowFlag(Qt::WindowStaysOnTopHint, bAlwaysOnTop);
	m_pPopUpWindow->setWindowFlag(Qt::WindowStaysOnTopHint, bAlwaysOnTop);
	m_pProgressDialog->setWindowFlag(Qt::WindowStaysOnTopHint, bAlwaysOnTop);

	//connect(theAPI, SIGNAL(LogMessage(const QString&, bool)), this, SLOT(OnLogMessage(const QString&, bool)));
	connect(theAPI, SIGNAL(LogSbieMessage(quint32, const QStringList&, quint32)), this, SLOT(OnLogSbieMessage(quint32, const QStringList&, quint32)));
#ifdef PRODUCT_WINEBOXIE
	// The setup steps of a box (the AutoExec lines of its templates) run before its first program.
	connect(theAPI, &CWineAPI::BoxSetupProgress, this, [this](const QString& BoxName, const QString& Text) {
		OnLogMessage(tr("%1: setup: %2").arg(BoxName).arg(Text));
	});
	// What a look at a box's prefix found: after its setup, and when its last program ended.
	connect(theAPI, &CWineAPI::BoxTemplatesFound, this, [this](const QString& BoxName, const QStringList& Suggested, const QStringList& Stale) {
		auto Titles = [](const QStringList& Names) {
			QStringList Titles;
			foreach(const QString& Name, Names) {
				QString Title = theAPI->SbieIniGet2("Template_" + Name, "Tmpl.Title", 0, false, true, true);
				Titles.append(Title.isEmpty() ? Name : Title);
			}
			return Titles.join(", ");
		};
		if (!Suggested.isEmpty())
			OnLogMessage(tr("%1: templates suggested for what is in this box: %2. They can be turned on in the box's options under App Templates.").arg(BoxName).arg(Titles(Suggested)), true);
		if (!Stale.isEmpty())
			OnLogMessage(tr("%1: templates of this box that are not meant for its version of Wine: %2.").arg(BoxName).arg(Titles(Stale)), true);
	});
	connect(theAPI, &CWineAPI::BoxMessage, this, [this](const QString& BoxName, const QString& Text) {
		OnLogMessage(BoxName + ": " + Text, true);
	});
	// a program that crashed waits for a debugger (Wine Debugging: keep it for one): where, and how to get there
	connect(theAPI, &CWineAPI::DebuggerWaiting, this, [](const QString& BoxName, const QString& Program, int Port, bool bCrashed) {
		CWineDebuggerDialog::Show(BoxName, Program, Port, bCrashed);
	});
	connect(theAPI, &CWineAPI::BoxSetupFinished, this, [this](const QString& BoxName, bool Ok, const QString& Error) {
		if (Ok)
			OnLogMessage(tr("%1: setup finished.").arg(BoxName));
		else // said so that it is seen: the program that was asked for is not started
			OnLogMessage(tr("%1: setup incomplete, the program was not started; it is tried again with the next start. %2").arg(BoxName).arg(Error), true);
	});
#endif
	connect(theAPI, SIGNAL(NotAuthorized(bool, bool&)), this, SLOT(OnNotAuthorized(bool, bool&)), Qt::DirectConnection);
	connect(theAPI, SIGNAL(QueuedRequest(quint32, quint32, quint32, const QVariantMap&)), this, SLOT(OnQueuedRequest(quint32, quint32, quint32, const QVariantMap&)), Qt::QueuedConnection);
	connect(theAPI, SIGNAL(FileToRecover(const QString&, const QString&, const QString&, quint32)), this, SLOT(OnFileToRecover(const QString&, const QString&, const QString&, quint32)), Qt::QueuedConnection);
	connect(theAPI, SIGNAL(ConfigReloaded()), this, SLOT(OnIniReloaded()));

    connect(qApp, &QGuiApplication::commitDataRequest, this, &CSandMan::commitData);

	m_uTimerID = startTimer(1000);

	if (!bAutoRun && g_PendingMessage.isEmpty())
		SafeShow(this);

	OnStatusChanged();
	if (CSbieUtils::IsRunning(CSbieUtils::eAll) || theConf->GetBool("Options/StartIfStopped", true))
	{
		SB_RESULT(void*) Status = ConnectSbie();
		HandleMaintenance(Status, &StartupMessages);
	}
	else
		StartupMessages.Finish(false);

#ifdef _WIN32
	connect(CSymbolProvider::Instance(), SIGNAL(StatusChanged(const QString&)), this, SLOT(OnSymbolStatus(const QString&)));
#endif

	//qApp->setWindowIcon(GetIcon("IconEmptyDC", false));
}

CSandMan::~CSandMan()
{
	if (m_pMcpServerImpl)
		m_pMcpServerImpl->Stop();
	delete m_pDocumentationWindow.data();
	theAPI->StopStartMenuScans();

	m_pPopUpWindow->close();
	delete m_pPopUpWindow;

	if(theAPI->IsMonitoring())
		theAPI->EnableMonitor(false);

	delete m_pBoxBorder;

	killTimer(m_uTimerID);

	m_pTrayIcon->show();
	m_pTrayIcon->hide();

	StoreState();

	CBoxEngine::StopAll();

	// A Box Assistant still open owns a CWizardEngine whose shadow boxes must be
	// discarded through theAPI; as our child it would only be destroyed after
	// theAPI is gone (QObject children are deleted after this body runs).
	foreach(CBoxAssistant* pWizard, findChildren<CBoxAssistant*>(Qt::FindDirectChildrenOnly))
		delete pWizard;

	theAPI = NULL;

	theGUI = NULL;
}

void CSandMan::LoadState(bool bFull)
{
	if (bFull) {
		setWindowState(Qt::WindowNoState);
		restoreGeometry(theConf->GetBlob("MainWindow/Window_Geometry"));
		restoreState(theConf->GetBlob("MainWindow/Window_State"));
	}

	//m_pBoxTree->restoreState(theConf->GetBlob("MainWindow/BoxTree_Columns"));
	if(m_pMessageLog) m_pMessageLog->GetView()->header()->restoreState(theConf->GetBlob("MainWindow/LogList_Columns"));
	if(m_pRecoveryLog) m_pRecoveryLog->GetView()->header()->restoreState(theConf->GetBlob("MainWindow/RecoveryLog_Columns"));
	if(m_pLogSplitter) m_pLogSplitter->restoreState(theConf->GetBlob("MainWindow/Log_Splitter"));
	if(m_pPanelSplitter) m_pPanelSplitter->restoreState(theConf->GetBlob("MainWindow/Panel_Splitter"));
	if(m_pLogTabs) m_pLogTabs->setCurrentIndex(theConf->GetInt("MainWindow/LogTab", 0));
}

void CSandMan::StoreState()
{
	theConf->SetBlob("MainWindow/Window_Geometry", saveGeometry());
	theConf->SetBlob("MainWindow/Window_State", saveState());

	//theConf->SetBlob("MainWindow/BoxTree_Columns", m_pBoxTree->saveState());
	if(m_pMessageLog) theConf->SetBlob("MainWindow/LogList_Columns", m_pMessageLog->GetView()->header()->saveState());
	if(m_pRecoveryLog) theConf->SetBlob("MainWindow/RecoveryLog_Columns", m_pRecoveryLog->GetView()->header()->saveState());
	if(m_pLogSplitter) theConf->SetBlob("MainWindow/Log_Splitter", m_pLogSplitter->saveState());
	if(m_pPanelSplitter) theConf->SetBlob("MainWindow/Panel_Splitter", m_pPanelSplitter->saveState());
	if(m_pLogTabs) theConf->SetValue("MainWindow/LogTab", m_pLogTabs->currentIndex());
}

QIcon CSandMan::GetIcon(const QString& Name, int iAction)
{
	int iNoIcons = theConf->GetInt("Options/NoIcons", 2);
	if (iNoIcons == 2)
		iNoIcons = theConf->GetInt("Options/ViewMode", 1) == 2 ? 1 : 0;
	if(iAction && iNoIcons)
		return QIcon();

	QString Path = QApplication::applicationDirPath() + "/Icons/" + Name + ".png";
	if(QFile::exists(Path))
		return QIcon(Path);
	return QIcon((iAction == 1 ? ":/Actions/" : ":/") + Name + ".png");
}

void CSandMan::CreateUI()
{
	SetUITheme();

	// Clear old ToolBar references.
	m_pNewBoxButton = nullptr;
	m_pCleanUpButton = nullptr;
	m_pEditIniButton = nullptr;
	m_pMcpButton = nullptr;

	int iViewMode = theConf->GetInt("Options/ViewMode", 1);

	if(iViewMode == 2)
		CreateOldMenus();
	else
		CreateMenus(iViewMode == 1);

	m_pMainLayout = new QVBoxLayout(m_pMainWidget);
	m_pMainLayout->setContentsMargins(2,2,2,2);
	m_pMainLayout->setSpacing(0);

	if(iViewMode == 1)
		CreateToolBar(false);
	else {
		m_pSeparator = NULL;
		CreateLabel();
		m_pMenuLayout->addWidget(m_pLabel);
		UpdateLabel();
	}

	CreateView(iViewMode);

	if (iViewMode != 2) {
		m_pMenuBrowse->setChecked(theConf->GetBool("Options/ShowFilePanel", false));
		m_pFileView->setVisible(m_pMenuBrowse->isChecked());
	}

	foreach(QAction * pAction, m_pViewMode->actions())
		pAction->setChecked(pAction->data().toInt() == iViewMode);

	statusBar()->setVisible(iViewMode == 1);

	if(m_pKeepTerminated) m_pKeepTerminated->setChecked(theConf->GetBool("Options/KeepTerminated"));
	if(m_pAutoExpand) m_pAutoExpand->setChecked(theConf->GetBool("Options/AutoExpandTree", true));
	if(m_pShowAllSessions) m_pShowAllSessions->setChecked(theConf->GetBool("Options/ShowAllSessions"));

	m_pWndTopMost->setChecked(theConf->GetBool("Options/AlwaysOnTop", false));


	// pizza background
	int iUsePizza = theConf->GetInt("Options/UseBackground", 2);
	if (iUsePizza == 2)
		iUsePizza = theConf->GetInt("Options/ViewMode", 1) == 2 ? 1 : 0;
	if (iUsePizza)
	{
		QPalette pizzaPalete = GetBoxView()->GetTree()->palette(); // QPalette pizzaPalete = QApplication::palette();
		SetPaleteTexture(pizzaPalete, QPalette::Base, QImage(":/Assets/background.png"));
		GetBoxView()->GetTree()->setPalette(pizzaPalete); // QApplication::setPalette(pizzaPalete);
		GetFileView()->GetTree()->setPalette(pizzaPalete); // QApplication::setPalette(pizzaPalete);
	}
}

void CSandMan::CreateMaintenanceMenu()
{
		m_pMaintenance = m_pMenuFile->addMenu(CSandMan::GetIcon("Maintenance"), tr("&Maintenance"));
			m_pConnect = m_pMaintenance->addAction(CSandMan::GetIcon("Connect"), tr("Connect"), this, SLOT(OnMaintenance()));
			m_pDisconnect = m_pMaintenance->addAction(CSandMan::GetIcon("Disconnect"), tr("Disconnect"), this, SLOT(OnMaintenance()));
			m_pMaintenance->addSeparator();
			m_pStopAll = m_pMaintenance->addAction(CSandMan::GetIcon("Stop"), tr("Stop All"), this, SLOT(OnMaintenance()));
			m_pMaintenanceItems = m_pMaintenance->addMenu(CSandMan::GetIcon("ManMaintenance"), tr("&Advanced"));
				m_pInstallDrv = m_pMaintenanceItems->addAction(tr("Install Driver"), this, SLOT(OnMaintenance()));
				m_pStartDrv = m_pMaintenanceItems->addAction(tr("Start Driver"), this, SLOT(OnMaintenance()));
				m_pStopDrv = m_pMaintenanceItems->addAction(tr("Stop Driver"), this, SLOT(OnMaintenance()));
				m_pUninstallDrv = m_pMaintenanceItems->addAction(tr("Uninstall Driver"), this, SLOT(OnMaintenance()));
				m_pMaintenanceItems->addSeparator();
				m_pInstallSvc = m_pMaintenanceItems->addAction(tr("Install Service"), this, SLOT(OnMaintenance()));
				m_pStartSvc = m_pMaintenanceItems->addAction(tr("Start Service"), this, SLOT(OnMaintenance()));
				m_pStopSvc = m_pMaintenanceItems->addAction(tr("Stop Service"), this, SLOT(OnMaintenance()));
				m_pUninstallSvc = m_pMaintenanceItems->addAction(tr("Uninstall Service"), this, SLOT(OnMaintenance()));
#ifdef PRODUCT_WINEBOXIE
				// There is no driver and nothing to install. The service is started when it is needed
				// and leaves by itself; by hand it can be started to stay, and stopped.
				m_pMaintenanceItems->menuAction()->setVisible(false);
				m_pMaintenanceItems->removeAction(m_pStartSvc);
				m_pMaintenanceItems->removeAction(m_pStopSvc);
				m_pMaintenance->insertAction(m_pStopAll, m_pStartSvc);
				m_pMaintenance->insertAction(m_pStopAll, m_pStopSvc);
				m_pStartSvc->setIcon(CSandMan::GetIcon("Start"));
				m_pStopSvc->setIcon(CSandMan::GetIcon("Stop"));
				m_pStartSvc->setToolTip(tr("Start the Wineboxie service so that it stays until it is stopped. Without this it is started when it is needed and leaves when no box is running."));
#endif

#ifdef _WIN32
			QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
			QString ImDiskCpl = env.value("SystemRoot") + "\\system32\\imdisk.cpl";
			if (QFile::exists(ImDiskCpl)) {
				m_pImDiskCpl = m_pMaintenance->addAction(LoadWindowsIcon(ImDiskCpl, 0), tr("Virtual Disks"), this, [ImDiskCpl]() {
					std::wstring imDiskCpl = ImDiskCpl.toStdWString();
					SHELLEXECUTEINFOW si = { 0 };
					si.cbSize = sizeof(si);
					si.lpVerb = L"runas";
					si.lpFile = imDiskCpl.c_str();
					si.nShow = SW_SHOW;
					ShellExecuteExW(&si);
				});
			}
#endif

			m_pMaintenance->addSeparator();
			m_pSetupWizard = m_pMaintenance->addAction(CSandMan::GetIcon("Wizard"), tr("Setup Wizard"), this, SLOT(OnMaintenance()));
			//m_pUpdateCore = m_pMaintenance->addAction(CSandMan::GetIcon("Install"), tr("Update Core Files"), this, SLOT(OnMaintenance()));
			if(theGUI->IsFullyPortable())
				m_pUninstallAll = m_pMaintenance->addAction(CSandMan::GetIcon("Uninstall"), tr("Uninstall All"), this, SLOT(OnMaintenance()));
}

void CSandMan::CreateViewBaseMenu()
{
		m_pViewMode = new QActionGroup(m_pMenuView);
		MakeAction(m_pViewMode, m_pMenuView, tr("Simple View"), 0);
		MakeAction(m_pViewMode, m_pMenuView, tr("Advanced View"), 1);
		MakeAction(m_pViewMode, m_pMenuView, tr("Vintage View (like SbieCtrl)"), 2);
		connect(m_pViewMode, SIGNAL(triggered(QAction*)), this, SLOT(OnViewMode(QAction*)));

		m_pMenuView->addSeparator();
		m_pWndTopMost = m_pMenuView->addAction(tr("Always on Top"), this, SLOT(OnAlwaysTop()));
		m_pWndTopMost->setCheckable(true);
}

void CSandMan::CreateHelpMenu(bool bAdvanced)
{
	m_pMenuHelp = m_pMenuBar->addMenu(tr("&Help"));
		//m_pMenuHelp->addAction(tr("Support Sandboxie-Plus on Patreon"), this, SLOT(OnHelp()));
		//m_pSupport = m_pMenuHelp->addAction(tr("Support Sandboxie-Plus with Donations"), this, SLOT(OnHelp()));
		//if (!bAdvanced) {
		//	m_pMenuHelp->removeAction(m_pSupport);
		//	m_pMenuBar->addAction(m_pSupport);
		//}
		m_pContribution = m_pMenuHelp->addAction(CSandMan::GetIcon("Support"), tr("Contribute to Sandboxie-Plus"), this, SLOT(OnHelp()));
		m_pBoxAssistant = m_pMenuHelp->addAction(CSandMan::GetIcon("FirstAid"), tr("Troubleshooting Wizard"), this, SLOT(OnBoxAssistant()));
		m_pMcpHelp = m_pMenuHelp->addAction(CSandMan::GetIcon("ChatBot"),
			tr("Troubleshoot with an AI Agent"), this, SLOT(OnMcpHelp()));
		m_pMcpHelp->setToolTip(tr("Set up an AI agent to look at a sandbox with you - which "
			"clients are supported, and the exact configuration each one needs."));
		m_pMenuHelp->addAction(CSandMan::GetIcon("Help"), tr("Offline Documentation"), this, [this]() {
			GetDocumentationWindow()->ShowDocumentation();
		});
		m_pManual = m_pMenuHelp->addAction(CSandMan::GetIcon("Help"), tr("Online Documentation"), this, SLOT(OnHelp()));
		m_pForum = m_pMenuHelp->addAction(CSandMan::GetIcon("Forum"), tr("Visit Support Forum"), this, SLOT(OnHelp()));
		m_pMenuHelp->addSeparator();
		m_pUpdate = m_pMenuHelp->addAction(CSandMan::GetIcon("Update"), tr("Check for Updates"), this, SLOT(CheckForUpdates()));
		m_pMenuHelp->addSeparator();
		m_pAboutQt = m_pMenuHelp->addAction(tr("About the Qt Framework"), this, SLOT(OnAbout()));
		m_pAbout = m_pMenuHelp->addAction(CSandMan::GetIcon("IconFull", 2), tr("About Sandboxie-Plus"), this, SLOT(OnAbout()));
}

void CSandMan::CreateMenus(bool bAdvanced)
{
	m_pMenuBar->clear();

#ifdef _WIN32
	m_pMenuFile = m_pMenuBar->addMenu(tr("&Sandbox"));
#elif defined(PRODUCT_WINEBOXIE)
	m_pMenuFile = m_pMenuBar->addMenu(tr("&Winebox"));
#endif
		m_pNewBox = m_pMenuFile->addAction(CSandMan::GetIcon("NewBox"), tr("Create New Box"), this, SLOT(OnSandBoxAction()));
		m_pNewGroup = m_pMenuFile->addAction(CSandMan::GetIcon("Group"), tr("Create Box Group"), this, SLOT(OnSandBoxAction()));
#ifdef PRODUCT_WINEBOXIE
		m_pImportPrefixes = m_pMenuFile->addAction(CSandMan::GetIcon("Folder"), tr("Import Wine Prefixes"), this, SLOT(OnImportPrefixes()));
		m_pInstallProgram = m_pMenuFile->addAction(CSandMan::GetIcon("Software"), tr("Install a Program..."), this, SLOT(OnInstallProgram()));
#endif
		m_pImportBoxes = m_pMenuFile->addAction(CSandMan::GetIcon("UnPackBox"), tr("Import Boxes"), this, SLOT(OnSandBoxAction()));
		m_pImportBoxes->setEnabled(CArchive::IsInit());
		m_pExportBoxes = m_pMenuFile->addAction(CSandMan::GetIcon("PackBox"), tr("Export Boxes"), this, SLOT(OnSandBoxAction()));
		m_pExportBoxes->setEnabled(CArchive::IsInit());
		m_pMenuFile->addSeparator();
		m_pRunBoxed = m_pMenuFile->addAction(CSandMan::GetIcon("Run"), tr("Run Sandboxed"), this, SLOT(OnSandBoxAction()));
		m_pPauseAll = m_pMenuFile->addAction(CSandMan::GetIcon("Pause"), tr("Suspend All Processes"), this, SLOT(OnPauseAll()));
		m_pEmptyAll = m_pMenuFile->addAction(CSandMan::GetIcon("EmptyAll"), tr("Terminate All Processes"), this, SLOT(OnEmptyAll()));
		m_pLockAll = m_pMenuFile->addAction(CSandMan::GetIcon("LockClosed"), tr("Lock All Encrypted Boxes"), this, SLOT(OnLockAll()));
#ifndef _WIN32
		m_pLockAll->setVisible(false); // Windows only: encrypted box images, Sandboxie's desktops, elevation
#endif
		m_pMenuFile->addSeparator();
		m_pWndFinder = m_pMenuFile->addAction(CSandMan::GetIcon("finder"), tr("Is Window Sandboxed?"), this, SLOT(OnWndFinder()));
#ifndef _WIN32
		{ extern bool CanPickWindow(); m_pWndFinder->setVisible(CanPickWindow()); } // a Wayland session lets no program pick a window
#endif

	if(bAdvanced || theGUI->IsFullyPortable())
		CreateMaintenanceMenu();
	else {
		m_pMaintenance = NULL;
			m_pConnect = NULL;
			m_pDisconnect = NULL;
			m_pMaintenanceItems = NULL;
			m_pInstallDrv = NULL;
			m_pStartDrv = NULL;
			m_pStopDrv = NULL;
			m_pUninstallDrv = NULL;
			m_pInstallSvc = NULL;
			m_pStartSvc = NULL;
			m_pStopSvc = NULL;
			m_pUninstallSvc = NULL;
			m_pStopAll = NULL;
			m_pUninstallAll = NULL;
			m_pSetupWizard = NULL;
			//m_pUpdateCore = NULL;
	}

		m_pDefaultDesktop = m_pMenuFile->addAction(CSandMan::GetIcon("Monitor"), tr("Return to Default Desktop"), this, SLOT(OnDefaultDesktop()));
#ifndef _WIN32
		m_pDefaultDesktop->setVisible(false); // Windows only: encrypted box images, Sandboxie's desktops, elevation
#endif
		if (m_BoxDesktop.isEmpty()) m_pDefaultDesktop->setEnabled(false);
		m_pMenuFile->addSeparator();
		m_pRestart = m_pMenuFile->addAction(CSandMan::GetIcon("Shield9"), tr("Restart As Admin"), this, SLOT(OnRestartAsAdmin()));
#ifndef _WIN32
		m_pRestart->setVisible(false); // Windows only: encrypted box images, Sandboxie's desktops, elevation
#endif
		m_pRestart->setEnabled(!IsElevated());
		m_pExit = m_pMenuFile->addAction(CSandMan::GetIcon("Quit"), tr("Exit"), this, SLOT(OnExit()));


	m_pMenuView = m_pMenuBar->addMenu(tr("&View"));

		CreateViewBaseMenu();

	if(bAdvanced) {
		m_pMenuView->addSeparator();

		m_pShowHidden = m_pMenuView->addAction(tr("Show Hidden Boxes"));
		m_pShowHidden->setCheckable(true);
		m_pShowAllSessions = m_pMenuView->addAction(tr("Show All Sessions"), this, SLOT(OnProcView()));
		m_pShowAllSessions->setCheckable(true);
	}
	else {
		m_pShowHidden = NULL;
		m_pShowAllSessions = NULL;
	}

		m_pMenuView->addSeparator();
		m_pMenuBrowse = m_pMenuView->addAction(CSandMan::GetIcon("Explore"), tr("Show File Panel"), this, SLOT(OnProcView()));
		m_pMenuBrowse->setCheckable(true);
		m_pMenuBrowse->setShortcut(QKeySequence("Ctrl+D"));
		m_pMenuBrowse->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		this->addAction(m_pMenuBrowse);

		m_pMenuView->addSeparator();

		m_pRefreshAll = m_pMenuView->addAction(CSandMan::GetIcon("Refresh"), tr("Refresh View"), this, SLOT(OnRefresh()));
		m_pRefreshAll->setShortcut(QKeySequence("F5"));
		m_pRefreshAll->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		this->addAction(m_pRefreshAll);

	if(bAdvanced) {
		m_pCleanUpMenu = m_pMenuView->addMenu(CSandMan::GetIcon("Clean"), tr("Clean Up"));
			m_pCleanUpProcesses = m_pCleanUpMenu->addAction(tr("Cleanup Processes"), this, SLOT(OnCleanUp()));
			m_pCleanUpMenu->addSeparator();
			m_pCleanUpMsgLog = m_pCleanUpMenu->addAction(tr("Cleanup Message Log"), this, SLOT(OnCleanUp()));
			m_pCleanUpTrace = m_pCleanUpMenu->addAction(tr("Cleanup Trace Log"), this, SLOT(OnCleanUp()));
			m_pCleanUpRecovery = m_pCleanUpMenu->addAction(tr("Cleanup Recovery Log"), this, SLOT(OnCleanUp()));

		m_pKeepTerminated = m_pMenuView->addAction(CSandMan::GetIcon("Keep"), tr("Keep terminated"), this, SLOT(OnProcView()));
		m_pKeepTerminated->setCheckable(true);

		m_pAutoExpand = m_pMenuView->addAction(CSandMan::GetIcon("Expand"), tr("Auto Expand Tree"), this, SLOT(OnAutoExpand()));
		m_pAutoExpand->setCheckable(true);
	}
	else {
		m_pCleanUpMenu = NULL;
			m_pCleanUpProcesses = NULL;
			m_pCleanUpMsgLog = NULL;
			m_pCleanUpTrace = NULL;
			m_pCleanUpRecovery = NULL;

		m_pKeepTerminated = NULL;

		m_pAutoExpand = NULL;
	}
		m_pMenuView->addSeparator();
		m_pEnableMonitoring = m_pMenuView->addAction(CSandMan::GetIcon("SetLogging"), tr("Trace Logging"), this, SLOT(OnMonitoring()));
		// Simple View also uses this checked state to toggle standalone monitoring.
		m_pEnableMonitoring->setCheckable(true);
	if (!bAdvanced)
		m_pMenuView->addAction(CSandMan::GetIcon("Recover"), tr("Recovery Log"), this, SLOT(OnRecoveryLog()));


	m_pMenuOptions = m_pMenuBar->addMenu(tr("&Options"));
		m_pMenuSettings = m_pMenuOptions->addAction(CSandMan::GetIcon("Settings"), tr("Global Settings"), this, SLOT(OnSettings()));

		m_pMenuOptions->addSeparator();
		m_pDisableForce = m_pMenuOptions->addAction(CSandMan::GetIcon("PauseForce"), tr("Pause Forcing Programs"), this, SLOT(OnDisableForce()));
		m_pDisableForce->setCheckable(true);
		m_pDisableForce2 = new QAction(CSandMan::GetIcon("PauseForce"), tr("Pause Forcing Programs"));
#ifndef _WIN32
		// nothing is forced into a box here
		m_pDisableForce->setVisible(false);
		m_pDisableForce2->setVisible(false);
#endif
		m_pDisableForce2->setCheckable(true);
		connect(m_pDisableForce2, SIGNAL(triggered()), this, SLOT(OnDisableForce2()));
	if(bAdvanced) {
		m_pDisableRecovery = m_pMenuOptions->addAction(GetIcon("DisableRecovery"), tr("Disable File Recovery"), this, SLOT(OnDisablePopUp()));
		m_pDisableRecovery->setCheckable(true);
		m_pDisableRecovery->setChecked(theConf->GetBool("UIConfig/DisabledRecovery", false));
		m_pDisableMessages = m_pMenuOptions->addAction(GetIcon("DisableMessagePopup"), tr("Disable Message Popup"), this, SLOT(OnDisablePopUp()));
		m_pDisableMessages->setCheckable(true);
		m_pDisableMessages->setChecked(theConf->GetBool("UIConfig/DisableMessages", false));
	}
	else {
		m_pDisableRecovery = NULL;
		m_pDisableMessages = NULL;
	}

		m_pMenuOptions->addSeparator();
		m_pMcpServer = m_pMenuOptions->addAction(CSandMan::GetIcon("ChatBot"),
			tr("AI Agent Connection (MCP)"), this, SLOT(OnToggleMcpServer()));
		m_pMcpServer->setCheckable(true);
		m_pMcpServer->setToolTip(tr("Let a local AI agent inspect this Sandboxie installation. Off until you turn it on, and unreachable from inside a sandbox."));
		m_pMcpWindowAction = m_pMenuOptions->addAction(CSandMan::GetIcon("ChatBot"),
			tr("AI Agent Session Window"), this, SLOT(OnMcpShowWindow()));
		m_pMcpWindowAction->setToolTip(tr("Everything the agent has asked for and what you answered. Opens on its own when an agent connects."));

		m_pMenuOptions->addSeparator();
		m_pEditIni = m_pMenuOptions->addAction(CSandMan::GetIcon("Editor"), tr("Edit Sandboxie.ini"), this, SLOT(OnEditIni()));
		m_pEditIni->setProperty("ini", "sbie");
		if (bAdvanced) {
			m_pEditIni2 = m_pMenuOptions->addAction(CSandMan::GetIcon("Editor2"), tr("Edit Templates.ini"), this, SLOT(OnEditIni()));
			m_pEditIni2->setProperty("ini", "tmpl");
			m_pEditIni3 = m_pMenuOptions->addAction(CSandMan::GetIcon("Editor4"), tr("Edit Sandboxie-Plus.ini"), this, SLOT(OnEditIni()));
			m_pEditIni3->setProperty("ini", "plus");
		} else
			m_pEditIni2 = m_pEditIni3 = NULL;
		m_pReloadIni = m_pMenuOptions->addAction(CSandMan::GetIcon("ReloadIni"), tr("Reload configuration"), this, SLOT(OnReloadIni()));

		m_pMenuOptions->addSeparator();
		m_pMenuResetMsgs = m_pMenuOptions->addAction(tr("Reset all hidden messages"), this, SLOT(OnResetMsgs()));
		m_pMenuResetGUI = m_pMenuOptions->addAction(tr("Reset all GUI options"), this, SLOT(OnResetGUI()));
		m_pMenuResetGUI->setShortcut(QKeySequence("Ctrl+Shift+R"));
		m_pMenuResetGUI->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		this->addAction(m_pMenuResetGUI);

	CreateHelpMenu(bAdvanced);

	// for old menu
	m_pSandbox = NULL;
}

void CSandMan::CreateOldMenus()
{
	m_pMcpServer = NULL; // not in these menus: nothing is to take the one of the menus before for it
	m_pMenuBar->clear();

	m_pMenuFile = m_pMenuBar->addMenu(tr("&File"));
		m_pRunBoxed = m_pMenuFile->addAction(CSandMan::GetIcon("Run"), tr("Run Sandboxed"), this, SLOT(OnSandBoxAction()));
		m_pPauseAll = m_pMenuFile->addAction(CSandMan::GetIcon("Pause"), tr("Suspend All Processes"), this, SLOT(OnPauseAll()));
		m_pEmptyAll = m_pMenuFile->addAction(CSandMan::GetIcon("EmptyAll"), tr("Terminate All Processes"), this, SLOT(OnEmptyAll()));
		m_pLockAll = m_pMenuFile->addAction(CSandMan::GetIcon("LockClosed"), tr("Lock All Encrypted Boxes"), this, SLOT(OnLockAll()));
#ifndef _WIN32
		m_pLockAll->setVisible(false); // Windows only: encrypted box images, Sandboxie's desktops, elevation
#endif
		m_pDisableForce = m_pMenuFile->addAction(CSandMan::GetIcon("PauseForce"), tr("Pause Forcing Programs"), this, SLOT(OnDisableForce()));
		m_pDisableForce->setCheckable(true);
		m_pDisableForce2 = new QAction(CSandMan::GetIcon("PauseForce"), tr("Pause Forcing Programs"));
#ifndef _WIN32
		// nothing is forced into a box here
		m_pDisableForce->setVisible(false);
		m_pDisableForce2->setVisible(false);
#endif
		m_pDisableForce2->setCheckable(true);
		connect(m_pDisableForce2, SIGNAL(triggered()), this, SLOT(OnDisableForce2()));
		//m_pDisableRecovery = m_pMenuFile->addAction(tr("Disable File Recovery"));
		//m_pDisableRecovery->setCheckable(true);
		m_pDisableRecovery = NULL;
		//m_pDisableMessages = m_pMenuFile->addAction(tr("Disable Message Popup"));
		//m_pDisableMessages->setCheckable(true);
		m_pDisableMessages = NULL;
		m_pMenuFile->addSeparator();
		m_pWndFinder = m_pMenuFile->addAction(CSandMan::GetIcon("finder"), tr("Is Window Sandboxed?"), this, SLOT(OnWndFinder()));
#ifndef _WIN32
		{ extern bool CanPickWindow(); m_pWndFinder->setVisible(CanPickWindow()); } // a Wayland session lets no program pick a window
#endif
		m_pEnableMonitoring = m_pMenuFile->addAction(CSandMan::GetIcon("SetLogging"), tr("Resource Access Monitor"), this, SLOT(OnMonitoring()));
		m_pEnableMonitoring->setCheckable(true);

		m_pMenuFile->addSeparator();

		if(theGUI->IsFullyPortable())
			CreateMaintenanceMenu();
		else {
			m_pMaintenance = NULL;
				m_pConnect = NULL;
				m_pDisconnect = NULL;
				m_pMaintenanceItems = NULL;
				m_pInstallDrv = NULL;
				m_pStartDrv = NULL;
				m_pStopDrv = NULL;
				m_pUninstallDrv = NULL;
				m_pInstallSvc = NULL;
				m_pStartSvc = NULL;
				m_pStopSvc = NULL;
				m_pUninstallSvc = NULL;
				m_pStopAll = NULL;
				m_pUninstallAll = NULL;
				m_pSetupWizard = NULL;
				//m_pUpdateCore = NULL;
		}
		m_pDefaultDesktop = m_pMenuFile->addAction(CSandMan::GetIcon("Monitor"), tr("Return to Default Desktop"), this, SLOT(OnDefaultDesktop()));
#ifndef _WIN32
		m_pDefaultDesktop->setVisible(false); // Windows only: encrypted box images, Sandboxie's desktops, elevation
#endif
		if (m_BoxDesktop.isEmpty()) m_pDefaultDesktop->setEnabled(false);
		m_pRestart = m_pMenuFile->addAction(CSandMan::GetIcon("Shield9"), tr("Restart As Admin"), this, SLOT(OnRestartAsAdmin()));
#ifndef _WIN32
		m_pRestart->setVisible(false); // Windows only: encrypted box images, Sandboxie's desktops, elevation
#endif
		m_pRestart->setEnabled(!IsElevated());
		m_pExit = m_pMenuFile->addAction(CSandMan::GetIcon("Quit"), tr("Exit"), this, SLOT(OnExit()));

	m_pMenuView = m_pMenuBar->addMenu(tr("&View"));

		CreateViewBaseMenu();

		m_pMenuView->addSeparator();
		QActionGroup* m_pView = new QActionGroup(m_pMenuView);
		MakeAction(m_pView, m_pMenuView, tr("Programs"), 0);
		MakeAction(m_pView, m_pMenuView, tr("Files and Folders"), 1);
		m_pView->actions().first()->setChecked(true);
		connect(m_pView, SIGNAL(triggered(QAction*)), this, SLOT(OnView(QAction*)));
		m_pMenuView->addSeparator();
		m_pMenuView->addAction(CSandMan::GetIcon("Recover"), tr("Recovery Log"), this, SLOT(OnRecoveryLog()));

		m_pMenuBrowse = NULL;
		//m_pMenuView->addSeparator();
		//m_pRefreshAll = m_pMenuView->addAction(CSandMan::GetIcon("Refresh"), tr("Refresh View"), this, SLOT(OnRefresh()));
		//m_pRefreshAll->setShortcut(QKeySequence("F5"));
		//m_pRefreshAll->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		//this->addAction(m_pRefreshAll);
		m_pRefreshAll = NULL;

		m_pCleanUpMenu = NULL;
			m_pCleanUpProcesses = NULL;
			m_pCleanUpMsgLog = NULL;
			m_pCleanUpTrace = NULL;
			m_pCleanUpRecovery = NULL;
		m_pKeepTerminated = NULL;
		m_pAutoExpand = NULL;

#ifdef _WIN32
	m_pSandbox = m_pMenuBar->addMenu(tr("&Sandbox"));
#elif defined(PRODUCT_WINEBOXIE)
	m_pSandbox = m_pMenuBar->addMenu(tr("&Winebox"));
#endif

		connect(m_pSandbox, SIGNAL(hovered(QAction*)), this, SLOT(OnBoxMenuHover(QAction*)));

		m_pSandbox->addSeparator();
		m_pNewBox = m_pSandbox->addAction(CSandMan::GetIcon("NewBox"), tr("Create New Sandbox"), this, SLOT(OnSandBoxAction()));
		m_pNewGroup = m_pSandbox->addAction(CSandMan::GetIcon("Group"), tr("Create New Group"), this, SLOT(OnSandBoxAction()));
#ifdef PRODUCT_WINEBOXIE
		m_pImportPrefixes = m_pSandbox->addAction(CSandMan::GetIcon("Folder"), tr("Import Wine Prefixes"), this, SLOT(OnImportPrefixes()));
		m_pInstallProgram = m_pSandbox->addAction(CSandMan::GetIcon("Software"), tr("Install a Program..."), this, SLOT(OnInstallProgram()));
#endif
		m_pImportBoxes = m_pSandbox->addAction(CSandMan::GetIcon("UnPackBox"), tr("Import Sandboxes"), this, SLOT(OnSandBoxAction()));
		m_pImportBoxes->setEnabled(CArchive::IsInit());
		m_pExportBoxes = m_pSandbox->addAction(CSandMan::GetIcon("PackBox"), tr("Export Sandboxes"), this, SLOT(OnSandBoxAction()));
		m_pExportBoxes->setEnabled(CArchive::IsInit());

		QAction* m_pSetContainer = m_pSandbox->addAction(CSandMan::GetIcon("Advanced"), tr("Set Container Folder"), this, SLOT(OnSettingsAction()));
		m_pSetContainer->setData("Sandbox");

		m_pArrangeGroups = m_pSandbox->addAction(tr("Set Layout and Groups"), this, SLOT(OnSettingsAction()));

		m_pShowHidden = m_pSandbox->addAction(tr("Reveal Hidden Boxes"));
		m_pShowHidden->setCheckable(true);
		//m_pShowAllSessions = m_pSandbox->addAction(tr("Show Boxes From All Sessions"), this, SLOT(OnProcView()));
		//m_pShowAllSessions->setCheckable(true);
		m_pShowAllSessions = NULL;

	m_pMenuOptions = m_pMenuBar->addMenu(tr("&Configure"));
		m_pMenuSettings = m_pMenuOptions->addAction(CSandMan::GetIcon("Settings"), tr("Global Settings"), this, SLOT(OnSettings()));
		m_pMenuOptions->addSeparator();

		QAction* m_pProgramAlert = m_pMenuOptions->addAction(CSandMan::GetIcon("Alarm"), tr("Program Alerts"), this, SLOT(OnSettingsAction()));
		m_pProgramAlert->setData("Alert");
		QAction* m_pWindowsShell = m_pMenuOptions->addAction(CSandMan::GetIcon("Shell"), tr("Windows Shell Integration"), this, SLOT(OnSettingsAction()));
		m_pWindowsShell->setData("Windows");
		QAction* m_pCompatibility = m_pMenuOptions->addAction(CSandMan::GetIcon("Compatibility"), tr("Software Compatibility"), this, SLOT(OnSettingsAction()));
		m_pCompatibility->setData("AppCompat");

		m_pMenuResetMsgs = m_pMenuOptions->addAction(tr("Reset all hidden messages"), this, SLOT(OnResetMsgs()));
		m_pMenuResetGUI = m_pMenuOptions->addAction(tr("Reset all GUI options"), this, SLOT(OnResetGUI()));
		m_pMenuResetGUI->setShortcut(QKeySequence("Ctrl+Shift+R"));
		m_pMenuResetGUI->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		this->addAction(m_pMenuResetGUI);
		m_pMenuOptions->addSeparator();
		QAction* m_pConfigLock = m_pMenuOptions->addAction(CSandMan::GetIcon("Lock"), tr("Lock Configuration"), this, SLOT(OnSettingsAction()));
		m_pConfigLock->setData("Lock");
		m_pEditIni = m_pMenuOptions->addAction(CSandMan::GetIcon("Editor"), tr("Edit Sandboxie.ini"), this, SLOT(OnEditIni()));
		m_pEditIni->setProperty("ini", "sbie");
		m_pEditIni2 = m_pEditIni3 = NULL;
		m_pReloadIni = m_pMenuOptions->addAction(CSandMan::GetIcon("ReloadIni"), tr("Reload configuration"), this, SLOT(OnReloadIni()));

	CreateHelpMenu(false);

}

void CSandMan::OnView(QAction* pAction)
{
	int iView = pAction->data().toInt();
	if(m_pViewStack) m_pViewStack->setCurrentIndex(iView);

	if (iView == 1) { // files
		m_pBoxCombo->clear();
		foreach(const CSandBoxPtr & pBox, theAPI->GetAllBoxes())
			m_pBoxCombo->addItem(tr("Sandbox %1").arg(GetBoxDisplayName(pBox, CSandBoxPlus::eDisplayCompact)), pBox->GetName());
		m_pBoxCombo->setCurrentIndex(m_pBoxCombo->findData(GetDefaultBox()));
	}
}

void CSandMan::SetToolBarItemsConfig(const QSet<QString>& items)
{
	QStringList list;
	for (auto item : items) list.append(item);
	theConf->SetValue(ToolBarConfigKey, list);
}

QSet<QString> CSandMan::GetToolBarItemsConfig()
{
	auto list = theConf->GetStringList(ToolBarConfigKey, DefaultToolBarItems);

	QSet<QString> validSet;

	for (auto item : GetAvailableToolBarActions()) {
		if (!item.scriptName.isEmpty()) validSet.insert(item.scriptName);
	}

	// remove invalid and obsolete items
	QSet<QString> items;
	for (auto item : list) {
		auto trimmed = item.trimmed();
		if (validSet.contains(trimmed))
			items.insert(trimmed);
		else
			// m_pMessageLog exists, but UI does not
			// AddLogMessage(tr("Invalid toolbar item in sandboxie-plus.ini: %1").arg(item));
			;
	}

	return items;
}

QList<ToolBarAction> CSandMan::GetAvailableToolBarActions()
{
	// Assumes Advanced-Mode and (menu-)actions have been created.
	// Return items in toolbar display order

	return QList<ToolBarAction> {
			ToolBarAction{ "NewBoxMenu", nullptr, tr("New-Box Menu") },  //tr: Name of button in toolbar for showing actions new box, new group, import},
			ToolBarAction{ "NewBox", m_pNewBox },
			ToolBarAction{ "NewGroup", m_pNewGroup },
			ToolBarAction{ "ImportBox", m_pImportBoxes },
			ToolBarAction{ "", nullptr },        // separator
			ToolBarAction{ "RunBoxed", m_pRunBoxed },
			ToolBarAction{ "IsBoxed", m_pWndFinder },
			ToolBarAction{ "SuspendAll", m_pPauseAll },
			ToolBarAction{ "TerminateAll", m_pEmptyAll },
			ToolBarAction{ "LockAll", m_pLockAll },
			ToolBarAction{ "", nullptr },        // separator
			ToolBarAction{ "CleanUpMenu", nullptr, tr("Cleanup") }, //tr: Name of button in toolbar for cleanup-all action
			ToolBarAction{ "KeepTerminated", m_pKeepTerminated },
			ToolBarAction{ "AutoExpand", m_pAutoExpand },
			ToolBarAction{ "Refresh", m_pRefreshAll },
			ToolBarAction{ "", nullptr },        // separator
			ToolBarAction{ "BrowseFiles", m_pMenuBrowse },
			ToolBarAction{ "", nullptr },        // separator
			ToolBarAction{ "Settings", m_pMenuSettings },
			ToolBarAction{ "", nullptr },        // separator
			ToolBarAction{ "EditIniMenu", nullptr, tr("Edit-ini Menu") },  //tr: Name of button in toolbar for showing edit-ini files actions},
			ToolBarAction{ "EditIni", m_pEditIni },
			ToolBarAction{ "EditTemplates", m_pEditIni2 },
			ToolBarAction{ "EditPlusIni", m_pEditIni3 },
			ToolBarAction{ "ReloadIni", m_pReloadIni },
			ToolBarAction{ "", nullptr },        // separator
			ToolBarAction{ "EnableMonitor", m_pEnableMonitoring },
			ToolBarAction{ "", nullptr },        // separator
			ToolBarAction{ "DisableForce", m_pDisableForce2},
			ToolBarAction{ "DisableRecovery", m_pDisableRecovery },
			ToolBarAction{ "DisableMessages", m_pDisableMessages },
			ToolBarAction{ "", nullptr },        // separator
			ToolBarAction{ "Connect", m_pConnect },
			ToolBarAction{ "Disconnect", m_pDisconnect },
			ToolBarAction{ "StopAll", m_pStopAll },
			// ToolBarAction{"SetupWizard", m_pSetupWizard},
			// ToolBarAction{"UninstallAll", m_pUninstallAll}, // removed because not always valid in menu system
			ToolBarAction{ "", nullptr },        // separator
			ToolBarAction{ "McpServer", m_pMcpServer, tr("AI Agent") },  //tr: Name of the button in the toolbar for the AI agent actions
			ToolBarAction{ "Troubleshooting", m_pBoxAssistant },
			ToolBarAction{ "CheckForUpdates", m_pUpdate },
			ToolBarAction{ "About", m_pAbout },
			ToolBarAction{ "", nullptr },        // separator
			ToolBarAction{ "MainDesk", m_pDefaultDesktop },
			ToolBarAction{ "", nullptr },        // separator
			ToolBarAction{ "RestartAsAdmin", m_pRestart },
			ToolBarAction{ "Exit", m_pExit },
			ToolBarAction{ "", nullptr },        // separator
			ToolBarAction{ "Contribute", m_pContribution }
	};
}

void CSandMan::OnResetToolBarMenuConfig()
{
	theConf->SetValue(ToolBarConfigKey, DefaultToolBarItems);
	CreateToolBar(true);
}

void CSandMan::OnToolBarMenuItemClicked(const QString& scriptName)
{
	// Toggles content of config. Ignores menu item state. Menu is immediately rebuilt with toolbar update.
	auto items = GetToolBarItemsConfig();
	if (!items.remove(scriptName)) items.insert(scriptName);
	SetToolBarItemsConfig(items);
	CreateToolBar(true);
}

void CSandMan::CreateToolBarConfigMenu(const QList<ToolBarAction>& actions, const QSet<QString>& currentItems)
{
	m_pToolBarContextMenu = new QMenu(tr("Toolbar Items"), m_pToolBar);

	m_pToolBarContextMenu->addAction(tr("Reset Toolbar"), this, &CSandMan::OnResetToolBarMenuConfig);
	m_pToolBarContextMenu->addSeparator();

	for (auto sa : actions)
	{
		if (sa.scriptName == nullptr) {
			m_pToolBarContextMenu->addSeparator();
			continue;
		}

		QString text = sa.scriptName;
		if (!sa.nameOverride.isEmpty())
			text = sa.nameOverride;
		else if (sa.action)
			text = sa.action->text();  // tr: already localised
		else
			qDebug() << "ERROR: Missing display name for " << sa.scriptName;

		auto scriptName = sa.scriptName;
		//auto menuAction = m_pToolBarContextMenu->addAction(text, this, [scriptName, this]() {
		auto menuAction = new QCheckBox(text);
		QWidgetAction* menuEntry = new QWidgetAction(this);
		menuEntry->setDefaultWidget(menuAction);
		m_pToolBarContextMenu->addAction(menuEntry);
		connect(menuAction, &QCheckBox::clicked, this, [scriptName, this]() {
			OnToolBarMenuItemClicked(scriptName);
			}
		);
		//menuAction->setCheckable(true);
		menuAction->setChecked(currentItems.contains(sa.scriptName));
	}

	m_pToolBar->setContextMenuPolicy(Qt::CustomContextMenu);
	QObject::connect(m_pToolBar, &QToolBar::customContextMenuRequested, this,
		[&](const QPoint& p) {
			m_pToolBarContextMenu->exec(mapToGlobal(p));
		}
	);
}

void CSandMan::CreateToolBar(bool rebuild)
{
	// Assumes UI is in Advanced-Mode and menus have been built.

	auto pOldToolBar = m_pToolBar;
	m_pToolBar = new QToolBar();
	m_pMainLayout->insertWidget(0, m_pToolBar);
	if (rebuild) {
		m_pLabel->deleteLater(); // should really be owned by m_pToolBar, not m_pMainWidget
		m_pMainLayout->removeWidget(pOldToolBar);
		pOldToolBar->deleteLater();
		m_pNewBoxButton = nullptr;  // deleted by pOldToolBar
		m_pEditIniButton = nullptr;
		m_pCleanUpButton = nullptr;
		m_pMcpButton = nullptr;
	}

	auto items = GetToolBarItemsConfig();
	auto scriptableActions = GetAvailableToolBarActions();
	CreateToolBarConfigMenu(scriptableActions, items);

	// Prevent leading, trailing, or consecutive separators
	bool needsSeparator = false; // true if we need to add a separator before the next action
	bool latestIsAction = false; // true if the most recent toolbar item is not a separator

	for (auto sa : scriptableActions)
	{
		if (sa.scriptName.isEmpty()) {
			// only trigger if we just added an action
			if (latestIsAction) needsSeparator = true;
			continue;
		}

		if (!items.contains(sa.scriptName)) continue;

		if (needsSeparator) {
			m_pToolBar->addSeparator();
			needsSeparator = false;
		}

		latestIsAction = true;

		if (sa.scriptName == "McpServer" && m_pMcpServer)
		{
			// A split button whose face follows the state, because what someone
			// reaching for it wants depends entirely on that state: with no
			// connection open they want to set an agent up, and with one open they
			// want the session window - the setup instructions they have already
			// read are the last thing they need. UpdateMcpAction swaps it.
			//
			// Everything is in the menu as well, so neither is ever unreachable:
			// the switch, the setup, and the window. The switch reads its own state
			// there - a checkable entry shows a proper check mark now that
			// CheckableMenuItemStyle stops the icon from displacing it.
			//
			// setDefaultAction rather than copying the icon and text across, so
			// the tooltip and the greying when an administrator has disabled the
			// feature follow the action instead of having to be mirrored.
			auto but = new QToolButton();
			but->setPopupMode(QToolButton::MenuButtonPopup);

			auto menu = new QMenu(but);
			menu->addAction(m_pMcpServer);
			menu->addSeparator();
			menu->addAction(m_pMcpHelp);
			menu->addAction(m_pMcpWindowAction);
			but->setMenu(menu);

			m_pMcpButton = but;
			// The face, set now rather than at the next state change: the toolbar can
			// be rebuilt at any time, and a split button with no default action has
			// no icon and does nothing when clicked.
			UpdateMcpAction();
			m_pToolBar->addWidget(but);
		}
		else if (sa.action)
		{
			m_pToolBar->addAction(sa.action);
		}
		else if (sa.scriptName == "CleanUpMenu")
		{
			auto but = new QToolButton();
			but->setIcon(CSandMan::GetIcon("Clean"));
			but->setToolTip(tr("Cleanup"));
			but->setText(tr("Cleanup"));
			but->setPopupMode(QToolButton::MenuButtonPopup);
			but->setMenu(m_pCleanUpMenu);
			QObject::connect(but, SIGNAL(clicked(bool)), this, SLOT(OnCleanUp()));
			m_pCleanUpButton = but;
			m_pToolBar->addWidget(but);
		}
		else if (sa.scriptName == "NewBoxMenu")
		{
			auto but = new QToolButton();
			but->setIcon(CSandMan::GetIcon("NewBox"));
			but->setToolTip(tr("Create New Box"));
			but->setText(tr("Create New Box"));
			but->setPopupMode(QToolButton::MenuButtonPopup);
			auto menu = new QMenu(but);
			menu->addAction(m_pNewBox);
			menu->addAction(m_pNewGroup);
			menu->addAction(m_pImportBoxes);
			but->setMenu(menu);
			QObject::connect(but, &QToolButton::clicked, this, [this]() {GetBoxView()->AddNewBox();});
			m_pNewBoxButton = but;
			m_pToolBar->addWidget(but);
		}
		else if (sa.scriptName == "EditIniMenu")
		{
			auto but = new QToolButton();
			but->setIcon(CSandMan::GetIcon("Editor"));
			but->setToolTip(tr("Edit Sandboxie.ini"));
			but->setText(tr("Edit Sandboxie.ini"));
			but->setPopupMode(QToolButton::MenuButtonPopup);
			auto menu = new QMenu(but);
			menu->addAction(m_pEditIni);
			menu->addAction(m_pEditIni2);
			menu->addAction(m_pEditIni3);
			but->setMenu(menu);
			QObject::connect(but, &QToolButton::clicked, this, [this]() {OnEditIni();});
			m_pEditIniButton = but;
			m_pToolBar->addWidget(but);
		}
		else
		{
			qDebug() << "ERROR: You forgot to handle ToolBarAction scriptName " << sa.scriptName;
		}
	}

	// Contribute-Label

	QWidget* pSpacer = new QWidget();
	pSpacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	m_pToolBar->addWidget(pSpacer);

	//m_pToolBar->addAction(m_pMenuElevate);

	m_pSeparator = m_pToolBar->addSeparator();
	CreateLabel();
	m_pToolBar->addWidget(m_pLabel);
	UpdateLabel();
}

void CSandMan::CreateLabel()
{
	m_pLabel = new QLabel(m_pMainWidget);
	m_pLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
	connect(m_pLabel, SIGNAL(linkActivated(const QString&)), this, SLOT(OpenUrl(const QString&)));

	m_pLabel->setAlignment(Qt::AlignCenter);
	m_pLabel->setContentsMargins(24, 0, 24, 0);

	QFont fnt = m_pLabel->font();
	fnt.setBold(true);
	//fnt.setWeight(QFont::DemiBold);
	m_pLabel->setFont(fnt);
}

void CSandMan::UpdateLabel()
{
	QString LabelText;
	QString LabelTip;

	if (!theConf->GetString("Updater/PendingUpdate").isEmpty())
	{
		QString FilePath = theConf->GetString("Updater/InstallerPath");
		if (!FilePath.isEmpty() && QFile::exists(FilePath)) {
			LabelText = tr("<a href=\"sbie://update/installer\" style=\"color: red;\">There is a new Sandboxie-Plus release %1 ready</a>").arg(theConf->GetString("Updater/InstallerVersion"));
			LabelTip = tr("Click to run installer");
		}
		else if (!theConf->GetString("Updater/UpdateVersion").isEmpty()){
			LabelText = tr("<a href=\"sbie://update/apply\" style=\"color: red;\">There is a new Sandboxie-Plus update %1 ready</a>").arg(theConf->GetString("Updater/UpdateVersion"));
			LabelTip = tr("Click to apply update");
		}
		else {
			LabelText = tr("<a href=\"sbie://update/check\" style=\"color: red;\">There is a new Sandboxie-Plus update v%1 available</a>").arg(theConf->GetString("Updater/PendingUpdate"));
			LabelTip = tr("Click to download update");
		}

		//auto neon = new CNeonEffect(10, 4, 180); // 140
		//m_pLabel->setGraphicsEffect(NULL);
	}
	else if (g_Certificate.isEmpty())
	{
		LabelText = theConf->GetString("Updater/LabelMessage");
		if(LabelText.isEmpty())
			LabelText = tr("<a href=\"https://sandboxie-plus.com/go.php?to=patreon\">Support Sandboxie-Plus on Patreon</a>");
		LabelTip = tr("Click to open web browser");

		//auto neon = new CNeonEffect(10, 4, 240);
		auto neon = new CNeonEffect(10, 4);
		//neon->setGlowColor(Qt::green);
		neon->setHue(240);
		/*if(m_DarkTheme)
			neon->setColor(QColor(218, 130, 42));
		else
			neon->setColor(Qt::blue);*/
		m_pLabel->setGraphicsEffect(neon);

		/*auto glowAni = new QVariantAnimation(neon);
		glowAni->setDuration(10000);
		glowAni->setLoopCount(-1);
		glowAni->setStartValue(0);
		glowAni->setEndValue(360);
		glowAni->setEasingCurve(QEasingCurve::InQuad);
			connect(glowAni, &QVariantAnimation::valueChanged, [neon](const QVariant &value) {
				neon->setHue(value.toInt());
				qDebug() << value.toInt();
		});
		glowAni->start();*/

		/*auto glowAni = new QVariantAnimation(neon);
		glowAni->setDuration(3000);
		glowAni->setLoopCount(-1);
		glowAni->setStartValue(5);
		glowAni->setEndValue(20);
		glowAni->setEasingCurve(QEasingCurve::InQuad);
			connect(glowAni, &QVariantAnimation::valueChanged, [neon](const QVariant &value) {
				neon->setBlurRadius(value.toInt());
				qDebug() << value.toInt();
		});
		glowAni->start();*/

		/*auto glowAni = new QVariantAnimation(neon);
		glowAni->setDuration(3000);
		glowAni->setLoopCount(-1);
		glowAni->setStartValue(1);
		glowAni->setEndValue(20);
		glowAni->setEasingCurve(QEasingCurve::InQuad);
			connect(glowAni, &QVariantAnimation::valueChanged, [neon](const QVariant &value) {
				neon->setGlow(value.toInt());
				qDebug() << value.toInt();
		});
		glowAni->start();*/

		/*auto glowAni = new QVariantAnimation(neon);
		glowAni->setDuration(3000);
		glowAni->setLoopCount(-1);
		glowAni->setStartValue(5);
		glowAni->setEndValue(25);
		glowAni->setEasingCurve(QEasingCurve::InQuad);
			connect(glowAni, &QVariantAnimation::valueChanged, [neon](const QVariant &value) {
				int iValue = value.toInt();
				if (iValue >= 15)
					iValue = 30 - iValue;
				neon->setGlow(iValue);
				neon->setBlurRadius(iValue);
		});
		glowAni->start();*/

	}

	if(m_pSeparator) m_pSeparator->setVisible(!LabelText.isEmpty());
	m_pLabel->setVisible(!LabelText.isEmpty());
	m_pLabel->setText(LabelText);
	m_pLabel->setToolTip(LabelTip);
}

void CSandMan::CreateView(int iViewMode)
{
	m_pMessageAutoScroll = NULL;
	m_pRecoveryAutoScroll = NULL;

	m_pBoxView = new CSbieView();
	connect(m_pBoxView, SIGNAL(BoxSelected()), this, SLOT(OnBoxSelected()));
	connect(m_pBoxView->GetSbieModel(), &CSbieModel::ResourceStatsUpdated,
		this, [this](int total, int active, int procs, quint64 mem) {
		if (m_pSummaryInfo)
			m_pSummaryInfo->setText(tr("Boxes: %1 (%2 active)  |  Processes: %3  |  Memory: %4")
				.arg(total).arg(active).arg(procs).arg(FormatSize(mem)));
	});
	m_pFileView = new CFileView();

	const QString mainGuide = QStringLiteral("sbie://docs/PlusContent/SandMan/");
	const QString boxGuide = QStringLiteral("sbie://docs/PlusContent/SandboxManagement/");
	const QString recoveryGuide = QStringLiteral("sbie://docs/PlusContent/FileRecovery/#recovery-log");
	setProperty("documentationBackgroundGuide", mainGuide);
	m_pMainWidget->setProperty("documentationBackgroundGuide", mainGuide);
	statusBar()->setProperty("documentationBackgroundGuide", mainGuide);
	m_pBoxView->setProperty("documentationBackgroundGuide", boxGuide);
	CControlHelp::BindTreeBackground(m_pBoxView->GetTree(), boxGuide);

	m_pLogTabs = iViewMode == 1 ? new QTabWidget() : nullptr;
	auto* help = CControlHelp::ForWindow(this);
	// Replace the layout's weak references on each rebuild. Vintage has a separate files page.
	help->SetF1Fallback([boxes = QPointer<CSbieView>(m_pBoxView), files = QPointer<CFileView>(m_pFileView),
		logs = QPointer<QTabWidget>(m_pLogTabs), iViewMode, boxGuide, mainGuide](QWidget* focus) {
		if (focus && logs && logs->isVisible() && (focus == logs.data() || logs->isAncestorOf(focus)) && logs->currentWidget())
			return logs->currentWidget()->property("documentationBackgroundGuide").toString();
		if (files && files->isVisible() && (iViewMode == 2 || (focus && (focus == files.data() || files->isAncestorOf(focus)))))
			return CFileView::DocumentationUrl();
		if (focus && boxes && boxes->isVisible() && (focus == boxes->GetTree() || boxes->GetTree()->isAncestorOf(focus))
			&& boxes->IsCurrentBoxOrGroup())
			return boxGuide;
		return mainGuide;
	});

	if (iViewMode != 1) {
		m_pRecoveryLogWnd = new CRecoveryLogWnd(m_pMainWidget);
		m_pRecoveryLogWnd->setProperty("documentationBackgroundGuide", recoveryGuide);
		CControlHelp::BindTreeBackground(m_pRecoveryLogWnd->m_pRecoveryLog->GetView(), recoveryGuide);
		CControlHelp::ForWindow(m_pRecoveryLogWnd)->SetF1Fallback([recoveryGuide](QWidget*) { return recoveryGuide; });
		connect(this, SIGNAL(Closed()), m_pRecoveryLogWnd, SLOT(close()));
	}
	else
		m_pRecoveryLogWnd = NULL;

	if (iViewMode == 2)
	{
		m_pViewStack = new QStackedLayout();
		m_pViewStack->addWidget(m_pBoxView);

		QWidget* pFileView = new QWidget();
		pFileView->setProperty("documentationBackgroundGuide", CFileView::DocumentationUrl());
		QGridLayout* pFileLayout = new QGridLayout(pFileView);
		pFileLayout->setContentsMargins(0,0,0,0);

		pFileLayout->addItem(new QSpacerItem(40, 20, QSizePolicy::Expanding, QSizePolicy::Minimum), 0, 0, 1, 1);

		m_pBoxCombo = new QComboBox();
		connect(m_pBoxCombo, SIGNAL(currentIndexChanged(int)), this, SLOT(OnBoxSelected()));
		pFileLayout->addWidget(m_pBoxCombo, 0, 1);

		pFileLayout->addWidget(m_pFileView, 1, 0, 1, 2);

		m_pViewStack->addWidget(pFileView);


		m_pMainLayout->addLayout(m_pViewStack);

		m_pPanelSplitter = NULL;
		m_pLogSplitter = NULL;

		m_pMessageLog = NULL;
		m_pTraceView = NULL;
		m_pRecoveryLog = NULL;

		return;
	}

	m_pViewStack = NULL;
	m_pBoxCombo = NULL;

	if (iViewMode == 1)
	{
		m_pLogSplitter = new QSplitter();
		m_pLogSplitter->setOrientation(Qt::Vertical);
		m_pMainLayout->addWidget(m_pLogSplitter);
	}

	m_pPanelSplitter = new QSplitter();
	m_pPanelSplitter->setOrientation(Qt::Horizontal);
	if (iViewMode == 1)
		m_pLogSplitter->addWidget(m_pPanelSplitter);
	else
		m_pMainLayout->addWidget(m_pPanelSplitter);

	m_pPanelSplitter->addWidget(m_pBoxView);
	m_pPanelSplitter->addWidget(m_pFileView);

	m_pPanelSplitter->setCollapsible(0, false);
	//m_pPanelSplitter->setCollapsible(1, false);

	if (iViewMode == 1)
	{
		m_pLogSplitter->addWidget(m_pLogTabs);

		// Message Log
		m_pMessageLog = new CPanelWidgetEx();
		auto delegate = new CMessageDelegate();
		delegate->setParent(m_pMessageLog->GetTree());
		m_pMessageLog->GetTree()->setItemDelegate(delegate);

		m_pMessageLog->GetTree()->setAlternatingRowColors(theConf->GetBool("Options/AltRowColors", false));

		//m_pMessageLog->GetView()->setItemDelegate(theGUI->GetItemDelegate());
		((QTreeWidgetEx*)m_pMessageLog->GetView())->setHeaderLabels(tr("Time|Message").split("|"));
		((QTreeWidgetEx*)m_pMessageLog->GetView())->setColumnFixed(1, true);

		m_pMessageAutoScroll = new CLogAutoScroll(m_pMessageLog->GetView(), m_pMessageLog->GetMenu(),
			theConf->GetBool("Options/MessageAutoScroll", true), CSandMan::GetIcon("Down"));
		connect(m_pMessageAutoScroll->GetAction(), &QAction::toggled, m_pMessageAutoScroll, [](bool bEnabled) {
			theConf->SetValue("Options/MessageAutoScroll", bEnabled);
		});

		m_pMessageLog->GetMenu()->insertAction(m_pMessageLog->GetMenu()->actions()[0], m_pCleanUpMsgLog);
		m_pMessageLog->GetMenu()->insertSeparator(m_pMessageLog->GetMenu()->actions()[0]);

		m_pMessageLog->GetView()->setSelectionMode(QAbstractItemView::ExtendedSelection);
		m_pMessageLog->GetView()->setSortingEnabled(false);
		m_pMessageLog->GetView()->setVerticalScrollMode(QAbstractItemView::ScrollPerItem);
		connect(m_pMessageLog->GetTree(), SIGNAL(itemDoubleClicked(QTreeWidgetItem*, int)), this, SLOT(OnMessageLogDblClick(QTreeWidgetItem*, int)));

		SetupMessageActions();
		const QString messageGuide = QStringLiteral("sbie://docs/Content/SBIEMessages/");
		m_pMessageLog->setProperty("documentationBackgroundGuide", messageGuide);
		CControlHelp::BindTreeBackground(m_pMessageLog->GetView(), messageGuide);
		m_pLogTabs->addTab(m_pMessageLog, tr("Sbie Messages"));

		m_PendingMessageLog.clear();
		m_MessageLogPlainItemModeUntil = 0;
		m_MessageLogFlushPending = false;
		m_FlushingMessageLog = false;
		foreach(const SSbieMsg & Msg, m_MessageLog)
			QueueMessage(Msg);
		//

		m_pTraceView = new CTraceView(false, this);
		connect(m_pBoxView, SIGNAL(ProcessDblClicked(quint64)), m_pTraceView, SLOT(SelectProcess(quint64)));

		m_pTraceView->AddAction(m_pCleanUpTrace);

		m_pLogTabs->addTab(m_pTraceView, tr("Trace Log"));


		// Recovery Log
		m_pRecoveryLog = new CPanelWidgetEx();
		m_pRecoveryLog->GetTree()->setItemDelegate(new CTreeItemDelegate());

		m_pRecoveryLog->GetTree()->setAlternatingRowColors(theConf->GetBool("Options/AltRowColors", false));

		//m_pRecoveryLog->GetView()->setItemDelegate(theGUI->GetItemDelegate());
		((QTreeWidgetEx*)m_pRecoveryLog->GetView())->setHeaderLabels(tr("Time|Box Name|File Path").split("|"));
		((QTreeWidgetEx*)m_pRecoveryLog->GetView())->setColumnFixed(1, true);
		((QTreeWidgetEx*)m_pRecoveryLog->GetView())->setColumnFixed(2, true);

		m_pRecoveryAutoScroll = new CLogAutoScroll(m_pRecoveryLog->GetView(), m_pRecoveryLog->GetMenu(),
			theConf->GetBool("Options/RecoveryAutoScroll", true), CSandMan::GetIcon("Down"));
		connect(m_pRecoveryAutoScroll->GetAction(), &QAction::toggled, m_pRecoveryAutoScroll, [](bool bEnabled) {
			theConf->SetValue("Options/RecoveryAutoScroll", bEnabled);
		});

		m_pRecoveryLog->GetMenu()->insertAction(m_pRecoveryLog->GetMenu()->actions()[0], m_pCleanUpRecovery);
		m_pRecoveryLog->GetMenu()->insertSeparator(m_pRecoveryLog->GetMenu()->actions()[0]);

		m_pRecoveryLog->GetView()->setSelectionMode(QAbstractItemView::ExtendedSelection);
		m_pRecoveryLog->GetView()->setSortingEnabled(false);

		m_pRecoveryLog->setProperty("documentationBackgroundGuide", recoveryGuide);
		CControlHelp::BindTreeBackground(m_pRecoveryLog->GetView(), recoveryGuide);
		m_pLogTabs->addTab(m_pRecoveryLog, tr("Recovery Log"));
		//
	}
	else {
		m_pLogSplitter = NULL;

		m_pMessageLog = NULL;
		m_pTraceView = NULL;
		m_pRecoveryLog = NULL;
	}
}

void CSandMan::CheckForUpdates(bool bManual)
{
	m_pUpdater->CheckForUpdates(bManual);
}

void CSandMan::OnDefaultDesktop()
{
#ifdef _WIN32 // Windows only (its action is hidden here)
	theAPI->SwitchToDesktop("Default");
#endif
}

#include "SandManTray.cpp"

void CSandMan::OnRestartAsAdmin() 
{
	theAPI->Disconnect();
	Restart(true);
	m_bExit = true;
	close();
}

void CSandMan::Restart(bool AsAdmin)
{
#ifdef _WIN32 // Windows only (its action is hidden here)
	WCHAR buf[255] = { 0 };
	GetModuleFileNameW(NULL, buf, 255);
	SHELLEXECUTEINFOW se;
	memset(&se, 0, sizeof(se));
	se.cbSize = sizeof(se);
	if(AsAdmin)
		se.lpVerb = L"runas";
	se.lpFile = buf;
	se.nShow = SW_SHOWNORMAL;
	se.fMask = 0;
	ShellExecuteExW(&se);
#endif
}

void CSandMan::RequestQuit()
{
	// A nested event loop can consume WM_QUIT before main enters app.exec().
	if (theGUI)
		theGUI->m_bQuitRequested = true;
	PostQuitMessage(0);
}

bool CSandMan::IsQuitRequested() const
{
	MSG msg;
	return m_bQuitRequested || PeekMessageW(&msg, NULL, WM_QUIT, WM_QUIT, PM_NOREMOVE);
}

void CSandMan::OnExit()
{
	m_bExit = true;
	close();
}

void CSandMan::closeEvent(QCloseEvent *e)
{
	if (!m_bExit)// && !theAPI->IsConnected())
	{
		QString OnClose = theConf->GetString("Options/OnClose", "ToTray");
		if ((m_pTrayIcon->isVisible() && OnClose.compare("ToTray", Qt::CaseInsensitive) == 0) || (OnClose.compare("Hide", Qt::CaseInsensitive) == 0))
		{
			StoreState();
			hide();

			if (theAPI->GetGlobalSettings()->GetBool("ForgetPassword", false))
				theAPI->ClearPassword();

			e->ignore();
			return;
		}
		else if(OnClose.compare("Prompt", Qt::CaseInsensitive) == 0)
		{
			CExitDialog ExitDialog(tr("Do you want to close Sandboxie Manager?"));
			if (!ExitDialog.exec())
			{
				e->ignore();
				return;
			}
		}
	}

	int PortableStop = 0;
	if (IsFullyPortable() && theAPI->IsConnected())
	{
		PortableStop = theConf->GetInt("Options/PortableStop", -1);
		if (PortableStop == -1)
		{
			bool State = false;
			auto Ret = CCheckableMessageBox::question(this, "Sandboxie-Plus", tr("Sandboxie-Plus was running in portable mode, now it has to clean up the created services. This will prompt for administrative privileges.\n\nDo you want to do the clean up?")
				, tr("Don't show this message again."), &State, QDialogButtonBox::Yes | QDialogButtonBox::No | QDialogButtonBox::Cancel, QDialogButtonBox::Yes, QMessageBox::Question);

			if (Ret == QDialogButtonBox::Cancel)
			{
				e->ignore();
				return;
			}

			PortableStop = (Ret == QDialogButtonBox::Yes) ? 1 : 0;

			if (State)
				theConf->SetValue("Options/PortableStop", PortableStop);
		}
	}

	emit Closed();

	if (PortableStop == 1) {
		SB_RESULT(void*) Status = StopSbie(true);
		// don't care for Status we quit here anyway
	}
	else if (theAPI->IsConnected() && theConf->GetBool("Options/TerminateWhenExit", false)) {
		theAPI->TerminateAll(!theConf->GetBool("Options/ExceptWhenAutoTerminate", false));
	}

	m_bQuitRequested = true;
	QApplication::quit();
}

void CSandMan::changeEvent(QEvent* e)
{
	if (e->type() == QEvent::WindowStateChange)
	{
        if (isMinimized())
		{
			if (m_bOnTop) {
				m_bOnTop = false;
				this->setWindowFlag(Qt::WindowStaysOnTopHint, m_bOnTop);
				SafeShow(this);
			}

            if (m_pTrayIcon->isVisible() && theConf->GetBool("Options/MinimizeToTray", false))
			{
				StoreState();
				hide();

				if (theAPI->GetGlobalSettings()->GetBool("ForgetPassword", false))
					theAPI->ClearPassword();

				e->ignore();
				return;
			}
        }
    }
    QMainWindow::changeEvent(e);
}

void CSandMan::commitData(QSessionManager& manager)
{
    //if (manager.allowsInteraction())
	//{
    //	manager.cancel();
	//	return;
    //}

	m_pBoxView->SaveState();
	m_pFileView->SaveState();
	StoreState();
	theConf->Sync();
}

QIcon CSandMan::GetBoxIcon(int boxType, bool inUse)
{
	int iViewMode = theConf->GetInt("Options/ViewMode", 1);
	if (iViewMode != 2)
		return GetColorIcon(m_BoxColors[boxType], inUse);
	return GetColorIcon(m_BoxColors[CSandBoxPlus::eDefault], inUse);
}

QIcon CSandMan::GetColorIcon(QColor boxColor, bool inUse/*, bool bOut*/)
{
	static QPixmap Sand;
	if(Sand.isNull())
		Sand = QPixmap(":/Boxes/Sand");

	static QPixmap Frame;
	if(Frame.isNull())
		Frame = QPixmap(":/Boxes/Frame");

	static QPixmap FrameDM;
	if(FrameDM.isNull())
		FrameDM = QPixmap(":/Boxes/FrameDM");

	static QPixmap Items;
	if(Items.isNull())
		Items = QPixmap(":/Boxes/Items");

	static QPixmap Out;
	if(Out.isNull())
		Out = QPixmap(":/Boxes/Out");

	QRgb rgb = boxColor.rgba();
	QImage MySand = Sand.toImage();
	//if (!bOut) {
	for (QRgb* c = (QRgb*)MySand.bits(); c != (QRgb*)(MySand.bits() + MySand.sizeInBytes()); c++) {
		if (*c == 0xFFFFFFFF)
			*c = rgb;
	}
	//}

	QPixmap result(32, 32);
	result.fill(Qt::transparent); // force alpha channel
	QPainter painter(&result);
	//if (bOut) {
	//	QImage MyOut = Out.toImage();
	//	for (QRgb* c = (QRgb*)MyOut.bits(); c != (QRgb*)(MyOut.bits() + MyOut.sizeInBytes()); c++) {
	//		*c = rgb;
	//	}
	//	painter.drawPixmap(0, 0, QPixmap::fromImage(MyOut));
	//}
	painter.drawPixmap(0, 0, QPixmap::fromImage(MySand));
	if (m_DarkTheme)
		painter.drawPixmap(0, 0, FrameDM);
	else
		painter.drawPixmap(0, 0, Frame);
	if (inUse)
	{
		//rgb = change_hsv_c(rgb, -60, 2, 1); // yellow -> red

		my_rgb rgb1 = { (double)qRed(rgb), (double)qGreen(rgb), (double)qBlue(rgb) };
		my_hsv hsv = rgb2hsv(rgb1);

		if (hsv.s > 0) {
			if ((hsv.h >= 30 && hsv.h < 150) || (hsv.h >= 210 && hsv.h < 330))		hsv.h -= 60;
			else if (hsv.h >= 150 && hsv.h < 210)									hsv.h += 120;
			else if ((hsv.h >= 330 && hsv.h < 360) || (hsv.h >= 0 && hsv.h < 30))	hsv.h -= 240;
		}

		if (hsv.h < 0) hsv.h += 360;
		else if (hsv.h >= 360) hsv.h -= 360;
		if(hsv.v < 64)
			hsv.v = 255;
		else
			hsv.s = 1; // make the content always fully saturated

		my_rgb rgb2 = hsv2rgb(hsv);
		rgb = qRgb(rgb2.r, rgb2.g, rgb2.b);

		QImage MyItems = Items.toImage();
		for (QRgb* c = (QRgb*)MyItems.bits(); c != (QRgb*)(MyItems.bits() + MyItems.sizeInBytes()); c++) {
			if (*c == 0xFF000000)
				*c = rgb;
		}
		painter.drawPixmap(0, 0, QPixmap::fromImage(MyItems));
	}

	return QIcon(result);
}

QIcon CSandMan::MakeIconBusy(const QIcon& Icon, int Index)
{
	static QPixmap overlay;
	if(overlay.isNull())
		overlay = QPixmap(":/Boxes/Busy");

	QPixmap base = Icon.pixmap(32, 32);
	QPixmap result(base.width(), base.height());
	result.fill(Qt::transparent); // force alpha channel
	QPainter painter(&result);
	painter.drawPixmap(0, 0, base);

	QTransform  rm;
	rm.rotate(90 * (Index % 4));
	painter.drawPixmap(8, 8, overlay.transformed(rm));
	return QIcon(result);
}

QIcon CSandMan::IconAddOverlay(const QIcon& Icon, const QString& Name, int Size)
{
	QPixmap overlay = QPixmap(Name).scaled(Size, Size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

	QPixmap base = Icon.pixmap(32, 32).scaled(32, 32, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	QPixmap result(base.width(), base.height());
	result.fill(Qt::transparent); // force alpha channel
	QPainter painter(&result);
	painter.drawPixmap(0, 0, base);

	painter.drawPixmap(32 - Size, 32 - Size, overlay);
	return QIcon(result);
}

QString CSandMan::GetBoxDescription(int boxType)
{
#ifdef PRODUCT_WINEBOXIE
	// Sandboxie's types, with what each is for a Wine prefix (CWineAPI::GetBoxPolicy, Docs/PLAN.md 5.1a).
	// Each says what the box's programs can see, what they can change, what they share with the
	// system, and what the type is meant for.
	QString Text;
	switch (boxType) {
	case CSandBoxPlus::eOpen:
		return tr("<b>Open box.</b> A Wine prefix and nothing more: a Windows installation of its own for its programs, apart from the other boxes but not from your system. "
			"Its programs can read and change every file you can (the whole system is their drive Z:), use the network, and see your other programs. "
			"For software you trust and that needs no confinement. It is the one type that needs no certificate.");
	case CSandBoxPlus::eAppBoxPlus:
	case CSandBoxPlus::eAppBox:
		Text = tr("<b>Application compartment.</b> It keeps a program's changes together without confining the program. "
			"The box's programs see your files, but what they change or create in your home folder is written into the box and not into the real files; there it can be looked at, recovered, or deleted with the box. "
			"Processes, devices, the network and your session are shared with the system, so this is no protection from a program that means harm. "
			"For software you trust but do not want writing into your home folder.");
		break;
	case CSandBoxPlus::eDefaultPlus:
	case CSandBoxPlus::eDefault:
		Text = tr("<b>Standard isolated box.</b> For software you want to keep at a distance. "
			"Its programs see your files but cannot change them: what they write to your home folder stays in the box. "
			"They run apart from your other programs and can neither see nor signal them, reach only the graphics and sound devices, have no access to your session's services (D-Bus), "
			"and are refused what a program has no business asking of the system, such as mounting or loading kernel modules. "
			"The network is there unless you block it or give the box firewall rules.");
		break;
	case CSandBoxPlus::eHardenedPlus:
	case CSandBoxPlus::eHardened:
		Text = tr("<b>Security hardened box.</b> For software you do not trust. "
			"All that a standard isolated box does, and stricter: no network unless you allow it, more requests to the system refused, "
			"and no access to the X11 display where your session offers Wayland, so that its programs cannot watch your other windows.");
		break;
	default:
		return QString();
	}
	if (boxType == CSandBoxPlus::eHardenedPlus || boxType == CSandBoxPlus::eDefaultPlus || boxType == CSandBoxPlus::eAppBoxPlus)
		Text += "<br /><br />" + tr("<b>With data protection</b> your files are not shown to the box at all: not your home folder, not the folders of other users, and not the drives mounted under /media, /mnt and /run/media. "
			"Its programs see the Wine prefix, a home folder of the box's own, and the folders you give the box on the Resource Access page. "
			"For software that should not be able to read your documents.");
	Text += "<br /><br />" + tr("A box's rules are put in place when it starts and hold until it stops. Under X11 a program in any box can see your other windows and what is typed into them. "
		"A Windows program under Wine can also act as a Linux program, so no box here is as tight as a driver-based sandbox on Windows.");
	return Text;
#endif
	QString Info;

	switch (boxType) {
	case CSandBoxPlus::eHardenedPlus:
	case CSandBoxPlus::eHardened:
		Info = tr("This box provides <a href=\"sbie://docs/security-mode\">enhanced security isolation</a>, it is suitable to test untrusted software.");
		break;
	case CSandBoxPlus::eDefaultPlus:
	case CSandBoxPlus::eDefault:
		Info = tr("This box provides standard isolation, it is suitable to run your software to enhance security.");
		break;
	case CSandBoxPlus::eAppBoxPlus:
	case CSandBoxPlus::eAppBox:
		Info = tr("This box does not enforce isolation, it is intended to be used as an <a href=\"sbie://docs/compartment-mode\">application compartment</a> for software virtualization only.");
		break;
	case CSandBoxPlus::ePrivate:
		Info = tr("This box will be <a href=\"sbie://docs/boxencryption\">encrypted</a> and <a href=\"sbie://docs/black-box\">access to sandboxed processes will be guarded</a>.");
		break;
	}

	if(boxType == CSandBoxPlus::eHardenedPlus || boxType == CSandBoxPlus::eDefaultPlus || boxType == CSandBoxPlus::eAppBoxPlus)
		Info.append(tr("<br /><br />This box <a href=\"sbie://docs/privacy-mode\">prevents access to all user data</a> locations, except explicitly granted in the Resource Access options."));

	return Info;
}

bool CSandMan::IsFullyPortable()
{
	QString SbiePath = theAPI->GetSbiePath();
	QString IniPath = theAPI->GetIniPath();
	if (IniPath.indexOf(SbiePath, 0, Qt::CaseInsensitive) == 0)
		return true;
	return false;
}

bool CSandMan::KeepTerminated()
{
	if (CWizardEngine::GetInstanceCount() > 0)
		return true;
	return m_pKeepTerminated && m_pKeepTerminated->isChecked();
}

bool CSandMan::IsSilentMode()
{
	if (!theConf->GetBool("Options/CheckSilentMode", true))
		return false;
	return IsFullScreenMode();
}

void CSandMan::SafeShow(QWidget* pWidget) 
{
#ifdef _WIN32
	if(theConf->GetBool("Options/CoverWindows", false))
		ProtectWindow((HWND)pWidget->winId());
#endif

	const bool wasVisible = pWidget->isVisible();
	static bool Lock = false;
	pWidget->setProperty("windowOpacity", 0.0);
	if (Lock == false) {
		Lock = true;
		pWidget->show();
		QApplication::processEvents(QEventLoop::ExcludeSocketNotifiers);
		Lock = false;
	} else
		pWidget->show();

	if (!wasVisible)
		CApplyConfiguredMonitorPlacement(pWidget);
	pWidget->setProperty("windowOpacity", 1.0);
}

QWidget* g_GUIParent = NULL;

int CSandMan::SafeExec(QDialog* pDialog)
{
	QWidget* pPrevParent = g_GUIParent;
	g_GUIParent = pDialog;
#ifndef _WIN32
	// Modal before it is shown: exec() does not make a dialog modal that is visible already, and
	// the window behind it could then be closed under it - which frees a dialog that still runs.
	if (pDialog->windowModality() == Qt::NonModal)
		pDialog->setWindowModality(Qt::ApplicationModal);
#endif
	SafeShow(pDialog);
	int ret = pDialog->exec();
	g_GUIParent = pPrevParent;
	return ret;
}

void CStartupMessageBuffer::Attach(CSandMan* pWnd)
{
	m_pWnd = pWnd;
	if (m_State != ePending)
		QTimer::singleShot(0, this, &CStartupMessageBuffer::Replay);
	else if (m_Messages.removeAll("ShowWnd"))
		OnMessage("ShowWnd");
}

void CStartupMessageBuffer::OnMessage(const QString& Message)
{
	if (m_pWnd && m_State == ePending && Message == "ShowWnd")
		QMetaObject::invokeMethod(m_pWnd, "OnMessage", Qt::QueuedConnection, Q_ARG(QString, Message));
	else
		m_Messages.append(Message);
}

void CStartupMessageBuffer::Finish(bool bConnected)
{
	m_State = bConnected && theAPI->IsConnected() ? eReady : eFailed;

	// SafeShow() can run the helper callback before Attach().
	if (m_pWnd) {
		if (m_State == eFailed)
			m_Messages.clear();
		QTimer::singleShot(0, this, &CStartupMessageBuffer::Replay);
	}
}

void CStartupMessageBuffer::Replay()
{
	// Keep later commands out of nested event loops in SafeExec().
	while (!m_Messages.isEmpty()) {
		if (m_pWnd->IsQuitRequested())
			return;
		QString Message = m_Messages.takeFirst();
		if (Message == "ShowWnd" || (m_State == eReady && theAPI->IsConnected()))
			m_pWnd->OnMessage(Message);
	}

	disconnect(qApp, SIGNAL(messageReceived(const QString&)), this, SLOT(OnMessage(const QString&)));
	connect(qApp, SIGNAL(messageReceived(const QString&)), m_pWnd, SLOT(OnMessage(const QString&)), Qt::QueuedConnection);
}

void CSandMan::OnMessage(const QString& MsgData)
{
	if (m_bQuitRequested)
		return;

	QStringList Messages = MsgData.split("\n");
	QString Message = Messages[0];
	if (Message == "ShowWnd")
	{
		if (!isVisible())
			show();
		setWindowState(Qt::WindowActive);
#ifdef _WIN32
		SetForegroundWindow(MainWndHandle);
#else
		activateWindow();
		raise();
#endif
	}
	else if (Message.left(9) == "AddForce:")
	{
		CSandBoxPtr pBox = SelectBoxForShellAction(g_GUIParent);
		if (pBox)
		{
			QString dirOrFile = Message.mid(9).replace("\"", "").trimmed();
			QFileInfo fileInfo(dirOrFile);
			if (Message.right(1) == "\\" || !Message.contains(".", Qt::CaseInsensitive)) {
				pBox->AppendText("ForceFolder", dirOrFile);
			}
			else {
				if (fileInfo.exists() && fileInfo.isDir()) {
					pBox->AppendText("ForceFolder", dirOrFile);
				}
				else if (fileInfo.exists() && fileInfo.isExecutable()) {
					pBox->AppendText("ForceProcess", dirOrFile.mid(dirOrFile.lastIndexOf("\\") + 1));
				}
				else {
					QMessageBox::warning(g_GUIParent, tr("Sandboxie-Plus Warning"), tr("The value is not an existing directory or executable."), QMessageBox::Ok, 0);
				}
			}
		}
	}
	else if (Message.left(8) == "AddOpen:")
	{
		CSandBoxPtr pBox = SelectBoxForShellAction(g_GUIParent);
		if (pBox)
			pBox->AppendText("OpenFilePath", Message.mid(8).replace("\"", ""));
	}
	else if (Message.left(4) == "Run:")
	{
		QString BoxName;
		QString CmdLine = Message.mid(4);

		if (CmdLine.contains("\\start.exe", Qt::CaseInsensitive) || CmdLine.contains("\\sandman.exe", Qt::CaseInsensitive)) {
			int pos = CmdLine.indexOf("/box:", 0, Qt::CaseInsensitive);
			int pos2 = CmdLine.indexOf(" ", pos);
			if (pos != -1 && pos2 != -1) {
				//BoxName = CmdLine.mid(pos + 5, pos2 - (pos + 5));
				CmdLine = CmdLine.mid(pos2 + 1);
			}
		}

		QString WrkDir;
		for (int i = 1; i < Messages.length(); i++) {
			if (Messages[i].left(5) == "From:") {
				WrkDir = Messages[i].mid(5);
				break;
			}
		}

		for (int i = 1; i < Messages.length(); i++) {
			if (Messages[i].left(3) == "In:") {
				BoxName = Messages[i].mid(3);
				break;
			}
		}

		CSupportDialog::CheckSupport(true);
		if (m_bQuitRequested)
			return;

		if (BoxName.isEmpty() && theConf->GetBool("Options/RunInDefaultBox", false) && (QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier) == 0)
			BoxName = GetDefaultBox();

		if (!BoxName.isEmpty())
			RunStart(BoxName == "*DFP*" ? "" : BoxName, CmdLine, CBoxAPI::eStartDefault, WrkDir);
		else
			RunSandboxed(QStringList(CmdLine), BoxName, WrkDir, true);
	}
	else if (Message.left(3) == "Op:")
	{
		QString Op = Message.mid(3);

		SB_RESULT(void*) Status;
		if (Op == "Connect")
			Status = ConnectSbie();
		else if (Op == "Disconnect")
			Status = DisconnectSbie();
		else if (Op == "Shutdown")
			Status = StopSbie();
		else if (Op == "EmptyAll")
			Status = theAPI->TerminateAll();
		// what the keys do (the hotkeys of the settings), for a key set in the desktop's own shortcuts
		else if (Op == "TerminateAll")
			Status = theAPI->TerminateAll();
		else if (Op == "SuspendAll" || Op == "ResumeAll") {
			for (auto pBox : theAPI->GetAllBoxes()) {
				pBox->SetSuspendedAll(Op == "SuspendAll");
				for (auto pProcess : pBox->GetProcessList())
					pProcess->TestSuspended();
			}
			return;
		}
		else if (Op == "ShowWindow") {
			if (!isVisible())
				show();
			setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
			activateWindow();
			raise();
			return;
		}
		else if (Op == "McpActivate" || Op.startsWith("McpActivate:")) {
			// Not a maintenance operation and it must not raise one: this is a
			// question for the user, and the only capability it has is asking.
			const int Colon = Op.indexOf(':');
			OnMcpActivate(Colon == -1 ? QString() : Op.mid(Colon + 1).trimmed());
			return;
		}
		else if (Op == "McpOn" || Op == "McpOff") {
			// Scripted arming, for testing the agent interface without a hand on
			// the menu - same purpose as the Desktop commands below. It is not a
			// way around anything: arming only opens the pipe, and a connection
			// still has to be authorised with a code shown on screen. Anyone able
			// to run this could click the menu item anyway.
			const bool bOn = (Op == "McpOn");
			if (bOn) StartMcpServer(); else StopMcpServer();
			UpdateMcpAction();
			OnLogMessage(tr("MCP: %1 requested via command line, now %2")
				.arg(Op).arg(IsMcpServerRunning() ? tr("on") : tr("off")));
			return;
		}
#ifdef SANDBOXIE_DESKTOP
		else if (Op.startsWith("Desktop")) {
			// headless sandbox-desktop mirror test harness (see DesktopViewer.cpp);
			// log the result instead of raising maintenance dialogs so it stays
			// usable for scripted testing.
			extern bool DesktopViewerTestCommand(const QString& Cmd);
			bool ok = DesktopViewerTestCommand(Op);
			OnLogMessage(tr("Desktop test command '%1' %2").arg(Op).arg(ok ? tr("ok") : tr("FAILED")));
			return;
		}
#endif
		else
			Status = SB_ERR(SB_Message, QVariantList () << (tr("Unknown operation '%1' requested via command line").arg(Op)));

		HandleMaintenance(Status);
	}
}

void CSandMan::dragEnterEvent(QDragEnterEvent* e)
{
	if (e->mimeData()->hasUrls()) {
		e->acceptProposedAction();
	}
}

bool CSandMan::RunSandboxed(const QStringList& Commands, QString BoxName, const QString& WrkDir, bool bShowFCP)
{
	if (BoxName.isEmpty()) {
		BoxName = GetDefaultBox();
		if(theConf->GetBool("Options/RememberLastBox", false))
			BoxName = theConf->GetString("Options/LastUsedBox", BoxName);
	}
	CSelectBoxWindow* pSelectBoxWindow = new CSelectBoxWindow(Commands, BoxName, WrkDir, g_GUIParent);
	if (bShowFCP) pSelectBoxWindow->ShowFCP();
	connect(this, SIGNAL(Closed()), pSelectBoxWindow, SLOT(close()));
	//pSelectBoxWindow->show();
	return SafeExec(pSelectBoxWindow) == 1;
}

SB_RESULT(quint32) CSandMan::RunStart(const QString& BoxName, const QString& Command, CBoxAPI::EStartFlags Flags, const QString& WorkingDir, QProcess* pProcess)
{
	if(theConf->GetBool("Options/RememberLastBox", false))
		theConf->SetValue("Options/LastUsedBox", BoxName);

	auto pBoxEx = theAPI->GetBoxByName(BoxName).objectCast<CSandBoxPlus>();
	if (pBoxEx && pBoxEx->UseImageFile() && pBoxEx->GetMountRoot().isEmpty()) 
	{
		SB_STATUS Status = ImBoxMount(pBoxEx, true);
		if (Status.IsError())
			return Status;
	}

#ifndef _WIN32
	// Sandboxie's Start.exe asks which program to run; here that is ours to do.
	if (Command == "run_dialog")
	{
		QString Dir = theConf->GetString("Options/LastRunDir");
		if (Dir.isEmpty() || !QFileInfo(Dir).isDir())
			Dir = pBoxEx && QFileInfo(pBoxEx->GetFileRoot() + "/drive_c").isDir() ? pBoxEx->GetFileRoot() + "/drive_c" : QDir::homePath();
		QString Path = QFileDialog::getOpenFileName(this, tr("Run in box %1").arg(BoxName), Dir,
			tr("Windows programs (*.exe *.msi *.bat *.cmd *.lnk *.EXE *.MSI);;All files (*)"));
		if (Path.isEmpty())
			return SB_ERR(SB_Canceled);
		theConf->SetValue("Options/LastRunDir", QFileInfo(Path).absolutePath());
		return RunStart(BoxName, "\"" + Path + "\"", Flags, WorkingDir, pProcess);
	}
#endif

	auto Res = theAPI->RunStart(BoxName, Command, Flags, WorkingDir, pProcess);

	if (!Res.IsError() && pBoxEx && pBoxEx->GetBool("UseSandboxDesktop", false))
	{
#ifdef _WIN32
#ifdef SANDBOXIE_DESKTOP
		if (pBoxEx->GetBool("SeamlessDesktop", false))
		{
			// seamless: proxy the box's windows onto the main desktop instead of switching
			QString BoxName2 = pBoxEx->GetName();
			QTimer::singleShot(1000, this, [BoxName2]() {
				theAPI->EnumBoxDesktops();
				extern void StartSeamlessDesktop(const QString& BoxName);
				StartSeamlessDesktop(BoxName2);
			});
		}
		else
#endif
		if (theConf->GetBool("Options/AutoDesktopSwitch", true))
		{
			QTimer::singleShot(1000, this, [pBoxEx]() {
				theAPI->EnumBoxDesktops();
				pBoxEx->SwitchToDesktop();
			});
		}
#endif
	}

	return Res;
}

SB_STATUS CSandMan::ImBoxMount(const CSandBoxPtr& pBox, bool bAutoUnmount)
{
#ifdef _WIN32
	auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
	if (!QFile::exists(pBoxEx->GetBoxImagePath())) {
		CBoxImageWindow window(CBoxImageWindow::eNew, this);
		if (theGUI->SafeExec(&window) != 1)
			return SB_ERR(SB_Canceled);
		pBoxEx->ImBoxCreate(window.GetImageSize() / 1024, window.GetPassword());
	}

	CBoxImageWindow window(CBoxImageWindow::eMount, this);
	window.SetForce(pBox->GetBool("ForceProtectionOnMount", false));
	window.SetAutoUnMount(bAutoUnmount);
	if (theGUI->SafeExec(&window) != 1)
		return SB_ERR(SB_Canceled);
	return pBox->ImBoxMount(window.GetPassword(), window.UseProtection(), window.AutoUnMount());
#else
	return SB_ERR(SB_Canceled);
#endif
}

void CSandMan::dropEvent(QDropEvent* e)
{
	QStringList Commands;
	foreach(const QUrl & url, e->mimeData()->urls()) {
		if (url.isLocalFile())
			Commands.append(url.toLocalFile().replace("/", "\\"));
	}
	if (Commands.isEmpty())
		return;

	QString BoxName;
	QList<CSandBoxPtr> Boxes = m_pBoxView->GetSelectedBoxes();
	if (Boxes.count() == 1)
		BoxName = Boxes.first()->GetName();

	QString WrkDir = QFileInfo(Commands.first()).absoluteDir().path().replace("/","\\");

	QTimer::singleShot(0, this, [Commands, BoxName, WrkDir, this]() { RunSandboxed(Commands, BoxName, WrkDir); });
}

void CSandMan::timerEvent(QTimerEvent* pEvent)
{
	if (pEvent->timerId() != m_uTimerID)
		return;

	// Relax driver and service polling while the window is hidden or minimized.
	const int kReloadVisibleMs = 1000;
	const int kReloadMinimizedMs = 5000;
	const int kProcVisibleMs = 1000;
	const int kProcMinimizedMs = 2000;
	const int kImDiskVisibleMs = 1000;
	const int kImDiskMinimizedMs = 30000;
	const int kStatusVisibleMs = 1000;
	const int kStatusMinimizedMs = 5000;
	const int kMountVisibleMs = 5000;
	const int kMountMinimizedMs = 30000;

	bool bMinimized = !isVisible() || windowState().testFlag(Qt::WindowMinimized);
	quint64 now = GetCurTick();
	const int kInteractionGraceMs = 1000;
	bool bPauseRefreshOnInteraction = theConf->GetBool("Options/PauseRefreshOnInteraction", true);
	bool bInteractionRefreshPaused = bPauseRefreshOnInteraction
		&& (QApplication::activePopupWidget() != nullptr || (m_pBoxView && m_pBoxView->IsRecentlyScrolled(GetCurTick(), kInteractionGraceMs)));

	bool bForceProcessDisabled = false;
	bool bIconBusy = false;

	if (theAPI->IsConnected())
	{
		{
			int intervalMs = bMinimized ? kReloadMinimizedMs : kReloadVisibleMs;
			if (!bInteractionRefreshPaused && now >= m_LastReloadBoxesMs && now - m_LastReloadBoxesMs >= (quint64)intervalMs) {
				m_LastReloadBoxesMs = now;
				theAPI->ReloadBoxes();
			}
		}

		{
			int intervalMs = bMinimized ? kProcMinimizedMs : kProcVisibleMs;
			if (!bInteractionRefreshPaused && now >= m_LastUpdateProcessesMs && now - m_LastUpdateProcessesMs >= (quint64)intervalMs) {
				m_LastUpdateProcessesMs = now;
				UpdateProcesses();
			}
		}

		// Refresh CPU/memory columns every 2 seconds, only while visible.
		if (!bMinimized && !bInteractionRefreshPaused && m_pBoxView && (++m_iRefreshTick % 2 == 0))
			m_pBoxView->GetSbieModel()->RefreshResourceStats();

#ifdef _WIN32
		{
			int intervalMs = bMinimized ? kStatusMinimizedMs : kStatusVisibleMs;
			if (!bInteractionRefreshPaused && (m_LastForceProcessDisabledMs == 0 || (now >= m_LastForceProcessDisabledMs && now - m_LastForceProcessDisabledMs >= (quint64)intervalMs))) {
				m_LastForceProcessDisabledMs = now;
				m_bForceProcessDisabledCached = theAPI->AreForceProcessDisabled();
			}
		}
		bForceProcessDisabled = m_bForceProcessDisabledCached;
		m_pDisableForce->setChecked(bForceProcessDisabled);
		m_pDisableForce2->setChecked(bForceProcessDisabled);
#else
		bForceProcessDisabled = false;
#endif

		{
			int intervalMs = bMinimized ? kStatusMinimizedMs : kStatusVisibleMs;
			if (!bInteractionRefreshPaused && (m_LastMonitoringStatusMs == 0 || (now >= m_LastMonitoringStatusMs && now - m_LastMonitoringStatusMs >= (quint64)intervalMs))) {
				m_LastMonitoringStatusMs = now;
				m_bMonitoringCached = theAPI->IsMonitoring();
			}
			bool bIsMonitoring = m_bMonitoringCached;
			if (m_pEnableMonitoring)
				m_pEnableMonitoring->setChecked(bIsMonitoring);
			if (m_pTraceView)
			{
				int iTraceCount = theAPI->GetTraceCount();
				if (!bIsMonitoring && iTraceCount > 0)
					bIsMonitoring = true; // don't disable the view as long as there are entries shown
				if (bIsMonitoring)
					m_pTraceInfo->setText(QString::number(iTraceCount));
				m_pTraceView->SetEnabled(bIsMonitoring);
			}
		}

		QMap<quint32, CBoxedProcessPtr> Processes = theAPI->GetAllProcesses();
		int ActiveProcesses = 0;
		if (KeepTerminated()) {
			foreach(const CBoxedProcessPtr & Process, Processes) {
				if (!Process->IsTerminated())
					ActiveProcesses++;
			}
		}
		else
			ActiveProcesses = Processes.count();

#ifdef _WIN32
#ifndef _DEBUG
		{
			int intervalMs = bMinimized ? kImDiskMinimizedMs : kImDiskVisibleMs;
			if (!bInteractionRefreshPaused && now >= m_LastImBoxQueryMs && now - m_LastImBoxQueryMs >= (quint64)intervalMs) {
				m_LastImBoxQueryMs = now;
				SB_RESULT(QVariantMap) ImBox = theAPI->ImBoxQuery();
				m_ImDiskReady = ImBox.GetStatus() != ERROR_DEVICE_NOT_AVAILABLE;
				if (!ImBox.IsError()) {
					if (!m_pRamDiskInfo) {
						m_pRamDiskInfo = new QLabel();
						statusBar()->addPermanentWidget(m_pRamDiskInfo);
					}
					m_pRamDiskInfo->setText(FormatSize(ImBox.GetValue().value("UsedSize").toULongLong()) + "/" + FormatSize(ImBox.GetValue().value("DiskSize").toULongLong()));
				}
				else if (m_pRamDiskInfo) {
					m_pRamDiskInfo->deleteLater();
					m_pRamDiskInfo = NULL;
				}
			}
		}
#endif
#endif


		// ReloadBoxes can skip unchanged INI data, so refresh external mount changes separately.
		{
			int intervalMs = bMinimized ? kMountMinimizedMs : kMountVisibleMs;
			if (!bInteractionRefreshPaused && now >= m_LastImageMountRefreshMs && now - m_LastImageMountRefreshMs >= (quint64)intervalMs) {
				m_LastImageMountRefreshMs = now;
				foreach(const CSandBoxPtr & pBox, theAPI->GetAllBoxes()) {
					if (pBox->GetBool("UseFileImage") || pBox->GetBool("UseRamDisk"))
						pBox->CSandBox::UpdateDetails();
				}
			}
		}

		if (theAPI->IsBusy() || m_iDeletingContent > 0)
			bIconBusy = true;

		if (m_iIconDisabled != (bForceProcessDisabled ? 1 : 0)) {
			QString Str1 = tr("No Force Process");
			m_pDisabledForce->setText(m_pDisableForce->isChecked() ? Str1 : QString(Str1.length(), ' '));
		}

		bool bUpdatePending = !theConf->GetString("Updater/PendingUpdate").isEmpty();
		if (m_pDismissUpdate) {
			if (bUpdatePending) {
				if (m_pDismissUpdate->isChecked())
					bUpdatePending = false;
				else if (!m_pDismissUpdate->isVisible())
					m_pDismissUpdate->setVisible(true);
			}
			else if (m_pDismissUpdate->isChecked())
				m_pDismissUpdate->setChecked(false);
			if (!bUpdatePending && m_pDismissUpdate->isVisible())
				m_pDismissUpdate->setVisible(false);
		}

		if (m_bIconEmpty != (ActiveProcesses == 0) || m_bIconBusy != bIconBusy || m_iIconDisabled != (bForceProcessDisabled ? 1 : 0) || bUpdatePending || m_bIconSun)
		{
			m_bIconEmpty = (ActiveProcesses == 0);
			m_bIconBusy = bIconBusy;
			m_iIconDisabled = (bForceProcessDisabled ? 1 : 0);

			m_bIconSun = bUpdatePending ? !m_bIconSun : false;
			m_pTrayIcon->setIcon(GetTrayIcon(true, m_bIconSun));
			m_pTrayIcon->setToolTip(GetTrayText());
		}
	}

	if (bMinimized)
		return;

	//QUERY_USER_NOTIFICATION_STATE NState; // todo
	//if (SHQueryUserNotificationState(&NState) == S_OK)
	//	;

	if (!bInteractionRefreshPaused) {
		theAPI->UpdateWindowMap();
		m_pBoxView->Refresh();
	}

	if(!IsSilentMode()) // do not check for updates when in presentation/game mode
	{
		quint64 CurrentTimeMs = GetCurTick();
		if (m_LastCheckInternetMs == 0 || (CurrentTimeMs >= m_LastCheckInternetMs && CurrentTimeMs - m_LastCheckInternetMs >= 60000)) // check internet every 60 seconds
		{
			m_LastCheckInternetMs = CurrentTimeMs;
			m_bHasInternet = CheckInternet();
		}
		if (m_bHasInternet)
			m_pUpdater->Process();
	}

	if (!m_MissingTemplates.isEmpty())
	{
		int CleanupTemplates = theConf->GetInt("Options/AutoCleanupTemplates", -1);
		if (CleanupTemplates == -1)
		{
			QStringList AllTemplates;
			foreach(const QSet<QString>& Templates, m_MissingTemplates) {
				foreach(const QString & Template, Templates) {
					if (!AllTemplates.contains(Template))
						AllTemplates.append(Template);
				}
			}

			QString AllTemplatesStr;
			foreach(auto& Templates, AllTemplates) {
				AllTemplatesStr.append(QString::fromWCharArray(L"\u2022 ")); // Unicode bullet
				AllTemplatesStr.append("<b>" + Templates  + "</b><br />");
			}

			bool State = false;
			CleanupTemplates = CCheckableMessageBox::question(this, "Sandboxie-Plus", tr("Some compatibility templates are missing:<br /><br />%1<br />Probably deleted, do you want to remove them from all boxes?")
				.arg(AllTemplatesStr)
				, tr("Don't show this message again."), &State, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::Yes, QMessageBox::Information) == QDialogButtonBox::Yes ? 1 : 0;

			if (State)
				theConf->SetValue("Options/AutoCleanupTemplates", CleanupTemplates);
		}

		if (CleanupTemplates)
		{
			for(auto I = m_MissingTemplates.begin(); I != m_MissingTemplates.end(); ++I)
			{
				QSharedPointer<CSbieIni> Section;
				if (I.key() == "GlobalSettings")
					Section = theAPI->GetGlobalSettings();
				else
					Section = theAPI->GetBoxByName(I.key());
				if (!Section) continue;

				Section->SetRefreshOnChange(false);
				foreach(const QString & Template, I.value())
					Section->DelValue("Template", Template);
				Section->SetRefreshOnChange(true);
				auto pBoxEx = Section.objectCast<CSandBoxPlus>();
				if (pBoxEx && pBoxEx->IsPortable())
					pBoxEx->CommitIniChanges();
			}

			theAPI->CommitIniChanges();

			OnLogMessage(tr("Cleaned up removed templates..."));
		}
		m_MissingTemplates.clear();
	}
}

void CSandMan::UpdateDrives()
{
	static bool UpdatePending = false;
	if (!UpdatePending) {
		UpdatePending = true;
		QTimer::singleShot(10, this, []() {
			UpdatePending = false;
			//qDebug() << "update drives";

#ifdef _WIN32
			theAPI->UpdateDriveLetters();
#endif
			theGUI->UpdateForceUSB();
			emit theGUI->DrivesChanged();

			/*auto volumes = ListAllVolumes();
			auto drives = ListAllDrives();
			qDebug() << "USB drives";
			qDebug() << "==============";
			for (auto I = volumes.begin(); I != volumes.end(); ++I) {
				for (auto J = I->mountPoints.begin(); J != I->mountPoints.end(); ++J) {

					QString Device;
					bool bOnUSB = false;
					for (auto J = I->disks.begin(); J != I->disks.end(); ++J) {
						SDriveInfo& info = drives[J->deviceName];
						if (info.Enum == L"USBSTOR")
							bOnUSB = true;
						if (!Device.isEmpty())
							Device += "+";
						Device += QString::fromStdWString(info.Name);
					}

					if (bOnUSB) {
						std::wstring label;
						quint32 sn = CSbieAPI::GetVolumeSN(I->deviceName.c_str(), &label);
						qDebug() << QString::fromStdWString(*J) << Device << QString("%1-%2").arg((ushort)HIWORD(sn), 4, 16, QChar('0')).arg((ushort)LOWORD(sn), 4, 16, QChar('0')).toUpper() << QString::fromStdWString(label);
					}
				}
			}*/
		});
	}
}

QString CSandMan::GetDefaultBox()
{
#ifdef _WIN32
	return theAPI->GetGlobalSettings()->GetText("DefaultBox", "DefaultBox");
#elif defined(PRODUCT_WINEBOXIE)
	QString Name = theAPI->GetGlobalSettings()->GetText("DefaultBox", CWineAPI::DefaultPrefixBox());
	if (Name.isEmpty() || theAPI->GetBoxByName(Name).isNull())
		return CWineAPI::DefaultPrefixBox();
	return Name;
#endif
}

#ifdef PRODUCT_WINEBOXIE
// The box "Default" is Wine's own ~/.wine (WineAPI.h). Its entry is written
// again when it is missing; a box of that name for another folder is renamed
// first, and what is fixed on it is put back if it was changed by hand.
void CSandMan::EnsureDefaultPrefixBox()
{
	const QString Name = CWineAPI::DefaultPrefixBox();
	const QString Path = CWineAPI::DefaultPrefixPath();
	auto Same = [](const QString& A, const QString& B) {
		QString CA = QFileInfo(A).canonicalFilePath(), CB = QFileInfo(B).canonicalFilePath();
		return (!CA.isEmpty() && CA == CB) || QDir::cleanPath(A) == QDir::cleanPath(B);
	};

	CSandBoxPtr pBox = theAPI->GetBoxByName(Name);
	if (pBox && !Same(pBox->GetFileRoot(), Path)) {
		QString NewName;
		for (int i = 1; ; i++) {
			NewName = Name + "_" + QString::number(i);
			if (theAPI->GetBoxByName(NewName).isNull() && theAPI->SbieIniGet(NewName, "Enabled").isEmpty())
				break;
		}
		SB_STATUS Status = pBox.objectCast<CSandBoxPlus>()->RenameBox(NewName);
		if (Status.IsError()) {
			OnLogMessage(tr("The box %1 is for %2, not for Wine's default prefix %3, and could not be renamed: %4")
				.arg(Name).arg(pBox->GetFileRoot()).arg(Path).arg(FormatError(Status)));
			return;
		}
		OnLogMessage(tr("The box %1 was for %2; it is %3 now, as %1 is Wine's default prefix %4.").arg(Name).arg(pBox->GetFileRoot()).arg(NewName).arg(Path));
		if (theAPI->GetGlobalSettings()->GetText("DefaultBox").compare(Name, Qt::CaseInsensitive) == 0)
			theAPI->GetGlobalSettings()->SetText("DefaultBox", NewName);
		pBox.clear();
	}

	if (pBox.isNull()) {
		foreach(const CSandBoxPtr& pOther, theAPI->GetAllBoxes()) {
			if (Same(pOther->GetFileRoot(), Path))
				OnLogMessage(tr("The box %1 is Wine's default prefix %2 as well, as the box %3 is.").arg(pOther->GetName()).arg(Path).arg(Name));
		}
		theAPI->SbieIniSet(Name, "Enabled", "y");
		theAPI->SbieIniSet(Name, "FileRootPath", "%HOME%/.wine");
		theAPI->SbieIniSet(Name, "Runner", "system");
		theAPI->ReloadBoxes(true);
		OnLogMessage(tr("The box %1, Wine's default prefix %2, was added.").arg(Name).arg(Path));
		return;
	}

	// fixed: the system's Wine, an open box
	if (pBox->GetText("Runner", "", false, false).compare("system", Qt::CaseInsensitive) != 0) {
		pBox->SetText("Runner", "system");
		OnLogMessage(tr("The box %1 runs with the system's Wine again: it is Wine's default prefix.").arg(Name));
	}
	if (pBox->GetBool("Isolated", false, false, false)) {
		pBox->DelValue("Isolated");
		OnLogMessage(tr("The box %1 is an open box again: it is Wine's default prefix.").arg(Name));
	}
	if (pBox->GetBool("PortableBox", false, false, false)) {
		pBox->DelValue("PortableBox");
		OnLogMessage(tr("The box %1 is no portable box: it is Wine's default prefix, Wineboxie's settings are not kept in it.").arg(Name));
	}
}
#endif

void CSandMan::UpdateForceUSB()
{
#ifdef _WIN32
	if (!theAPI->GetGlobalSettings()->GetBool("ForceUsbDrives", false) || !g_CertInfo.active)
		return;

	QString UsbSandbox = theAPI->GetGlobalSettings()->GetText("UsbSandbox", "USB_Box");

	CSandBoxPtr pBox = theAPI->GetBoxByName(UsbSandbox);
	if (pBox.isNull()) {
		OnLogMessage(tr("USB sandbox not found; creating: %1").arg(UsbSandbox));
		SB_PROGRESS Status = theAPI->CreateBox(UsbSandbox);
		if (!Status.IsError())
			pBox = theAPI->GetBoxByName(UsbSandbox);
		if (pBox.isNull())
			return;

		pBox->SetBool("UseFileDeleteV2", true);
		pBox->SetBool("UseRegDeleteV2", true);

		//pBox->SetBool("SeparateUserFolders", false);

		pBox->SetBool("UseVolumeSerialNumbers", true);
	}

	QStringList ForceMounts;
	QStringList DisabledForceVolume = theAPI->GetGlobalSettings()->GetTextList("DisabledForceVolume", false);
	auto volumes = ListAllVolumes();
	auto drives = ListAllDrives();
	for (auto I = volumes.begin(); I != volumes.end(); ++I) {

		bool bOnUSB = false;
		for (auto J = I->disks.begin(); J != I->disks.end(); ++J) {
			SDriveInfo& info = drives[J->deviceName];
			if (info.Enum == L"USBSTOR")
				bOnUSB = true;
		}

		if (bOnUSB) {
			quint32 sn = CSbieAPI::GetVolumeSN(I->deviceName.c_str());
			QString SN = QString("%1-%2").arg((ushort)HIWORD(sn), 4, 16, QChar('0')).arg((ushort)LOWORD(sn), 4, 16, QChar('0')).toUpper();
			if (!DisabledForceVolume.contains(SN)) {

				for (auto J = I->mountPoints.begin(); J != I->mountPoints.end(); ++J)
					ForceMounts.append(QString::fromStdWString(*J));
			}
		}
	}

	pBox->UpdateTextList("ForceFolder", ForceMounts, false);
#endif
}

void CSandMan::OnBoxSelected()
{
	CSandBoxPtr pBox;
	if (m_pPanelSplitter) {
		QList<CSandBoxPtr> boxes = m_pBoxView->GetSelectedBoxes();
		if (m_pPanelSplitter->sizes().at(1) > 0 && m_pFileView->isVisible() && boxes.count() == 1)
			pBox = boxes.first();
	}

	// for vintage mode
	if (m_pBoxCombo && m_pViewStack->currentIndex() == 1) {
		QString Name = m_pBoxCombo->currentData().toString();
		if (Name.isEmpty())
			Name = GetDefaultBox();
		pBox = theAPI->GetBoxByName(Name);
	}

	if (!pBox.isNull()) {
		if (!m_pFileView->isEnabled()) m_pFileView->setEnabled(true);
		if (pBox != m_pFileView->GetBox()) m_pFileView->SetBox(pBox);
	}
	else if (m_pFileView->isEnabled()) {
		m_pFileView->setEnabled(false);
		m_pFileView->SetBox(CSandBoxPtr());
	}
}

SB_STATUS CSandMan::DeleteBoxContent(const CSandBoxPtr& pBox, EDelMode Mode, bool DeleteSnapshots)
{
	SB_STATUS Ret = SB_OK;

	if (Mode != eAuto) {
		Ret = pBox->TerminateAll();
		if (Ret.IsError())
			return Ret;
		UpdateProcesses();
	}

	auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
	const bool UseAsyncDelete = theConf->GetBool("Options/UseAsyncBoxOps", false) || theGUI->IsSilentMode();
	QString AutoDeleteSnapshotTarget = pBox->GetText("AutoDeleteSnapshotTarget", QString(), true, true, true);
	if (AutoDeleteSnapshotTarget.compare("Current", Qt::CaseInsensitive) != 0
	 && AutoDeleteSnapshotTarget.compare("Default", Qt::CaseInsensitive) != 0)
		AutoDeleteSnapshotTarget = UseAsyncDelete ? "Default" : "Current";
	const bool UseCurrentSnapshot = Mode == eAuto
		&& AutoDeleteSnapshotTarget.compare("Current", Qt::CaseInsensitive) == 0;

	if (pBoxEx->UseImageFile()) {
		if (pBoxEx->GetMountRoot().isEmpty()) {
			if (Mode != eForDelete)
				return CSbieStatus(SB_DeleteNoMount);

			if(QFile::exists(pBoxEx->GetBoxImagePath()) && !QFile::remove(pBoxEx->GetBoxImagePath()))
				return SB_ERR(SB_DeleteFailed, QVariantList() << pBoxEx->GetName() << pBoxEx->GetBoxImagePath());

			if(QDir().exists(pBoxEx->GetFileRoot()) && !QDir().rmdir(pBoxEx->GetFileRoot()))
				return SB_ERR(SB_DeleteFailed, QVariantList() << pBoxEx->GetName() << pBoxEx->GetFileRoot());

			return Ret;
		}
	}

	if (Mode != eForDelete) {

		//
		// schedule async OnBoxDelete triggers and clean up
		//

		if (UseAsyncDelete)
			return pBoxEx->DeleteContentAsync(DeleteSnapshots, UseCurrentSnapshot);
	}

	m_iDeletingContent++;
	if (m_pTrayIcon) {
		bool isConnected = theAPI->IsConnected();
		m_pTrayIcon->setIcon(GetTrayIcon(isConnected));
		m_pTrayIcon->setToolTip(GetTrayText(isConnected));
	}

	if (Mode != eForDelete) {

		//
		// execute OnBoxDelete triggers
		//

		foreach(const QString & Value, pBox->GetTextList("OnBoxDelete", true, false, true)) {
			QString Value2 = pBox->Expand(Value);
			CSbieProgressPtr pProgress = CSbieUtils::RunCommand(Value2, true);
			if (!pProgress.isNull()) {
				AddAsyncOp(pProgress, true, tr("Executing OnBoxDelete: %1").arg(Value2));
				if (pProgress->IsCanceled()) {
					Ret = CSbieStatus(SB_Canceled);
					goto finish;
				}
			}
		}
	}

	{
		//
		// delete content synchronously
		//

		SB_PROGRESS Status;
#ifdef PRODUCT_WINEBOXIE
		// The content is what the box's programs wrote to the home folder. The
		// prefix is the installation: it goes back to the snapshot the box is
		// on only when that was asked for by hand (DeleteSnapshots stands for
		// that here; a prefix without its snapshots would be no prefix).
		// After the last program of an isolated box ended, the box itself is
		// still up for a moment: it is taken down, there is nothing in it.
		if (Mode == eAuto && pBox->GetActiveProcessCount() == 0)
			theAPI->StopBox(pBox->GetName());
		Status = pBox->CleanBox();
		if (!Status.IsError() && Mode == eCleanUp && DeleteSnapshots && pBox->HasSnapshots()) {
			QString Current;
			pBox->GetDefaultSnapshot(&Current);
			if (!Current.isEmpty())
				Status = pBox->SelectSnapshot(Current);
		}
#else
		if (Mode != eForDelete && !DeleteSnapshots && pBox->HasSnapshots()) {
			QString Current;
			QString Default = pBox->GetDefaultSnapshot(&Current);
			Status = pBox->SelectSnapshot(UseCurrentSnapshot ? Current : Default);
		}
		else // if there are no snapshots just use the normal cleaning procedure
			Status = pBox->CleanBox();
#endif

		Ret = Status;
		if (Status.GetStatus() == OP_ASYNC) {
			Ret = AddAsyncOp(Status.GetValue(), true, tr("Auto Deleting %1 Content").arg(GetBoxDisplayName(pBox)));
			OnBoxCleaned(qobject_cast<CSandBoxPlus*>(pBox.data()));
		}
	}

finish:
	m_iDeletingContent = qMax(0, m_iDeletingContent - 1);
	if (m_pTrayIcon) {
		bool isConnected = theAPI->IsConnected();
		m_pTrayIcon->setIcon(GetTrayIcon(isConnected));
		m_pTrayIcon->setToolTip(GetTrayText(isConnected));
	}
	return Ret;
}

void CSandMan::UpdateProcesses()
{
	theAPI->UpdateProcesses(KeepTerminated() ? -1 : 1500, ShowAllSessions()); // keep for 1.5 sec
#ifdef _WIN32
	theAPI->EnumBoxDesktops();
#endif
}

void CSandMan::OnBoxAdded(const CSandBoxPtr& pBox)
{
	connect(pBox.data(), SIGNAL(StartMenuChanged()), this, SLOT(OnStartMenuChanged()));
}

void CSandMan::EnumBoxLinks(QMap<QString, QMap<QString,SBoxLink> > &BoxLinks, const QString& Prefix, const QString& Folder, bool bWithSubDirs)
{
	QRegularExpression exp("(^|/)\\[[0-9Sa-zA-Z_]+\\] ");

	QStringList	Files = ListDir(Folder, QStringList() << "*.lnk" << "*.url", bWithSubDirs);
	foreach(QString File, Files)
	{
		auto result = exp.match(File);
		if(!result.hasMatch())
			continue;

		int pos = result.capturedStart() + 1;
		int len = result.capturedLength() - 1;
		QString BoxName = File.mid(pos + 1, len - 3);

		SBoxLink BoxLink;
		BoxLink.RelPath = (Prefix + "/" + QString(File).remove(pos, len));
		BoxLink.FullPath = Folder + "/" + File;

		QVariantMap Link = ResolveShortcut(BoxLink.FullPath);
		BoxLink.Target = Link["Arguments"].toString().trimmed();
		if (BoxLink.Target.left(4) == "/box") {
			if(int pos = BoxLink.Target.indexOf(" ") + 1)
				BoxLink.Target = BoxLink.Target.mid(pos).trimmed();
		}

		BoxLinks[BoxName.toLower()].insert(BoxLink.RelPath.toLower(), BoxLink);
	}
}

void CSandMan::CleanupShortcutPath(const QString& Path)
{
	QRegularExpression exp("\\[[0-9Sa-zA-Z_]+\\] ");

	StrPair PathName = Split2(Path, "/", true);
	if (PathName.first.indexOf(exp) != -1) {
		if (ListDir(PathName.first).isEmpty())
		{
			QDir().rmdir(PathName.first);
			//qDebug() << "delete dir" << PathName.first;
			CleanupShortcutPath(PathName.first);
		}
	}
}

void CSandMan::DeleteShortcut(const QString& Path)
{
	QFile::remove(Path);
	//qDebug() << "delete link" << Path;
	CleanupShortcutPath(Path);
}

void CSandMan::CleanUpStartMenu(QMap<QString, QMap<QString, SBoxLink> >& BoxLinks)
{
	for (auto I = BoxLinks.begin(); I != BoxLinks.end(); ++I) {
		for (auto J = I->begin(); J != I->end(); ++J) {
			//qDebug() << "Delete Shortcut" << J.value();
			OnLogMessage(tr("Removed Shortcut: %1").arg(J.key()));
			DeleteShortcut(J->FullPath);
		}
	}
}

#ifdef _WIN32 // elsewhere in LinuxHelper.cpp: a menu of this system is made of other things
void CSandMan::ClearStartMenu()
{
	QMap<QString, QMap<QString, SBoxLink> > BoxLinks;
	EnumBoxLinks(BoxLinks, "Programs", QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation));
	EnumBoxLinks(BoxLinks, "Desktop", QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), false);

	CleanUpStartMenu(BoxLinks);
}

bool CSandMan__MatchLinkTarget(QString L, QString R)
{
	if (L == R)
		return true;
	if (L.left(1) == "\"" &&  L == "\"" + R + "\"")
		return true;
	return false;
}

void CSandMan::SyncStartMenu()
{
	m_StartMenuUpdatePending = false;

	int MenuMode = theConf->GetInt("Options/IntegrateStartMenu", 0);
	int DeskMode = theConf->GetInt("Options/IntegrateDesktop", 0);
	if (MenuMode == 0 && DeskMode == 0)
		return;

	QMap<QString, QMap<QString, SBoxLink> > BoxLinks;
	EnumBoxLinks(BoxLinks, "Programs", QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation));
	EnumBoxLinks(BoxLinks, "Desktop", QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), false);

	QMap<QString, CSandBoxPtr> Boxes = theAPI->GetAllBoxes();
	foreach(const CSandBoxPtr & pBox, Boxes)
	{
		CSandBoxPlus* pBoxEx = (CSandBoxPlus*)pBox.data();
		if (!pBoxEx->IsStartMenuReady()) {
			// A pending or failed scan is not an authoritative empty shortcut list.
			BoxLinks.remove(pBoxEx->GetName().toLower());
			continue;
		}

		QMap<QString, SBoxLink>& CurLinks = BoxLinks[pBoxEx->GetName().toLower()];

		foreach(const CSandBoxPlus::SLink & Link, pBoxEx->GetStartMenu())
		{
			QString Location;
			QString Prefix;
			StrPair LocPath = Split2(Link.Folder, "/");

			int Mode = 0;
			if (LocPath.first == "Programs")
				Mode = MenuMode;
			else if (LocPath.first == "Desktop")
				Mode = DeskMode;
			if (!Mode)
				continue;

			if (Mode == 2) // deep integration
			{
				if (LocPath.first == "Programs")
					Location = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
				else if (LocPath.first == "Desktop")
					Location = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
				else
					continue;
			}
			else //if(Mode == 1) // contained integration
			{
				Prefix = "Programs\\Sandboxie-Plus\\";
				Location = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + "\\Sandboxie-Plus";
				Location += "\\" + LocPath.first;
			}

			QString Folder;
			if (LocPath.second.isEmpty()) {
				Folder = Location;
				Location += "\\[" + pBoxEx->GetName() + "] ";
			} else {
				Location += "\\[" + pBoxEx->GetName() + "] " + LocPath.second + "\\";
				Folder = Location;
			}

			QString Key = QString(Prefix + Link.Folder + "\\" + Link.Name + ".lnk").replace("\\", "/").toLower();
			SBoxLink BoxLink = CurLinks.take(Key);
			if (BoxLink.FullPath.isEmpty() || !CSandMan__MatchLinkTarget(BoxLink.Target, Link.Target)) {
				//qDebug() << "CreateShortcut" << Location + Link.Name;
				if (!BoxLink.FullPath.isEmpty()) {
					QFile::remove(BoxLink.FullPath);
					OnLogMessage(tr("Updated Shortcut to: %1").arg(Key));
				} else
					OnLogMessage(tr("Added Shortcut to: %1").arg(Key));
				QDir().mkpath(Folder);
				QString StartExe = theAPI->GetSbiePath() + "\\SandMan.exe";
				CSbieUtils::CreateShortcut(StartExe, Location + Link.Name,
						Link.Name, pBoxEx->GetName(), Link.Target, Link.Icon.isEmpty() ? Link.Target : Link.Icon, Link.IconIndex);
			}
		}
	}

	CleanUpStartMenu(BoxLinks);
}

#endif

void CSandMan::OnStartMenuChanged()
{
	if (!m_StartMenuUpdatePending)
	{
		m_StartMenuUpdatePending = true;
		QTimer::singleShot(1000, this, SLOT(SyncStartMenu()));
	}
}

void CSandMan::OnBoxOpened(const CSandBoxPtr& pBox)
{
	CSupportDialog::CheckSupport(true);
}

void CSandMan::OnBoxClosed(const CSandBoxPtr& pBox)
{
#ifdef SANDBOXIE_DESKTOP
	// tear down seamless proxying when the box's last process exits
	{
		extern void StopSeamlessDesktop(const QString& BoxName);
		StopSeamlessDesktop(pBox->GetName());
	}
#endif

#ifdef _WIN32
	if (!m_BoxDesktop.isEmpty() && m_BoxDesktop.compare(pBox->GetName(), Qt::CaseInsensitive) == 0)
	{
		if (!theAPI->IsCurrentDesktopActive())
			OnExit();
		return;
	}
#endif

#ifdef SBIE_HAS_DIAG_EVENTS
	EvalDiagEvents(pBox);
#endif

#ifdef _WIN32
	foreach(const QString & Value, pBox->GetTextList("OnBoxTerminate", true, false, true)) {
		QString Value2 = pBox->Expand(Value);
		CSbieProgressPtr pProgress = CSbieUtils::RunCommand(Value2, true);
		if (!pProgress.isNull()) {
			AddAsyncOp(pProgress, true, tr("Executing OnBoxTerminate: %1").arg(Value2));
		}
	}
#elif defined(PRODUCT_WINEBOXIE)
	foreach(const QString & Value, pBox->GetTextList("OnBoxTerminate", true, false, true)) {
		QString Value2 = pBox->Expand(Value);
		CSbieProgressPtr pProgress = theAPI->RunCommand(Value2, true);
		if (!pProgress.isNull()) {
			AddAsyncOp(pProgress, true, tr("Executing OnBoxTerminate: %1").arg(Value2));
		}
	}
#endif

	QString tempValPrefix = "Temp_";
	QString tempValLocalPrefix = "Local_Temp_";
	QStringList to_delete;
#ifdef _WIN32
	QStringList list = pBox->GetTextList("Template", false);
#else
	QStringList list = pBox->GetTextList("Template", false);
#endif
	foreach(const QString& Value, list) {
		if (tempValPrefix.compare(Value.left(5)) == 0)
			to_delete.append(Value);
		else if (tempValLocalPrefix.compare(Value.left(11)) == 0)
			to_delete.append(Value);
	}
	if (!to_delete.isEmpty()) {
		foreach(const QString& Value, to_delete) {
			if (tempValLocalPrefix.compare(Value.left(11)) == 0)
				theAPI->SbieIniSet("Template_" + tempValLocalPrefix, "*", "", CSbieIni::eIniUpdate);
			list.removeAt(list.indexOf(Value));
		}
		pBox->UpdateTextList("Template", list, false);
	}

	if (!pBox->GetBool("NeverDelete", false))
	{
		if (pBox->GetBool("AutoDelete", false))
		{
			bool DeleteSnapshots = false;
			// if this box auto deletes first show the recovry dialog with the option to abort deletion
			if (!theGUI->OpenRecovery(pBox, DeleteSnapshots, true)) // unless no files are found than continue silently
				return;

			if (theConf->GetBool("Options/AutoBoxOpsNotify", false))
				OnLogMessage(tr("Auto deleting content of %1").arg(GetBoxDisplayName(pBox)), true);

			SB_STATUS Status = DeleteBoxContent(pBox, eAuto, DeleteSnapshots);
			if (Status.IsError()) // said, not swallowed: the user was told the content goes
				OnLogMessage(tr("The content of %1 could not be deleted: %2").arg(GetBoxDisplayName(pBox), FormatError(Status)), true);
		}
	}
}

void CSandMan::OnBoxCleaned(CSandBoxPlus* pBoxEx)
{
	if (pBoxEx->GetBool("AutoRemove", false))
	{
		if (theConf->GetBool("Options/AutoBoxOpsNotify", false))
			OnLogMessage(tr("Auto removing sandbox %1").arg(pBoxEx->GetDisplayName()), true);

		pBoxEx->RemoveBox();
		return;
	}
}

void CSandMan::OnStatusChanged()
{
#ifdef INSIDER_BUILD
	QString appTitle = tr("Sandboxie-Plus Insider [%1]").arg(QString(__DATE__));
#else
	QString appTitle = tr("Sandboxie-Plus v%1").arg(GetVersion());
#endif

	bool bConnected = theAPI->IsConnected();
	if (m_pConnect) m_pConnect->setEnabled(!bConnected);
	if (m_pDisconnect) m_pDisconnect->setEnabled(bConnected);

	if (bConnected)
	{
		bool bPortable = IsFullyPortable();

		QString SbiePath = theAPI->GetSbiePath();
		OnLogMessage(tr("%1 Directory: %2").arg(bPortable ? tr("Application") : tr("Installation")).arg(SbiePath));
		OnLogMessage(tr("Sandboxie-Plus Version: %1 (%2)").arg(GetVersion()).arg(theAPI->GetVersion()));
		OnLogMessage(tr("Current Config: %1").arg(theAPI->GetIniPath()));
#ifdef _WIN32
		OnLogMessage(tr("Data Directory: %1").arg(QString(theConf->GetConfigDir()).replace("/","\\")));
#elif defined(PRODUCT_WINEBOXIE)
		OnLogMessage(tr("Data Directory: %1").arg(theConf->GetConfigDir()));
		SyncWineMenuBuilder();
#endif

		//statusBar()->showMessage(tr("Driver version: %1").arg(theAPI->GetVersion()));

		//appTitle.append(tr("   -   Driver: v%1").arg(theAPI->GetVersion()));
		if (bPortable)
		{
			//appTitle.append(tr("   -   Portable"));

			QString BoxPath = QDir::cleanPath(QApplication::applicationDirPath() + "/../Sandbox").replace("/", "\\");

			int PortableRootDir = theConf->GetInt("Options/PortableRootDir", 2);
			if (PortableRootDir == 2)
			{
				QString NtBoxRoot = theAPI->GetGlobalSettings()->GetText("FileRootPath", theAPI->GetStdBoxLocations().first(), false, false).replace("GlobalSettings", "[BoxName]");
				QString DosBoxPath = theAPI->Nt2DosPath(NtBoxRoot);

				if (DosBoxPath != BoxPath + "\\%SANDBOX%")
				{
					bool State = false;
					PortableRootDir = CCheckableMessageBox::question(this, "Sandboxie-Plus",
						tr("Sandboxie-Plus was started in portable mode, do you want to put the Sandbox folder into its parent directory?\nYes will choose: %1\nNo will choose: %2")
						.arg(BoxPath + "\\[BoxName]")
						.arg(DosBoxPath)
						, tr("Don't show this message again."), &State, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::Yes, QMessageBox::Information) == QDialogButtonBox::Yes ? 1 : 0;

					if (State)
						theConf->SetValue("Options/PortableRootDir", PortableRootDir);
				}
			}

			if (PortableRootDir == 1)
				theAPI->GetGlobalSettings()->SetText("FileRootPath", BoxPath + "\\%SANDBOX%");
		}

		if (SbiePath.compare(QApplication::applicationDirPath().replace("/", "\\"), Qt::CaseInsensitive) == 0)
		{
			QString AgentCmd = theAPI->GetUserSettings()->GetText("SbieCtrl_AutoStartAgent");
			if (AgentCmd.isEmpty() || AgentCmd == "SandMan.exe")
				theAPI->GetUserSettings()->SetText("SbieCtrl_AutoStartAgent", "SandMan.exe -autorun");

			QString cmd = CSbieUtils::GetContextMenuStartCmd();
			if (!cmd.isEmpty() && !cmd.contains("SandMan.exe", Qt::CaseInsensitive))
				CSettingsWindow::AddContextMenu();
		}

		m_pBoxView->Clear();
		m_pBoxView->ReloadUserConfig();
		m_pPopUpWindow->ReloadHiddenMessages();

		theAPI->WatchIni(true, theConf->GetBool("Options/WatchIni", true));

		SB_STATUS Status = ReloadCert();
		if (Status)
			CSettingsWindow::LoadCertificate();
		else if(Status.GetStatus() != 0xc0000225 /*STATUS_NOT_FOUND*/)
			SetCertificate(""); // always delete invalid certificates
		// The label asking for support is for those without a certificate.
		// Where the certificate is only found on connecting (beside the
		// configuration, not beside the program) it was made before that.
		UpdateLabel();

		uchar UsageFlags = 0;
		if (theAPI->GetSecureParam("UsageFlags", &UsageFlags, sizeof(UsageFlags))) {
			if (!CERT_IS_TYPE(g_CertInfo, eCertBusiness)) {
				if ((UsageFlags & (2 | 1)) != 0) {
					if(g_CertInfo.active)
						appTitle.append(tr(" for Personal use"));
					else
						appTitle.append(tr("   -   for Non-Commercial use ONLY"));
				}
			}
		}
		else { // migrate value form ini to registry // todo remove in later builds
			int BusinessUse = theConf->GetInt("Options/BusinessUse", 2);
			if (BusinessUse == 1) {
				UsageFlags = 1;
				theAPI->SetSecureParam("UsageFlags", &UsageFlags, sizeof(UsageFlags));
			}
		}

		g_FeatureFlags = theAPI->GetFeatureFlags();

		Status = theAPI->ReloadBoxes(true);
		if (Status) {

			// A shadow is discarded by its owner being destroyed, so a crash - or a
			// client that went away without a tidy exit - leaves the section behind.
			// Swept once per connection, before anything can legitimately own one;
			// this covers the troubleshooting wizard too, which leaks them the same
			// way.
			//
			// Placed between the reload and the box list below, and both halves of
			// that matter. After ReloadBoxes, because the sweep walks GetAllBoxes()
			// and earlier in this same function that list is still empty for this
			// connection - a sweep up there finds nothing and reports success, which
			// is how shadows came to survive restarts. Before AllBoxes is taken,
			// because the sweep removes sections, and a list captured first would
			// name boxes that no longer exist.
			UpdateMcpAction();

			if (!m_bSweptShadows) {
				m_bSweptShadows = true;
				const int Swept = McpOperate::SweepOrphanShadows();
				if (Swept)
					OnLogMessage(tr("Removed %1 leftover sandbox configuration copies from an "
						"interrupted troubleshooting session").arg(Swept));
			}

#ifdef PRODUCT_WINEBOXIE
			EnsureDefaultPrefixBox();
#endif
			auto AllBoxes = theAPI->GetAllBoxes();

			m_pBoxView->ClearUserUIConfig(AllBoxes, true);

			foreach(const QString & Key, theConf->ListKeys("SizeCache")) {
				if (!AllBoxes.contains(Key.toLower()) || !theConf->GetBool("Options/WatchBoxSize", false))
					theConf->DelValue("SizeCache/" + Key);
			}

#ifdef _WIN32
			QString DefaultBox = theAPI->GetGlobalSettings()->GetText("DefaultBox", "DefaultBox");
			if (!AllBoxes.contains(DefaultBox.toLower())) {
				OnLogMessage(tr("Default sandbox not found; creating: %1").arg(DefaultBox));
				theAPI->CreateBox(DefaultBox);
			}
#endif

			UpdateForceUSB();

			if (theConf->GetBool("Options/CleanUpOnStart", false)) {

				//
				// clean up Auto Delete boxes after reboot
				//

				theAPI->UpdateProcesses(0, ShowAllSessions());

				foreach(const CSandBoxPtr & pBox, AllBoxes) {
					if (pBox->GetActiveProcessCount() == 0)
						OnBoxClosed(pBox);
				}
			}
		}

#ifdef _WIN32
		int DynData = theAPI->IsDyndataActive();
		if (DynData != 1 && COnlineUpdater::VersionToInt(theAPI->GetVersion()) >= COnlineUpdater::VersionToInt("5.68.0"))
		{
			RTL_OSVERSIONINFOEXW versionInfo;
			memset(&versionInfo, 0, sizeof(RTL_OSVERSIONINFOEXW));
			versionInfo.dwOSVersionInfoSize = sizeof(RTL_OSVERSIONINFOEXW);
			NTSTATUS(WINAPI *RtlGetVersion)(PRTL_OSVERSIONINFOEXW);
			*(void**)&RtlGetVersion = GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion");
			if (RtlGetVersion != NULL)
				RtlGetVersion(&versionInfo);
			else
				GetVersionExW((LPOSVERSIONINFOW)&versionInfo); // since windows 10 this one is lying
			RtlGetVersion(&versionInfo);

			if (DynData == 0)
			{
				QString Message = tr("Your Windows build %1 exceeds the current support capabilities of your Sandboxie version, "
					"resulting in the disabling of token-based security isolation. Consequently, all applications will operate in application compartment mode without secure isolation.\n"
					"Please check if there is an update for sandboxie.").arg(versionInfo.dwBuildNumber);
				OnLogMessage(Message, true);

				int IgnoreUnkBuild = theConf->GetInt("Options/IgnoreUnkBuild", 0);
				if (IgnoreUnkBuild != versionInfo.dwBuildNumber)
				{
					bool Ignore = false;
					CCheckableMessageBox::question(this, "Sandboxie-Plus", Message, tr("Don't show this message again for the current build."), &Ignore, QDialogButtonBox::Ok, QDialogButtonBox::Ok, QMessageBox::Critical);
					if (Ignore)
						theConf->SetValue("Options/IgnoreUnkBuild", (int)versionInfo.dwBuildNumber);
				}
			}
			else if (DynData == -1)
			{
				OnLogMessage(tr("Your Windows build %1 exceeds the current known support capabilities of your Sandboxie version, "
					"Sandboxie will attempt to use the last-known offsets which may cause system instability.").arg(versionInfo.dwBuildNumber), true);
			}
		}
#endif

		if (isVisible())
			CheckSupport();
		if (m_bQuitRequested)
			return;

#ifdef PRODUCT_WINEBOXIE
		extern void TidyOpenBoxBorders();
		TidyOpenBoxBorders(); // once: see there
#endif

		int WizardLevel = abs(theConf->GetInt("Options/WizardLevel", 0));
#ifdef _WIN32
		int WizardNeeded = !g_CertInfo.active ? SETUP_LVL_3 : (theConf->GetInt("Options/CheckForUpdates", 2) != 1 ? SETUP_LVL_2 : SETUP_LVL_1);
#else
		int WizardNeeded = SETUP_LVL_1; // its pages for the certificate and the updater are Windows' only: it is not shown again for them
#endif
		if (WizardLevel < WizardNeeded) {
			if (!CSetupWizard::ShowWizard(WizardLevel)) { // if user canceled, mark that and do not show again, until there is something new
				if(QMessageBox::question(NULL, "Sandboxie-Plus", tr("Do you want the setup wizard to be omitted?"), QMessageBox::Yes, QMessageBox::No | QMessageBox::Default) == QMessageBox::Yes)
					theConf->SetValue("Options/WizardLevel", -SETUP_LVL_CURRENT);
			}
		}

		if (theConf->GetInt("Options/ScanWindowsUpdates", 1) == 2)
		{
			auto Ret = QMessageBox::question(NULL, "Sandboxie-Plus", tr("Sandman did not finish enumerating installed windows updates last time, it probably hangs.\n"
				"Do you want to disable Windows Updates scanning from the software compatibility detection?"), QMessageBox::Yes, QMessageBox::No | QMessageBox::Default);
			theConf->SetValue("Options/ScanWindowsUpdates", Ret == QMessageBox::Yes ? 0 : 1);
		}

		if (theConf->GetBool("Options/AutoRunSoftCompat", true) && g_PendingMessage.isEmpty())
			CheckCompat(this, "OpenCompat");
	}
	else
	{
		appTitle.append(tr("   -   NOT connected"));

		m_pBoxView->Clear();

		theAPI->WatchIni(false);

		theAPI->StopMonitor();
	}

	this->setWindowTitle(appTitle);

	UpdateState();
}

void CSandMan::CheckCompat(QObject* receiver, const char* member)
{
#ifdef _WIN32
	++m_CompatChecks;
	emit CompatCheckChanged();

	QElapsedTimer* timer = new QElapsedTimer();
	timer->start();

	if (theConf->GetBool("Options/SmartAppCompatibility", true)) {
		QString Script = theGUI->GetScripts()->GetScript("AppCompatibility");
		if (!Script.isEmpty()) {
			CBoxEngine* pEngine = new CBoxEngine(this);
			QPointer<QObject> pObj = receiver; // QPointer tracks lifetime of receiver
			connect(pEngine, &CBoxEngine::finished, this, [pEngine, this, timer, pObj, member]() {

				m_SbieTemplates->SetCheckResult(pEngine->GetResult().toStringList());

				qDebug() << "Compatibility Check took" << timer->elapsed() << "ms";
				delete timer;
				pEngine->deleteLater(); // script done
				--m_CompatChecks;
				emit CompatCheckChanged();

				if (pObj) QMetaObject::invokeMethod(pObj, member);
			});
			pEngine->RunScript(Script, "AppCompatibility.js"); // note: script runs asynchronously
			return;
		}
	}

	m_SbieTemplates->RunCheck();

	qDebug() << "Template Check took" << timer->elapsed() << "ms";
	delete timer;
	--m_CompatChecks;
	emit CompatCheckChanged();

	if (receiver) QMetaObject::invokeMethod(receiver, member);
#endif
}

void CSandMan::OpenCompat()
{
#ifdef _WIN32
	if (m_SbieTemplates->GetCheckState())
		OpenSettings("AppCompat");
#endif
}

void CSandMan::OpenSettings(const QString& Tab)
{
	CSettingsWindow* pSettingsWindow = new CSettingsWindow(this);
	connect(pSettingsWindow, SIGNAL(OptionsChanged(bool)), this, SLOT(UpdateSettings(bool)));
	if (!Tab.isEmpty())
		pSettingsWindow->showTab(Tab);
	else
		CSandMan::SafeShow(pSettingsWindow);
}

void CSandMan::UpdateState()
{
	bool isConnected = theAPI->IsConnected();

	//m_pSupport->setVisible(g_Certificate.isEmpty());

	m_pTrayIcon->setIcon(GetTrayIcon(isConnected));
	m_pTrayIcon->setToolTip(GetTrayText(isConnected));
	m_bIconEmpty = true;
	m_iIconDisabled = -1;
	m_bIconBusy = false;
	m_bIconSun = false;
	m_iDeletingContent = 0;

	m_pRunBoxed->setEnabled(isConnected);
	m_pNewBox->setEnabled(isConnected);
	m_pNewGroup->setEnabled(isConnected);
	m_pImportBoxes->setEnabled(isConnected);
#ifdef PRODUCT_WINEBOXIE
	m_pImportPrefixes->setEnabled(isConnected);
	if (m_pInstallProgram) m_pInstallProgram->setEnabled(isConnected);
#endif
	m_pExportBoxes->setEnabled(isConnected);
	m_pPauseAll->setEnabled(isConnected);
	m_pEmptyAll->setEnabled(isConnected);
	m_pLockAll->setEnabled(isConnected);
	m_pDisableForce->setEnabled(isConnected);
	m_pDisableForce2->setEnabled(isConnected);

	m_pEditIni->setEnabled(isConnected);
	if(m_pEditIni2) m_pEditIni2->setEnabled(isConnected);
	m_pReloadIni->setEnabled(isConnected);
	if(m_pEnableMonitoring) m_pEnableMonitoring->setEnabled(isConnected);

	if (m_pNewBoxButton) m_pNewBoxButton->setEnabled(isConnected);
	if (m_pEditIniButton) m_pEditIniButton->setEnabled(isConnected);
	//if (m_pCleanUpButton) m_pCleanUpButton->setEnabled(isConnected);
}

void CSandMan::OnMenuHover(QAction* action)
{
	//if (!m_pMenuBar->actions().contains(action))
	//	return; // ignore sub menus


	if (m_pMenuBar->actions().at(0) == action && m_pMaintenance)
	{
		m_pMaintenanceItems->setEnabled(!theAPI->IsConnected());

		bool DrvInstalled = CSbieUtils::IsInstalled(CSbieUtils::eDriver);
		bool DrvLoaded = CSbieUtils::IsRunning(CSbieUtils::eDriver);
		m_pInstallDrv->setEnabled(!DrvInstalled);
		m_pStartDrv->setEnabled(!DrvLoaded);
		m_pStopDrv->setEnabled(DrvLoaded);
		m_pUninstallDrv->setEnabled(DrvInstalled);

		bool SvcInstalled = CSbieUtils::IsInstalled(CSbieUtils::eService);
		bool SvcStarted = CSbieUtils::IsRunning(CSbieUtils::eService);
		m_pInstallSvc->setEnabled(!SvcInstalled);
		m_pStartSvc->setEnabled(!SvcStarted && DrvInstalled);
		m_pStopSvc->setEnabled(SvcStarted);
		m_pUninstallSvc->setEnabled(SvcInstalled);
#ifdef PRODUCT_WINEBOXIE
		{
			extern bool IsDaemonRunning();
			bool bRunning = IsDaemonRunning();
			m_pStartSvc->setEnabled(!bRunning);
			m_pStopSvc->setEnabled(bRunning);
		}
#endif

		//m_pMenuStopAll - always enabled
	}

	if (m_pMenuBar->actions().at(2) == action && m_pSandbox)
		CreateBoxMenu(m_pSandbox);
}

void CSandMan::CheckSupport()
{
	if (CSupportDialog::CheckSupport())
		return;

	static bool ReminderShown = false;
	if (!ReminderShown && (g_CertInfo.expired || (g_CertInfo.expirers_in_sec > 0 && g_CertInfo.expirers_in_sec < (60 * 60 * 24 * 30))) && !theConf->GetBool("Options/NoSupportCheck", false))
	{
		ReminderShown = true;
		OpenSettings("Support");
	}
	else if (CSettingsWindow::CertRefreshRequired())
	{
		if (!g_CertInfo.active)
			OpenSettings("Support");
		else if (CSettingsWindow::CertRefreshRequired())
			CSettingsWindow::TryRefreshCert(this, this, SLOT(OnCertData(const QByteArray&, const QVariantMap&)));
	}
}

void CSandMan::OnCertData(const QByteArray& Certificate, const QVariantMap& Params)
{
	if (Certificate.isEmpty())
	{
		/*QString Error = Params["error"].toString();
		qDebug() << Error;
		QString Message = tr("Error retrieving certificate: %1").arg(Error.isEmpty() ? tr("Unknown Error (probably a network issue)") : Error);
		CSandMan::ShowMessageBox(this, QMessageBox::Critical, Message);*/
		return;
	}

	SetCertificate(Certificate);
	ReloadCert(this);
}

#define HK_PANIC	1
#define HK_TOP		2
#define HK_FORCE	3
#define HK_SUSPEND	4

void CSandMan::SetupHotKeys()
{
	QString HotKey;
	try
	{
		m_pHotkeyManager->unregisterAllHotkeys();

		HotKey = "PanicKey";
		if (theConf->GetBool("Options/EnablePanicKey", false))
			m_pHotkeyManager->registerHotkey(theConf->GetString("Options/PanicKeySequence", "Shift+Pause"), HK_PANIC);

		HotKey = "TopMostKey";
		if (theConf->GetBool("Options/EnableTopMostKey", false))
			m_pHotkeyManager->registerHotkey(theConf->GetString("Options/TopMostKeySequence", "Alt+Pause"), HK_TOP);

		HotKey = "PauseForceKey";
		if (theConf->GetBool("Options/EnablePauseForceKey", false))
			m_pHotkeyManager->registerHotkey(theConf->GetString("Options/PauseForceKeySequence", "Ctrl+Alt+F"), HK_FORCE);

		HotKey = "SuspendKey";
		if (theConf->GetBool("Options/EnableSuspendKey", false))
			m_pHotkeyManager->registerHotkey(theConf->GetString("Options/SuspendKeySequence", "Shift+Alt+Pause"), HK_SUSPEND);
	}
	catch (UException& err) 
	{
		QMessageBox::critical(this, "Sandboxie-Plus", tr("Failed to configure hotkey %1, error: %2").arg(HotKey).arg(err.what()));
	}
}

void CSandMan::OnHotKey(size_t id)
{
	switch (id)
	{
	case HK_PANIC:
	{
		// terminate with no exceptions when clicked 3 times
		static quint64 LastClickTick = 0;
		static int LastClickCount = 0;
		if (GetCurTick() - LastClickTick > 1000)
			LastClickCount = 0;
		LastClickCount++;
		if(LastClickCount != 2) // skip second click as it may take more than a second
			theAPI->TerminateAll(LastClickCount >= 3);
		LastClickTick = GetCurTick();
		break;
	}

	case HK_SUSPEND:
	{
		for (auto pBox: theAPI->GetAllBoxes()) {
			pBox->SetSuspendedAll(true);
			for (auto pProcess : pBox->GetProcessList())
				pProcess->TestSuspended();
		}
		break;
	}

	case HK_TOP:
		if (this->isActiveWindow() && m_bOnTop)
			m_bOnTop = false;
		else {
			m_bOnTop = true;
			QTimer::singleShot(100, [this]() {
				this->setWindowState((this->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
#ifdef _WIN32
				SetForegroundWindow(MainWndHandle);
#else
				theGUI->activateWindow();
				theGUI->raise();
#endif
			});
		}
		this->setWindowFlag(Qt::WindowStaysOnTopHint, m_bOnTop);
		SafeShow(this);
		break;

	case HK_FORCE:
	{
		bool Status = !theAPI->AreForceProcessDisabled();
		if (!theAPI->DisableForceProcess(Status).IsError()) {
			m_bForceProcessDisabledCached = Status;
			m_LastForceProcessDisabledMs = GetCurTick();
		}
		break;
	}
	}
}

CDocumentation* CSandMan::GetDocumentation(bool refresh)
{
	if (!m_Documentation)
		m_Documentation.reset(new CDocumentation());
	if (refresh) {
		const QString path = m_Documentation->GetPackPath();
		const QDateTime modified = m_Documentation->GetPackModified();
		m_Documentation->Open();
		if (path != m_Documentation->GetPackPath() || modified != m_Documentation->GetPackModified())
			emit DocumentationChanged(true);
	} else if (!m_Documentation->IsOpen())
		m_Documentation->Open();
	return m_Documentation.data();
}

//
// The MCP listener is off until a human turns it on, and goes away again when
// they turn it off - there is no "start with SandMan" default, by design.
//
bool CSandMan::StartMcpServer()
{
	if (IsMcpServerRunning())
		return true;

	if (!m_pMcpServerImpl) {
		m_pMcpServerImpl = new CMcpServer(this);
		connect(m_pMcpServerImpl, SIGNAL(LogMessage(int, const QString&)), this, SLOT(OnMcpLogMessage(int, const QString&)));
		CMcpSessionManager* pSessions = m_pMcpServerImpl->GetSessions();
		connect(pSessions, SIGNAL(PairingCodeMinted(const QString&, const QString&, const QString&, int)), this, SLOT(OnMcpPairingCode(const QString&, const QString&, const QString&, int)));
		connect(pSessions, SIGNAL(PairingSucceeded(const QString&)), this, SLOT(OnMcpPaired(const QString&)));
		connect(pSessions, SIGNAL(PairingFailed(const QString&, const QString&)), this, SLOT(OnMcpPairingFailed(const QString&, const QString&)));
		connect(pSessions, SIGNAL(SessionSuspended(const QString&)), this, SLOT(OnMcpSuspended(const QString&)));
		connect(pSessions, SIGNAL(SessionStarted(const QString&, const QString&)), this, SLOT(OnMcpSessionStarted(const QString&, const QString&)));
	}

	// The user's own switch, which is separate from arming: arming is "right
	// now", this is "at all". With it off the menu entry does nothing and a
	// doorbell from a client is dropped without troubling anybody.
	if (!theConf->GetBool("Options/McpEnabled", true)) {
		OnLogMessage(tr("The AI agent connection is turned off in the settings"));
		return false;
	}

	// The administrator's veto, and it lives in Sandboxie.ini rather than here
	// on purpose. Sandboxie-Plus.ini is the GUI's own per-user file and anything
	// running as the user can rewrite it; Sandboxie.ini is covered by the
	// service's configuration protection and EditAdminOnly. A switch that says
	// "this machine does not do this" has to be in the file that cannot be
	// flipped by whatever it is meant to restrain.
	if (theAPI && theAPI->IsConnected()
		&& !theAPI->GetGlobalSettings()->GetBool("AllowAiAgent", true)) {
		OnLogMessage(tr("The AI agent connection is disabled by AllowAiAgent=n in Sandboxie.ini"));
		return false;
	}

	// A pipe name by default. The name has to be stable because a client config
	// is written once and cannot learn a per-session one.
	//
	// Sandboxie.ini wins where it is set, for the same reason as above: an
	// administrator who pins the name should not be overridden by a per-user
	// file. The listener validates whatever comes out of this either way.
	QString Endpoint = theAPI && theAPI->IsConnected()
		? theAPI->GetGlobalSettings()->GetText("AiAgentEndpoint", QString()) : QString();
	if (Endpoint.isEmpty())
		Endpoint = theConf->GetString("Options/McpEndpoint", McpProtocol::kEndpointPrefix);
#ifdef PRODUCT_WINEBOXIE
	if (Endpoint == "SbieMcp" || Endpoint == "BoxMcp")	// the names it had before
		Endpoint = McpProtocol::kEndpointPrefix;
#endif
	if (!m_pMcpServerImpl->Start(Endpoint))
		return false;

	OnLogMessage(tr("An AI agent can now connect to Sandboxie on %1%2").arg(Endpoint).arg(CMcpServer::kEndpointPath), true);
	return true;
}

void CSandMan::StopMcpServer()
{
	if (!m_pMcpServerImpl)
		return;
	const bool bWas = m_pMcpServerImpl->IsListening();
	m_pMcpServerImpl->Stop();
	if (bWas)
		OnLogMessage(tr("The AI agent connection is closed"));

	// Here rather than only in the toggle handler, because the session window
	// now stops the server too - and a toolbar button still showing "on" over a
	// listener that is off is worse than no button at all.
	UpdateMcpAction();

	// The window belongs to the connection: with the connection closed, its
	// history, its pairing code and its pending write-up all describe something
	// that is over. Kept, they would greet the next agent with the last one's
	// session - and the questions it had already answered.
	//
	// Only if it exists; stopping a server that was never started must not
	// build a window to tell it so.
	if (bWas && m_pMcpWindow)
		m_pMcpWindow->ResetAll();
}

bool CSandMan::IsMcpServerRunning() const
{
	return m_pMcpServerImpl && m_pMcpServerImpl->IsListening();
}

//
// The toolbar button and the menu entry are the same QAction, so this is
// also what the button shows. Three states, not two: on, off, and "off and
// not yours to turn on" - which has to look different from merely off, or a
// user whose administrator disabled the feature just clicks a button that
// never does anything.
//
void CSandMan::UpdateMcpAction()
{
	if (!m_pMcpServer)
		return;

	const bool bRunning = IsMcpServerRunning();
	const bool bUserEnabled = theConf->GetBool("Options/McpEnabled", true);
	const bool bAdminAllows = !theAPI || !theAPI->IsConnected()
		|| theAPI->GetGlobalSettings()->GetBool("AllowAiAgent", true);

	m_pMcpServer->setChecked(bRunning);
	m_pMcpServer->setEnabled(bRunning || (bUserEnabled && bAdminAllows));

	if (!bAdminAllows)
		m_pMcpServer->setToolTip(tr("Turned off for this machine by AllowAiAgent=n in Sandboxie.ini."));
	else if (!bUserEnabled)
		m_pMcpServer->setToolTip(tr("Turned off in Settings, under General Config, AI Agent."));
	else if (bRunning)
		m_pMcpServer->setToolTip(tr("An AI agent can connect. Click to close the connection."));
	else
		m_pMcpServer->setToolTip(tr("Let a local AI agent inspect this Sandboxie installation. "
			"Off until you turn it on, and unreachable from inside a sandbox."));

	// Left enabled even when the connection is closed: the window holds what
	// the last agent did, and that is worth reading afterwards rather than
	// only while it is still connected.
	if (m_pMcpWindowAction)
		m_pMcpWindowAction->setEnabled(true);

	// The toolbar button's primary click, which is whichever of the two is
	// useful now: the session window while an agent can reach us, the setup
	// instructions while one cannot. Both stay in the menu either way.
	if (m_pMcpButton) {
		QAction* pFace = bRunning ? m_pMcpWindowAction : m_pMcpHelp;
		if (!pFace)
			pFace = m_pMcpServer;
		if (pFace && m_pMcpButton->defaultAction() != pFace)
			m_pMcpButton->setDefaultAction(pFace);
	}

	// This one fronts the toolbar button, so its state is the button's state.
	// Greyed only where an administrator has forbidden the feature, because
	// that is the case the user can do nothing about. When they have merely
	// turned it off themselves it stays available - the dialog is how someone
	// finds out what this is in the first place.
	if (m_pMcpHelp) {
		m_pMcpHelp->setEnabled(bAdminAllows);
		if (!bAdminAllows)
			m_pMcpHelp->setToolTip(tr("Turned off for this machine by AllowAiAgent=n in Sandboxie.ini."));
	}
}

void CSandMan::OnToggleMcpServer()
{
	if (IsMcpServerRunning())
		StopMcpServer();
	else if (!StartMcpServer())
		QMessageBox::warning(this, "Sandboxie-Plus", tr("The AI agent connection could not be opened. The message log has the reason."));

	UpdateMcpAction();
}

//
// Created on demand rather than at startup: most SandMan runs never connect an
// agent, and a window nobody asked for is a window nobody wants.
//
CMcpSessionWindow* CSandMan::GetMcpWindow()
{
	if (!m_pMcpWindow)
		m_pMcpWindow = new CMcpSessionWindow(this);
	return m_pMcpWindow;
}

void CSandMan::OnMcpShowWindow()
{
	GetMcpWindow()->Appear();
}

void CSandMan::OnMcpSessionStarted(const QString& ClientName, const QString& Identity)
{
	const QString Who = ClientName.isEmpty() ? tr("An unidentified program") : ClientName;

	CMcpSessionWindow* pWnd = GetMcpWindow();
	pWnd->RefreshConsentMode(true);
	// A new agent gets to ask about its own report, even if the last one was
	// turned down - a decline is final for that conversation, not for ever.
	pWnd->NoteSessionStarted();
	pWnd->SetStatus(tr("connected, waiting to be authorised"), Who);
	pWnd->AddEntry(CMcpSessionWindow::eInfo, tr("%1 connected").arg(Who), Identity);
	// Opened before the agent has asked for anything, so the first thing the user
	// sees is a window they can read at their own pace rather than a question
	// that arrived on its own.
	pWnd->Appear();
}

void CSandMan::OnMcpActivate(const QString& ClientName)
{
	if (IsMcpServerRunning())
		return;	// already armed - the bridge only has to retry

	// Turned off means not asked about. A prompt for a feature the user has
	// disabled is just a way of nagging them to re-enable it.
	if (!theConf->GetBool("Options/McpEnabled", true))
		return;

	if (m_bMcpPrompting)
		return;	// a prompt is already on screen

	if (m_McpPromptCooldown.isValid() && QDateTime::currentDateTime() < m_McpPromptCooldown) {
		OnLogMessage(tr("MCP: ignored a connection request from %1 (asked too recently)")
			.arg(ClientName.isEmpty() ? tr("an unidentified application") : ClientName));
		return;
	}

	const QString Who = ClientName.isEmpty() ? tr("An application") : ClientName;

	CMcpSessionWindow* pWnd = GetMcpWindow();
	pWnd->SetStatus(tr("asking to connect"), Who);
	pWnd->AddEntry(CMcpSessionWindow::eInfo, tr("%1 is asking to connect").arg(Who));

	m_bMcpPrompting = true;
	const bool bAccepted = pWnd->AskPrompt(
		tr("%1 is asking to connect an AI agent to Sandboxie-Plus.").arg(Who),
		tr("Allowing this lets the agent read Sandboxie's own documentation straight away.\n\n"
		   "To look at YOUR sandboxes - what exists, what is running, what was blocked - it "
		   "then has to ask you for a code, which this window will show you. To change "
		   "anything, start anything or stop anything, it has to ask you again, every time.\n\n"
		   "It is not reachable from inside a sandbox.\n\n"
		   "If you did not just ask an AI assistant to look at Sandboxie, refuse this."),
		tr("Allow the Connection"));
	m_bMcpPrompting = false;

	if (!bAccepted) {
		// A single No is usually a misclick or a change of mind, and making the
		// user wait a minute to correct it would be its own bug - so the next
		// attempt is allowed immediately. Only a run of refusals looks like a
		// client in a retry loop, and that is what the cooldown is for.
		const int kDeniesBeforeCooldown = 5;
		m_McpDenyStreak++;
		pWnd->AddEntry(CMcpSessionWindow::eRefused, tr("the connection was refused"));
		pWnd->SetStatus(tr("not connected"), Who);
		if (m_McpDenyStreak >= kDeniesBeforeCooldown) {
			m_McpPromptCooldown = QDateTime::currentDateTime().addSecs(60);
			OnLogMessage(tr("MCP: declined a connection request from %1 (%2 in a row - further requests ignored for a minute)")
				.arg(Who).arg(m_McpDenyStreak));
		}
		else
			OnLogMessage(tr("MCP: declined a connection request from %1").arg(Who));
		return;
	}

	m_McpDenyStreak = 0;
	m_McpPromptCooldown = QDateTime();
	pWnd->AddEntry(CMcpSessionWindow::eAllowed, tr("the connection was allowed"));
	if (!StartMcpServer())
		QMessageBox::warning(g_GUIParent, "Sandboxie-Plus",
			tr("The AI agent connection could not be opened. The message log has the reason."));
	UpdateMcpAction();
}

//
// The entry point for someone who has not done this before: what it is, how to
// point a client at it, and the switch to turn it on. The full
// connect-an-agent flow with per-client config writing comes later; what makes
// this usable now is the exact command line, because every stdio client takes
// one and getting the path right by hand is the only hard part.
//
void CSandMan::OnMcpHelp()
{
	CMcpConnectDialog Dialog(this);
	SafeExec(&Dialog);
}

//
// The code is shown in the session window rather than in a box of its own: the
// user has to read it to the agent, which means looking away and typing
// somewhere else, and a dialog that has to survive that is not a dialog.
//
void CSandMan::OnMcpPairingCode(const QString& ClientName, const QString& Identity, const QString& Code, int ValidSeconds)
{
	m_McpPendingIdentity = Identity;

	const QString Who = ClientName.isEmpty() ? tr("An AI agent") : ClientName;
	CMcpSessionWindow* pWnd = GetMcpWindow();
	pWnd->SetStatus(tr("waiting for the code below to be read to it"), Who);
	pWnd->AddEntry(CMcpSessionWindow::eInfo, tr("%1 asked to be authorised").arg(Who), Identity);
	// Never the code itself in the history or the log - it would outlive the
	// exchange it was meant to protect.
	pWnd->ShowCode(Code, ValidSeconds, Identity);

	OnLogMessage(tr("MCP: %1 is asking to connect; a pairing code is displayed").arg(Who));
}

void CSandMan::OnMcpPaired(const QString& ClientName)
{
	const QString Who = ClientName.isEmpty() ? tr("an AI agent") : ClientName;
	CMcpSessionWindow* pWnd = GetMcpWindow();

	// Read the checkbox before the code area that holds it is cleared.
	if (pWnd->IsRememberChecked() && !m_McpPendingIdentity.isEmpty()) {
		CMcpClients::Remember(m_McpPendingIdentity);
		pWnd->AddEntry(CMcpSessionWindow::eWarning,
			tr("this program will be authorised without asking from now on"), m_McpPendingIdentity);
		OnLogMessage(tr("MCP: %1 will be authorised without asking from now on").arg(m_McpPendingIdentity));
	}
	m_McpPendingIdentity.clear();

	pWnd->ClearCode();
	pWnd->NoteAuthorised();
	pWnd->SetStatus(tr("authorised - it can read freely, and must ask for anything else"), Who);
	pWnd->AddEntry(CMcpSessionWindow::eAllowed, tr("%1 is now authorised").arg(Who));
	OnLogMessage(tr("MCP: %1 is now authorised").arg(Who), true);
}

void CSandMan::OnMcpPairingFailed(const QString& ClientName, const QString& Reason)
{
	const QString Who = ClientName.isEmpty() ? tr("an AI agent") : ClientName;
	GetMcpWindow()->AddEntry(CMcpSessionWindow::eWarning,
		tr("%1 failed to authorise (%2)").arg(Who).arg(Reason));
	OnLogMessage(tr("MCP: %1 failed to authorise (%2)").arg(Who).arg(Reason));
}

void CSandMan::OnMcpSuspended(const QString& ClientName)
{
	const QString Who = ClientName.isEmpty() ? tr("an AI agent") : ClientName;
	CMcpSessionWindow* pWnd = GetMcpWindow();
	pWnd->SetStatus(tr("suspended after an hour idle - it must be authorised again"), Who);
	pWnd->AddEntry(CMcpSessionWindow::eInfo, tr("the session for %1 was suspended after an hour idle").arg(Who));
	OnLogMessage(tr("MCP: the session for %1 was suspended after an hour idle; it can be resumed by authorising again").arg(Who));
}

void CSandMan::OnMcpLogMessage(int Level, const QString& Message)
{
	// Debug chatter stays out of the user-facing log unless they asked for it.
	if (Level >= CHttpServer::eLogDebug && !theConf->GetBool("Options/McpVerbose", false))
		return;
	OnLogMessage(tr("MCP: %1").arg(Message));
}

void CSandMan::OnLogMessage(const QString& Message, bool bNotify)
{
	AddLogMessage(Message);

	if (bNotify) {
		statusBar()->showMessage(Message);
		m_pTrayIcon->showMessage(Brand().Name, Message);
	}
}

void CSandMan::AddLogMessage(const QString& Message)
{
	// Recorded before the early return and before the view is consulted: a
	// notice raised while the log tab does not exist yet still happened, and it
	// used to be lost.
	AppendMessageLog(SSbieMsg{ QDateTime::currentDateTime(), 0, QStringList() << Message,
		QString(), QString(), SSbieMsg::eNotice });
}

void CSandMan::AppendMessageLog(const SSbieMsg& Msg)
{
	m_MessageLog.append(Msg);
	QueueMessage(Msg);
	// Oldest first. The recent past is what a diagnosis needs, and an unbounded
	// list is a slow leak.
	if (m_MessageLog.count() > m_MessageLogLimit)
		m_MessageLog.remove(0, m_MessageLog.count() - m_MessageLogLimit);
}

void CSandMan::QueueMessage(const SSbieMsg& msg)
{
	if (!m_pMessageLog || msg.Kind == SSbieMsg::eDiagnostic)
		return;

	const QString Link = msg.MsgCode ? MakeSbieMsgLink(msg.MsgCode, msg.MsgData, msg.ProcessName) : QString();
	const QString Message = msg.Kind == SSbieMsg::eNotice ? msg.MsgData.value(0)
		: FormatSbieMessage(msg.MsgCode, msg.MsgData, msg.ProcessName);
	if (!m_PendingMessageLog.isEmpty() && m_PendingMessageLog.last().Message == Message
		&& m_PendingMessageLog.last().Context.SameContext(msg)) {
		m_PendingMessageLog.last().Count++;
		return;
	}

	SPendingMessageLogEntry Entry;
	Entry.Context = msg;
	Entry.Message = Message;
	Entry.Link = Link;
	Entry.Count = 1;
	m_PendingMessageLog.append(Entry);
	ScheduleMessageLogFlush();
}

void CSandMan::ScheduleMessageLogFlush()
{
	if (m_MessageLogFlushPending)
		return;

	m_MessageLogFlushPending = true;
	QTimer::singleShot(10, this, SLOT(OnFlushMessageLog()));
}

void CSandMan::OnFlushMessageLog()
{
	m_MessageLogFlushPending = false;

	if (m_FlushingMessageLog)
		return;

	if (m_PendingMessageLog.isEmpty())
		return;

	if (!m_pMessageLog) {
		m_PendingMessageLog.clear();
		m_MessageLogPlainItemModeUntil = 0;
		return;
	}

	m_FlushingMessageLog = true;

	QTreeWidget* pTree = m_pMessageLog->GetTree();
	const bool UpdatesEnabled = pTree->updatesEnabled();
	const bool ScrollToBottom = m_pMessageAutoScroll->ShouldFollow();
	pTree->setUpdatesEnabled(false);

	const qint64 MaxFlushTimeNs = 8 * 1000 * 1000;
	const int MinMessagesPerFlush = 25;
	const int MaxMessagesPerFlush = 500;
	QElapsedTimer FlushTimer;
	FlushTimer.start();

	int ProcessedCount = 0;
	while (!m_PendingMessageLog.isEmpty())
	{
		SPendingMessageLogEntry Entry = m_PendingMessageLog.takeFirst();
		AddLogMessageNow(Entry.Context, Entry.Message, Entry.Link, Entry.Count);
		ProcessedCount++;

		if (ProcessedCount >= MaxMessagesPerFlush)
			break;
		if (ProcessedCount >= MinMessagesPerFlush && FlushTimer.nsecsElapsed() >= MaxFlushTimeNs)
			break;
	}

	// keep the view bounded like m_MessageLog, every entry may carry a rich text QLabel
	// (with its own QTextDocument), an unbounded view eventually runs out of memory
	int Excess = pTree->topLevelItemCount() - m_MessageLogLimit;
	while (Excess-- > 0)
		delete pTree->takeTopLevelItem(0);

	pTree->setUpdatesEnabled(UpdatesEnabled);
	m_pMessageAutoScroll->Follow(ScrollToBottom);

	m_FlushingMessageLog = false;

	if (!m_PendingMessageLog.isEmpty())
		ScheduleMessageLogFlush();
}

void CSandMan::AddLogMessageNow(const SSbieMsg& msg, const QString& Message, const QString& Link, int Count)
{
	QString TextMessage = Message;
	if (msg.Kind == SSbieMsg::eNotice) {
		static const QRegularExpression tags("<[^>]*>");
		TextMessage.remove(tags);
	}

#ifndef _DEBUG
	const int PlainItemBacklogThreshold = 25;
	const qint64 PlainItemModeMs = 2000;
	const qint64 NowMs = QDateTime::currentMSecsSinceEpoch();
	if (m_PendingMessageLog.count() + 1 >= PlainItemBacklogThreshold)
		m_MessageLogPlainItemModeUntil = NowMs + PlainItemModeMs;

	const bool UsePlainItem = NowMs < m_MessageLogPlainItemModeUntil;
#endif

	int last = m_pMessageLog->GetTree()->topLevelItemCount();
	if (last > 0) {
		QTreeWidgetItem* pItem = m_pMessageLog->GetTree()->topLevelItem(last-1);
		if (pItem->data(1, Qt::UserRole).toString() == Message
			&& pItem->data(1, MessageContextRole).value<SSbieMsg>().SameContext(msg)) {
			int TotalCount = pItem->data(0, Qt::UserRole).toInt();
			if (TotalCount == 0)
				TotalCount = 1;
			TotalCount += Count;
			pItem->setData(0, Qt::UserRole, TotalCount);
			pItem->setText(1, TextMessage + tr(" (%1)").arg(TotalCount));
#ifndef _DEBUG
			QLabel* pLabel = qobject_cast<QLabel*>(m_pMessageLog->GetTree()->itemWidget(pItem, 1));
			if (pLabel)
				pLabel->setText(LinkedPreview(pItem->text(1), Link, msg.ProcessName));
#endif
			return;
		}
	}

	QString DisplayTextMessage = Count > 1 ? TextMessage + tr(" (%1)").arg(Count) : TextMessage;

	QTreeWidgetItem* pItem = new QTreeWidgetItem(); // Time|Message
	pItem->setText(0, msg.TimeStamp.toString("dd.MM.yyyy hh:mm:ss.zzz"));
	pItem->setData(1, Qt::UserRole, Message);
	pItem->setData(1, Qt::UserRole + 1, Link);
	pItem->setData(1, MessageContextRole, QVariant::fromValue(msg));
	if (Count > 1)
		pItem->setData(0, Qt::UserRole, Count);
	m_pMessageLog->GetTree()->addTopLevelItem(pItem);

#ifndef _DEBUG
	if (!UsePlainItem && !Link.isEmpty()) {
		auto pLabel = new CMessageLabel();
		pLabel->Index = m_pMessageLog->GetTree()->model()->index(last, 1);
		pLabel->setText(LinkedPreview(DisplayTextMessage, Link, msg.ProcessName));
		pLabel->setContentsMargins(3, 0, 0, 0);
		pLabel->setAutoFillBackground(true);
		connect(pLabel, &QLabel::linkActivated, this, [this, msg, Link](const QString&) {
			OpenMessageLink(QString(Link), SSbieMsg(msg));
		});
		m_pMessageLog->GetTree()->setItemWidget(pItem, 1, pLabel);
	}
#endif

	pItem->setText(1, DisplayTextMessage);
}

void CSandMan::SetupMessageActions()
{
	auto tree = m_pMessageLog->GetTree();
	auto menu = m_pMessageLog->GetMenu();
	auto before = menu->actions().first();
	auto fix = new QAction(GetIcon("FirstAid"), tr("Troubleshoot..."), tree);
	auto docs = new QAction(tr("Open Documentation"), tree);
	docs->setShortcut(QKeySequence(Qt::Key_F1));
	docs->setShortcutContext(Qt::WidgetWithChildrenShortcut);
	docs->setAutoRepeat(false);
	tree->addAction(docs);
	auto details = new QAction(tr("Message Details..."), tree);
	auto copy = new QAction(tr("Copy Full Message"), tree);
	menu->insertActions(before, { fix, docs, details, copy });
	menu->insertSeparator(before);
	menu->setToolTipsVisible(true);

	auto selected = [tree]() -> QTreeWidgetItem* {
		const auto items = tree->selectedItems();
		return items.size() == 1 ? items.first() : nullptr;
	};
	auto update = [tree, fix, docs, details, copy]() {
		const auto items = tree->selectedItems();
		auto item = items.size() == 1 ? items.first() : nullptr;
		details->setEnabled(item != nullptr);
		copy->setEnabled(item != nullptr);
		docs->setEnabled(item && !item->data(1, Qt::UserRole + 1).toString().isEmpty());
		fix->setEnabled(item && CanTroubleshoot(item->data(1, MessageContextRole).value<SSbieMsg>()));
		fix->setToolTip(items.isEmpty() ? tr("Select a message to troubleshoot.")
			: !item ? tr("Select a single message to troubleshoot.")
			: !fix->isEnabled() ? tr("No troubleshooting procedure is available for this message.")
			: tr("Troubleshoot the selected message."));
	};
	connect(tree, &QTreeWidget::itemSelectionChanged, tree, update);
	connect(menu, &QMenu::aboutToShow, tree, update);
	connect(GetScripts(), &CScriptManager::IssuesUpdated, tree, update);
	connect(fix, &QAction::triggered, tree, [this, selected]() {
		if (auto item = selected())
			TroubleshootMessage(item->data(1, MessageContextRole).value<SSbieMsg>());
	});
	connect(details, &QAction::triggered, tree, [this, selected]() {
		if (auto item = selected())
			ShowMessageDetails(item);
	});
	connect(docs, &QAction::triggered, tree, [this, selected]() {
		if (auto item = selected())
			OpenMessageLink(item->data(1, Qt::UserRole + 1).toString(), item->data(1, MessageContextRole).value<SSbieMsg>());
	});
	connect(copy, &QAction::triggered, tree, [selected]() {
		if (auto item = selected())
			QApplication::clipboard()->setText(item->text(1));
	});
	update();
}

void CSandMan::ShowMessageDetails(QTreeWidgetItem* item)
{
	// The bounded log can evict this row while the dialog is open.
	const auto msg = item->data(1, MessageContextRole).value<SSbieMsg>();
	const QString link = item->data(1, Qt::UserRole + 1).toString();
	const QString text = item->text(1);
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Message Details"));
	auto layout = new QVBoxLayout(&dialog);
	QStringList fields;
	fields << tr("Time: %1").arg(item->text(0));
	if (msg.MsgCode)
		fields << tr("Message: SBIE%1").arg(msg.MsgCode & 0xFFFF);
	if (!msg.BoxName.isEmpty())
		fields << tr("Sandbox: %1").arg(msg.BoxName);
	if (!msg.ProcessName.isEmpty())
		fields << tr("Process: %1").arg(msg.ProcessName);
	auto info = new QLabel();
	info->setTextFormat(Qt::PlainText);
	info->setText(fields.join("\n"));
	info->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(info);
	auto body = new QPlainTextEdit();
	body->setReadOnly(true);
	body->setPlainText(text);
	layout->addWidget(body);
	auto buttons = new QDialogButtonBox(QDialogButtonBox::Close);
	auto copy = buttons->addButton(tr("Copy"), QDialogButtonBox::ActionRole);
	connect(copy, &QPushButton::clicked, &dialog, [text]() { QApplication::clipboard()->setText(text); });
	auto docs = buttons->addButton(tr("Documentation"), QDialogButtonBox::ActionRole);
	docs->setEnabled(!link.isEmpty());
	auto fix = buttons->addButton(tr("Troubleshoot..."), QDialogButtonBox::ActionRole);
	fix->setIcon(GetIcon("FirstAid"));
	fix->setEnabled(CanTroubleshoot(msg));
	if (!fix->isEnabled())
		fix->setToolTip(tr("No troubleshooting procedure is available for this message."));
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(fix, &QPushButton::clicked, &dialog, &QDialog::accept);
	connect(docs, &QPushButton::clicked, &dialog, [&dialog]() { dialog.done(2); });
	layout->addWidget(buttons);
	dialog.resize(640, 360);
	const int result = dialog.exec();
	if (result == QDialog::Accepted)
		TroubleshootMessage(msg);
	else if (result == 2)
		OpenMessageLink(link, msg);
}

void CSandMan::TroubleshootMessage(const SSbieMsg& msg)
{
	if (CanTroubleshoot(msg))
		ShowMessageAssistant(msg.MsgCode, msg.MsgData, msg.ProcessName, msg.BoxName);
}

void CSandMan::OnMessageLogDblClick(QTreeWidgetItem* pItem, int Column)
{
	if (!pItem || Column != 1)
		return;

	QString Link = pItem->data(1, Qt::UserRole + 1).toString();
	if (!Link.isEmpty())
		OpenMessageLink(Link, pItem->data(1, MessageContextRole).value<SSbieMsg>());
	else
		ShowMessageDetails(pItem);
}

QString CSandMan::FormatSbieMessage(quint32 MsgCode, const QStringList& MsgData, QString ProcessName, QString* pLink)
{
	QString Message;
	const quint32 MessageId = MsgCode & 0xFFFF;

	auto ResolveBoxDisplayName = [this](const QString& BoxName, QString& DisplayName) {
		CSandBoxPtr pBox = theAPI->GetBoxByName(BoxName);
		if (!pBox)
			return false;

		DisplayName = GetBoxDisplayName(pBox);
		return true;
	};

	const QStringList NoSuffix = QStringList() << "";
	const QStringList ImageSuffix = QStringList() << "" << " *";
	const QStringList ServiceSuffix = QStringList() << " (NtLoadDriver)" << " (StartService)";

	auto FormatBracketedBox = [&](const QString& Value, const QStringList& AllowedSuffixes) {
		const int OpenBracket = Value.lastIndexOf(" [");
		if (OpenBracket <= 0)
			return Value;

		const int CloseBracket = Value.indexOf(']', OpenBracket + 2);
		if (CloseBracket < 0)
			return Value;

		const QString Suffix = Value.mid(CloseBracket + 1);
		if (!AllowedSuffixes.contains(Suffix))
			return Value;

		const QString BoxName = Value.mid(OpenBracket + 2, CloseBracket - OpenBracket - 2);
		QString DisplayName;
		if (!ResolveBoxDisplayName(BoxName, DisplayName))
			return Value;

		return Value.left(OpenBracket + 2) + DisplayName + Value.mid(CloseBracket);
	};

	auto FormatBracketedBoxWithValue = [&](const QString& Value) {
		const int OpenBracket = Value.lastIndexOf(" [");
		if (OpenBracket <= 0)
			return Value;

		const int ValueSeparator = Value.indexOf(" /", OpenBracket + 2);
		if (ValueSeparator <= OpenBracket + 2)
			return Value;

		const int CloseBracket = Value.indexOf(']', ValueSeparator + 2);
		if (CloseBracket < 0 || !Value.mid(CloseBracket + 1).isEmpty())
			return Value;

		const QString BoxName = Value.mid(OpenBracket + 2, ValueSeparator - OpenBracket - 2);
		QString DisplayName;
		if (!ResolveBoxDisplayName(BoxName, DisplayName))
			return Value;

		return Value.left(OpenBracket + 2) + DisplayName + Value.mid(ValueSeparator);
	};

	auto FormatLeadingBox = [&](const QString& Value, const QString& Separator) {
		const int SeparatorPos = Value.indexOf(Separator);
		if (SeparatorPos <= 0)
			return Value;

		const QString BoxName = Value.left(SeparatorPos);
		QString DisplayName;
		if (!ResolveBoxDisplayName(BoxName, DisplayName))
			return Value;

		return DisplayName + Value.mid(SeparatorPos);
	};

	if (MsgCode != 0) {
		Message = theAPI->GetSbieMsgStr(MsgCode, m_LanguageId);
		// Build only the URL here; wrap it once below, after argument substitution.
		// Early wrapping can consume URL escapes as placeholders; double wrapping breaks the tag.
		if (pLink)
			*pLink = MakeSbieMsgLink(MsgCode, MsgData, ProcessName);
	}
	else if(MsgData.size() > 0)
		Message = MsgData[0];

	for (int i = 1; i < MsgData.size(); i++) {
		QString Value = MsgData[i];
		if (i == 1) {
			// These messages embed BoxName in their first formatted argument.
			switch (MessageId) {
			case 1307:
			case 1308:
			case 1313:
				Value = FormatBracketedBox(Value, ImageSuffix);
				break;
			case 2102:
			case 2113:
			case 2114:
			case 2115:
				Value = FormatBracketedBoxWithValue(Value);
				break;
			case 2103:
				Value = FormatBracketedBox(Value, ServiceSuffix);
				break;
			case 2104:
			case 2219:
			case 2224:
				Value = FormatBracketedBox(Value, NoSuffix);
				break;
			case 2227:
				Value = FormatLeadingBox(Value, " (");
				break;
			case 2230:
				Value = FormatLeadingBox(Value, " [");
				break;
			default:
				break;
			}
		}
		if (Value == MsgData[i])
			Value = GetBoxDisplayName(Value);
		Message = Message.arg(Value);
	}

	if (MsgCode != 0 && pLink) {
		Message.insert(8, "</a>");
		Message.prepend("<a href=\"" + pLink->toHtmlEscaped() + "\">");
	}

	if (ProcessName != "System") // if it's not from the driver, add the pid
		Message.prepend(ProcessName + ": ");

	return Message;
}

QString CSandMan::MakeSbieMsgLink(quint32 MsgCode, const QStringList& MsgData, QString ProcessName)
{
	QUrl Url("https://sandboxie-plus.com/go.php");
	QUrlQuery Query;
	Query.addQueryItem("to", "sbie-sbie" + QString::number(MsgCode & 0xFFFF));
	for (int i = 1; i < MsgData.size(); i++)
		Query.addQueryItem("data" + QString::number(i), MsgData[i]);
	if(!ProcessName.isEmpty() && ProcessName.left(4) != "PID:")
		Query.addQueryItem("process", ProcessName);
	Url.setQuery(Query);
	return Url.toString();
}

void CSandMan::OnLogSbieMessage(quint32 MsgCode, const QStringList& MsgData, quint32 ProcessId)
{
	if ((MsgCode & 0xFFFF) == 2198) // file migration progress
	{
		if (!IsDisableMessages() && theConf->GetBool("Options/ShowMigrationProgress", true))
			m_pPopUpWindow->ShowProgress(MsgCode, MsgData, ProcessId);
		return;
	}

	if ((MsgCode & 0xFFFF) == 1411) // removed/missing template
	{
		if (MsgData.size() >= 3)
			m_MissingTemplates[MsgData[1]].insert(MsgData[2]);
	}

	if ((MsgCode & 0xFFFF) == 6004 || (MsgCode & 0xFFFF) == 6008 || (MsgCode & 0xFFFF) == 6009) // certificate error
	{
		QString Message;
		QString BoxDisplayName = GetBoxDisplayName(MsgData[1]);
		if ((MsgCode & 0xFFFF) == 6008)
		{
			Message = tr("The box %1 is configured to use features exclusively available to project supporters.").arg(BoxDisplayName);
			Message.append(tr("<br /><a href=\"https://sandboxie-plus.com/go.php?to=sbie-get-cert\">Become a project supporter</a>, and receive a <a href=\"https://sandboxie-plus.com/go.php?to=sbie-cert\">supporter certificate</a>"));
		}
		else if ((MsgCode & 0xFFFF) == 6009)
		{
			Message = tr("The box %1 is configured to use features which require an <b>advanced</b> supporter certificate.").arg(BoxDisplayName);
			if(g_CertInfo.active)
				Message.append(tr("<br /><a href=\"https://sandboxie-plus.com/go.php?to=sbie-upgrade-cert\">Upgrade your Certificate</a> to unlock advanced features."));
			else
				Message.append(tr("<br /><a href=\"https://sandboxie-plus.com/go.php?to=sbie-get-cert\">Become a project supporter</a>, and receive a <a href=\"https://sandboxie-plus.com/go.php?to=sbie-cert\">supporter certificate</a>"));
		}
		else
		{
			static quint64 iLastCertWarning = 0;
			if (iLastCertWarning + 60 < QDateTime::currentDateTime().toSecsSinceEpoch()) { // reset after 60 seconds
				iLastCertWarning = QDateTime::currentDateTime().toSecsSinceEpoch();

				if (!MsgData[2].isEmpty())
					Message = tr("The program %1 started in box %2 will be terminated in 5 minutes because the box was configured to use features exclusively available to project supporters.").arg(MsgData[2]).arg(BoxDisplayName);
				else
					Message = tr("The box %1 is configured to use features exclusively available to project supporters, these presets will be ignored.").arg(BoxDisplayName);
				Message.append(tr("<br /><a href=\"https://sandboxie-plus.com/go.php?to=sbie-get-cert\">Become a project supporter</a>, and receive a <a href=\"https://sandboxie-plus.com/go.php?to=sbie-cert\">supporter certificate</a>"));

				//bCertWarning = false;
			}
		}

		if (!Message.isEmpty())
		{
			ShowMessageBox(this, QMessageBox::Critical, Message);
			/*msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
			if (msgBox.exec() == QDialogButtonBox::Yes) {
				OpenUrl(QUrl("https://sandboxie-plus.com/go.php?to=sbie-get-cert"));
			}*/
		}
		// return;
	}

	CBoxedProcessPtr pProcess;
	QString BoxName;
	QString ProcessName;
	if (ProcessId == 4)
		ProcessName = "System";
	else {
		pProcess = theAPI->GetProcessById(ProcessId);
		if (!pProcess.isNull()) {
			ProcessName = QString("%1 (%2)").arg(pProcess->GetProcessName()).arg(ProcessId);
			BoxName = pProcess->GetBoxName();
		}
		else
			ProcessName = QString("PID: %1").arg(ProcessId);
	}

#ifdef SBIE_HAS_DIAG_EVENTS
	if ((MsgCode & 0xFFFF) >= 7001 && (MsgCode & 0xFFFF) <= 7099) { // diagnostic events
		if (BoxName.isEmpty())
			BoxName = GetDefaultBox();

		// Into the one list first. The per-box diagnostic list below is a
		// working set that gets consumed - a report reads it, the wizard clears
		// it - so routing an event only there meant it could stop existing
		// anywhere at all. Kept out of the message *view* as before; that is
		// what Kind is for.
		AppendMessageLog(SSbieMsg{ QDateTime::currentDateTime(), MsgCode, MsgData, ProcessName, BoxName, SSbieMsg::eDiagnostic });

		auto pBoxEx = theAPI->GetBoxByName(BoxName).objectCast<CSandBoxPlus>();
		if (pBoxEx && !theConf->GetBool("Options/IgnoreDiagnosticEvents", false))
			pBoxEx->AddDiagEvent(pProcess, MsgCode & 0xFFFF, MsgData);
		return;
	}
#endif

	const SSbieMsg message{ QDateTime::currentDateTime(), MsgCode, MsgData, ProcessName, BoxName, SSbieMsg::eSbieMessage };
	AppendMessageLog(message);

	if ((MsgCode & 0xFFFF) == 6004) // certificate error
		return; // don't pop that one up

	if ((MsgCode & 0xFFFF) == 2111) // process open denided
		return; // don't pop that one up

	if ((MsgCode & 0xFFFF) == 1321) // process forced
		return; // don't pop that one up

	if(MsgCode != 0 && theConf->GetBool("Options/ShowNotifications", true) && !IsDisableMessages())
		m_pPopUpWindow->AddLogMessage(message, pProcess);
}

void CSandMan::ShowMessageBox(QWidget* Widget, QMessageBox::Icon Icon, const QString& Message)
{
	QMessageBox msgBox(Widget);
	msgBox.setTextFormat(Qt::RichText);
	msgBox.setIcon(Icon);
	msgBox.setWindowTitle("Sandboxie-Plus");
	msgBox.setText(Message);
	msgBox.setStandardButtons(QMessageBox::Ok);
	msgBox.exec();
}

QString CSandMan::GetBoxDisplayName(const CSandBoxPtr& pBox, CSandBoxPlus::EDisplayNameContext Context)
{
	QSharedPointer<CSandBoxPlus> pBoxEx = pBox.objectCast<CSandBoxPlus>();
	return pBoxEx ? pBoxEx->GetDisplayName(Context) : (pBox ? pBox->GetName() : QString());
}

QString CSandMan::GetBoxDisplayName(const QString& BoxName, CSandBoxPlus::EDisplayNameContext Context)
{
	CSandBoxPtr pBox = theAPI->GetBoxByName(BoxName);
	return pBox ? GetBoxDisplayName(pBox, Context) : BoxName;
}

void CSandMan::SaveMessageLog(QIODevice* pFile)
{
	foreach(const SSbieMsg& Msg, m_MessageLog) {
		const QString Text = (Msg.Kind == SSbieMsg::eNotice)
			? Msg.MsgData.value(0)
			: FormatSbieMessage(Msg.MsgCode, Msg.MsgData, Msg.ProcessName);
		pFile->write((Msg.TimeStamp.toString("dd.MM.yyyy hh:mm:ss.zzz")  + "\t" + Text).toLatin1() + "\n");
	}
}

#ifdef SBIE_HAS_DIAG_EVENTS
void CSandMan::EvalDiagEvents(const CSandBoxPtr& pBox)
{
	auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
	if (theConf->GetBool("Options/UseDiagnosticMonitor", true) && pBoxEx->HasDiagEvents()) {
		QString Script = theGUI->GetScripts()->GetScript("DiagnosticMonitor");
		if (!Script.isEmpty()) {
			CBoxEngine* pEngine = new CBoxEngine(this);
			QVariantMap Params;
			Params["boxName"] = pBoxEx->GetName();
			pEngine->RunScript(Script, "DiagnosticMonitor.js", Params); // note: script runs asynchronously
			connect(pEngine, &CBoxEngine::finished, this, [pBoxEx, pEngine, this]() {

				QVariantMap Result = pEngine->GetResult().toMap();
				pEngine->deleteLater(); // script done

				if (Result.contains("knownFixes")) {

					// todo: xxxxxxx
				}

				if (Result["isNotRelevant"].toBool()) {
					pBoxEx->ClearDiagEvents();
					return;
				}

				NotifyDiagEvents(pBoxEx);
			});
			return;
		}
	}

	NotifyDiagEvents(pBox);
}

void CSandMan::NotifyDiagEvents(const CSandBoxPtr& pBox)
{
	auto pBoxEx = pBox.objectCast<CSandBoxPlus>();
	if (!pBoxEx->HasDiagEvents())
		return;

	if (theConf->GetBool("Options/AutoSubmitIssueReports", false))
		SubmitDiagReport(pBoxEx);
	else
		m_pPopUpWindow->ShowDiagPrompt(pBoxEx);
}

void CSandMan::ShowDiagReport(const CSandBoxPtr& pBox)
{
#ifdef _WIN32
	SetWindowPos((HWND)m_pPopUpWindow->winId(), HWND_NOTOPMOST , 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#endif

	QPointer<CBoxAssistant> pWizard = new CBoxAssistant(this);
	pWizard->ShowReport(pBox->GetName());
    pWizard->setAttribute(Qt::WA_DeleteOnClose);
    SafeShow(pWizard);
	QTimer::singleShot(100, this, [pWizard]() {
		if (pWizard) {
			pWizard->setWindowState((pWizard->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
#ifdef _WIN32
			SetForegroundWindow((HWND)pWizard->winId());
#else
			pWizard->activateWindow();
			pWizard->raise();
#endif
			//SetWindowPos((HWND)pWizard->winId(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
			//QThread::msleep(10);
			//SetWindowPos((HWND)pWizard->winId(), HWND_NOTOPMOST , 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		}
	});
}

void CSandMan::SubmitDiagReport(const CSandBoxPtr& pBox)
{
	CBoxReport::SubmitReport(pBox->GetName());
}
#endif

QString CSandMan::MkGoUrl(const QString& Target)
{
#ifndef _WIN32
	// Wineboxie's targets are named wbie-..., see OpenUrl
	if (Target.startsWith("sbie-"))
		return QString("https://sandboxie-plus.com/go.php?to=wbie-%1&language=%2").arg(Target.mid(5)).arg(QLocale::system().name());
#endif
	return QString("https://sandboxie-plus.com/go.php?to=%1&language=%2").arg(Target).arg(QLocale::system().name());
}

bool CSandMan::SetCertificate(const QByteArray& Certificate)
{
	g_Certificate = Certificate;
	SB_STATUS Status = theAPI->SetDatFile("Certificate.dat", Certificate);
	return Status;
}

bool CSandMan::CheckCertificate(QWidget* pWidget, int iType)
{
	QString Message;
	if (iType == 1 || iType == 2)
	{
		if (iType == 1 ? g_CertInfo.opt_enc : g_CertInfo.opt_net)
			return true;

		Message = tr("The selected feature requires an <b>advanced</b> supporter certificate.");
		if (iType == 2 && CERT_IS_TYPE(g_CertInfo, eCertPatreon))
			Message.append(tr("<br />you need to be on the Great Patreon level or higher to unlock this feature."));
		else if (g_CertInfo.active)
			Message.append(tr("<br /><a href=\"https://sandboxie-plus.com/go.php?to=sbie-upgrade-cert\">Upgrade your Certificate</a> to unlock advanced features."));
		else
			Message.append(tr("<br /><a href=\"https://sandboxie-plus.com/go.php?to=sbie-get-cert\">Become a project supporter</a>, and receive a <a href=\"https://sandboxie-plus.com/go.php?to=sbie-cert\">supporter certificate</a>"));
	}
	else
	{
		if (iType == -1 ? g_CertInfo.active : g_CertInfo.opt_sec)
			return true;

		if(iType == 2)
			Message = tr("The selected feature set is only available to project supporters.<br />"
				"<a href=\"https://sandboxie-plus.com/go.php?to=sbie-get-cert\">Become a project supporter</a>, and receive a <a href=\"https://sandboxie-plus.com/go.php?to=sbie-cert\">supporter certificate</a>");
		else
			Message = tr("The selected feature set is only available to project supporters. Processes started in a box with this feature set enabled without a supporter certificate will be terminated after 5 minutes.<br />"
				"<a href=\"https://sandboxie-plus.com/go.php?to=sbie-get-cert\">Become a project supporter</a>, and receive a <a href=\"https://sandboxie-plus.com/go.php?to=sbie-cert\">supporter certificate</a>");
	}

	QMessageBox msgBox(pWidget);
	msgBox.setTextFormat(Qt::RichText);
	msgBox.setIcon(QMessageBox::Information);
	msgBox.setWindowTitle("Sandboxie-Plus");
	msgBox.setText(Message);
	msgBox.setStandardButtons(QMessageBox::Ok);
	msgBox.exec();
	/*msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
	if (msgBox.exec() == QDialogButtonBox::Yes) {
		OpenUrl(QUrl("https://sandboxie-plus.com/go.php?to=sbie-get-cert"));
	}*/

	return false;
}

void InitCertSlot();

SB_STATUS CSandMan::ReloadCert(QWidget* pWidget)
{
	SB_STATUS Status = theAPI->ReloadCert();

	theAPI->GetDriverInfo(-1, &g_CertInfo.State, sizeof(g_CertInfo.State));

	if (!Status.IsError())
	{
		quint8 CertBlocked = 0;
		theAPI->GetSecureParam("CertBlocked", &CertBlocked, sizeof(CertBlocked));
		if (CertBlocked) {
			if (g_CertInfo.type == eCertEvaluation)
				g_CertInfo.active = 0; // no eval when cert blocked
			else {
				CertBlocked = 0;
				theAPI->SetSecureParam("CertBlocked", &CertBlocked, sizeof(CertBlocked));
			}
		}
	}
	else if (Status.GetStatus() == 0xC0000804L /*STATUS_CONTENT_BLOCKED*/)
	{
		QMessageBox::critical(pWidget ? pWidget : this, "Sandboxie-Plus",
			tr("The certificate you are attempting to use has been blocked, meaning it has been invalidated for cause. Any attempt to use it constitutes a breach of its terms of use!"));

		quint8 CertBlocked = 1;
		theAPI->SetSecureParam("CertBlocked", &CertBlocked, sizeof(CertBlocked));
	}
	else if (Status.GetStatus() != 0xC0000225L /*STATUS_NOT_FOUND*/)
	{
		QString Info;
		switch (Status.GetStatus())
		{
		case 0xC000000DL: /*STATUS_INVALID_PARAMETER*/
		case 0xC0000079L: /*STATUS_INVALID_SECURITY_DESCR:*/
		case 0xC000A000L: /*STATUS_INVALID_SIGNATURE:*/			Info = tr("The Certificate Signature is invalid!"); break;
		case 0xC0000024L: /*STATUS_OBJECT_TYPE_MISMATCH:*/		Info = tr("The Certificate is not suitable for this product."); break;
		case 0xC0000485L: /*STATUS_FIRMWARE_IMAGE_INVALID:*/	Info = tr("The Certificate is node locked."); break;
		default:												Info = QString("0x%1").arg((quint32)Status.GetStatus(), 8, 16, QChar('0'));
		}

		QMessageBox::critical(pWidget ? pWidget : this, "Sandboxie-Plus", tr("The support certificate is not valid.\nError: %1").arg(Info));
	}

#ifdef _DEBUG
	qDebug() << "g_CertInfo" << g_CertInfo.State;
	qDebug() << "g_CertInfo.active" << g_CertInfo.active;
	qDebug() << "g_CertInfo.expired" << g_CertInfo.expired;
	qDebug() << "g_CertInfo.outdated" << g_CertInfo.outdated;
	qDebug() << "g_CertInfo.grace_period" << g_CertInfo.grace_period;
	qDebug() << "g_CertInfo.type" << CSettingsWindow::GetCertType();
	qDebug() << "g_CertInfo.level" << CSettingsWindow::GetCertLevel();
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

	if (CERT_IS_TYPE(g_CertInfo, eCertBusiness))
		InitCertSlot();

	if (CERT_IS_TYPE(g_CertInfo, eCertEvaluation))
	{
		if (g_CertInfo.expired)
			OnLogMessage(tr("The evaluation period has expired!!!"));
	}
	else
	{
		if (g_CertInfo.outdated)
			OnLogMessage(tr("The supporter certificate is not valid for this build, please get an updated certificate"));
		// outdated always implicates it is no longer valid
		else if (g_CertInfo.expired) // may be still valid for the current and older builds
			OnLogMessage(tr("The supporter certificate has expired%1, please get an updated certificate")
				.arg(!g_CertInfo.outdated ? tr(", but it remains valid for the current build") : ""));
		else if (g_CertInfo.expirers_in_sec > 0 && g_CertInfo.expirers_in_sec < (60 * 60 * 24 * 30))
			OnLogMessage(tr("The supporter certificate will expire in %1 days, please get an updated certificate").arg(g_CertInfo.expirers_in_sec / (60 * 60 * 24)));
	}

	emit CertUpdated();

	return Status;
}

void CSandMan::OnQueuedRequest(quint32 ClientPid, quint32 ClientTid, quint32 RequestId, const QVariantMap& Data)
{
	if (Data["id"].toInt() == 0)
	{
		QVariantMap Ret;
		Ret["retval"] = (theAPI->IsStarting(ClientPid) || CSupportDialog::ShowDialog()) ? 1 : 0;
#ifdef _WIN32
		theAPI->SendQueueRpl(RequestId, Ret);
#endif
		return;
	}
	m_pPopUpWindow->AddUserPrompt(RequestId, Data, ClientPid);
}

#include "SandManRecovery.cpp"

int CSandMan::ShowQuestion(const QString& question, const QString& checkBoxText, bool* checkBoxSetting, int buttons, int defaultButton, int type, QWidget* pParent)
{
	return CCheckableMessageBox::question(pParent, "Sandboxie-Plus", question, checkBoxText, checkBoxSetting, (QDialogButtonBox::StandardButtons)buttons, (QDialogButtonBox::StandardButton)defaultButton, (QMessageBox::Icon)type);
}

void CSandMan::ShowMessage(const QString& message, int type)
{
    QMessageBox mb(this);
    mb.setWindowTitle("Sandboxie-Plus");
    mb.setIconPixmap(QMessageBox::standardIcon((QMessageBox::Icon)type));
    mb.setText(message);
    mb.exec();
	QTimer::singleShot(10, [this]() {
		this->raise();
	});
}

void CSandMan::OnNotAuthorized(bool bLoginRequired, bool& bRetry)
{
	if (!bLoginRequired)
	{
		QMessageBox::warning(this, "Sandboxie-Plus", tr("Only Administrators can change the config."));
		return;
	}

	static bool LoginOpen = false;
	if (LoginOpen)
		return;
	LoginOpen = true;
	for (;;)
	{
		QString Value = QInputDialog::getText(this, "Sandboxie-Plus", tr("Please enter the configuration password."), QLineEdit::Password);
		if (Value.isEmpty())
			break;
		SB_STATUS Status = theAPI->UnlockConfig(Value);
		if (!Status.IsError()) {
			bRetry = true;
			break;
		}
		QMessageBox::warning(this, "Sandboxie-Plus", tr("Login Failed: %1").arg(FormatError(Status)));
	}
	LoginOpen = false;
}

void CSandMan::OnBoxDblClick(QTreeWidgetItem* pItem)
{
	if (!pItem || !m_pBoxView || !theAPI)
		return;
	QString Name = pItem->data(0, Qt::UserRole).toString();
	if (Name.isEmpty())
		return;
	CSandBoxPtr pBox = theAPI->GetBoxByName(Name);
	if (pBox.isNull())
		return;
	m_pBoxView->OnDoubleClicked(pBox);
}

void CSandMan::OnSandBoxAction()
{
	QAction* pAction = qobject_cast<QAction*>(sender());

	if (pAction == m_pNewBox)
		GetBoxView()->AddNewBoxAction();
	else if (pAction == m_pNewGroup)
		GetBoxView()->AddNewGroupAction();
	else if (pAction == m_pImportBoxes)
		GetBoxView()->ImportBoxesAction();
	else if (pAction == m_pExportBoxes)
		ExportMultiBoxes(this);
	else if (pAction == m_pRunBoxed)
		RunSandboxed(QStringList() << "run_dialog");
}

void CSandMan::OnEmptyAll()
{
 	if (theConf->GetInt("Options/WarnTerminateAll", -1) == -1)
	{
		bool State = false;
		if(CCheckableMessageBox::question(this, "Sandboxie-Plus", tr("Do you want to terminate all processes in all sandboxes?")
			, tr("Don't ask in future"), &State, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::Yes, QMessageBox::Information) != QDialogButtonBox::Yes)
			return;

		if (State)
			theConf->SetValue("Options/WarnTerminateAll", 1);
	}

#ifdef PRODUCT_WINEBOXIE
	if (!ConfirmEndDuringSetup(theAPI->GetAllBoxes().values(), this))
		return;
#endif

	theAPI->TerminateAll();
}

void CSandMan::OnPauseAll()
{
	for (auto pBox: theAPI->GetAllBoxes()) {
		pBox->SetSuspendedAll(true);
		for (auto pProcess : pBox->GetProcessList())
			pProcess->TestSuspended();
	}
}

void CSandMan::OnLockAll()
{
#ifdef _WIN32 // Windows only (its action is hidden here)
 	if (theConf->GetInt("Options/WarnLockAll", -1) == -1)
	{
		bool State = false;
		if(CCheckableMessageBox::question(this, "Sandboxie-Plus", tr("Do you want to terminate all processes in encrypted sandboxes, and unmount them?")
			, tr("Don't ask in future"), &State, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::Yes, QMessageBox::Information) != QDialogButtonBox::Yes)
			return;

		if (State)
			theConf->SetValue("Options/WarnLockAll", 1);
	}

	QMap<QString, CSandBoxPtr> Boxes = theAPI->GetAllBoxes();
	foreach(const CSandBoxPtr & pBox, Boxes) {
		if (!pBox->GetMountRoot().isEmpty()) {
			pBox->TerminateAll();
			pBox->ImBoxUnmount();
		}
	}
#endif
}

void CSandMan::OnDisableForce()
{
	bool Status = m_pDisableForce->isChecked();
	int Seconds = 0;
	if (Status)
	{
		int LastValue = theAPI->GetGlobalSettings()->GetNum("ForceDisableSeconds", 60);

		bool bOK = false;
		Seconds = QInputDialog::getInt(this, "Sandboxie-Plus", tr("Please enter the duration, in seconds, for disabling Forced Programs rules."), LastValue, 0, INT_MAX, 1, &bOK);
		if (!bOK)
			return;
	}
	if (!theAPI->DisableForceProcess(Status, Seconds).IsError()) {
		m_bForceProcessDisabledCached = Status;
		m_LastForceProcessDisabledMs = GetCurTick();
	}
}

void CSandMan::OnDisableForce2()
{
	bool Status = m_pDisableForce2->isChecked();
	if (!theAPI->DisableForceProcess(Status).IsError()) {
		m_bForceProcessDisabledCached = Status;
		m_LastForceProcessDisabledMs = GetCurTick();
	}
}

void CSandMan::OnDisablePopUp()
{
	QString Str2 = tr("No Recovery");
	if (m_pDisableRecovery) {
		m_pDisabledRecovery->setText(m_pDisableRecovery->isChecked() ? Str2 : QString(Str2.length(), ' '));
		theConf->SetValue("UIConfig/DisabledRecovery", m_pDisableRecovery->isChecked());
	}

	QString Str3 = tr("No Messages");
	if (m_pDisableMessages) {
		m_pDisabledMessages->setText(m_pDisableMessages->isChecked() ? Str3 : QString(Str3.length(), ' '));
		theConf->SetValue("UIConfig/DisableMessages", m_pDisableMessages->isChecked());
	}
}

SB_RESULT(void*) CSandMan::ConnectSbie()
{
	SB_RESULT(void*) Status;
	if (!CSbieUtils::IsRunning(CSbieUtils::eAll))
	{
		if (!CSbieUtils::IsInstalled(CSbieUtils::eAll))
		{
			int PortableStart = theConf->GetInt("Options/PortableStart", -1);
			if (PortableStart == -1)
			{
				bool State = false;
				PortableStart = CCheckableMessageBox::question(this, "Sandboxie-Plus", tr("Sandboxie-Plus was started in portable mode and it needs to create necessary services. This will prompt for administrative privileges.")
					, tr("Don't show this message again."), &State, QDialogButtonBox::Ok | QDialogButtonBox::Cancel, QDialogButtonBox::Ok, QMessageBox::Information) == QDialogButtonBox::Ok ? 1 : 0;

				if (State)
					theConf->SetValue("Options/PortableStart", PortableStart);
			}

			if(!PortableStart)
				return SB_OK;
		}

		Status = CSbieUtils::Start(CSbieUtils::eAll);
	}

	if (Status.GetStatus() == OP_ASYNC) {
		m_bConnectPending = true;
		return Status;
	}
	if (Status.IsError())
		return Status;

	return ConnectSbieImpl();
}

SB_STATUS CSandMan::ConnectSbieImpl()
{
	SB_STATUS Status = theAPI->Connect(g_PendingMessage.isEmpty(), theConf->GetBool("Options/UseInteractiveQueue", true));

	if (!g_PendingMessage.isEmpty()) {
		OnMessage(g_PendingMessage);
#ifdef _WIN32
		RequestQuit();
#else
		QTimer::singleShot(0, qApp, SLOT(quit()));
#endif
	}

	if (Status.GetStatus() == 0xC0000038L /*STATUS_DEVICE_ALREADY_ATTACHED*/) {
		OnLogMessage(tr("CAUTION: Another agent (probably SbieCtrl.exe) is already managing this Sandboxie session, please close it first and reconnect to take over."));
		Status = SB_OK;
	}
	else if (Status.GetStatus() == 0xC000A000L /*STATUS_INVALID_SIGNATURE*/) {
		QMessageBox::critical(this, "Sandboxie-Plus", tr("<b>ERROR:</b> The Sandboxie-Plus Manager (SandMan.exe) does not have a valid signature (SandMan.exe.sig). Please download a trusted release from the <a href=\"https://sandboxie-plus.com/go.php?to=sbie-get\">official Download page</a>."));
		Status = SB_OK;
	}

	return Status;
}

SB_STATUS CSandMan::DisconnectSbie()
{
	return theAPI->Disconnect();
}

SB_RESULT(void*) CSandMan::StopSbie(bool andRemove)
{
	SB_RESULT(void*) Status;

	if (theAPI->IsConnected()) {
		Status = theAPI->TerminateAll(true);
		theAPI->Disconnect();
	}
	if (!Status.IsError()) {
		if(andRemove)
			Status = CSbieUtils::Uninstall(CSbieUtils::eAll); // it stops it first of course
		else
			Status = CSbieUtils::Stop(CSbieUtils::eAll);
		if (Status.GetStatus() == OP_ASYNC)
			m_bStopPending = true;
	}

	return Status;
}

void CSandMan::OnMaintenance()
{
	SB_RESULT(void*) Status;
	if (sender() == m_pConnect)
		Status = ConnectSbie();
	else if (sender() == m_pDisconnect)
		Status = DisconnectSbie();
	else if (sender() == m_pStopAll)
		Status = StopSbie();

	// advanced
	else if (sender() == m_pInstallDrv)
		Status = CSbieUtils::Install(CSbieUtils::eDriver);
	else if (sender() == m_pStartDrv)
		Status = CSbieUtils::Start(CSbieUtils::eDriver);
	else if (sender() == m_pStopDrv)
		Status = CSbieUtils::Stop(CSbieUtils::eDriver);
	else if (sender() == m_pUninstallDrv)
		Status = CSbieUtils::Uninstall(CSbieUtils::eDriver);

	else if (sender() == m_pInstallSvc)
		Status = CSbieUtils::Install(CSbieUtils::eService);
	else if (sender() == m_pStartSvc)
		Status = CSbieUtils::Start(CSbieUtils::eService);
	else if (sender() == m_pStopSvc) {
#ifndef _WIN32
		DisconnectSbie(); // connected, this program would start it again with the next thing it asks
#endif
		Status = CSbieUtils::Stop(CSbieUtils::eService);
	}
	else if (sender() == m_pUninstallSvc)
		Status = CSbieUtils::Uninstall(CSbieUtils::eService);

	else if (sender() == m_pSetupWizard) {
		CSetupWizard::ShowWizard();
		return;
	}

	//else if (sender() == m_pUpdateCore) {
	//	// todo
	//	return;
	//}

	// uninstall
	else if (sender() == m_pUninstallAll) {

		Status = StopSbie(true);

		CSetupWizard::ShellUninstall();
	}

	HandleMaintenance(Status);
}

void CSandMan::HandleMaintenance(SB_RESULT(void*) Status, CStartupMessageBuffer* pStartup)
{
#ifdef _WIN32
	if (Status.GetStatus() == OP_ASYNC) {

		HANDLE hProcess = Status.GetValue();
		QWinEventNotifier* processFinishedNotifier = new QWinEventNotifier(hProcess);
		processFinishedNotifier->setEnabled(true);
		connect(processFinishedNotifier, &QWinEventNotifier::activated, this, [processFinishedNotifier, this, hProcess, pStartup]() {
			processFinishedNotifier->setEnabled(false);
			processFinishedNotifier->deleteLater();

			DWORD dwStatus;
			if (!GetExitCodeProcess(hProcess, &dwStatus))
				dwStatus = GetLastError();

			if (dwStatus != 0)
			{
				if(m_bStopPending)
					QMessageBox::warning(this, tr("Sandboxie-Plus - Error"), tr("Failed to stop all Sandboxie components"));
				else if(m_bConnectPending)
					QMessageBox::warning(this, tr("Sandboxie-Plus - Error"), tr("Failed to start required Sandboxie components"));

				OnLogMessage(tr("Maintenance operation failed (%1)").arg((quint32)dwStatus));
				CheckResults(QList<SB_STATUS>() << SB_ERR(dwStatus), this);
				if (pStartup)
					pStartup->Finish(false);
			}
			else
			{
				OnLogMessage(tr("Maintenance operation completed"));
				if (pStartup || m_bConnectPending) {
					QTimer::singleShot(1000, this, [this, pStartup]() {
						SB_STATUS Status = this->ConnectSbieImpl();
						CheckResults(QList<SB_STATUS>() << Status, this);
						if (Status.IsError())
							theAPI->LoadEventLog();
						if (pStartup)
							pStartup->Finish(!Status.IsError());
					});
				}
			}
			m_pProgressDialog->hide();
			//statusBar()->showMessage(tr("Maintenance operation completed"), 3000);
			m_bConnectPending = false;
			m_bStopPending = false;

			CloseHandle(hProcess);
		});

		//statusBar()->showMessage(tr("Executing maintenance operation, please wait..."));
		m_pProgressDialog->OnStatusMessage(tr("Executing maintenance operation, please wait..."));
		SafeShow(m_pProgressDialog);

		return;
	}

	CheckResults(QList<SB_STATUS>() << Status, this);
	if (pStartup)
		pStartup->Finish(!Status.IsError());
#else
	// nothing is run on the side here: what was asked for is done, or has failed
	CheckResults(QList<SB_STATUS>() << Status, this);
#endif
}

void CSandMan::OnViewMode(QAction* pAction)
{
	int iViewMode = pAction->data().toInt();
	theConf->SetValue("Options/ViewMode", iViewMode);
	UpdateSettings(true);
}

void CSandMan::OnAlwaysTop()
{
	m_bOnTop = false;

	StoreState();
	bool bAlwaysOnTop = m_pWndTopMost->isChecked();
	theConf->SetValue("Options/AlwaysOnTop", bAlwaysOnTop);
	this->setWindowFlag(Qt::WindowStaysOnTopHint, bAlwaysOnTop);
	LoadState();
	SafeShow(this); // why is this needed?

	m_pPopUpWindow->setWindowFlag(Qt::WindowStaysOnTopHint, bAlwaysOnTop);
	m_pProgressDialog->setWindowFlag(Qt::WindowStaysOnTopHint, bAlwaysOnTop);
}

bool CSandMan::IsAlwaysOnTop() const
{
	return m_bOnTop || theConf->GetBool("Options/AlwaysOnTop", false);
}

void CSandMan::OnRefresh()
{
	if (!theAPI->IsConnected())
		return;

	theAPI->ReloadBoxes(true);

	QMap<QString, CSandBoxPtr> Boxes = theAPI->GetAllBoxes();
	foreach(const CSandBoxPtr & pBox, Boxes) {
		pBox.objectCast<CSandBoxPlus>()->UpdateSize();
		if (theConf->GetBool("Options/ScanStartMenu", true))
			pBox.objectCast<CSandBoxPlus>()->ScanStartMenu();
	}
}

void CSandMan::OnCleanUp()
{
	if (sender() == m_pCleanUpMsgLog || sender() == m_pCleanUpButton) {
		m_MessageLog.clear();
		m_PendingMessageLog.clear();
		m_MessageLogPlainItemModeUntil = 0;
		m_MessageLogFlushPending = false;
		m_FlushingMessageLog = false;
		if (m_pMessageLog) m_pMessageLog->GetTree()->clear();
	}

	if (sender() == m_pCleanUpTrace || sender() == m_pCleanUpButton)
		if (m_pTraceView) {
			m_pTraceView->Clear();
			m_pTraceInfo->clear();
		}

	if (sender() == m_pCleanUpRecovery || sender() == m_pCleanUpButton)
		if(m_pRecoveryLog) m_pRecoveryLog->GetTree()->clear();

	if (sender() == m_pCleanUpProcesses || sender() == m_pCleanUpButton)
		theAPI->UpdateProcesses(0, ShowAllSessions());
}

void CSandMan::OnProcView()
{
	if(m_pKeepTerminated) theConf->SetValue("Options/KeepTerminated", m_pKeepTerminated->isChecked());
	if(m_pShowAllSessions) theConf->SetValue("Options/ShowAllSessions", m_pShowAllSessions->isChecked());

	if (m_pMenuBrowse) {
		theConf->SetValue("Options/ShowFilePanel", m_pMenuBrowse->isChecked());
		m_pFileView->setVisible(m_pMenuBrowse->isChecked());

		if (m_pMenuBrowse->isChecked()) {
			QTimer::singleShot(10, [&] {
				auto Sizes = m_pPanelSplitter->sizes();
				if (Sizes.at(1) == 0) {
					Sizes[1] = 100;
					m_pPanelSplitter->setSizes(Sizes);
				}
				OnBoxSelected();
			});
		}
	}
}

void CSandMan::OnAutoExpand()
{
	theConf->SetValue("Options/AutoExpandTree", m_pAutoExpand->isChecked());

	m_pBoxView->SetAutoExpand(m_pAutoExpand->isChecked(),
		theConf->GetBool("Options/LegacyAutoExpandTree", false));
}

void CSandMan::OnSettings()
{
	static CSettingsWindow* pSettingsWindow = NULL;
	if (pSettingsWindow == NULL) {
		pSettingsWindow = new CSettingsWindow();
		connect(this, SIGNAL(Closed()), pSettingsWindow, SLOT(close()));
		connect(pSettingsWindow, SIGNAL(OptionsChanged(bool)), this, SLOT(UpdateSettings(bool)));
		connect(pSettingsWindow, &CSettingsWindow::Closed, [this]() {
			pSettingsWindow = NULL;
			});
		SafeShow(pSettingsWindow);
	}
	else {
		pSettingsWindow->setWindowState((pSettingsWindow->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
#ifdef _WIN32
		SetForegroundWindow((HWND)pSettingsWindow->winId());
#else
		pSettingsWindow->activateWindow();
		pSettingsWindow->raise();
#endif
	}
}

// for old menu
void CSandMan::OnSettingsAction()
{
	QAction* pAction = qobject_cast<QAction*>(sender());

	if (pAction == m_pArrangeGroups)
	{
		QMessageBox *msgBox = new QMessageBox(this);
		msgBox->setAttribute(Qt::WA_DeleteOnClose);
		msgBox->setWindowTitle("Sandboxie-Plus");
		msgBox->setText(tr("In the Plus UI, this functionality has been integrated into the main sandbox list view."));
		msgBox->setInformativeText(tr("Using the box/group context menu, you can move boxes and groups to other groups. You can also use drag and drop to move the items around. "
			"Alternatively, you can also use the arrow keys while holding ALT down to move items up and down within their group.<br />"
			"You can create new boxes and groups from the Sandbox menu."));
		QPixmap pic(":/Assets/LayoutAndGroups.png");
		msgBox->setIconPixmap(pic.scaled(pic.width() * 3/4, pic.height() * 3/4, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
		SafeExec(msgBox);
	}
	else
	{
		CSettingsWindow* pSettingsWindow = new CSettingsWindow(this);
		connect(pSettingsWindow, SIGNAL(OptionsChanged(bool)), this, SLOT(UpdateSettings(bool)));
		QString Name = pAction->data().toString();
		pSettingsWindow->showTab(Name, true);
	}
}

void CSandMan::UpdateSettings(bool bRebuildUI)
{
	if(m_pTrayBoxes) m_pTrayBoxes->clear(); // force refresh

	//GetBoxView()->UpdateRunMenu();

	SetupHotKeys();

	if (theConf->GetInt("Options/SysTrayIcon", 1))
		m_pTrayIcon->show();
	else
		m_pTrayIcon->hide();


	if (bRebuildUI)
	{
		StoreState();

		RebuildUI();
	}
}

void CSandMan::RebuildUI()
{
	LoadLanguage();

	if(m_pRefreshAll) this->removeAction(m_pRefreshAll);
	if(m_pMenuBrowse) this->removeAction(m_pMenuBrowse);
	if(m_pMenuResetGUI) this->removeAction(m_pMenuResetGUI);

	m_pMainWidget->deleteLater();
	m_pMainWidget = new QWidget(this);
	setCentralWidget(m_pMainWidget);

	m_pLabel->deleteLater();

	CreateUI();

	m_pTrayMenu->deleteLater();
	CreateTrayMenu();

	LoadState(false);

	GetBoxView()->ReloadUserConfig();

	UpdateState();

	if(m_pTrayBoxes) m_pTrayBoxes->setStyle(QStyleFactory::create(m_DefaultStyle));
}

void CSandMan::OnResetMsgs()
{
	auto Ret = QMessageBox("Sandboxie-Plus", tr("Do you also want to reset hidden message boxes (yes), or only all log messages (no)?"),
		QMessageBox::Question, QMessageBox::Yes | QMessageBox::Default, QMessageBox::No, QMessageBox::Cancel | QMessageBox::Escape, this).exec();
	if (Ret == QMessageBox::Cancel)
		return;

	if (Ret == QMessageBox::Yes)
	{
		theConf->DelValue("Options/WarnDeleteV2");
		theConf->DelValue("Options/WarnBoxCrypto");
		theConf->DelValue("Options/WarnDesktop");

		theConf->DelValue("Options/PortableStop");
		theConf->DelValue("Options/PortableStart");
		theConf->DelValue("Options/PortableRootDir");

		theConf->DelValue("Options/NoEditInfo");
		theConf->DelValue("Options/NoEditWarn");

		theConf->DelValue("Options/BoxedExplorerInfo");
		theConf->DelValue("Options/ExplorerInfo");

		theConf->DelValue("Options/OpenUrlsSandboxed");

		theConf->DelValue("Options/AutoCleanupTemplates");
		theConf->DelValue("Options/WarnTerminateAll");
		theConf->DelValue("Options/WarnLockAll");
		theConf->DelValue("Options/WarnTerminate");

		theConf->DelValue("Options/InfoMkLink");

		theConf->DelValue("Options/WarnOpenCOM");

		theConf->DelValue("Options/WarnWizardOnClose");

		theConf->DelValue("Options/IgnoreUnkBuild");

		theConf->DelValue("Options/AskCertRefresh");

		//theConf->DelValue("Options/IgnoreDiagnosticEvents");
		//theConf->DelValue("Options/QuickSendIssueReports");
		//theConf->DelValue("Options/AutoSubmitIssueReports");
	}

	theAPI->GetUserSettings()->UpdateTextList("SbieCtrl_HideMessage", QStringList(), true);
	m_pPopUpWindow->ReloadHiddenMessages();
}

void CSandMan::OnResetGUI()
{
	foreach(const QString& Option, theConf->ListKeys("RecoveryWindow"))
		theConf->DelValue("RecoveryWindow/" + Option);

	foreach(const QString& Option, theConf->ListKeys("MainWindow"))
		theConf->DelValue("MainWindow/" + Option);

	foreach(const QString& Option, theConf->ListKeys("SettingsWindow"))
		theConf->DelValue("SettingsWindow/" + Option);

	foreach(const QString& Option, theConf->ListKeys("OptionsWindow"))
		theConf->DelValue("OptionsWindow/" + Option);

	theConf->DelValue("ErrorWindow/Window_Geometry");
	theConf->DelValue("PopUpWindow/Window_Geometry");
	theConf->DelValue("TraceWindow/Window_Geometry");
	theConf->DelValue("SelectBoxWindow/Window_Geometry");
	theConf->DelValue("SnapshotsWindow/Window_Geometry");
	theConf->DelValue("FileBrowserWindow/Window_Geometry");
	theConf->DelValue("RecoveryLogWindow/Window_Geometry");
	theConf->DelValue("NtObjectBrowserWindow/Window_Geometry");

//	theConf->SetValue("Options/DPIScaling", 1);
	theConf->SetValue("Options/FontScaling", 100);

	RebuildUI();
}

void CSandMan::OnEditIni()
{
	QString ini = ((QAction*)sender())->property("ini").toString();

	QString IniPath;
	bool bPlus;
	if (bPlus = (ini == "plus"))
	{
#ifdef _WIN32
		IniPath = QString(theConf->GetConfigDir() + "/Sandboxie-Plus.ini").replace("/", "\\");
#elif defined(PRODUCT_WINEBOXIE)
		IniPath = theConf->GetConfigDir() + "/" MY_PRODUCT_NAME_STRING "-GUI.ini";
#endif
	}
	else if (ini == "tmpl")
	{
#ifdef _WIN32
		IniPath = theAPI->GetSbiePath() + "\\Templates.ini";
#else
		IniPath = theAPI->GetSbiePath() + "/Templates.ini";
#endif

		if (theConf->GetBool("Options/NoEditWarn", true)) {
			bool State = false;
			CCheckableMessageBox::question(this, "Sandboxie-Plus",
				tr("You are about to edit the Templates.ini, this is generally not recommended.\n"
					"This file is part of Sandboxie and all change done to it will be reverted next time Sandboxie is updated.")
				, tr("Don't show this message again."), &State, QDialogButtonBox::Ok, QDialogButtonBox::Ok, QMessageBox::Warning);

			if (State)
				theConf->SetValue("Options/NoEditWarn", false);
		}
	}
	else //if (ini == "sbie")
	{
		IniPath = theAPI->GetIniPath();

		if (theConf->GetBool("Options/NoEditInfo", true)) {
			bool State = false;
			CCheckableMessageBox::question(this, "Sandboxie-Plus",
				theConf->GetBool("Options/WatchIni", true)
				? tr("The changes will be applied automatically whenever the file gets saved.")
				: tr("The changes will be applied automatically as soon as the editor is closed.")
				, tr("Don't show this message again."), &State, QDialogButtonBox::Ok, QDialogButtonBox::Ok, QMessageBox::Information);

			if (State)
				theConf->SetValue("Options/NoEditInfo", false);
		}
	}

	EditIni(IniPath, bPlus);
}

void CSandMan::EditIni(const QString& IniPath, bool bPlus)
{
	bool bIsWritable = bPlus;
	if (!bIsWritable) {
		QFile File(IniPath);
		if (File.open(QFile::ReadWrite)) {
			bIsWritable = true;
			File.close();
		}
		// todo: warn user about file not being protected
	}

#ifdef _WIN32
	std::wstring Editor = theConf->GetString("Options/Editor", "notepad.exe").toStdWString();
	std::wstring iniPath = L"\"" + IniPath.toStdWString() + L"\"";

	SHELLEXECUTEINFOW si = { 0 };
	si.cbSize = sizeof(si);
	si.fMask = SEE_MASK_NOCLOSEPROCESS;
	si.hwnd = NULL;
	si.lpVerb = bIsWritable ? NULL : L"runas"; // plus ini does not require admin privileges
	si.lpFile = Editor.c_str();
	si.lpParameters = iniPath.c_str();
	si.lpDirectory = NULL;
	si.nShow = SW_SHOW;
	si.hInstApp = NULL;
	ShellExecuteExW(&si);
	//WaitForSingleObject(si.hProcess, INFINITE);
	//CloseHandle(si.hProcess);

	if (!bPlus && theConf->GetBool("Options/WatchIni", true))
		return; // if the ini is watched don't double reload

	QWinEventNotifier* processFinishedNotifier = new QWinEventNotifier(si.hProcess);
	processFinishedNotifier->setEnabled(true);
	connect(processFinishedNotifier, &QWinEventNotifier::activated, this, [processFinishedNotifier, this, si, bPlus]() {
		processFinishedNotifier->setEnabled(false);
		processFinishedNotifier->deleteLater();
		if (bPlus)
			theConf->Sync();
		else
			this->OnReloadIni();
		CloseHandle(si.hProcess);
	});
#else
	// The editor that is set, or whatever the desktop opens a text file with.
	// xdg-open returns at once, so with it the reload happens before the
	// editing and the ini watcher has to do the rest.
	QStringList Editor = QProcess::splitCommand(theConf->GetString("Options/Editor", ""));
	// Windows' own, which the settings wrote as the default where nothing was chosen,
	// or a program that is not there: the desktop's choice instead of nothing at all
	if (!Editor.isEmpty() && (Editor.first().compare("notepad.exe", Qt::CaseInsensitive) == 0 || QStandardPaths::findExecutable(Editor.first()).isEmpty()))
		Editor.clear();
	QProcess* pProcess = new QProcess(this);
	connect(pProcess, &QProcess::errorOccurred, this, [pProcess, this, IniPath](QProcess::ProcessError Error) {
		if (Error != QProcess::FailedToStart)
			return;
		pProcess->deleteLater();
		QMessageBox::warning(this, MY_PRODUCT_NAME_STRING, tr("No editor could be started for %1. Set one in the settings, under General Config.").arg(IniPath));
	});
	connect(pProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [pProcess, this, bPlus]() {
		pProcess->deleteLater();
		if (bPlus)
			theConf->Sync();
		else if (!theConf->GetBool("Options/WatchIni", true))
			this->OnReloadIni();
	});
	if (Editor.isEmpty())
		pProcess->start("xdg-open", QStringList() << IniPath);
	else
		pProcess->start(Editor.first(), Editor.mid(1) << IniPath);
#endif
}

#ifdef PRODUCT_WINEBOXIE
#include "Windows/PrefixImportWindow.h"

void CSandMan::OnImportPrefixes()
{
	CPrefixImportWindow Window(this);
	SafeExec(&Window);
}

#include "Windows/CatalogWindow.h"

void CSandMan::OnInstallProgram()
{
	CCatalogWindow Window(this);
	SafeExec(&Window);
}
#endif

void CSandMan::OnReloadIni()
{
	theAPI->ReloadConfig(true);
}

void CSandMan::OnIniReloaded()
{
	if (theAPI->GetTarget() == CBoxAPI::eTargetWindows)	// here the configuration is read again after every change made: nothing to tell
		OnLogSbieMessage(0, QStringList() << tr("Sandboxie config has been reloaded") << "" << "", 4);

	m_pBoxView->ReloadUserConfig();
	m_pPopUpWindow->ReloadHiddenMessages();

	g_FeatureFlags = theAPI->GetFeatureFlags();

	if (theAPI->GetGlobalSettings()->GetBool("MonitorStackTrace", false)) {
		QString SymPath = theConf->GetString("Options/Debug");
		if (SymPath.isEmpty()){
			SymPath = "SRV*C:\\Symbols*https://msdl.microsoft.com/download/symbols";
			theConf->SetValue("Options/Debug", SymPath);
		}
#ifdef _WIN32
		CSymbolProvider::Instance()->SetSymPath(SymPath);
#endif
	}
}

void CSandMan::OnMonitoring()
{
//#ifdef _DEBUG
//	return theAPI->FillTraceLog(1* 1000000);
//#else
//	return theAPI->FillTraceLog(10*1000000);
//#endif

	if (m_pTraceView)
	{
		bool Status = m_pEnableMonitoring->isChecked();
		if (!theAPI->EnableMonitor(Status).IsError()) {
			m_bMonitoringCached = Status;
			m_LastMonitoringStatusMs = GetCurTick();
		}

		if(m_pEnableMonitoring->isChecked() && !m_pToolBar->isVisible())
			m_pLogTabs->show();

		if(m_pEnableMonitoring->isChecked())
			m_pKeepTerminated->setChecked(true);
		else
			m_pKeepTerminated->setChecked(theConf->GetBool("Options/KeepTerminated"));
	}
	else
	{
		static CTraceWindow* pTraceWindow = NULL;
		bool Status = m_pEnableMonitoring->isChecked();
		if (!pTraceWindow && !Status && theAPI->IsMonitoring())
			Status = true;

		if (!theAPI->EnableMonitor(Status).IsError()) {
			m_bMonitoringCached = Status;
			m_LastMonitoringStatusMs = GetCurTick();
			m_pEnableMonitoring->setChecked(Status);
		}

		if (!Status)
			return;

		if (!pTraceWindow) {
			pTraceWindow = new CTraceWindow();
			connect(this, &CSandMan::Closed, pTraceWindow, &CTraceWindow::CloseWithoutPrompt);
			//pTraceWindow->setAttribute(Qt::WA_DeleteOnClose);
			connect(pTraceWindow, &CTraceWindow::Closed, this, [this]() {
				pTraceWindow = NULL;
				if (theAPI && m_pEnableMonitoring) {
					m_bMonitoringCached = theAPI->IsMonitoring();
					m_LastMonitoringStatusMs = GetCurTick();
					m_pEnableMonitoring->setChecked(m_bMonitoringCached);
				}
			});
			SafeShow(pTraceWindow);
		}
	}
}

void CSandMan::OnSymbolStatus(const QString& Message)
{
	statusBar()->showMessage(Message, 30*1000);
}

SB_STATUS CSandMan::AddAsyncOp(const CSbieProgressPtr& pProgress, bool bWait, const QString& InitialMsg, QWidget* pParent)
{
	m_pAsyncProgress.insert(pProgress.data(), qMakePair(pProgress, pParent));
	connect(pProgress.data(), SIGNAL(Message(const QString&)), this, SLOT(OnAsyncMessage(const QString&)));
	connect(pProgress.data(), SIGNAL(Progress(int)), this, SLOT(OnAsyncProgress(int)));
	connect(pProgress.data(), SIGNAL(Finished()), this, SLOT(OnAsyncFinished()));

	m_pProgressDialog->OnStatusMessage(InitialMsg);
	if (bWait) {
		m_pProgressModal = true;
		m_pProgressDialog->exec(); // safe exec breaks the closing
		m_pProgressModal = false;
	}
	else
		SafeShow(m_pProgressDialog);

	if (pProgress->IsFinished()) // Note: since the operation runs asynchronously, it may have already finished, so we need to test for that
		OnAsyncFinished(pProgress.data());

	if (pProgress->IsCanceled())
		return CSbieStatus(SB_Canceled);
	return SB_OK;
}

void CSandMan::OnAsyncFinished()
{
	OnAsyncFinished(qobject_cast<CSbieProgress*>(sender()));
}

void CSandMan::OnAsyncFinished(CSbieProgress* pSender)
{
	auto Pair = m_pAsyncProgress.take(pSender);
	CSbieProgressPtr pProgress = Pair.first;
	if (pProgress.isNull())
		return;
	disconnect(pProgress.data() , SIGNAL(Finished()), this, SLOT(OnAsyncFinished()));

	SB_STATUS Status = pProgress->GetStatus();
	if(Status.IsError())
		CheckResults(QList<SB_STATUS>() << Status, Pair.second.data());

	if (m_pAsyncProgress.isEmpty()) {
		if(m_pProgressModal)
			m_pProgressDialog->close();
		else
			m_pProgressDialog->hide();
	}
}

void CSandMan::OnAsyncMessage(const QString& Text)
{
	m_pProgressDialog->OnStatusMessage(Text);
}

void CSandMan::OnAsyncProgress(int Progress)
{
	m_pProgressDialog->OnProgressMessage("", Progress);
}

void CSandMan::OnCancelAsync()
{
	foreach(auto Pair, m_pAsyncProgress)
		Pair.first->Cancel();
}

QString CSandMan::FormatError(const SB_STATUS& Error)
{
	//QString Text = Error.GetText();
	//if (!Text.isEmpty())
	//	return Text;

	QString Message;
	switch (Error.GetMsgCode())
	{
	case SB_Generic:		return tr("Error Status: 0x%1 (%2)").arg((quint32)Error.GetStatus(), 8, 16, QChar('0')).arg(
		(Error.GetArgs().isEmpty() || Error.GetArgs().first().toString().isEmpty()) ? tr("Unknown") : Error.GetArgs().first().toString().trimmed());
	case SB_Message:		Message = "%1"; break;
	case SB_NeedAdmin:		Message = tr("Administrator rights are required for this operation."); break;
	case SB_ExecFail:		Message = tr("Failed to execute: %1"); break;
	case SB_DriverFail:		Message = tr("Failed to connect to the driver"); break;
	case SB_ServiceFail:	Message = tr("Failed to communicate with Sandboxie Service: %1"); break;
	case SB_Incompatible:	Message = tr("An incompatible Sandboxie %1 was found. Compatible versions: %2"); break;
	case SB_PathFail:		Message = tr("Can't find Sandboxie installation path."); break;
	case SB_FailedCopyConf:	Message = tr("Failed to copy configuration from sandbox %1: %2"); break;
	case SB_AlreadyExists:  Message = tr("A sandbox of the name %1 already exists"); break;
	case SB_DeleteFailed:	Message = tr("Failed to delete sandbox %1: %2"); break;
	case SB_NameLenLimit:	Message = tr("The sandbox name can not be longer than 32 characters."); break;
	case SB_BadNameDev:		Message = tr("The sandbox name can not be a device name."); break;
	case SB_BadNameChar:	Message = tr("The sandbox name can contain only letters, digits and underscores which are displayed as spaces."); break;
	case SB_FailedKillAll:	Message = tr("Failed to terminate all processes"); break;
	case SB_DeleteProtect:	Message = tr("Delete protection is enabled for the sandbox"); break;
	case SB_DeleteNotEmpty:	Message = tr("All sandbox processes must be stopped before the box content can be deleted"); break;
	case SB_DeleteError:	Message = tr("Error deleting sandbox folder: %1"); break;
	case SB_RemNotStopped:	Message = tr("All processes in a sandbox must be stopped before it can be renamed."); break;
	//case SB_RemNotEmpty:	Message = tr("A sandbox must be emptied before it can be renamed."); break;
	case SB_DelNotEmpty:	Message = tr("A sandbox must be emptied before it can be deleted."); break;
	case SB_FailedMoveDir:	Message = tr("Failed to move directory '%1' to '%2'"); break;
	case SB_FailedMoveImage:Message = tr("Failed to move box image '%1' to '%2'"); break;
	case SB_SnapIsRunning:	Message = tr("This Snapshot operation can not be performed while processes are still running in the box."); break;
	case SB_SnapMkDirFail:	Message = tr("Failed to create directory for new snapshot"); break;
	case SB_SnapCopyDatFail:Message = tr("Failed to copy box data files"); break;
	case SB_SnapNotFound:	Message = tr("Snapshot not found"); break;
	case SB_SnapMergeFail:	Message = tr("Error merging snapshot directories '%1' with '%2', the snapshot has not been fully merged."); break;
	case SB_SnapRmDirFail:	Message = tr("Failed to remove old snapshot directory '%1'"); break;
	case SB_SnapIsShared:	Message = tr("Can't remove a snapshot that is shared by multiple later snapshots"); break;
	case SB_SnapDelDatFail:	Message = tr("Failed to remove old box data files"); break;
	case SB_NotAuthorized:	Message = tr("You are not authorized to update configuration in section '%1'"); break;
	case SB_ConfigFailed:	Message = tr("Failed to set configuration setting %1 in section %2: %3"); break;
	case SB_SnapIsEmpty:	Message = tr("Can not create snapshot of an empty sandbox"); break;
	case SB_NameExists:		Message = tr("A sandbox with that name already exists"); break;
	case SB_PasswordBad:	Message = tr("The config password must not be longer than 64 characters"); break;
	case SB_Canceled:		Message = tr("The operation was canceled by the user"); break;
	case SB_DeleteNoMount:	Message = tr("The content of an unmounted sandbox can not be deleted"); break;

	case SB_OtherError:		Message = tr("%1"); break;

	case SBX_7zNotReady:	Message = tr("Import/Export not available, 7z.dll could not be loaded"); break;
	case SBX_7zCreateFailed: Message = tr("Failed to create the box archive"); break;
	case SBX_7zOpenFailed:	Message = tr("Failed to open the 7z archive"); break;
	case SBX_7zExtractFailed: Message = tr("Failed to unpack the box archive"); break;
	case SBX_NotBoxArchive:	Message = tr("The selected 7z file is NOT a box archive"); break;
	case SBX_FailedCopyDir: Message = tr("Failed to copy directory '%1' to '%2'"); break;

	default:				return tr("Unknown Error Status: 0x%1").arg((quint32)Error.GetStatus(), 8, 16, QChar('0'));
	}

	int ArgIndex = 0;
	foreach(const QVariant& Arg, Error.GetArgs()) {
		QString Value = Arg.toString();
		if (Error.GetMsgCode() == SB_DeleteFailed && ArgIndex == 0)
			Value = GetBoxDisplayName(Value);
		Message = Message.arg(Value); // todo: make quint32 hex and so on
		ArgIndex++;
	}

	return Message;
}

void CSandMan::CheckResults(QList<SB_STATUS> Results, QWidget* pParent, bool bAsync)
{
	QStringList Errors;
	for (QList<SB_STATUS>::iterator I = Results.begin(); I != Results.end(); ++I) {
		if (I->IsError() && I->GetStatus() != OP_CANCELED)
			Errors.append(FormatError(*I));
	}

	if (bAsync) {
		foreach(const QString &Error, Errors)
			theGUI->OnLogMessage(Error, true);
	}
	else if (Errors.count() == 1)
		QMessageBox::warning(pParent ? pParent : this, tr("Sandboxie-Plus - Error"), Errors.first());
	else if (Errors.count() > 1) {
		CMultiErrorDialog Dialog("Sandboxie-Plus", tr("Operation failed for %1 item(s).").arg(Errors.size()), Errors, pParent ? pParent : this);
		theGUI->SafeExec(&Dialog);
	}
}

void CSandMan::OnBoxAssistant()
{
	CBoxAssistant* pWizard = new CBoxAssistant(this);
    pWizard->setAttribute(Qt::WA_DeleteOnClose);
    SafeShow(pWizard);
}

void CSandMan::TryFix(quint32 MsgCode, const QStringList& MsgData, const QString& ProcessName, const QString& BoxName)
{
#ifdef _WIN32
	SetWindowPos((HWND)m_pPopUpWindow->winId(), HWND_NOTOPMOST , 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#endif

	ShowMessageAssistant(MsgCode, MsgData, ProcessName, BoxName);
}

void CSandMan::ShowMessageAssistant(quint32 MsgCode, const QStringList& MsgData, const QString& ProcessName, const QString& BoxName)
{
	QPointer<CBoxAssistant> pWizard = new CBoxAssistant(this);
	pWizard->TryFix(MsgCode, MsgData, ProcessName, BoxName);
    pWizard->setAttribute(Qt::WA_DeleteOnClose);
    SafeShow(pWizard);
	QTimer::singleShot(100, this, [pWizard]() {
		if (pWizard) {
			pWizard->setWindowState((pWizard->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
#ifdef _WIN32
			SetForegroundWindow((HWND)pWizard->winId());
#else
			pWizard->activateWindow();
			pWizard->raise();
#endif
			//SetWindowPos((HWND)pWizard->winId(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
			//QThread::msleep(10);
			//SetWindowPos((HWND)pWizard->winId(), HWND_NOTOPMOST , 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		}
	});
}

bool CSandMan::IsFollowingDocumentation() const
{
	return m_pDocumentationWindow && m_pDocumentationWindow->IsFollowing();
}

CDocumentationWindow* CSandMan::GetDocumentationWindow()
{
	if (!m_pDocumentationWindow)
		m_pDocumentationWindow = new CDocumentationWindow();
	return m_pDocumentationWindow.data();
}

#ifndef DEFAULT_DOCUMENTATION_SOURCE
// Build default: 0 for GitHub Pages, 1 for the Sandboxie-Plus website.
#define DEFAULT_DOCUMENTATION_SOURCE 0
#endif

static const QUrl GitHubDocumentation("https://sandboxie-plus.github.io/sandboxie-docs/");
static const QUrl WebsiteDocumentation("https://sandboxie-plus.com/sandboxie/");

static bool UseDocumentationWebsite()
{
	const int source = theConf->GetInt("Options/DocumentationOnlineSource", 0);
	return source == 1 || (source != 2 && DEFAULT_DOCUMENTATION_SOURCE == 1);
}

QUrl CSandMan::OnlineDocumentationUrl(const QString& path, const QString& fragment, const QString& setting)
{
	const bool website = UseDocumentationWebsite();
	QUrl url = website ? WebsiteDocumentation : GitHubDocumentation;
	QString article = path;
	if (article.endsWith(".md", Qt::CaseInsensitive))
		article.chop(3);
	if (website)
		article = article.section('/', -1).toLower();
	if (!article.isEmpty())
		url.setPath(url.path() + article + "/");
	else if (!setting.isEmpty()) {
		QUrlQuery query;
		query.addQueryItem(website ? "s" : "q", setting.startsWith("Template_") ? QString("Template") : setting);
		url.setQuery(query);
	}
	url.setFragment(fragment);
	return url;
}

void CSandMan::OpenOnlineDocumentation(const QString& path, const QString& fragment, const QString& setting)
{
	// Explicit online navigation must not re-enter the documentation preference.
	const QUrl url = OnlineDocumentationUrl(path, fragment, setting);
	if (url.isEmpty())
		return;
#ifndef _WIN32
	// QDesktopServices calls our HTTPS handler synchronously before opening the system browser.
	m_OnlineDocumentationTarget = url;
#endif
	OpenBrowser(url, nullptr);
#ifndef _WIN32
	m_OnlineDocumentationTarget.clear();
#endif
}

bool CSandMan::DocumentationName(const QUrl& url, QString& name)
{
	if (!url.isValid() || !url.userInfo().isEmpty() || url.port() != -1)
		return false;

	name = url.path();
	if (url.hasQuery()) {
		// Only the New Sandbox wizard's legacy link maps to this offline article.
		if (url != QUrl("https://sandboxie-plus.com/go.php?to=sbie-delete-v2"))
			return false;
		name = "Content/Delete-V2";
	} else {
		const bool internal = url.scheme() == "sbie" && url.host() == "docs";
		const bool web = url.scheme() == "https" || url.scheme() == "http";
		const bool github = web && url.host() == GitHubDocumentation.host() && name.startsWith(GitHubDocumentation.path());
		const bool website = web && url.host() == WebsiteDocumentation.host() && name.startsWith(WebsiteDocumentation.path());
		if (internal) {
			if (name == "/check" || name == "/installer" || name == "/apply")
				return false;
			name.remove(0, 1);
		} else if (github || website)
			name.remove(0, (github ? GitHubDocumentation : WebsiteDocumentation).path().size());
		else
			return false;

		if (name.endsWith('/'))
			name.chop(1);
		if (name.endsWith(".html"))
			name.chop(5);
		if (name.isEmpty())
			return true;
		const bool qualified = name.startsWith("Content/") || name.startsWith("PlusContent/");
		if ((github && !qualified) || (website && qualified) || name.count('/') != (qualified ? 1 : 0))
			return false;
		const QString stem = name.section('/', -1);
		if (stem.isEmpty() || stem.contains('.') || stem.contains('\\'))
			return false;
	}

	return true;
}

bool CSandMan::RouteDocumentation(const QUrl& url)
{
	QString name;
	if (!DocumentationName(url, name))
		return false;

	auto openOnline = [&]() {
		// A flat legacy link needs the archive to recover its directory and original case.
		QString path = name;
		if (!name.isEmpty() && !name.contains('/') && !UseDocumentationWebsite())
			path = GetDocumentation()->ResolvePage(name);
		OpenOnlineDocumentation(path, url.fragment(), name);
		return true;
	};
	switch (ChooseDocumentationTarget()) {
	case DocumentationTarget::Online: return openOnline();
	case DocumentationTarget::Cancel: return true;
	case DocumentationTarget::Offline: break;
	}

	const bool metadataOnly = GetDocumentationSource() == MetadataOnly;
	if (name.isEmpty() && (metadataOnly || GetDocumentation()->IsOpen())) {
		GetDocumentationWindow()->ShowDocumentation(true);
		return true;
	}
	CDocumentation* docs = GetDocumentation();
	const QString path = docs->ResolvePage(name);
	if (metadataOnly) {
		// A guide can share a name with a setting. Prefer the pack's explicit association.
		const QString key = path.isEmpty() ? name.section('/', -1) : docs->PageEntry(path).value("documents").toString();
		SettingInfo info;
		if (!key.isEmpty() && CIniHighlighter::EnsureSettingsLoaded() && CIniHighlighter::GetSettingInfo(key, &info)) {
			GetDocumentationWindow()->ShowSetting(info.name.isEmpty() ? key : info.name, 0, true, url.fragment());
			return true;
		}
	}
	if (!path.isEmpty() && GetDocumentationWindow()->ShowPage(path, url.fragment()))
		return true;
	if (theConf->GetBool("Options/DocumentationOnlineFallback", true))
		return openOnline();
	QMessageBox::information(QApplication::activeWindow(), tr("Documentation"),
		tr("This documentation is not available offline."));
	return true;
}

CSandMan::DocumentationTarget CSandMan::ChooseDocumentationTarget()
{
	const int mode = theConf->GetInt("Options/DocumentationMode", 0);
	if (mode == 2) {
		QMessageBox box(QMessageBox::Question, tr("Documentation"), tr("Where do you want to open this documentation?"),
			QMessageBox::Cancel, QApplication::activeWindow());
		QPushButton* offline = box.addButton(tr("Built-in Browser"), QMessageBox::AcceptRole);
		QPushButton* online = box.addButton(tr("Online"), QMessageBox::ActionRole);
		box.exec();
		if (box.clickedButton() == online)
			return DocumentationTarget::Online;
		if (box.clickedButton() != offline)
			return DocumentationTarget::Cancel;
	} else if (mode != 1)
		return DocumentationTarget::Online;
	return DocumentationTarget::Offline;
}

CSandMan::DocumentationSource CSandMan::GetDocumentationSource() const
{
	const int source = theConf->GetInt("Options/DocumentationSource", CombinedSource);
	return source == DocumentationOnly || source == MetadataOnly ? DocumentationSource(source) : CombinedSource;
}

void CSandMan::SetDocumentationLanguage(const QString& language, bool interfaceChanged)
{
	if (language != theConf->GetString("Options/DocumentationLanguage"))
		theConf->SetValue("Options/DocumentationLanguage", language);
	else if (!interfaceChanged || !language.isEmpty())
		return;
	emit DocumentationChanged(false);
}

void CSandMan::ReloadDocumentation()
{
	if (m_Documentation)
		m_Documentation->Close();
	GetDocumentation();
	emit DocumentationChanged(true);
}

void CSandMan::SetDocumentationSource(int source)
{
	if (source < CombinedSource || source > MetadataOnly || source == GetDocumentationSource())
		return;
	theConf->SetValue("Options/DocumentationSource", source);
	emit DocumentationSourceChanged(source);
}

void CSandMan::OpenSettingDocumentation(const QString& name, char context, bool activate)
{
	const DocumentationTarget target = ChooseDocumentationTarget();
	if (target == DocumentationTarget::Cancel)
		return;
	if (target == DocumentationTarget::Offline) {
		GetDocumentationWindow()->ShowSetting(name, context, activate);
		return;
	}
	OpenOnlineDocumentation(CDocumentationWindow::SettingPage(GetDocumentation(), name), QString(), name.section('=', 0, 0));
}

void CSandMan::OpenUrl(QUrl url)
{
	if (url != m_OnlineDocumentationTarget && RouteDocumentation(url))
		return;
	QString scheme = url.scheme();
	QString host = url.host();
	QString path = url.path();
	QString query = url.query();

	if (host == "sandboxie-plus.com" && path == "/go.php") {
#ifdef PRODUCT_WINEBOXIE
		// Wineboxie's targets of the redirect are named wbie-..., where Sandboxie's are sbie-...
		if (query.startsWith("to=sbie-"))
			query.replace(0, 8, "to=wbie-");
		query.replace("&to=sbie-", "&to=wbie-");
#endif
		query += "&language=" + QLocale::system().name();
		url.setQuery(query);
	}

	if (scheme == "addon") {
		m_AddonManager->TryInstallAddon(host, qobject_cast<QWidget*>(sender()));
		return;
	}

	if (scheme == "sbie") {
		if (path == "/check")
			m_pUpdater->CheckForUpdates(true);
		else if (path == "/installer")
			m_pUpdater->RunInstaller(false);
		else if (path == "/apply")
			m_pUpdater->ApplyUpdate(COnlineUpdater::eFull, false);
		else {
			QUrl online = WebsiteDocumentation;
			online.setPath(online.path().chopped(1) + path);
			if (host == "docs" && url.hasFragment())
				online.setFragment(url.fragment());
			OpenUrl(online);
		}
		return;
	}

	OpenBrowser(url, nullptr);
}

void CSandMan::OpenMessageDocumentation(const SSbieMsg& msg)
{
	if (msg.MsgCode)
		OpenMessageLink(MakeSbieMsgLink(msg.MsgCode, msg.MsgData, msg.ProcessName), msg);
}

// Return false only when the caller should open its original online link.
bool CSandMan::HandleMessageDocumentation(quint32 code)
{
	const DocumentationTarget target = ChooseDocumentationTarget();
	if (target == DocumentationTarget::Cancel)
		return true;
	if (target == DocumentationTarget::Offline) {
		CDocumentation* docs = GetDocumentation();
		const QString topic = QString("SBIE%1").arg(code & 0xFFFF);
		const QString path = docs->ResolvePage(topic);
		if (!path.isEmpty() && GetDocumentationWindow()->ShowPage(path, QString()))
			return true;
		if (!theConf->GetBool("Options/DocumentationOnlineFallback", true)) {
			if (docs->IsOpen() && GetDocumentationWindow()->ShowMessageIndex(topic))
				return true;
			QMessageBox::information(QApplication::activeWindow(), tr("Documentation"),
				docs->IsOpen() ? tr("%1 and the SBIE message index are not available offline.").arg(topic)
					: tr("The offline documentation package is unavailable. Cannot open %1.").arg(topic));
			return true;
		}
	}
	return false;
}

void CSandMan::OpenWizardMessageDocumentation(quint32 code, QString link)
{
	// The wizard is already troubleshooting this message. Do not offer to start another one.
	if (code && !link.isEmpty() && !HandleMessageDocumentation(code))
		OpenUrl(link);
}

void CSandMan::OpenMessageLink(QString link, SSbieMsg msg)
{
	// Keep a copy of the message across modal prompts; its log row may be evicted.
	if (link.isEmpty() || HandleMessageDocumentation(msg.MsgCode))
		return;

	// Only generated message documentation links carry a troubleshooting context.
	QUrl url(link);
	QUrlQuery query(url);
	query.addQueryItem("language", QLocale::system().name());
	url.setQuery(query);
	OpenBrowser(url, &msg);
}

void CSandMan::OpenBrowser(QUrl url, const SSbieMsg* msg)
{
#ifndef _WIN32
	// in the browser of this system; a box has none of its own to offer
	QDesktopServices::openUrl(url);
#else
	int iSandboxed = theConf->GetInt("Options/OpenUrlsSandboxed", 2);

	if (iSandboxed == 2)
	{
		bool bCheck = false;
		//QString Message = tr("Do you want to open %1 in a sandboxed (yes) or unsandboxed (no) Web browser?").arg(url.toString());
		//QDialogButtonBox::StandardButton Ret = CCheckableMessageBox::question(this, "Sandboxie-Plus", Message , tr("Remember choice for later."),
		//	&bCheck, QDialogButtonBox::Yes | QDialogButtonBox::No | QDialogButtonBox::Cancel, QDialogButtonBox::Yes, QMessageBox::Question);

		CCheckableMessageBox mb(this);
		mb.setWindowTitle("Sandboxie-Plus");
		mb.setIconPixmap(QMessageBox::standardIcon(QMessageBox::Question));
		mb.setText(tr("Do you want to open %1 in a sandboxed or unsandboxed Web browser?").arg(url.toString()));
		mb.setCheckBoxText(tr("Remember choice for later."));
		mb.setChecked(bCheck);
		mb.setStandardButtons(QDialogButtonBox::Yes | QDialogButtonBox::No | QDialogButtonBox::Cancel);
		mb.button(QDialogButtonBox::Yes)->setText(tr("Sandboxed"));
		mb.button(QDialogButtonBox::No)->setText(tr("Unsandboxed"));
		QPushButton* fix = nullptr;
		if (msg && CanTroubleshoot(*msg)) {
			fix = mb.addButton(tr("Troubleshoot..."), QDialogButtonBox::ActionRole);
			connect(fix, &QPushButton::clicked, &mb, &QDialog::accept);
			fix->setIcon(GetIcon("FirstAid"));
		}
		mb.setDefaultButton(QDialogButtonBox::Yes);
		mb.exec();
		if (fix && mb.clickedButton() == fix) {
			TroubleshootMessage(*msg);
			return;
		}
		bCheck = mb.isChecked();
		QDialogButtonBox::StandardButton Ret = mb.clickedStandardButton();

		if (Ret != QDialogButtonBox::Yes && Ret != QDialogButtonBox::No) return;
		iSandboxed = Ret == QDialogButtonBox::Yes ? 1 : 0;
		if(bCheck) theConf->SetValue("Options/OpenUrlsSandboxed", iSandboxed);
	}

	if (iSandboxed) RunSandboxed(QStringList(url.toString()));
	else ShellExecuteW(MainWndHandle, NULL, url.toString().toStdWString().c_str(), NULL, NULL, SW_SHOWNORMAL);
#endif
}

bool CSandMan::IsWFPEnabled() const
{
	return (g_FeatureFlags & CBoxAPI::eSbieFeatureWFP) != 0;
}

QString CSandMan::GetVersion(bool bWithUpdates)
{
	QString Version = QString::number(VERSION_MJR) + "." + QString::number(VERSION_MIN) + "." + QString::number(VERSION_REV);
	if (bWithUpdates) {
		int iUpdate = COnlineUpdater::GetCurrentUpdate();
		if (iUpdate)
			Version += QChar('a' + (iUpdate - 1));
	}
#if VERSION_UPD > 0
	else
		Version += QChar('a' + VERSION_UPD - 1);
#endif
	return Version;
}

void CSandMan::SetUITheme()
{
	m_ThemeUpdatePending = false;


	bool bDark;
	int iDark = theConf->GetInt("Options/UseDarkTheme", 2);
	if (iDark == 2) {
		QSettings settings("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", QSettings::NativeFormat);
		bDark = (settings.value("AppsUseLightTheme") == 0);
	} else
		bDark = (iDark == 1);

	if (bDark)
		QApplication::setPalette(m_DarkPalett);
	else
		QApplication::setPalette(m_DefaultPalett);
	m_DarkTheme = bDark;


	bool bFusion;
	int iFusion = theConf->GetInt("Options/UseFusionTheme", 2);
	if (iFusion == 2)
		bFusion = bDark;
	else
		bFusion = (iFusion == 1);

	if (bFusion)
		QApplication::setStyle(QStyleFactory::create("Fusion"));
	else {
		int iViewMode = theConf->GetInt("Options/ViewMode", 1);
		QApplication::setStyle(QStyleFactory::create((bDark || iViewMode == 2) ? "Windows" : m_DefaultStyle));
	}
	// Application wide, so every menu gets it - the main menu bar, the box
	// context menus and the tray.
	QApplication::setStyle(new KeepSubMenusVisibleStyle(new CheckableMenuItemStyle(new CustomTabStyle(QApplication::style()))));


	CTreeItemModel::SetDarkMode(bDark);
	//CListItemModel::SetDarkMode(bDark); // not used
	CPopUpWindow::SetDarkMode(bDark);
	CPanelView::SetDarkMode(bDark);
	CFinder::SetDarkMode(bDark);


	QFont font = QApplication::font();
	QString customFontStr = theConf->GetString("UIConfig/UIFont", "");
	if (customFontStr != "") {
		font.setFamily(customFontStr);
		QApplication::setFont(font);
	}
	double newFontSize = m_DefaultFontSize * theConf->GetInt("Options/FontScaling", 100) / 100.0;
	if (newFontSize != font.pointSizeF()) {
		font.setPointSizeF(newFontSize);
		QApplication::setFont(font);
	}

#if defined(Q_OS_WIN)
	foreach(QWidget * pWidget, QApplication::topLevelWidgets())
	{
		if (pWidget->isVisible())
			SetTitleTheme((HWND)pWidget->winId());
	}
#endif
}

#ifdef _WIN32 // Windows only: the title bar's theme
void CSandMan::SetTitleTheme(const HWND& hwnd)
{
	static const int CurrentVersion = QSettings("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
												QSettings::NativeFormat).value("CurrentBuild").toInt();
	if (CurrentVersion < 17763) // Windows 10 1809 -
		return;

	HMODULE dwmapi = GetModuleHandleW(L"dwmapi.dll");
	if (dwmapi)
	{
		typedef HRESULT(WINAPI* P_DwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
		P_DwmSetWindowAttribute pDwmSetWindowAttribute = reinterpret_cast<P_DwmSetWindowAttribute>(GetProcAddress(dwmapi, "DwmSetWindowAttribute"));
		if (pDwmSetWindowAttribute)
		{
#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE_BEFORE_20H1
#define DWMWA_USE_IMMERSIVE_DARK_MODE_BEFORE_20H1 19
#endif
#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
			BOOL bDark = m_DarkTheme;
			pDwmSetWindowAttribute(hwnd,
				CurrentVersion >= 18985 ? DWMWA_USE_IMMERSIVE_DARK_MODE : DWMWA_USE_IMMERSIVE_DARK_MODE_BEFORE_20H1,
				&bDark,
				sizeof(bDark));
		}
	}
}
#endif

void CSandMan::UpdateTheme()
{
	if (!m_ThemeUpdatePending)
	{
		m_ThemeUpdatePending = true;
		QTimer::singleShot(500, this, SLOT(SetUITheme()));
	}
}

#ifdef _WIN32 // Windows only: the title bar's theme
void CSandMan::UpdateTitleTheme(const HWND& hwnd)
{
	SetTitleTheme(hwnd);
}
#endif

void CSandMan::LoadLanguage()
{
	m_Language = theConf->GetString("Options/UiLanguage");
	if(m_Language.isEmpty())
		m_Language = QLocale::system().name();

	if (m_Language.compare("native", Qt::CaseInsensitive) == 0)
#ifdef _DEBUG
		m_Language = "en";
#else
		m_Language.clear();
#endif

#ifdef _WIN32
	m_LanguageId = LocaleNameToLCID(m_Language.toStdWString().c_str(), 0);
#else
	m_LanguageId = 0;	// a Windows language number
#endif
	if (!m_LanguageId)
		m_LanguageId = 1033; // default to English

	QString translationFile = m_Language;
	Qt::LayoutDirection layoutDir = QLocale(m_Language).textDirection();

	if (m_Language.compare("ar_MA", Qt::CaseInsensitive) == 0 || m_Language.compare("ar-MA", Qt::CaseInsensitive) == 0) {
		translationFile = "ar";         // Load standard Arabic translation
		layoutDir = Qt::LeftToRight;    // But force LTR layout
	}

	LoadLanguage(translationFile, "sandman", 0);
	LoadLanguage(translationFile, "qt", 1);

	qApp->setLayoutDirection(layoutDir);

	QTreeViewEx::m_ResetColumns = tr("Reset Columns");
	CPanelView::m_CopyCell = tr("Copy Cell");
	CPanelView::m_CopyRow = tr("Copy Row");
	CPanelView::m_CopyPanel = tr("Copy Panel");
	CFinder::m_CaseInsensitive = tr("Case Sensitive");
	CFinder::m_RegExpStr = tr("RegExp");
	CFinder::m_Highlight = tr("Highlight");
	CFinder::m_CloseStr = tr("Close");
	CFinder::m_FindStr = tr("&Find ...");
	CFinder::m_AllColumns = tr("All columns");
}

void CSandMan::LoadLanguage(const QString& Lang, const QString& Module, int Index)
{
	BrandRemoveTranslation(&m_Translator[Index]);
	if (Index == 0)
		BrandSetLanguage(QString(), QString());

	QString LangDir;
	if (LoadTranslation(m_Translator[Index], Lang, Module, &LangDir))
		BrandAddTranslation(&m_Translator[Index]);
	if (Index == 0)
		BrandSetLanguage(Lang, LangDir);
}

bool CSandMan::LoadTranslation(QTranslator& translator, const QString& Lang, const QString& Module, QString* pLangDir)
{
	if (Lang.isEmpty())
		return false;

	QString LangAux = Lang; // Short version as fallback
	LangAux.truncate(LangAux.lastIndexOf('_'));

	QString LangDir;
	C7zFileEngineHandler LangFS("lang", this);
	if (LangFS.Open(QApplication::applicationDirPath() + "/translations.7z"))
		LangDir = LangFS.Prefix() + "/";
	else
		LangDir = QApplication::applicationDirPath() + "/translations/";

	if (pLangDir)
		*pLangDir = LangDir;

	QString LangPath = LangDir + Module + "_";
	bool bAux = false;
	if (QFile::exists(LangPath + Lang + ".qm") || (bAux = QFile::exists(LangPath + LangAux + ".qm")))
		return translator.load(LangPath + (bAux ? LangAux : Lang) + ".qm", LangDir);
	return false;
}

void CSandMan::OnHelp()
{
	// On Windows OpenUrl asks whether to open the page in a sandbox, these
	// pages have always been opened without asking.
#ifdef _WIN32
	auto Open = [](const QUrl& Url) { QDesktopServices::openUrl(Url); };
#else
	auto Open = [this](const QUrl& Url) { OpenUrl(Url); };
#endif

	//if (sender() == m_pSupport)
	//	QDesktopServices::openUrl(QUrl("https://sandboxie-plus.com/go.php?to=donate"));
	//else
	if (sender() == m_pContribution)
		Open(QUrl("https://sandboxie-plus.com/go.php?to=sbie-contribute"));
	else if (sender() == m_pManual)
		OpenOnlineDocumentation(QString(), QString());
	else if (sender() == m_pForum)
		Open(QUrl("https://sandboxie-plus.com/go.php?to=sbie-forum"));
	else
		Open(QUrl("https://sandboxie-plus.com/go.php?to=patreon"));
}

void CSandMan::OnAbout()
{
	if (sender() == m_pAbout)
	{
		if ((QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier) != 0){
			CheckSupport();
			return;
		}

		QString AboutCaption = tr(
			"<h3>About Sandboxie-Plus</h3>"
			"<p>Version %1</p>"
			"<p>" MY_COPYRIGHT_STRING "</p>"
		).arg(theGUI->GetVersion(true));

		QString CertInfo;
		if (!g_Certificate.isEmpty())
			CertInfo = tr("This copy of Sandboxie-Plus is certified for: %1").arg(GetArguments(g_Certificate, '\n', ':').value("NAME"));
		else
			CertInfo = tr("Sandboxie-Plus is free for personal and non-commercial use.");

		QString SbiePath = theAPI->GetSbiePath();

#ifndef _WIN32
		// No driver, service or dll of Sandboxie here, nor its feature flags
		QString AboutText = tr(
			"Sandboxie-Plus is an open source continuation of Sandboxie.<br />"
			"Visit <a href=\"https://sandboxie-plus.com\">sandboxie-plus.com</a> for more information.<br />"
			"<br />"
			"%2<br />"
			"<br />"
			"Installation: %1<br />"
			"<br />"
			"Icons from <a href=\"https://icons8.com\">icons8.com</a>"
		).arg(SbiePath).arg(CertInfo);
#else
		QString AboutText = tr(
			"Sandboxie-Plus is an open source continuation of Sandboxie.<br />"
			"Visit <a href=\"https://sandboxie-plus.com\">sandboxie-plus.com</a> for more information.<br />"
			"<br />"
			"%2<br />"
			"<br />"
			"Features: %3<br />"
			"<br />"
			"Installation: %1<br />"
			"SbieDrv.sys: %4<br /> SbieSvc.exe: %5<br /> SbieDll.dll: %6<br />"
			"<br />"
			"Icons from <a href=\"https://icons8.com\">icons8.com</a>"
		).arg(SbiePath).arg(CertInfo).arg(theAPI->GetFeatureStr())
		.arg(GetProductVersion(SbiePath + "\\SbieDrv.sys")).arg(GetProductVersion(SbiePath + "\\SbieSvc.exe")).arg(GetProductVersion(SbiePath + "\\SbieDll.dll"));
#endif

		QMessageBox *msgBox = new QMessageBox(this);
		msgBox->setAttribute(Qt::WA_DeleteOnClose);
		msgBox->setWindowTitle(tr("About Sandboxie-Plus"));
		msgBox->setText(AboutCaption);
		msgBox->setInformativeText(AboutText);

		QIcon ico(BrandAppIcon());

		QPixmap pix(128, 160);
		pix.fill(Qt::transparent);

		QPainter painter(&pix);
		painter.drawPixmap(0, 0, ico.pixmap(128, 128));

		if (g_CertInfo.active)
		{
			//painter.setPen(Qt::blue);
			//painter.drawRect(0, 0, 127, 159);

			QFont font;
			font.fromString("Cooper Black");
			//font.setItalic(true);

			font.setPointSize(12);
			painter.setFont(font);
			painter.setPen(CSettingsWindow::GetCertColor());

			QString Type = CSettingsWindow::GetCertType();
			QSize TypeSize = QFontMetrics(painter.font()).size(Qt::TextSingleLine, Type);
			//painter.drawText((128 - TypeSize.width()) / 2, 128, TypeSize.width(), TypeSize.height(), 0, Type);
			painter.drawText(0, 128 - 8, 128, TypeSize.height(), Qt::AlignHCenter, Type);

			if (g_CertInfo.level != eCertMaxLevel && g_CertInfo.level != eCertStandard) {

				font.setPointSize(10);
				painter.setFont(font);
				painter.setPen(Qt::black);

				QString Level = CSettingsWindow::GetCertLevel();
				painter.drawText(0, 128 + 8, 120, TypeSize.height(), Qt::AlignRight, Level);
			}
		}

		msgBox->setIconPixmap(pix);

		SafeExec(msgBox);
	}
	else if (sender() == m_pAboutQt)
		QMessageBox::aboutQt(this);
}

// Make sure that QPlatformTheme strings won't be marked as vanished in all .ts files, even after running lupdate

static const char* platform_strings[] = {
QT_TRANSLATE_NOOP("QPlatformTheme", "OK"),
QT_TRANSLATE_NOOP("QPlatformTheme", "Apply"),
QT_TRANSLATE_NOOP("QPlatformTheme", "Cancel"),
QT_TRANSLATE_NOOP("QPlatformTheme", "&Yes"),
QT_TRANSLATE_NOOP("QPlatformTheme", "&No"),
};

// Make sure that CSandBox strings won't be marked as vanished in all .ts files, even after running lupdate

static const char* CSandBox_strings[] = {
QT_TRANSLATE_NOOP("CSandBox", "Waiting for folder: %1"),
QT_TRANSLATE_NOOP("CSandBox", "Deleting folder: %1"),
QT_TRANSLATE_NOOP("CSandBox", "Merging folders: %1 &gt;&gt; %2"),
QT_TRANSLATE_NOOP("CSandBox", "Finishing Snapshot Merge..."),
};


#ifdef _WIN32
#include "SbieFindWnd.cpp"
#endif

std::wstring g_SlotName;
#ifdef _WIN32
HANDLE g_MailThread = NULL;
wchar_t g_MyName[MAX_COMPUTERNAME_LENGTH + 1];
#endif
bool g_MailRun = false;
quint64 g_LastSlotScan = 0;
std::map<std::wstring, quint64> g_CertUsers;
std::mutex g_CertUsersLock;
int g_CertAmount = 0;

// The seats of a certificate (AMOUNT): the instances on the network that use
// the same one are counted through a mailslot. Windows only, and by decision,
// not for want of a port (2026-12-07): on Linux a certificate's seats are not
// counted. On Windows it is best effort too, mailslots being deprecated.
// CountSeats() is 0 there and g_CertAmount stays 0, so nothing ever exceeds.
void SlotSend(const std::wstring& message)
{
#ifdef _WIN32 // Windows only, see above SlotSend
	std::wstring strSlotName = L"\\\\*\\mailslot\\" + g_SlotName;
    HANDLE hSlot = CreateFileW(strSlotName.c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ,
        (LPSECURITY_ATTRIBUTES) NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        (HANDLE) NULL);
    if (hSlot == INVALID_HANDLE_VALUE)
    {
		//GetLastError();
		return;
    }

    DWORD cbWritten;
	WriteFile(hSlot, message.c_str(), (DWORD)(message.size() + 1) * sizeof(wchar_t), &cbWritten, NULL);

	CloseHandle(hSlot);
#endif
}

void CleanUpSeats()
{
#ifdef _WIN32 // Windows only, see above SlotSend
	std::lock_guard<std::mutex> lock(g_CertUsersLock);

	for (auto I = g_CertUsers.begin(); I != g_CertUsers.end();) {
		if (I->second + 10 * 1000 < g_LastSlotScan)
			I = g_CertUsers.erase(I);
		else
			++I;
	}
#endif
}

void ScanForSeats()
{
#ifdef _WIN32 // Windows only, see above SlotSend
	if (g_LastSlotScan + 5 * 1000 < GetTickCount64())
		SlotSend(L"?");
#endif
}

int CountSeats()
{
#ifdef _WIN32 // Windows only, see above SlotSend
	std::lock_guard<std::mutex> lock(g_CertUsersLock);
	return g_CertUsers.size();
#else
	return {};
#endif
}

#ifdef _WIN32 // Windows only, see above SlotSend
DWORD WINAPI MailThreadFunc(LPVOID lpParam)
{
	std::wstring strSlotName = L"\\\\.\\mailslot\\" + g_SlotName;
	HANDLE hSlot = CreateMailslotW(strSlotName.c_str(),
        0,                             // no maximum message size
        MAILSLOT_WAIT_FOREVER,         // no time-out for operations
        (LPSECURITY_ATTRIBUTES) NULL); // default security
    if (hSlot == INVALID_HANDLE_VALUE)  {
        //GetLastError()
        return FALSE;
    }

	ScanForSeats();

	int EvalCounter = 0;

	while (g_MailRun)
	{
		DWORD cbMessage;
		DWORD dwMessageCount;
		if(!GetMailslotInfo(hSlot, // mailslot handle
			(LPDWORD)NULL,         // no maximum message size
			&cbMessage,            // size of next message
			&dwMessageCount,       // number of messages
			(LPDWORD)NULL))        // no read time-out
		{
			//GetLastError();
			continue;
		}

		if (cbMessage == MAILSLOT_NO_MESSAGE)
		{
			if (EvalCounter && --EvalCounter == 0) {
				if (CountSeats() > g_CertAmount) {
					QTimer::singleShot(0, theGUI, []() {
						if(!CSupportDialog::ShowDialog())
							CSandMan::RequestQuit();
					});
				}
			}

			//printf("Waiting for a message...\n");
			Sleep(100);
			continue;
		}

		DWORD cbRead;
		wchar_t* lpszBuffer = (wchar_t*)GlobalAlloc(GPTR, (cbMessage + 1) * sizeof(wchar_t));
		if (ReadFile(hSlot, lpszBuffer, cbMessage, &cbRead, NULL))
		{
			lpszBuffer[cbRead/sizeof(wchar_t)] = L'\0';
			if (_wcsicmp(lpszBuffer, L"?") == 0)
			{
				if (g_LastSlotScan + 10 * 1000 < GetTickCount64()) {
					CleanUpSeats();
					g_LastSlotScan = GetTickCount64();
					if(g_CertAmount)
						EvalCounter = 30; // 3 sec
				}

				SlotSend(g_MyName);
			}
			else
			{
				std::lock_guard<std::mutex> lock(g_CertUsersLock);
				g_CertUsers[lpszBuffer] = GetTickCount64();
			}
		}
		GlobalFree((HGLOBAL)lpszBuffer);
	}

	return TRUE;
}
#endif

void InitCertSlot()
{
#ifdef _WIN32 // Windows only, see above SlotSend
	DWORD dwSize = ARRSIZE(g_MyName);
	GetComputerNameW(g_MyName, &dwSize);

	if (g_MailRun) {
		g_MailRun = false;
		if (WaitForSingleObject(g_MailThread, 10 * 1000) != WAIT_OBJECT_0)
			TerminateThread(g_MailThread, -2);
		g_MailThread = NULL;
	}

	auto CertData = GetArguments(g_Certificate, L'\n', L':');
	QString UpdateKey = CertData.value("UPDATEKEY");
	g_SlotName = L"sbie-plus_" + UpdateKey.toStdWString();
	g_CertAmount = CertData.value("AMOUNT").toInt();

	g_MailRun = true;
	g_MailThread = CreateThread(NULL, 0, MailThreadFunc, NULL, 0, NULL);
#endif
}