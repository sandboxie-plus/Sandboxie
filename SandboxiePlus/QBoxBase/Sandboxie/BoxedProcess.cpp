/*
 *
 * Copyright (c) 2020-2022, David Xanatos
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
#include "BoxedProcess.h"
#include "SandBox.h"
#include "../BoxAPI.h"
#include "../SbieDefs.h"

#include <chrono>

#ifdef _WIN32
#include <ntstatus.h>
#define WIN32_NO_STATUS
typedef long NTSTATUS;

#include <windows.h>
#endif

// A clock that only runs forward, in milliseconds. Never zero, which
// m_uTerminated uses for "not terminated".
static quint64 CBoxedProcess__GetTick()
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() + 1;
}

CBoxedProcess::CBoxedProcess(quint32 ProcessId, class CSandBox* pBox)
{
	m_pBox = pBox;
	if (pBox) m_BoxName = pBox->GetName();

	m_pAPI = pBox ? pBox->Api() : NULL;

	m_ProcessId = ProcessId;

	m_ParendPID = 0;
	m_SessionId = -1;

	m_ProcessFlags = 0;
	m_ImageType = -1;
	m_ReturnCode = STATUS_PENDING;

	m_uTerminated = 0;
	m_bSuspended = false;

	m_ProcessInfo.Flags = 0;
}

CBoxedProcess::~CBoxedProcess()
{
}

bool CBoxedProcess::InitProcessInfo()
{
	m_pHandle = m_pBox->Api()->OpenProcessHandle(m_ProcessId);

	SB_STATUS Status = m_pBox->Api()->GetProcessInfo(m_ProcessId, &m_ParendPID, &m_ProcessInfo.Flags, &m_bSuspended,
		&m_ImagePath, &m_CommandLine, &m_WorkingDir);

	if (m_ImagePath.left(8) == "\\Device\\" && m_ImagePath.left(m_pBox->m_FileRePath.length()).compare(m_pBox->m_FileRePath, Qt::CaseInsensitive) == 0)
		m_ImagePath = m_pBox->m_FilePath + m_ImagePath.mid(m_pBox->m_FileRePath.length());
	
	return !Status.IsError();
}

void CBoxedProcess::UpdateProcessInfo()
{
	if (m_ProcessFlags == 0 && m_pBox)
		m_ProcessFlags = m_pBox->Api()->QueryProcessInfo(m_ProcessId);
	m_ImageType = m_pBox->Api()->QueryProcessInfo(m_ProcessId, 'gpit');

	if (m_bSuspended)
		TestSuspended();
}

SB_STATUS CBoxedProcess::Terminate()
{
	SB_STATUS Status = m_pBox->Api()->Terminate(m_ProcessId);
	if (!Status.IsError())
		SetTerminated();
	return Status;
}

void CBoxedProcess::SetTerminated()
{
	m_uTerminated = CBoxedProcess__GetTick();

	m_ReturnCode = m_pHandle ? m_pHandle->GetExitCode() : 0;
}

bool CBoxedProcess::IsTerminated(quint64 forMs) const 
{ 
	if (m_uTerminated == 0)
		return false;
	if (forMs == 0)
		return true;
	return CBoxedProcess__GetTick() - m_uTerminated > forMs;
}

SB_STATUS CBoxedProcess::SetSuspended(bool bSuspended)
{
	SB_STATUS Status = m_pBox->Api()->SetSuspended(m_ProcessId, bSuspended);
	if (!Status.IsError())
		m_bSuspended = bSuspended;
	return Status;
}

bool CBoxedProcess::TestSuspended()
{
	m_pBox->Api()->GetProcessInfo(m_ProcessId, NULL, NULL, &m_bSuspended);
	return m_bSuspended;
}

void CBoxedProcess::ResolveSymbols(const QVector<quint64>& Addresses)
{
	foreach(quint64 Address, Addresses) 
	{
		if (!m_Symbols.contains(Address)) {
			SSymbol Symbol;
			m_Symbols[Address] = Symbol;
			if (m_pAPI) m_pAPI->ResolveSymbolAsync(m_ProcessId, Address, this, SLOT(OnSymbol(quint64, const QString&)));
		}
	}
}

void CBoxedProcess::OnSymbol(quint64 Address, const QString& Name)
{
	if (Name.isEmpty()) {
		m_Symbols.remove(Address);
		return;
	}

	m_Symbols[Address].Name = Name;
	emit SymbolChanged(Address);
}
