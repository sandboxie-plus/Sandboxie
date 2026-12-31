#include "stdafx.h"
#include "SbiePlusAPI.h"
#include "SbieProcess.h"
#include "BoxPlusHost.h"
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/OtherFunctions.h"
#include "../MiscHelpers/Common/Settings.h"

#include <ntstatus.h>
#define WIN32_NO_STATUS
typedef long NTSTATUS;

#include <windows.h>
#include <Shlobj_core.h>

#include "../QSbieAPI/SbieUtils.h"
#include "../SandMan/Helpers/WinHelper.h"

#include "..\..\Sandboxie\common\win32_ntddk.h"

#include "../QSbieAPI/Helpers/NtIO.h"

//
// The Windows side of the Plus layer: what the shared code in
// SbiePlusAPI.cpp asks of the API object and Sandboxie answers with the
// Windows shell and the NT file functions. These were functions of
// CSandBoxPlus before the layer was shared between backends; the code is the
// same, reaching the box through a pointer instead of being part of it.
//

SB_STATUS CSbiePlusAPI::BoxCopyFolder(const CSbieProgressPtr& pProgress, const QString& SourcePath, const QString& DestinationPath)
{
	SNtObject src_dir(L"\\??\\" + SourcePath.toStdWString());
	SNtObject dest_dir(L"\\??\\" + DestinationPath.toStdWString());
	NTSTATUS status = NtIo_CopyFolder(&src_dir.attr, &dest_dir.attr, [](const WCHAR* info, void* param) {
		CSbieProgress* pProgress = (CSbieProgress*)param;
		pProgress->ShowMessage(CSandBox::tr("Copying folder: %1").arg(QString::fromWCharArray(info)));
		return !pProgress->IsCanceled();
	}, pProgress.data());
	if (!NT_SUCCESS(status) && status != STATUS_OBJECT_NAME_NOT_FOUND && status != STATUS_OBJECT_PATH_NOT_FOUND)
		return SB_ERR((ESbieMsgCodes)SBX_FailedCopyDir, QVariantList() << SourcePath << DestinationPath, status);
	return SB_OK;
}

quint64 CSbiePlusAPI::GetFileSizeOnDisk(const QString& Path)
{
	LARGE_INTEGER liSparseFileCompressedSize;
	liSparseFileCompressedSize.LowPart = GetCompressedFileSizeW(Path.toStdWString().c_str(), (LPDWORD)&liSparseFileCompressedSize.HighPart);
	return liSparseFileCompressedSize.QuadPart;
}

CSbieProgressPtr CSbiePlusAPI::RunCommand(const QString& Command, bool bHidden)
{
	return CSbieUtils::RunCommand(Command, bHidden);
}

//
// The scan of a box's start menu, run by a thread of the pool: it works on the
// values it was given and touches neither the box nor the API object.
//

bool CSandBoxPlus::IsFileDeleted(const QString& RealPath, const QString& Snapshot, const QStringList& SnapshotList, const QMap<QString, QList<QString>>& DeletedPaths)
{
	int NextIndex = SnapshotList.indexOf(Snapshot) - 1;
	if (NextIndex < 0) return false; // no newer snapshot

	QString NewerSnapshot = SnapshotList.at(NextIndex);

	foreach(const QString &DeletedPath, DeletedPaths[NewerSnapshot]) {
		int len = DeletedPath.length();
		if (RealPath.length() >= len && RealPath.left(len).compare(DeletedPath, Qt::CaseInsensitive) == 0) {
			if (RealPath.length() == len || RealPath[len] == '\\')
				return true;
		}
	}

	return IsFileDeleted(RealPath, NewerSnapshot, SnapshotList, DeletedPaths);
}

static bool CSandBoxPlus__ReadDeletedPaths(const QString& PathsFile, QList<QString>& Deleted, const SStartMenuScan& Scan)
{
	QFile File(PathsFile);
	if (!File.open(QFile::ReadOnly))
		return !File.exists();
	QByteArray Data;
	while (!File.atEnd()) {
		if (Scan.Cancelled.load()) return false;
		QByteArray Part = File.read(64 * 1024);
		if (File.error() != QFile::NoError) return false;
		Data.append(Part);
	}
	File.close();
	QString Text = QString::fromWCharArray((const wchar_t*)Data.constData(), Data.size() / sizeof(wchar_t));
	QTextStream in(&Text);
	while (!in.atEnd()) {
		if (Scan.Cancelled.load()) return false;
		QStringList Line = in.readLine().split("|");
		if (Line.length() < 2 || Line[1] != "1")
			continue; // not a delete entry
		Deleted.append(CSbieAPI::Nt2DosPath(Scan.Paths, Line[0]));
	}
	return !Scan.Cancelled.load();
}

void CSandBoxPlus::ScanStartMenuWorker(const QSharedPointer<SStartMenuScan>& Scan)
{
	if (Scan->Cancelled.load()) return;
	const HRESULT ComStatus = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	if (FAILED(ComStatus)) return;
	struct SComScope { ~SComScope() { CoUninitialize(); } } ComScope;
	const CSbieAPI::SBoxPathContext& Paths = Scan->Paths;
	QMap<QString, SLink>& Links = Scan->Links;
	QStringList SnapshotList;
	SnapshotList.append("");

	QString CurSnapshot;
	QMap<QString, SBoxSnapshot> Snapshots = CSbieAPI::GetSnapshots(Paths.FileRoot, &CurSnapshot);
	while(!CurSnapshot.isEmpty()) {
		if (Scan->Cancelled.load() || SnapshotList.contains(CurSnapshot)) return;
		SnapshotList.append(CurSnapshot);
		CurSnapshot = Snapshots[CurSnapshot].Parent;
	}

	QMap<QString, QList<QString>> DeletedPaths;
	foreach (const QString& Snapshot, SnapshotList)
	{
		if (Scan->Cancelled.load()) return;
		QString PathsBase = Paths.FileRoot;
		if (!Snapshot.isEmpty())
			PathsBase += "\\snapshot-" + Snapshot;

		QList<QString> Deleted;
		if (!CSandBoxPlus__ReadDeletedPaths(PathsBase + "\\FilePaths.dat", Deleted, *Scan)) return;
		DeletedPaths[Snapshot] = Deleted;
	}

	QMap<QString, SFoundLink> FoundLinks;

	int csidls[] = { CSIDL_DESKTOPDIRECTORY, CSIDL_COMMON_DESKTOPDIRECTORY, CSIDL_STARTMENU, CSIDL_COMMON_STARTMENU };
	for (int i = 0; i < ARRAYSIZE(csidls); i++)
	{
		if (Scan->Cancelled.load()) return;
		WCHAR path[2048];
		if (SHGetFolderPathW(NULL, csidls[i], NULL, SHGFP_TYPE_CURRENT, path) != S_OK)
			continue;

		foreach (const QString& Snapshot, SnapshotList)
		{
			QString BoxPath = CSbieAPI::GetBoxedPath(Paths, QString::fromWCharArray(path), Snapshot);
			QStringList	Files = ListDir(BoxPath, QStringList() << "*.lnk" << "*.url", i >= 2, &Scan->Cancelled); // no subdir scan for desktop as people like to put junk there
			foreach(QString File, Files)
			{
				if (Scan->Cancelled.load()) return;
				QString RealPath = CSbieAPI::GetRealPath(Paths, BoxPath + "\\" + QString(File).replace("/", "\\"));

				// we scan the snapshots newest to oldest
				if (FoundLinks.contains(RealPath.toLower())) 
					continue;
				
				// check if the shortcut file is marked deleted
				if (IsFileDeleted(RealPath, Snapshot, SnapshotList, DeletedPaths))
					continue;

				SFoundLink FoundLink;
				FoundLink.Snapshot = Snapshot;
				FoundLink.LinkPath = BoxPath + "\\" + QString(File).replace("/", "\\");
				FoundLink.RealPath = RealPath;
				FoundLink.SubPath = (i >= 2 ? "" : "Desktop/") + File;
				FoundLinks.insert(FoundLink.RealPath.toLower(), FoundLink);
			}
		}
	}


	auto OldStartMenu = ListToSet(Links.keys());

	foreach (const SFoundLink& FoundLink, FoundLinks) {

		OldStartMenu.remove(FoundLink.SubPath.toLower());

		if (Scan->Cancelled.load()) return;
		SLink* pLink = NULL;

		StrPair PathName = Split2(FoundLink.SubPath, "/", true);
		StrPair NameExt = Split2(PathName.second, ".", true);
		if (NameExt.second.toLower() == "lnk") 
		{
			QVariantMap Link = ResolveShortcut(FoundLink.LinkPath);
			if (!Link.contains("Path"))
				continue;

			pLink = &Links[FoundLink.SubPath.toLower()];
			pLink->Folder = PathName.first;
			pLink->Name = NameExt.first;

			pLink->Target = Link["Path"].toString();
			if(pLink->Target.mid(1,2) != ":\\")
				pLink->Url = true;
			pLink->Arguments = Link["Arguments"].toString();
			pLink->Icon = Link["IconPath"].toString();
			pLink->IconIndex = Link["IconIndex"].toInt();
			pLink->WorkDir = Link["WorkingDir"].toString();	
		}
		else if (NameExt.second.toLower() == "url") 
		{
			std::wstring urlFile = FoundLink.LinkPath.toStdWString();

			auto ReadIni = [&urlFile](const wchar_t* Section, const wchar_t* Key) {
				wchar_t strBuffer[0x1000];
				DWORD Read = GetPrivateProfileStringW(Section, Key, L"", strBuffer, ARRSIZE(strBuffer), urlFile.c_str());
				return QString::fromWCharArray(strBuffer, Read);
			};

			QString Url = ReadIni(L"InternetShortcut", L"URL");
			if (Url.isEmpty())
				continue;

			pLink = &Links[FoundLink.SubPath.toLower()];
			pLink->Folder = PathName.first;
			pLink->Name = NameExt.first;

			pLink->Url = true;
			pLink->Target = Url;
			//pLink->Arguments = ;
			pLink->Icon = ReadIni(L"InternetShortcut", L"IconFile");
			pLink->IconIndex = ReadIni(L"InternetShortcut", L"IconIndex").toInt();
			if (pLink->Icon.isEmpty())
				pLink->IconIndex = -1;
			//pLink->WorkDir = ;
		}

		if (pLink) {
			if (!pLink->Url && !pLink->Target.isEmpty() && !QFile::exists(pLink->Target) && !pLink->Target.startsWith(Paths.FileRoot, Qt::CaseInsensitive))
				pLink->Target = CSbieAPI::GetBoxedPath(Paths, pLink->Target, FoundLink.Snapshot);
			if (!pLink->WorkDir.isEmpty() && !QFile::exists(pLink->WorkDir) && !pLink->WorkDir.startsWith(Paths.FileRoot, Qt::CaseInsensitive))
				pLink->WorkDir = CSbieAPI::GetBoxedPath(Paths, pLink->WorkDir, FoundLink.Snapshot);
			if (!pLink->Icon.isEmpty() && !QFile::exists(pLink->Icon) && !pLink->Icon.startsWith(Paths.FileRoot, Qt::CaseInsensitive))
				pLink->Icon = CSbieAPI::GetBoxedPath(Paths, pLink->Icon, FoundLink.Snapshot);
		}
	}

	foreach(const QString &Path, OldStartMenu)
		Links.remove(Path);
	
	Scan->Complete = !Scan->Cancelled.load();
}

///////////////////////////////////////////////////////////////////////////////
// CSbieTemplatesEx
//

//#include <ntstatus.h>
#define WIN32_NO_STATUS
typedef long NTSTATUS;
#include <Windows.h>
//#include <Winternl.h>

#include "..\..\Sandboxie\common\win32_ntddk.h"

#define MAX_KEY_NAME 255
#define MAX_VALUE_NAME 16383
#define MAX_VALUE_DATA 1024000

#include <comdef.h>
#include <wuapi.h>

void CSbieTemplatesEx::CollectUpdates()
{
	if (theConf->GetInt("Options/ScanWindowsUpdates", 1) == 0)
		return;

	theConf->SetValue("Options/ScanWindowsUpdates", 2);
	theConf->Sync();

	IUpdateSession* updateSession = NULL;
	IUpdateSearcher* updateSearcher = NULL;
	ISearchResult* searchResult = NULL;
	IUpdateCollection* updates = NULL;
	HRESULT res;

	res = CoInitializeEx(NULL, 0);
	if (FAILED(res)) {
		theHost->OnLogMessage(tr("Failed to initialize COM"));
		goto cleanup;
	}

	res = CoCreateInstance(CLSID_UpdateSession, NULL, CLSCTX_INPROC_SERVER, IID_IUpdateSession, (LPVOID*)&updateSession);
	if (FAILED(res)) {
		theHost->OnLogMessage(tr("Failed to create update session"));
		goto cleanup;
	}

	res = updateSession->CreateUpdateSearcher(&updateSearcher);
	if (FAILED(res)) {
		theHost->OnLogMessage(tr("Failed to create update searcher"));
		goto cleanup;
	}

	res = updateSearcher->put_IncludePotentiallySupersededUpdates(VARIANT_TRUE);
	if (FAILED(res)) {
		theHost->OnLogMessage(tr("Failed to set search options"));
		goto cleanup;
	}

	{BSTR criteria = SysAllocString(L"IsInstalled=1"); // or IsHidden=1
	res = updateSearcher->Search(criteria, &searchResult);
	SysFreeString(criteria); }
	if (FAILED(res)) {
		theHost->OnLogMessage(tr("Failed to enumerate installed Windows updates"));
		goto cleanup;
	}

	res = searchResult->get_Updates(&updates);
	if (FAILED(res)) {
		theHost->OnLogMessage(tr("Failed to retrieve update list from search result"));
		goto cleanup;
	}

	LONG updateCount;
	res = updates->get_Count(&updateCount);
	if (FAILED(res)) {
		theHost->OnLogMessage(tr("Failed to get update count"));
		goto cleanup;
	}


	for (LONG i = 0L; i < updateCount; ++i)
	{
		QVariantMap entry;

		IUpdate* update = NULL;
		res = updates->get_Item(i, &update);
		if (!FAILED(res))
		{
			IStringCollection* updateKBIDs = NULL;
			res = update->get_KBArticleIDs(&updateKBIDs);
			if (SUCCEEDED(res)) {
				LONG kbIDCount;
				res = updateKBIDs->get_Count(&kbIDCount);
				if (SUCCEEDED(res)) {
					QVariantList kb;
					for (LONG j = 0L; j < kbIDCount; ++j) {
						BSTR kbID;
						res = updateKBIDs->get_Item(j, &kbID);
						if (FAILED(res))
							continue;
						kb.append("KB" + QString::fromWCharArray(kbID));
						SysFreeString(kbID);
					}
					entry["kb"] = kb;
				}
				updateKBIDs->Release();
			}

			BSTR updateTitle;
			res = update->get_Title(&updateTitle);
			if (!FAILED(res)) {
				entry["title"] = QString::fromWCharArray(updateTitle);
				SysFreeString(updateTitle);
			}

			update->Release();
		}
		m_Updates.append(entry);
	}

cleanup:
	if (updates != NULL) updates->Release();
	if (searchResult != NULL) searchResult->Release();
	if (updateSearcher != NULL) updateSearcher->Release();
	if (updateSession != NULL) updateSession->Release();

	CoUninitialize();

	theConf->SetValue("Options/ScanWindowsUpdates", 1);
	theConf->Sync();
}

void CSbieTemplatesEx::Reset()
{
	CSbieTemplates::Reset();
	m_Updates.clear();
}

QList<QVariantMap> CSbieTemplatesEx::GetUpdates()
{
	if (m_Updates.isEmpty())
		CollectUpdates();

	return m_Updates;
}

bool CSbieTemplatesEx::CheckUpdates(const QString& value)
{
	if (m_Updates.isEmpty())
		CollectUpdates();

	auto I = std::find_if(m_Updates.begin(), m_Updates.end(), [value](const QVariantMap& cur)->bool {
		return cur["kb"].toStringList().contains(value, Qt::CaseInsensitive);
	});
	bool bRet = (I != m_Updates.end());
	return bRet;
}
