#pragma once

//#define _TRACE
#include "../corehelpers_global.h"

COREHELPERS_EXPORT bool IsDebuggerAttached();

COREHELPERS_EXPORT void WaitForDebugger();

COREHELPERS_EXPORT void DbgPrint(const wchar_t* format, ...);

#if defined(_DEBUG) || defined(_TRACE)


COREHELPERS_EXPORT void Assert(bool test);

 #define TRACE				CTracer()
 #define ASSERT(x)			Assert(x)
 #define VERIFY(f)          ASSERT(f)
 #define DEBUG_ONLY(f)      (f)

COREHELPERS_EXPORT extern bool g_assert_active;

class COREHELPERS_EXPORT CTracer
{
public:
	void operator()(const QString &sLine) const;
	void operator()(const wchar_t *sLine, ...) const;
	void operator()(const char *sLine, ...) const;
};

////////////////////////////////////////////////////////////////////////////////////////////
// Tracers
////////////////////////////////////////////////////////////////////////////////////////////

class COREHELPERS_EXPORT CMemTracer
{
public:
	//CMemTracer();
	//~CMemTracer();

	void	DumpTrace();

	void	TraceAlloc(std::string Name);
	void	TraceFree(std::string Name);
	void	TracePre(std::string Name);
	

private:
	QMutex				m_Locker;
	std::map<std::string,int>		m_MemoryTrace;
	std::map<std::string,int>		m_MemoryTrace2;
};

COREHELPERS_EXPORT extern CMemTracer memTracer;

 #define TRACE_ALLOC(x)		memTracer.TraceAlloc(x);
 #define TRACE_FREE(x)		memTracer.TraceFree(x);
 #define TRACE_PRE_FREE(x)	memTracer.TracePre(x);
 #define TRACE_MEMORY		memTracer.DumpTrace();

class COREHELPERS_EXPORT CCpuTracer
{
public:
	//CCpuTracer();
	//~CCpuTracer();

	void	DumpTrace();
	void	ResetTrace();

	void	TraceStart(std::string Name);
	void	TraceStop(std::string Name);

private:
	struct SCycles
	{
		SCycles()
		{
			Counting = 0;
			Total = 0;
		}
		quint64	Counting;
		quint64	Total;
	};
	QMutex					m_Locker;
	std::map<std::string,SCycles>		m_CpuUsageTrace;
};

COREHELPERS_EXPORT extern CCpuTracer cpuTracer;

 #define TRACE_RESET	cpuTracer.ResetTrace();
 #define TRACE_START(x)	cpuTracer.TraceStart(x);
 #define TRACE_STOP(x)	cpuTracer.TraceStop(x);
 #define TRACE_CPU		cpuTracer.DumpTrace();


class COREHELPERS_EXPORT CLockTracer
{
public:
	//CLockTracer();
	//~CLockTracer();

	void	DumpTrace();

	void	TraceLock(std::string Name, int op);

private:
	QMutex					m_Locker;
	struct SLocks
	{
		SLocks()
		{
			LockTime = 0;
			LockCount = 0;
		}
		time_t	LockTime;
		int		LockCount;
	};
	std::map<std::string,SLocks>		m_LockTrace;
};

COREHELPERS_EXPORT extern CLockTracer lockTracer;

 #define TRACE_LOCK(x)	lockTracer.TraceLock(x,1);
 #define TRACE_UNLOCK(x)lockTracer.TraceLock(x,-1);
 #define TRACE_LOCKING	lockTracer.DumpTrace();

class COREHELPERS_EXPORT CLockerTrace
{
public:
	CLockerTrace(std::string Name)
	{
		m_Name = Name;
		lockTracer.TraceLock(m_Name,1);
	}
	~CLockerTrace()
	{
		lockTracer.TraceLock(m_Name,-1);
	}

private:
	std::string	m_Name;
};

 #define TRACE_LOCKER(x)CLockerTrace LockTrace(x)



#else

//#define X_ASSERT(x)  if(!(x)) throw "Assertion failed in: " __FUNCTION__ "; File:" __FILE__ "; Line:" STR(__LINE__) ";";

 #define TRACE
 #define ASSERT(x)
 #define VERIFY(f)          (f)
 #define DEBUG_ONLY(f)

 #define TRACE_ALLOC(x)
 #define TRACE_FREE(x)
 #define TRACE_MEMORY

 #define TRACE_RESET
 #define TRACE_START(x)
 #define TRACE_STOP(x)
 #define TRACE_CPUUSAGE
 #define TRACE_CPU

 #define TRACE_LOCK(x)
 #define TRACE_UNLOCK(x)
 #define TRACE_LOCKING
 #define TRACE_LOCKER(x)
#endif

COREHELPERS_EXPORT void InitMiniDumpWriter(const wchar_t* Name, const wchar_t* Path);
COREHELPERS_EXPORT extern bool g_MyCrashHandlerExceptionFilter_Engaged;
COREHELPERS_EXPORT quint64 GetCurCycle();