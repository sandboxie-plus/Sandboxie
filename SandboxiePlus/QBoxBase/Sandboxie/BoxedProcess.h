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

#include "../qboxbase_global.h"

#include "../SbieStatus.h"

//
// A process kept hold of, so that its exit code can still be asked for after
// it has ended. The backend makes it and it cleans up after itself: a process
// object can outlive its box, so there is nobody it could ask to do that.
//
class QBOXBASE_EXPORT CBoxedProcessHandle
{
public:
	virtual ~CBoxedProcessHandle() {}
	virtual quint32			GetExitCode() const = 0;
};

class QBOXBASE_EXPORT CBoxedProcess : public QObject
{
	Q_OBJECT
public:
	CBoxedProcess(quint32 ProcessId, class CSandBox* pBox);
	virtual ~CBoxedProcess();

	virtual bool			InitProcessInfo();
	virtual void			UpdateProcessInfo();

	virtual quint32			GetProcessId() const { return m_ProcessId; }
	virtual quint32			GetParendPID() const  { return m_ParendPID; }
	virtual QString			GetProcessName() const  { return m_ImageName; }
	virtual QString			GetCommandLine() const  { return m_CommandLine; }
	virtual QString			GetWorkingDir() const  { return m_WorkingDir; }
	virtual QString			GetFileName() const { return m_ImagePath; }
	virtual QDateTime		GetTimeStamp() const { return m_StartTime; }
	virtual quint32			GetProcessFlags() const { return m_ProcessFlags; }
	virtual quint32			GetImageType() const { return m_ImageType; }
	virtual quint32			GetReturnCode() const { return m_ReturnCode; }

	virtual SB_STATUS		Terminate();
	virtual bool			IsTerminated(quint64 forMs = 0) const;
	virtual void			SetTerminated();

	virtual SB_STATUS		SetSuspended(bool bSuspended);
	//virtual bool			IsSuspended() const;
	virtual bool			TestSuspended();

	virtual bool			IsWoW64() const { return m_ProcessInfo.IsWoW64; }

	virtual bool			HasElevatedToken() const { return m_ProcessInfo.IsElevated; }
	virtual bool			HasSystemToken() const { return m_ProcessInfo.IsSystem; }
	virtual bool			HasFakeToken() const { return m_ProcessInfo.IsFakeAdmin; }
	virtual bool			HasFakeSysToken() const { return m_ProcessInfo.IsFakeSystem; }
	virtual bool			HasRestrictedToken() const { return m_ProcessInfo.IsRestricted; }
	virtual bool			HasAppContainerToken() const { return m_ProcessInfo.IsAppContainer; }

	virtual QString			GetBoxName() const { return m_BoxName; }
	virtual class CSandBox* GetBoxPtr() const { return m_pBox; }

	virtual void			ResolveSymbols(const QVector<quint64>& Addresses);
	virtual QString			GetSymbol(quint64 Address) { return m_Symbols.value(Address).Name; }

signals:
	void					SymbolChanged(quint64 Address);

public slots:
	virtual void			OnSymbol(quint64 Address, const QString& Name);

protected:
	friend class CBoxAPI;
	// the backends; friendship is not inherited from CBoxAPI
	friend class CSbieAPI;
	friend class CWineAPI;

	//virtual void			InitProcessInfoImpl(void* ProcessHandle);

	quint32			m_ProcessId;
	QString			m_BoxName;
	quint32			m_ParendPID;
	QString			m_ImageName;
	QString			m_ImagePath;
	quint32			m_ProcessFlags;
	quint32			m_ImageType;
	QString			m_CommandLine;
	QString			m_WorkingDir;
	quint32			m_SessionId;
	QDateTime		m_StartTime;
	quint32			m_ReturnCode;
	quint64			m_uTerminated;
	bool			m_bSuspended;
	// Flags
	union
	{
		quint32 Flags;
		struct
		{
			quint32
				IsWoW64 : 1,
				IsElevated : 1,
				IsSystem : 1,
				IsRestricted : 1,
				IsAppContainer : 1,
				IsFakeAdmin : 1,
				IsFakeSystem : 1,
				Spare : 25;
		};
	}						m_ProcessInfo;

	class CSandBox*	m_pBox;
	class CBoxAPI*	m_pAPI;

	QSharedPointer<CBoxedProcessHandle> m_pHandle;

	struct SSymbol {
		QString Name;
	};

	QHash<quint64, SSymbol> m_Symbols;
};

typedef QSharedPointer<CBoxedProcess> CBoxedProcessPtr;
typedef QWeakPointer<CBoxedProcess> CBoxedProcessRef;