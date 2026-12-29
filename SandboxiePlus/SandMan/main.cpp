#include "stdafx.h"
#include "../version.h"
#include "Brand.h"
#include "SandMan.h"
#include <QtWidgets/QApplication>
#include "BoxBackend.h"
#include "../QtSingleApp/src/qtsingleapplication.h"
#include "../QSbieAPI/SbieUtils.h"
#include "../MiscHelpers/Common/Common.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include "./Windows/SettingsWindow.h"
#include "./Wizards/SetupWizard.h"
#include "./Helpers/WinAdmin.h"
#ifdef _WIN32
#include "./Helpers/MiniDumpFilter.h"
#endif
#include <QThread>
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
#include <QtCore/private/qcoreapplication_p.h>
#endif

CSettings* theConf = NULL;

QString g_PendingMessage;

int main(int argc, char *argv[])
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
	// Qt treats the first thread that touches its per-thread data as the "main thread".
	// Global QObjects in our DLLs (e.g. the QLibrary inside MiscHelpers' theArc) are constructed
	// during DLL initialization, which runs on whichever thread initializes the process. When
	// third-party code (e.g. the r77 rootkit) injects a remote thread into our still-suspended
	// process, that thread does the loader initialization and Qt adopts it as the main thread.
	// QThread::isMainThread() then returns false for the real main thread and the QApplication
	// constructor crashes in qwindows (QPixmap's thread check calls into the not yet set
	// platform integration). Re-establish this thread as Qt's main thread before creating the app.
	QThread* pCurThread = QThread::currentThread(); // adopts this thread if not yet known to Qt
	if (!QThread::isMainThread()) {
		QCoreApplicationPrivate::theMainThread.storeRelease(pCurThread);
		QCoreApplicationPrivate::theMainThreadId.storeRelaxed(QThread::currentThreadId());
	}
#endif

	srand(QDateTime::currentDateTimeUtc().toSecsSinceEpoch());

#ifdef _WIN32
	wchar_t szPath[MAX_PATH];
	GetModuleFileNameW(NULL, szPath, ARRAYSIZE(szPath));
	*wcsrchr(szPath, L'\\') = L'\0';
	QString AppDir = QString::fromWCharArray(szPath);
#else
	// where the program file is, which is where its data is looked for
	QString AppDir = QFileInfo("/proc/self/exe").canonicalPath();
	if (AppDir.isEmpty())
		AppDir = QFileInfo(QString::fromLocal8Bit(argv[0])).absolutePath();
#endif

	if (QFile::exists(AppDir + "/Certificate.dat"))
		CSettingsWindow::LoadCertificate(AppDir + "/Certificate.dat");

	// use AppFolder/PlusData when present, else fallback to AppFolder
	QString ConfDir = AppDir + "/PlusData";
	if(!QFile::exists(ConfDir))
		ConfDir = AppDir;
	
#ifdef _WIN32
	// todo: Remove import at some later point
	{
		QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
		if (dirs.count() > 2) { // Note: last 2 are AppDir and AppDir/data
			QString OldPath;
			QString NewPath;
			if (dirs.count() > 3 && QFile::exists((OldPath = dirs[1] + "/Sandboxie-Plus") + "/Sandboxie-Plus.ini"))
				NewPath = dirs[1] + "/Xanasoft";
			else if (QFile::exists((OldPath = dirs[0] + "/Sandboxie-Plus") + "/Sandboxie-Plus.ini"))
				NewPath = dirs[0] + "/Xanasoft";
		
			if (!NewPath.isEmpty() && !QFile::exists(NewPath + "/Sandboxie-Plus" + "/Sandboxie-Plus.ini")){
				QDir().mkpath(NewPath);
				QDir().rename(OldPath, NewPath + "/Sandboxie-Plus");
			}
		}
	}
	// use a shared setting location when used in a business environment for easier administration
	theConf = new CSettings(ConfDir, "Sandboxie-Plus", "Xanasoft");
#else
	// The program's own settings share the folder of the boxes' configuration
	// (~/.config/xanasoft/wineboxie): that one is Wineboxie.ini, this one is
	// Wineboxie-GUI.ini - there is no classic and plus here to name it after.
	// Beside the program it means portable, as everywhere.
	const QString GuiName = MY_PRODUCT_NAME_STRING "-GUI";
	// until 2026-12 the file was Wineboxie-Plus.ini: taken along once
	auto TakeOld = [&](const QString& Dir) {
		if (!QFile::exists(Dir + "/" + GuiName + ".ini") && QFile::exists(Dir + "/" MY_PRODUCT_NAME_STRING "-Plus.ini"))
			QFile::rename(Dir + "/" MY_PRODUCT_NAME_STRING "-Plus.ini", Dir + "/" + GuiName + ".ini");
	};
	TakeOld(ConfDir);
	if (QFile::exists(ConfDir + "/" + GuiName + ".ini"))
		theConf = new CSettings(ConfDir, GuiName);
	else {
		QString UserDir = qEnvironmentVariable("WINEBOXIE_CONFIG_DIR");
		if (UserDir.isEmpty())
			UserDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/xanasoft/" MY_PRODUCT_ID;
		TakeOld(UserDir);
		theConf = new CSettings(UserDir, GuiName, CSettings::eExplicitDir);
	}
#endif

	QString AppID = MY_MANAGER_NAME; // by product: they can run side by side

#ifdef _WIN32
	if (!IsDebuggerAttached()) {
		MiniDumpFilter_Init(NULL, QString("%1-v%2").arg(AppID).arg(CSandMan::GetVersion()).toStdWString().c_str(), MDF_TYPE_TRIAGE, NULL);
	}
#endif
	//DebugBreak();

	// this must be done before we create QApplication
	int DPI = theConf->GetInt("Options/DPIScaling", 1);
	if (DPI == 1) {
		//SetProcessDPIAware();
		//SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
		//SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
#ifdef _WIN32
		typedef DPI_AWARENESS_CONTEXT(WINAPI* P_SetThreadDpiAwarenessContext)(DPI_AWARENESS_CONTEXT dpiContext);
		P_SetThreadDpiAwarenessContext pSetThreadDpiAwarenessContext = (P_SetThreadDpiAwarenessContext)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext");
		if(pSetThreadDpiAwarenessContext) // not present on windows 7
			pSetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
		else
			SetProcessDPIAware();
#endif
	}
	else if (DPI == 2) {
		QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling); 
	}
	//else {
	//	QCoreApplication::setAttribute(Qt::AA_DisableHighDpiScaling);
	//}


	// The box whose desktop this instance was started on, where boxes have
	// desktops of their own.
	QString BoxDesktop;
#ifdef _WIN32
	QString CurDesk = CSbieAPI::GetCurrentDesktopName();
	BoxDesktop = CSbieAPI::GetNameFromDesktopName(CurDesk);
	if (!BoxDesktop.isEmpty()) 
	{
		bool bIsAutorun = false;
		for (int i = 1; i < argc; i++) {
			if (stricmp(argv[i], "-autorun") == 0) {
				bIsAutorun = true;
				break;
			}
		}

		if (bIsAutorun)
		{
			QStringList StartArgs;
			StartArgs << "/Box:" + BoxDesktop;
			StartArgs << "/fcp";
			if(QFile::exists(AppDir + "\\SbieShell.exe")) // check if the SbieShell addon is installed
				StartArgs << AppDir + "\\SbieShell.exe";
			else // fallback to using windows explorer
			{
				WCHAR cmdline[MAX_PATH];
				GetSystemWindowsDirectoryW(cmdline, MAX_PATH);
				wcscat_s(cmdline, MAX_PATH, L"\\Explorer.exe");
				StartArgs << QString::fromWCharArray(cmdline);
			}
			QProcess::startDetached(AppDir + "\\start.exe", StartArgs);

			CSandMan::Restart();
			TerminateProcess(GetCurrentProcess(), 0);
			return 0;
		}

		AppID.append("_" + BoxDesktop);
	}
#endif

	QtSingleApplication* pApp = new QtSingleApplication(AppID, argc, argv);
#ifndef _WIN32
	// On Windows a window takes the icon of its program file; here it has to
	// be said, or the title bar and the task bar show the display's own.
	QApplication::setWindowIcon(QIcon(BrandAppIcon()));
	// Wineboxie's name in the texts, and its entry for the desktop
	extern void InitLinuxLook(QApplication* pApp);
	InitLinuxLook(pApp);
#endif
	pApp->setQuitOnLastWindowClosed(false);

#if QT_VERSION > QT_VERSION_CHECK(6, 7, 0)
	if (pApp->style()->name() == "windows11" && !theConf->GetBool("Options/UseW11Style", false))
		pApp->setStyle("windowsvista");
#endif

	//InitConsole(false);

#ifdef _WIN32
	bool IsBoxed = GetModuleHandleW(L"SbieDll.dll") != NULL;

	if (!IsBoxed) {
		SB_STATUS Status = CSbieUtils::DoAssist();
		if (Status.GetStatus()) {
			if (Status.GetStatus() != ERROR_OK)
				return Status.GetStatus();
			return 0;
		}
	}

#else
	bool IsBoxed = false;

#endif
	QStringList Args = QCoreApplication::arguments();
	
#ifdef _WIN32
	int CmdPos = Args.indexOf("/OpenReg", Qt::CaseInsensitive);
	if (CmdPos != -1) {
		if (Args.count() > CmdPos + 2) {
			QProcess::startDetached(Args.at(CmdPos + 2));
			QThread::msleep(1000);
		}
		ShellOpenRegKey(Args.at(CmdPos + 1));
		return 0;
	}

	CmdPos = Args.indexOf("/ShellUninstall", Qt::CaseInsensitive);
	if (CmdPos != -1) {
		CSetupWizard::ShellUninstall();
		return 0;
	}

#else
	int CmdPos = -1;

#endif
	CmdPos = Args.indexOf("-op", Qt::CaseInsensitive);
	if (CmdPos != -1) {
		QString Op;
		if (Args.count() > CmdPos)
			Op = Args.at(CmdPos + 1);
		g_PendingMessage = "Op:" + Op;
	}

	// Context Menu invocations
	int BoxPos = -1;
	for (int i = 0; i < Args.size(); i++) {
		if (Args[i].left(5).compare("/box:", Qt::CaseInsensitive) == 0) {
			BoxPos = i;
			break;
		}
	}
	int DfpPos = Args.indexOf("/disable_force", Qt::CaseInsensitive);
	int AfpPos = Args.indexOf("/add_force", Qt::CaseInsensitive);
	int AOPos = Args.indexOf("/add_open", Qt::CaseInsensitive);

	//Add_Force has the highest priority.
	if (AfpPos != -1) {
		DfpPos = -1;
		BoxPos = -1;
	}
	else if (AOPos != -1)
	{
		DfpPos = -1;
		BoxPos = -1;
	}
		// the first argument wins
	else if (BoxPos != -1 && DfpPos != -1) {
		if (BoxPos < DfpPos) DfpPos = -1;
		else				 BoxPos = -1;
	}
	// run sandboxed
	if (BoxPos != -1) 
	{
		// Note: a escaped command ending with \" will fail and unescape "
		//QString CommandLine;
		//for (int i = BoxPos + 1; i < Args.count(); i++)
		//	CommandLine += "\"" + Args[i] + "\" ";
		//g_PendingMessage = "Run:" + CommandLine.trimmed();
#ifdef _WIN32
		LPWSTR cmdLine0 = wcsstr(GetCommandLineW(), L"/box:");
		if (!cmdLine0) return -1;
		LPWSTR cmdLine = wcschr(cmdLine0 + 5, L' ');
		if (!cmdLine) return -2;

		if (IsBoxed) {
			ShellExecuteW(NULL, L"open", cmdLine + 1, NULL, NULL, SW_SHOWNORMAL);
			return 0;
		}

		g_PendingMessage = "Run:" + QString::fromWCharArray(cmdLine + 1);
		g_PendingMessage += "\nFrom:" + QDir::currentPath();

		QString BoxName = QString::fromWCharArray(cmdLine0 + 5, cmdLine - (cmdLine0 + 5));
		if(BoxName != "__ask__") 
			g_PendingMessage += "\nIn:" + BoxName;
#else
		// Everything behind "/box:Name" is the command. The arguments come
		// apart from the shell here, so the ones with spaces are quoted again.
		QStringList Command;
		foreach(const QString& Arg, Args.mid(BoxPos + 1))
			Command.append(Arg.contains(" ") ? "\"" + Arg + "\"" : Arg);
		if (Command.isEmpty()) return -2;

		g_PendingMessage = "Run:" + Command.join(" ");
		g_PendingMessage += "\nFrom:" + QDir::currentPath();

		QString BoxName = Args[BoxPos].mid(5);
		if(BoxName != "__ask__") 
			g_PendingMessage += "\nIn:" + BoxName;
#endif
	}
#ifdef _WIN32
	// run un sandboxed
	if (DfpPos != -1)
	{
		LPWSTR cmdLine0 = wcsstr(GetCommandLineW(), L"/disable_force");
		if (!cmdLine0) return -1;
		LPWSTR cmdLine = cmdLine0 + 14;

		if (IsBoxed) {
			ShellExecuteW(NULL, L"open", cmdLine + 1, NULL, NULL, SW_SHOWNORMAL);
			return 0;
		}

		g_PendingMessage = "Run:" + QString::fromWCharArray(cmdLine + 1);
		g_PendingMessage += "\nFrom:" + QDir::currentPath();

		g_PendingMessage += "\nIn:*DFP*";
	}
	if (AfpPos != -1) {
		LPWSTR cmdLine0 = wcsstr(GetCommandLineW(), L"/add_force");
		if (!cmdLine0) return -1;
		LPWSTR cmdLine = cmdLine0 + 10;
		g_PendingMessage = "AddForce:" + QString::fromWCharArray(cmdLine + 1);
	}
	if (AOPos != -1) {
		LPWSTR cmdLine0 = wcsstr(GetCommandLineW(), L"/add_open");
		if (!cmdLine0) return -1;
		LPWSTR cmdLine = cmdLine0 + 9;
		g_PendingMessage = "AddOpen:" + QString::fromWCharArray(cmdLine + 1);
	}
#endif
	
	if (IsBoxed) {
		QMessageBox::critical(NULL, "Sandboxie-Plus", CSandMan::tr("Sandboxie Manager can not be run sandboxed!"));
		return -1;
	}

	bool bAutoRun = pApp->arguments().contains("-autorun");

	if (!g_PendingMessage.isEmpty()) {
		if(pApp->sendMessage(g_PendingMessage))
			return 0;
		pApp->disableSingleApp(); // we start to do one job and exit, don't interfere with starting a regular instance
	}
	else {
		if (bAutoRun && pApp->isRunning())
			return 0;
		if (pApp->sendMessage("ShowWnd"))
			return 0;
	}

#ifdef _WIN32
	if(!IsElevated())
	{
		if (SkipUacRun())
			return 0;
	}
#endif

	//QThreadPool::globalInstance()->setMaxThreadCount(theConf->GetInt("Options/MaxThreadPool", 10));

	// Buffer single-instance messages arriving during CSandMan construction
	// (e.g. while a startup modal dialog spins a nested event loop) so they
	// are not acknowledged by QtLocalPeer and silently dropped before connect.
	// Use string-based SIGNAL/SLOT because SandMan links QtSingleApp.dll
	// without QT_QTSINGLEAPPLICATION_IMPORT (so staticMetaObject cannot be
	// referenced directly).
	CStartupMessageBuffer StartupMsgBuffer;
	QObject::connect(pApp, SIGNAL(messageReceived(const QString&)), &StartupMsgBuffer, SLOT(OnMessage(const QString&)));

	CSandMan* pWnd = new CSandMan(BoxDesktop, bAutoRun, StartupMsgBuffer);
	int ret = 0;
	if (!pWnd->IsQuitRequested()) {
		StartupMsgBuffer.Attach(pWnd);
		ret = pApp->exec();
	}

	delete pWnd;

	delete theConf;
	theConf = NULL;

	delete pApp;

	return ret;
}
