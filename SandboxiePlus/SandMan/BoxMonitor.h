#pragma once

//
// Watches the folders of open boxes and adds up their size in a thread of
// its own.
//
// Told that something changed by the system's directory watcher: Windows'
// change notifications through CReadDirectoryChanges, which cover a whole
// tree; elsewhere QFileSystemWatcher on the box folder itself, which only
// sees what happens directly in it. That is enough to notice a box coming to
// life; changes deep inside are picked up by the next scan that is asked
// for.
//
#ifdef _WIN32
#include "../SandMan/Helpers/ReadDirectoryChanges.h"
#else
#include <QFileSystemWatcher>
#endif
#include <QThread>
#include <QPointer>
#include "SbiePlusAPI.h"

class CBoxMonitor : public QThread
#ifdef _WIN32
	, public CReadDirectoryChanges
#endif
{
	Q_OBJECT
public:
	CBoxMonitor();
	~CBoxMonitor();

#ifdef _WIN32
	virtual void Notify(const std::wstring& strDirectory);
#endif

	virtual void run();

	void WatchBox(CSandBoxPlus* pBox);
	void ScanBox(CSandBoxPlus* pBox);
	void CloseBox(CSandBoxPlus* pBox);
	void RemoveBox(CSandBoxPlus* pBox);

	bool IsScanPending(const CSandBoxPlus* pBox);

	void Stop();

private slots:
	void UpdateBox(const QString& Path);

protected:

	struct SBox
	{
		SBox() {
			ForceUpdate = false;
			Changed = false;
			IsWatched = false;
			LastScan = 0;
			ScanDuration = 0;
			TotalSize = 0;
		}

		QPointer<CSandBoxPlus> pBox;
		bool ForceUpdate;
		bool Changed;
		bool IsWatched;
		quint64 LastScan;
		quint64 ScanDuration;

		quint64 TotalSize;
	};

	quint64 CounDirSize(const QString& Dir, SBox* Box);

	void AddWatch(const QString& Path);
	void RemoveWatch(const QString& Path);
	void MarkChanged(const QString& Path);

#ifndef _WIN32
	QFileSystemWatcher m_Watcher;
#endif

	QMutex m_Mutex;
	QMap<QString, SBox> m_Boxes;
	bool m_bTerminate;
};