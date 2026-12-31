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
#pragma once
#include <qobject.h>
#include <memory>

#include "../qboxbase_global.h"

#include "BoxedProcess.h"
#include "SbieIni.h"

struct QBOXBASE_EXPORT SBoxSnapshot
{
	QString ID;
	QString Parent;

	QString NameStr;
	QString InfoStr;
	QDateTime SnapDate;
};

// A shortcut found in a box: a start menu or desktop entry.
struct QBOXBASE_EXPORT SBoxLink
{
	SBoxLink() : Url(false), IconIndex(0) {}
	QString SubPath;	// where it was found, relative to the menu; identifies it
	QString Folder;
	QString Name;
	bool Url;
	QString Target;
	QString Arguments;
	QString Icon;
	int IconIndex;
	QString WorkDir;
	// whether the entry is the same; SubPath is what it is found by
	bool operator==(const SBoxLink& Other) const {
		return Folder == Other.Folder && Name == Other.Name && Url == Other.Url
			&& Target == Other.Target && Arguments == Other.Arguments && Icon == Other.Icon
			&& IconIndex == Other.IconIndex && WorkDir == Other.WorkDir;
	}
};

class QBOXBASE_EXPORT CSandBox : public CSbieIni
{
	Q_OBJECT
public:
	CSandBox(const QString& BoxName, class CBoxAPI* pAPI);
	virtual ~CSandBox();

	virtual void					UpdateDetails();

	virtual void					SetBoxPaths(const QString& FilePath, const QString& RegPath, const QString& IpcPath);
	virtual void					SetFileRoot(const QString& FilePath);
	virtual QString					GetFileRoot() const { return m_FilePath; }
	virtual QString					GetRegRoot() const { return m_RegPath; }
	virtual QString					GetIpcRoot() const { return m_IpcPath; }
	virtual QString					GetMountRoot() const { return m_Mount; }

	virtual QMap<quint32, CBoxedProcessPtr>	GetProcessList() const { return m_ProcessList; }

	virtual int						GetActiveProcessCount() const { return m_ActiveProcessCount; }

	virtual SB_STATUS				RunStart(const QString& Command, bool Elevated = false);
	virtual SB_STATUS				RunSandboxed(const QString& Command);
	virtual SB_STATUS				TerminateAll();
	virtual SB_STATUS				SetSuspendedAll(bool bSuspended);

	virtual void					OpenBox();
	virtual void					CloseBox();

	virtual bool					IsEnabled() const  { return m_IsEnabled; }

	virtual bool					IsEmpty() const;
	virtual bool					IsInitialized() const;
	virtual bool					HasSnapshots() const;
	virtual SB_PROGRESS				CleanBox();
	virtual SB_STATUS				RenameBox(const QString& NewName);
	virtual SB_STATUS				RemoveBox();

	virtual QString					Expand(const QString& Value);

	virtual QMap<QString, SBoxSnapshot>	GetSnapshots(QString* pCurrent = NULL, QString* pDefault = NULL) const;
	virtual void					SetDefaultSnapshot(QString Default);
	virtual QString					GetDefaultSnapshot(QString* pCurrent = NULL) const;
	virtual SB_PROGRESS				TakeSnapshot(const QString& Name);
	virtual SB_PROGRESS				RemoveSnapshot(const QString& ID);
	virtual SB_PROGRESS				SelectSnapshot(const QString& ID);
	virtual SB_STATUS				SetSnapshotInfo(const QString& ID, const QString& Name, const QString& Description = QString());

	// Mount Manager
	virtual SB_STATUS				ImBoxCreate(quint64 uSizeKb, const QString& Password = QString());
	virtual SB_STATUS				ImBoxMount(const QString& Password = QString(), int iProtect = 0, bool bAutoUnmount = false);
	virtual SB_STATUS				ImBoxUnmount();

	// Desktop Manager
	virtual QString					GetDesktop() const { return m_Desktop; }
	virtual SB_STATUS				SwitchToDesktop();

	virtual bool					IsPortable() const { return !m_PortablePath.isEmpty(); }

	virtual SB_STATUS				RenameSection(const QString& NewName, bool deleteOld = true);
	virtual SB_STATUS				RemoveSection();
	virtual void					CommitIniChanges();
	SB_STATUS						CommitIniChangesEx();

	virtual SB_STATUS				SbieIniSet(const QString& Section, const QString& Setting, const QString& Value, ESetMode Mode = eIniUpdate, bool bRefresh = true);
	virtual QString					SbieIniGet(const QString& Section, const QString& Setting, quint32 Index, qint32* ErrCode = NULL, quint32* pType = NULL) const;
	virtual QString					SbieIniGetEx(const QString& Section, const QString& Setting) const;

	class CBoxAPI*					Api() { return m_pAPI; }

protected:
	friend class CBoxedProcess;
	friend class CBoxAPI;
	// The backends, which carry out what a box hands to its API object and
	// reach into the box to do it. Friendship is not inherited from CBoxAPI.
	friend class CSbieAPI;
	friend class CWineAPI;

	SB_PROGRESS						CleanBoxFolders(const QStringList& BoxFolders);

	QString							m_FilePath;
	QString							m_FileRePath; // reparsed Nt path
	//QString							m_FileNtPath;
	QString							m_RegPath;
	QString							m_IpcPath;
	QString							m_Mount;

	QString							m_Desktop;
	
	bool							m_IsEnabled;
	QString							m_PortablePath;
	// An ini file of its own, where the backend knows such boxes. The backend
	// makes it; a shared pointer remembers how to delete it.
	std::shared_ptr<class CIniFile>	m_pIniFile;
	
	QMap<quint32, CBoxedProcessPtr>	m_ProcessList;
	int								m_ActiveProcessCount;
	bool							m_ActiveProcessDirty;

//private:
//	struct SSandBox* m;
};

typedef QSharedPointer<CSandBox> CSandBoxPtr;
typedef QWeakPointer<CSandBox> CSandBoxRef;