/*
 *
 * Copyright (c) 2020, David Xanatos
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
#include "stdafx.h"
#include <QtConcurrent>
#include "../SbieAPI.h"

#include <ntstatus.h>
#define WIN32_NO_STATUS
typedef long NTSTATUS;

#include <windows.h>
#include "..\..\Sandboxie\common\win32_ntddk.h"
#include "..\..\Sandboxie\core\drv\api_flags.h"

#include "..\..\Sandboxie\common\ini.cpp"

#include "../Helpers/NtIO.h"

static void CSandBox__CleanBoxAsync(const CSbieProgressPtr& pProgress, const QStringList& BoxFolders);
static void CSandBox__DeleteSnapshotAsync(const CSbieProgressPtr& pProgress, const QString& BoxPath, const QString& ID);
static void CSandBox__MergeSnapshotAsync(const CSbieProgressPtr& pProgress, const QString& BoxPath, const QString& TargetID, const QString& SourceID, const QPair<const QString, class CSbieAPI*>& params);

//
// Sandboxie's side of a box: what CSandBox hands to its API object. The rest
// of the class, the same for every backend, is in QBoxBase.
//

void CSbieAPI::BoxInitConfig(CSandBox* pBox)
{
	// when loading a sandbox that is not initialized, initialize it
	int cfglvl = pBox->GetNum("ConfigLevel");
	if (cfglvl >= 10)
		return;

	if (cfglvl == 0)
	{
		pBox->SetBool("BlockNetworkFiles", true);

		// recovery
		pBox->AppendText("RecoverFolder", "%Desktop%");
		//pBox->AppendText("RecoverFolder", "%Favorites%"); // obsolete
		pBox->AppendText("RecoverFolder", "%Personal%");
		pBox->AppendText("RecoverFolder", "%{374DE290-123F-4565-9164-39C4925E467B}%"); // %USERPROFILE%\Downloads

		pBox->SetText("BorderColor", "#00FFFF,ttl"); // "#00FFFF,off"
	}

	if (cfglvl < 6)
	{
		// templates L6
		pBox->AppendText("Template", "AutoRecoverIgnore");
		//pBox->AppendText("Template", "Firefox_Phishing_DirectAccess");
		//pBox->AppendText("Template", "Chrome_Phishing_DirectAccess");
		pBox->AppendText("Template", "LingerPrograms");
	}

	if (cfglvl < 7)
	{
		// templates L7
		pBox->AppendText("Template", "BlockPorts");
		//pBox->AppendText("Template", "WindowsFontCache"); // since 5.46.3 open by driver
		pBox->AppendText("Template", "qWave");
	}

	if (cfglvl < 8)
	{
		// templates L8
		pBox->AppendText("Template", "FileCopy");
		pBox->AppendText("Template", "SkipHook");
	}
	
	if (cfglvl < 9)
	{
		// fix the unfortunate typo
		if (pBox->GetTextList("Template", false).contains("FileCppy"))
		{
			pBox->AppendText("Template", "FileCopy");
			pBox->DelValue("Template", "FileCppy");
		}

		pBox->DelValue("Template", "WindowsFontCache");

		// templates L9
		if (pBox->GetBool("DropAdminRights", false) == false) 
		{
			// enable those templates only for non hardened boxes
			pBox->AppendText("Template", "OpenBluetooth");
		}
	}

	if (cfglvl < 10)
	{
		// starting with 5.62.3 OpenProtectedStorage is a template
		if (pBox->GetBool("OpenProtectedStorage")) {
			pBox->DelValue("OpenProtectedStorage");
			pBox->AppendText("Template", "OpenProtectedStorage");
		}
	}

	pBox->SetNum("ConfigLevel", 10);
}

void CSbieAPI::BoxUpdateDetails(CSandBox* pBox)
{
	if (pBox->GetBool("UseRamDisk") || pBox->GetBool("UseFileImage"))
	{
		auto res = ImBoxQuery(pBox->m_RegPath);
		if (res.IsError()) {
			pBox->m_Mount.clear();
			return;
		}
		QVariantMap Info = res.GetValue();
		pBox->m_Mount = Info["DiskRoot"].toString();
	}
	else if(!pBox->m_Mount.isEmpty())
		pBox->m_Mount.clear();
}

void CSbieAPI::BoxOpenBox(CSandBox* pBox)
{
	HANDLE hFile = CreateFileW((LPCWSTR)pBox->m_FilePath.utf16(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
	if (hFile != INVALID_HANDLE_VALUE) 
	{
		WCHAR targetPath[MAX_PATH];
		if(GetFinalPathNameByHandleW(hFile, targetPath, MAX_PATH, FILE_NAME_NORMALIZED | VOLUME_NAME_NT))
			pBox->m_FileRePath = QString::fromWCharArray(targetPath);
		CloseHandle(hFile);
	}
}

SB_PROGRESS CSbieAPI::BoxCleanBoxFolders(CSandBox* pBox, const QStringList& BoxFolders)
{
	CSbieProgressPtr pProgress = CSbieProgressPtr(new CSbieProgress());
	QtConcurrent::run(CSandBox__CleanBoxAsync, pProgress, BoxFolders);
	return SB_PROGRESS(OP_ASYNC, pProgress);
}

SB_STATUS CSandBox__DeleteFolder(const CSbieProgressPtr& pProgress, const QString& Folder)
{
	if (!QDir().exists(Folder))
		return SB_OK;

	pProgress->ShowMessage(CSandBox::tr("Waiting for folder: %1").arg(Folder));

	SNtObject ntObject(L"\\??\\" + Folder.toStdWString());

	NtIo_WaitForFolder(&ntObject.attr, 10, [](const WCHAR* info, void* param) {
		return !((CSbieProgress*)param)->IsCanceled(); 
	}, pProgress.data());

	if (pProgress->IsCanceled())
		return SB_ERR(SB_DeleteError, QVariantList() << Folder, STATUS_CANCELLED);

	pProgress->ShowMessage(CSandBox::tr("Deleting folder: %1").arg(Folder));

	NTSTATUS status = NtIo_DeleteFolderRecursively(&ntObject.attr, [](const WCHAR* info, void* param) {
		CSbieProgress* pProgress = (CSbieProgress*)param;
		pProgress->ShowMessage(CSandBox::tr("Deleting folder: %1").arg(QString::fromWCharArray(info)));
		return !pProgress->IsCanceled(); 
	}, pProgress.data());

	if (!NT_SUCCESS(status))
		return SB_ERR(SB_DeleteError, QVariantList() << Folder, status);
	return SB_OK;
}

static void CSandBox__CleanBoxAsync(const CSbieProgressPtr& pProgress, const QStringList& BoxFolders)
{
	SB_STATUS Status;

	foreach(const QString& Folder, BoxFolders)
	{
		for (int i = 0; i < 10; i++) {
			Status = CSandBox__DeleteFolder(pProgress, Folder);
			if (!Status.IsError() || Status.GetStatus() == STATUS_CANCELLED)
				break;
			
			QThread::sleep(1); // wait a second and retry
		}

		if (Status.IsError())
			break;
	}

	pProgress->Finish(Status);
}

QMap<QString, SBoxSnapshot> CSbieAPI::BoxGetSnapshots(CSandBox* pBox, QString* pCurrent, QString* pDefault)
{
	return GetSnapshots(pBox->m_FilePath, pCurrent, pDefault);
}

QMap<QString, SBoxSnapshot> CSbieAPI::GetSnapshots(const QString& FileRoot, QString* pCurrent, QString* pDefault)
{
	QSettings ini(FileRoot + "\\Snapshots.ini", QSettings::IniFormat);

	QMap<QString, SBoxSnapshot> Snapshots;

	foreach(const QString& Snapshot, ini.childGroups())
	{
		if (Snapshot.indexOf("Snapshot_") != 0)
			continue;

		SBoxSnapshot BoxSnapshot;
		BoxSnapshot.ID = Snapshot.mid(9);
		BoxSnapshot.Parent = ini.value(Snapshot + "/Parent").toString();

		BoxSnapshot.NameStr = ini.value(Snapshot + "/Name").toString();
		BoxSnapshot.InfoStr = ini.value(Snapshot + "/Description").toString();
		BoxSnapshot.SnapDate = QDateTime::fromSecsSinceEpoch(ini.value(Snapshot + "/SnapshotDate").toULongLong());

		Snapshots.insert(BoxSnapshot.ID, BoxSnapshot);
	}

	if(pCurrent)
		*pCurrent = ini.value("Current/Snapshot").toString();
	if(pDefault)
		*pDefault = ini.value("Current/Default").toString();

	return Snapshots;
}

void CSbieAPI::BoxSetDefaultSnapshot(CSandBox* pBox, QString Default)
{
	QSettings ini(pBox->m_FilePath + "\\Snapshots.ini", QSettings::IniFormat);

	ini.setValue("Current/Default", Default);
	ini.sync();
}

QString CSbieAPI::BoxGetDefaultSnapshot(CSandBox* pBox, QString* pCurrent)
{
	QSettings ini(pBox->m_FilePath + "\\Snapshots.ini", QSettings::IniFormat);

	if(pCurrent)
		*pCurrent = ini.value("Current/Snapshot").toString();

	return ini.value("Current/Default").toString();
}

QStringList CSandBox__BoxSubFolders = QStringList() << "drive" << "user" << "share";

struct SBoxDataFile
{
	SBoxDataFile(QString name, bool required, bool recursive) : Name(name), Required(required), Recursive(recursive) {}
	QString Name;
	bool Required; // fail on fail
	bool Recursive;
};

QList<SBoxDataFile> CSandBox__BoxDataFiles = QList<SBoxDataFile>() 
	<< SBoxDataFile("RegHive", true, false) 
	<< SBoxDataFile("RegPaths.dat", false, false) 
	<< SBoxDataFile("FilePaths.dat", false, true)
;

bool CSbieAPI::BoxIsInitialized(CSandBox* pBox)
{
	if (pBox->IsEmpty())
		return false;

	foreach(const QString & BoxSubFolder, CSandBox__BoxSubFolders) {
		if (QDir(pBox->m_FilePath + "\\" + BoxSubFolder).exists())
			return true;
	}
	foreach(const SBoxDataFile& BoxDataFile, CSandBox__BoxDataFiles) {
		if (BoxDataFile.Required && QFile::exists(pBox->m_FilePath + "\\" + BoxDataFile.Name))
			return true;
	}
	return false;
}

bool CSbieAPI::BoxHasSnapshots(CSandBox* pBox)
{
	return QFile::exists(pBox->m_FilePath + "\\Snapshots.ini");
}

SB_STATUS CSandBox__MoveFolder(const QString& SourcePath, const QString& ParentFolder, const QString& TargetName)
{
	SNtObject src_dir(L"\\??\\" + SourcePath.toStdWString());
	SNtObject dest_dir(L"\\??\\" + ParentFolder.toStdWString());
	NTSTATUS status = NtIo_RenameFolder(&src_dir.attr, &dest_dir.attr, TargetName.toStdWString().c_str());
	if (!NT_SUCCESS(status) && status != STATUS_OBJECT_NAME_NOT_FOUND && status != STATUS_OBJECT_PATH_NOT_FOUND)
		return SB_ERR(SB_FailedMoveDir, QVariantList() <<SourcePath << (ParentFolder + "\\" + TargetName), status);
	return SB_OK;
}

SB_PROGRESS CSbieAPI::BoxTakeSnapshot(CSandBox* pBox, const QString& Name)
{
	QSettings ini(pBox->m_FilePath + "\\Snapshots.ini", QSettings::IniFormat);

	if (HasProcesses(pBox->m_Name))
		return SB_ERR(SB_SnapIsRunning);

	if (!pBox->IsInitialized())
		return SB_ERR(SB_SnapIsEmpty);

	QStringList Snapshots = ini.childGroups();

	QString ID;
	for (int i = 1; ; i++)
	{
		ID = QString::number(i);
		if(!Snapshots.contains("Snapshot_" + ID))
			break;
	}

	if (!QDir().mkpath(pBox->m_FilePath + "\\snapshot-" + ID))
		return SB_ERR(SB_SnapMkDirFail);

	foreach(const SBoxDataFile& BoxDataFile, CSandBox__BoxDataFiles) 
	{
		if (!QFile::copy(pBox->m_FilePath + "\\" + BoxDataFile.Name, pBox->m_FilePath + "\\snapshot-" + ID + "\\" + BoxDataFile.Name)) {
			if (BoxDataFile.Required)
				return SB_ERR(SB_SnapCopyDatFail);
		}
		else if (BoxDataFile.Recursive) // this one is incremental, hence delete it from the copy root, after it was copied to the snapshot
			QFile::remove(pBox->m_FilePath + "\\" + BoxDataFile.Name);
	}

	ini.setValue("Snapshot_" + ID + "/Name", Name);
	ini.setValue("Snapshot_" + ID + "/SnapshotDate", QDateTime::currentDateTime().toSecsSinceEpoch());
	QString Current = ini.value("Current/Snapshot").toString();
	if(!Current.isEmpty())
		ini.setValue("Snapshot_" + ID + "/Parent", Current);

	ini.setValue("Current/Snapshot", ID);
	ini.sync();

	foreach(const QString& BoxSubFolder, CSandBox__BoxSubFolders) 
	{
		SB_STATUS Status = CSandBox__MoveFolder(pBox->m_FilePath + "\\" + BoxSubFolder, pBox->m_FilePath + "\\snapshot-" + ID, BoxSubFolder);
		if (Status.IsError())
			return Status;
	}
	return SB_OK;
}

SB_PROGRESS CSbieAPI::BoxRemoveSnapshot(CSandBox* pBox, const QString& ID)
{
	QSettings ini(pBox->m_FilePath + "\\Snapshots.ini", QSettings::IniFormat);

	if (!ini.childGroups().contains("Snapshot_" + ID))
		return SB_ERR(SB_SnapNotFound);

	if (HasProcesses(pBox->m_Name))
		return SB_ERR(SB_SnapIsRunning);
	
	QStringList ChildIDs;
	foreach(const QString& Snapshot, ini.childGroups())
	{
		if (Snapshot.indexOf("Snapshot_") != 0)
			continue;

		if (ini.value(Snapshot + "/Parent").toString() == ID)
			ChildIDs.append(Snapshot.mid(9));
	}

	QString Current = ini.value("Current/Snapshot").toString();
	bool IsCurrent = Current == ID;

	if (ChildIDs.count() >= 2 || (ChildIDs.count() == 1 && IsCurrent))
		return SB_ERR(SB_SnapIsShared);

	CSbieProgressPtr pProgress = CSbieProgressPtr(new CSbieProgress());
	if (ChildIDs.count() == 1 || IsCurrent)
		QtConcurrent::run(CSandBox__MergeSnapshotAsync, pProgress, pBox->m_FilePath, ID, IsCurrent ? QString() : ChildIDs.first(), qMakePair(pBox->m_Name, this));
	else
		QtConcurrent::run(CSandBox__DeleteSnapshotAsync, pProgress, pBox->m_FilePath, ID);
	return SB_PROGRESS(OP_ASYNC, pProgress);
}

static void CSandBox__DeleteSnapshotAsync(const CSbieProgressPtr& pProgress, const QString& BoxPath, const QString& ID)
{
	SB_STATUS Status = CSandBox__DeleteFolder(pProgress, BoxPath + "\\snapshot-" + ID);

	if (!Status.IsError())
	{
		QSettings ini(BoxPath + "\\Snapshots.ini", QSettings::IniFormat);

		ini.remove("Snapshot_" + ID);
		ini.sync();
	}

	pProgress->Finish(Status);
}

SB_STATUS CSandBox__MergeFolders(const CSbieProgressPtr& pProgress, const QString& TargetFolder, const QString& SourceFolder)
{
	if (!QDir().exists(SourceFolder))
		return SB_OK; // nothing to do

	pProgress->ShowMessage(CSandBox::tr("Waiting for folder: %1").arg(SourceFolder));

	SNtObject ntSource(L"\\??\\" + SourceFolder.toStdWString());

	NtIo_WaitForFolder(&ntSource.attr, 10, [](const WCHAR* info, void* param) {
		return !((CSbieProgress*)param)->IsCanceled(); 
	}, pProgress.data());

	if (!QDir().exists(TargetFolder))
		QDir().mkpath(TargetFolder); // just make it
	
	pProgress->ShowMessage(CSandBox::tr("Waiting for folder: %1").arg(TargetFolder));

	SNtObject ntTarget(L"\\??\\" + TargetFolder.toStdWString());

	NtIo_WaitForFolder(&ntTarget.attr, 10, [](const WCHAR* info, void* param) {
		return !((CSbieProgress*)param)->IsCanceled(); 
	}, pProgress.data());

	if (pProgress->IsCanceled())
		return SB_ERR(SB_SnapMergeFail, QVariantList() << TargetFolder << SourceFolder, STATUS_CANCELLED);

	pProgress->ShowMessage(CSandBox::tr("Merging folders: %1 >> %2").arg(SourceFolder).arg(TargetFolder));

	NTSTATUS status = NtIo_MergeFolder(&ntSource.attr, &ntTarget.attr, [](const WCHAR* info, void* param) {
		CSbieProgress* pProgress = (CSbieProgress*)param;
		pProgress->ShowMessage(CSandBox::tr("Merging folder: %1").arg(QString::fromWCharArray(info)));
		return !pProgress->IsCanceled(); 
	}, pProgress.data());

	if (!NT_SUCCESS(status))
		return SB_ERR(SB_SnapMergeFail, QVariantList() << TargetFolder << SourceFolder, status);
	return SB_OK;
}

SB_STATUS CSandBox__CleanupSnapshot(const QString& Folder)
{
	// remove files which may be in the snapshot
	foreach(const SBoxDataFile& BoxDataFile, CSandBox__BoxDataFiles) 
		QFile::remove(Folder + "\\" + BoxDataFile.Name);

	// delete snapshot folder, at this stage it should be empty
	// when its not empty delete will fail
	SNtObject ntSnapshotFile(L"\\??\\" + Folder.toStdWString());
	NTSTATUS status = NtDeleteFile(&ntSnapshotFile.attr);
	if (!NT_SUCCESS(status))
		return SB_ERR(SB_SnapRmDirFail, QVariantList() << Folder, status);
	return SB_OK;
}

void CSandBox__MoveDataFilesSafe(const QString& SourceFolder, const QString& TargetFolder)
{
	foreach(const SBoxDataFile& BoxDataFile, CSandBox__BoxDataFiles)
	{
		if (!QFile::exists(SourceFolder + "\\" + BoxDataFile.Name))
			continue;

		QFile::remove(TargetFolder + "\\" + BoxDataFile.Name);
		QFile::rename(SourceFolder + "\\" + BoxDataFile.Name, TargetFolder + "\\" + BoxDataFile.Name);
	}
}

// path flags, saved to file
#define FILE_DELETED_FLAG       0x0001
#define FILE_RELOCATION_FLAG    0x0002

static void CSandBox__MergeSnapshotAsync(const CSbieProgressPtr& pProgress, const QString& BoxPath, const QString& TargetID, const QString& SourceID, const QPair<const QString, class CSbieAPI*>& params)
{
	//
	// Targe is to be removed;
	// Source is the child snpshot that has to remain
	// we merge target with source by overwrite target with source
	// than we rename target to source
	// finally we adapt the ini
	//

	bool IsCurrent = SourceID.isEmpty();
	QString SourceFolder = IsCurrent ? BoxPath : (BoxPath + "\\snapshot-" + SourceID);
	QString TargetFolder = BoxPath + "\\snapshot-" + TargetID;

	auto GetBoxedPath = [BoxPath, params](const QString& Path, const QString& TargetFolder) {
		QString SubPath = params.second->GetBoxedPath(params.first, Path).mid(BoxPath.length());
		return TargetFolder + SubPath;
	};

	SB_STATUS Status = SB_OK;

	// apply source FilePaths.dat on the targetfolder
	if (QFile::exists(SourceFolder + "\\FilePaths.dat")) 
	{
		QFile datSource(SourceFolder + "\\FilePaths.dat");
		if (datSource.open(QFile::ReadOnly)) 
		{
			QByteArray datBin = datSource.readAll();

			QStringList datData = QString::fromWCharArray((wchar_t*)datBin.data(), datBin.size() / sizeof(wchar_t)).split("\n");

			// process relocations
			foreach (const QString& Line, datData) {
				QStringList Data = Line.trimmed().split("|");

				QString Path = Data[0];
				if (Path.isEmpty()) continue;
				Path = GetBoxedPath(Path, TargetFolder);
				int Flags = Data.size() >= 2 ? Data[1].toInt() : 0;

				if (Flags & FILE_RELOCATION_FLAG)
				{
					QString Relocation = Data.size() >= 3 ? GetBoxedPath(Data[2], TargetFolder) : QString();
					
					SNtObject ntSrc(L"\\??\\" + Relocation.toStdWString());

					if (NtIo_FileExists(&ntSrc.attr)) {

						SNtObject ntOld(L"\\??\\" + Path.toStdWString());

						NTSTATUS status = NtIo_DeleteFolderRecursively(&ntOld.attr, [](const WCHAR* info, void* param) {
							CSbieProgress* pProgress = (CSbieProgress*)param;
							pProgress->ShowMessage(CSandBox::tr("Deleting folder: %1").arg(QString::fromWCharArray(info)));
							return !pProgress->IsCanceled();
						}, pProgress.data());

						if (NT_SUCCESS(status))
						{
							QStringList PathX = Path.split("\\");
							QString Name = PathX.takeLast();
							SNtObject ntDest(L"\\??\\" + PathX.join("\\").toStdWString());

							status = NtIo_RenameFolder(&ntSrc.attr, &ntDest.attr, Name.toStdWString().c_str());
						}
					}
				}
			}

			// process deletions
			foreach (const QString& Line, datData) {
				QStringList Data = Line.trimmed().split("|");

				QString Path = Data[0];
				if (Path.isEmpty()) continue;
				Path = GetBoxedPath(Path, TargetFolder);
				int Flags = Data.size() >= 2 ? Data[1].toInt() : 0;

				if (Flags & FILE_DELETED_FLAG)
				{
					SNtObject ntPath(L"\\??\\" + Path.toStdWString());

					NTSTATUS status = NtIo_DeleteFile(ntPath, [](const WCHAR* info, void* param) {
						CSbieProgress* pProgress = (CSbieProgress*)param;
						pProgress->ShowMessage(CSandBox::tr("Deleting: %1").arg(QString::fromWCharArray(info)));
						return !pProgress->IsCanceled(); 
					}, pProgress.data());
				}
			}

			// merge DeleteV2 file entries to the Target FilePaths.dat
			QFile datTarget(TargetFolder + "\\FilePaths.dat");
			if (datTarget.open(QFile::ReadWrite)) {
				// merge with target
				datTarget.seek(datTarget.size());
				datTarget.write(datBin);
				datTarget.close();
			}

			// remove source FilePaths.dat
			datSource.close();
			datSource.remove();
		}
	}

	// merge source folders to the target snapshot
	foreach(const QString& BoxSubFolder, CSandBox__BoxSubFolders) 
	{
		Status = CSandBox__MergeFolders(pProgress, TargetFolder + "\\" + BoxSubFolder, SourceFolder + "\\" + BoxSubFolder);
		if (Status.IsError())
			break;
	}

	pProgress->ShowMessage(CSandBox::tr("Finishing Snapshot Merge..."));

	if(!Status.IsError())
	{
		// copy other data files from source to target
		CSandBox__MoveDataFilesSafe(SourceFolder, TargetFolder);

		if (IsCurrent)
		{
			// move all folders out of the snapshot to root
			foreach(const QString& BoxSubFolder, CSandBox__BoxSubFolders) 
			{
				Status = CSandBox__MoveFolder(TargetFolder + "\\" + BoxSubFolder, SourceFolder, BoxSubFolder);
				if (Status.IsError())
					break;
			}

			// move all data files out of the snapshot to root
			CSandBox__MoveDataFilesSafe(TargetFolder, SourceFolder);
			
			// delete snapshot rest
			if (!Status.IsError())
				Status = CSandBox__CleanupSnapshot(TargetFolder);
		}
		else
		{
			// delete rest of source snpshot
			Status = CSandBox__CleanupSnapshot(SourceFolder);

			// rename target snapshot to source snapshot
			if (!Status.IsError())
				Status = CSandBox__MoveFolder(TargetFolder, BoxPath, "snapshot-" + SourceID);
		}
	}

	// save changes to the ini
	if (!Status.IsError())
	{
		QSettings ini(BoxPath + "\\Snapshots.ini", QSettings::IniFormat);

		QString TargetParent = ini.value("Snapshot_" + TargetID + "/Parent").toString();
		if (IsCurrent)
			ini.setValue("Current/Snapshot", TargetParent);
		else
			ini.setValue("Snapshot_" + SourceID + "/Parent", TargetParent);

		ini.remove("Snapshot_" + TargetID);
		ini.sync();
	}

	pProgress->Finish(Status);
}

SB_PROGRESS CSbieAPI::BoxSelectSnapshot(CSandBox* pBox, const QString& ID)
{
	QSettings ini(pBox->m_FilePath + "\\Snapshots.ini", QSettings::IniFormat);

	if (!ID.isEmpty() && !ini.childGroups().contains("Snapshot_" + ID))
		return SB_ERR(SB_SnapNotFound);

	if (HasProcesses(pBox->m_Name))
		return SB_ERR(SB_SnapIsRunning);

	foreach(const SBoxDataFile& BoxDataFile, CSandBox__BoxDataFiles)
	{
		QFile::remove(pBox->m_FilePath + "\\" + BoxDataFile.Name);

		if (ID.isEmpty() || BoxDataFile.Recursive)
			continue; // this one is incremental, don't restore it

		if (!QFile::copy(pBox->m_FilePath + "\\snapshot-" + ID + "\\" + BoxDataFile.Name, pBox->m_FilePath + "\\" + BoxDataFile.Name)) {
			if (BoxDataFile.Required)
				return SB_ERR(SB_SnapCopyDatFail);
		}
	}

	ini.setValue("Current/Snapshot", ID);
	ini.sync();

	QStringList BoxFolders;
	foreach(const QString& BoxSubFolder, CSandBox__BoxSubFolders)
		BoxFolders.append(pBox->m_FilePath + "\\" + BoxSubFolder);
	return BoxCleanBoxFolders(pBox, BoxFolders);
}

SB_STATUS CSbieAPI::BoxSetSnapshotInfo(CSandBox* pBox, const QString& ID, const QString& Name, const QString& Description)
{
	QSettings ini(pBox->m_FilePath + "\\Snapshots.ini", QSettings::IniFormat);

	if (!ini.childGroups().contains("Snapshot_" + ID))
		return SB_ERR(SB_SnapNotFound);

	if (!Name.isNull())
		ini.setValue("Snapshot_" + ID + "/Name", Name);
	if (!Description.isNull())
		ini.setValue("Snapshot_" + ID + "/Description", Description);

	return SB_OK;
}

void CSbieAPI::BoxCommitIniChanges(CSandBox* pBox)
{
	if (pBox->m_pIniFile)
	{
		pBox->m_pIniFile->SaveIni((WCHAR*)pBox->m_PortablePath.utf16());
		pBox->m_pIniFile.reset();
		ReloadConfig();
		return;
	}
	pBox->CSbieIni::CommitIniChanges();
}

SB_STATUS CSbieAPI::BoxCommitIniChangesEx(CSandBox* pBox)
{
	if (pBox->m_pIniFile)
	{
		NTSTATUS status = pBox->m_pIniFile->SaveIni((WCHAR*)pBox->m_PortablePath.utf16());
		if (!NT_SUCCESS(status))
			return SB_ERR(status);
		SB_STATUS reloadStatus = this->ReloadConfig();
		if (!reloadStatus)
			return reloadStatus;
		pBox->m_pIniFile.reset();

		return SB_OK;
	}
	return this->CommitIniChangesEx();
}

SB_STATUS CSbieAPI::BoxSbieIniSet(CSandBox* pBox, const QString& Section, const QString& Setting, const QString& Value, CSbieIni::ESetMode Mode, bool bRefresh)
{
	if (!pBox->m_IsVirtual && !pBox->m_PortablePath.isEmpty())
	{
		NTSTATUS status = STATUS_SUCCESS;

		if (!pBox->m_pIniFile) {
			pBox->m_pIniFile = std::make_shared<CIniFile>();
			status = pBox->m_pIniFile->LoadIni((WCHAR*)pBox->m_PortablePath.utf16());
		}

		if(NT_SUCCESS(status)) {
			if(Mode == CSbieIni::eIniUpdate && Setting == "*" && Value.isEmpty())
				status = pBox->m_pIniFile->RemoveSection((WCHAR*)Section.utf16());
			else if(Mode == CSbieIni::eIniAppend || Mode == CSbieIni::eIniInsert)
				status = pBox->m_pIniFile->AddValue((WCHAR*)Section.utf16(), (WCHAR*)Setting.utf16(), (WCHAR*)Value.utf16(), Mode == CSbieIni::eIniInsert);
			else if(Mode == CSbieIni::eIniDelete)
				status = pBox->m_pIniFile->RemoveValue((WCHAR*)Section.utf16(), (WCHAR*)Setting.utf16(), (WCHAR*)Value.utf16());
			else
				status = pBox->m_pIniFile->SetValue((WCHAR*)Section.utf16(), (WCHAR*)Setting.utf16(), (WCHAR*)Value.utf16(), Value.length());
		}

		if(!NT_SUCCESS(status))
			return SB_ERR(status);

		if (bRefresh) {
			status = pBox->m_pIniFile->SaveIni((WCHAR*)pBox->m_PortablePath.utf16());
			if (!NT_SUCCESS(status)) return SB_ERR(status);
			return ReloadConfig();
		}

		return SB_OK;
	}
	return pBox->CSbieIni::SbieIniSet(Section, Setting, Value, Mode, bRefresh);
}

QString CSbieAPI::BoxSbieIniGetEx(CSandBox* pBox, const QString& Section, const QString& Setting)
{
	if (!pBox->m_IsVirtual && !pBox->m_PortablePath.isEmpty())
	{
		NTSTATUS status = STATUS_SUCCESS;

		if (!pBox->m_pIniFile) {
			pBox->m_pIniFile = std::make_shared<CIniFile>();
			status = pBox->m_pIniFile->LoadIni((WCHAR*)pBox->m_PortablePath.utf16());
		}

		std::wstring iniData;
		if (NT_SUCCESS(status)) {
			status = pBox->m_pIniFile->GetValue((WCHAR*)Section.utf16(), (WCHAR*)Setting.utf16(), iniData);
			if (NT_SUCCESS(status))
				return QString::fromStdWString(iniData);
		}
		return QString();
	}
	return pBox->CSbieIni::SbieIniGetEx(Section, Setting);
}
