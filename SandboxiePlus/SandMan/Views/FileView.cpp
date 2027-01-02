#include "stdafx.h"
#ifndef _WIN32
#include <sys/stat.h>
#ifndef _WIN32
#include <sys/xattr.h>
#include <unistd.h>
#endif
#endif
#include "FileView.h"
#include "SandMan.h"
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/Settings.h"
#include "../MiscHelpers/Common/TreeItemModel.h"
#include "../MiscHelpers/Common/OtherFunctions.h"
#include "../QSbieAPI/SbieUtils.h"
#include "../Windows/SettingsWindow.h"
#include "../Windows/DocumentationWindow.h"
#include <QKeyEvent>
#include <QDir>
#include <QDirIterator>
#include <QMenu>
#include <QStandardPaths>
#include <QClipboard>
#include <QDesktopServices>
#include <QFileDialog>
#include <QMessageBox>
#include "SbieView.h"

////////////////////////////////////////////////////////////////////////////////////////
// CFileSearchThread

CFileSearchThread::CFileSearchThread(const QString& rootPath, const QRegularExpression& pattern, QObject* parent)
    : QThread(parent), m_RootPath(rootPath), m_SearchPattern(pattern)
{
}

void CFileSearchThread::run()
{
    emit progressUpdate(0, 100);
    searchDirectory(m_RootPath, 0.0, 100.0);
    emit progressUpdate(100, 100);
}

void CFileSearchThread::searchDirectory(const QString& dirPath, double baseProgress, double availableProgress)
{
	if (m_bCancelled)
		return;

	QDir dir(dirPath);
	if (!dir.exists())
		return;

	QFileInfoList entries = dir.entryInfoList(QDir::NoDotAndDotDot | QDir::AllDirs | QDir::Files | QDir::Hidden | QDir::System);
	int entryCount = entries.count();

	double progressPerEntry = availableProgress / entryCount;

	for (int i = 0; i < entryCount; i++)
	{
		if (m_bCancelled)
			return;

		const QFileInfo& entry = entries[i];

		double currentProgress = baseProgress + (i * progressPerEntry);
		//emit progressUpdate((int)currentProgress, 100);

		QString fileName = entry.fileName();
		QString fullPath = entry.absoluteFilePath();

		if (m_SearchPattern.match(fileName).hasMatch())
			emit pathFound(fullPath);

#ifndef _WIN32
		// A link to a folder is not the folder: a prefix's dosdevices has one to the root of the
		// system (z:), and following it would be searching all of it, in circles.
		if (entry.isSymLink())
			continue;
#endif
		if (entry.isDir())
			searchDirectory(fullPath, currentProgress, progressPerEntry);
	}

	emit progressUpdate((int)(baseProgress + availableProgress), 100);
}

////////////////////////////////////////////////////////////////////////////////////////
// CFileFilterProxyModel

#ifdef _WIN32
#include <windows.h>
#include <winternl.h>
#include <QtConcurrent/QtConcurrentRun>
#include <QWinEventNotifier>

using TFolderSizes = QMap<QString, qint64>;

// A rename or a failed open invalidates the whole subtree, even if the
// directory itself was already missing from the cache.
static void DropFolder(TFolderSizes& Sizes, const QString& Path)
{
	Sizes.remove(Path);
	const QString Prefix = Path + "/";
	auto it = Sizes.lowerBound(Prefix);
	while (it != Sizes.end() && it.key().startsWith(Prefix))
		it = Sizes.erase(it);
}

struct SFolderScan
{
	TFolderSizes Sizes;
	QSet<QString> Locked;
	bool Changed = false;
};

// Open children relative to the directory we enumerated. A folder may have
// been replaced with a junction since we read its entry.
static NTSTATUS OpenSubFolder(HANDLE Parent, const QString& Name, HANDLE& Handle)
{
	UNICODE_STRING FileName;
	RtlInitUnicodeString(&FileName, (PCWSTR)Name.utf16());
	OBJECT_ATTRIBUTES Object;
	InitializeObjectAttributes(&Object, &FileName, 0, Parent, NULL);
	IO_STATUS_BLOCK IoStatus;
	return NtOpenFile(&Handle, FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | SYNCHRONIZE, &Object, &IoStatus,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_DIRECTORY_FILE | FILE_OPEN_REPARSE_POINT | FILE_SYNCHRONOUS_IO_NONALERT);
}

static qint64 ScanFolder(HANDLE Directory, const QString& Path, SFolderScan& Result, QPromise<SFolderScan>& Scan, const TFolderSizes& Previous, int Depth = 0, bool Retry = false)
{
	constexpr qint64 TooDeep = -2;
	if (Depth > 256)
		return TooDeep;

	FILE_ATTRIBUTE_TAG_INFO Attributes;
	if (!GetFileInformationByHandleEx(Directory, FileAttributeTagInfo, &Attributes, sizeof(Attributes))
		|| (Attributes.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
		return -1;

	qint64 Total = 0;
	auto AddSize = [&Total](qint64 Size) {
		if (Total < 0)
			return;
		if (Size < 0 || Size > LLONG_MAX - Total)
			Total = -1;
		else
			Total += Size;
	};

	// Finish enumerating this directory before spending time in its children.
	QStringList Folders;
	QByteArray Buffer(16384, Qt::Uninitialized);
	auto Info = FileIdBothDirectoryRestartInfo;
	while (!Scan.isCanceled()) {
		if (!GetFileInformationByHandleEx(Directory, Info, Buffer.data(), (DWORD)Buffer.size())) {
			if (GetLastError() != ERROR_NO_MORE_FILES)
				return -1;
			break;
		}
		Info = FileIdBothDirectoryInfo;
		FILE_ID_BOTH_DIR_INFO* Next = (FILE_ID_BOTH_DIR_INFO*)Buffer.data();
		while (Next) {
			auto Entry = Next;
			Next = Entry->NextEntryOffset ? (FILE_ID_BOTH_DIR_INFO*)((BYTE*)Entry + Entry->NextEntryOffset) : NULL;
			if (Entry->FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
				continue;
			if (Entry->FileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
				QString Name = QString::fromWCharArray(Entry->FileName, Entry->FileNameLength / sizeof(WCHAR));
				if (Name != "." && Name != "..")
					Folders.append(Name);
			} else
				AddSize(Entry->EndOfFile.QuadPart);
		}
	}

	for (const QString& Name : std::as_const(Folders)) {
		if (Scan.isCanceled())
			return -1;
		QString Child = Path + "/" + Name;
		// Sharing locks can change without a directory notification.
		HANDLE Handle;
		NTSTATUS Status = OpenSubFolder(Directory, Name, Handle);
		if (!NT_SUCCESS(Status)) {
			DropFolder(Result.Sizes, Child);
			ULONG Error = RtlNtStatusToDosError(Status);
			if (Error == ERROR_FILE_NOT_FOUND || Error == ERROR_PATH_NOT_FOUND || Error == ERROR_DELETE_PENDING) {
				// A child moved while we were opening the folders. Retry this level once.
				if (Retry)
					return Total < 0 ? -1 : Previous.value(Path, -1);
				return ScanFolder(Directory, Path, Result, Scan, Previous, Depth, true);
			}
			if (Error == ERROR_SHARING_VIOLATION)
				Result.Locked.insert(Child);
			continue;
		}

		qint64 Size = Result.Sizes.value(Child, -1);
		if (Size < 0) {
			Size = ScanFolder(Handle, Child, Result, Scan, Previous, Depth + 1);
			if (Size >= 0)
				Result.Sizes.insert(Child, Size);
		}
		CloseHandle(Handle);
		if (Size == TooDeep)
			Total = TooDeep; // Don't display a partial total for its ancestors.
		if (Size < 0)
			continue;
		AddSize(Size);
	}
	return Scan.isCanceled() ? -1 : Total;
}

static TFolderSizes ReuseFolderSizes(const QString& Root, const TFolderSizes& Previous, const QSet<QString>& Changes)
{
	if (Changes.isEmpty())
		return {};

	TFolderSizes Sizes = Previous;
	for (QString Path : Changes) {
		DropFolder(Sizes, Path);
		while (Path.lastIndexOf('/') > Root.size()) {
			Path.truncate(Path.lastIndexOf('/'));
			Sizes.remove(Path);
		}
	}
	return Sizes;
}

struct SFolderRoot
{
	QString Path;
	QString Mount;
};

static HANDLE OpenRootFolder(const SFolderRoot& Root, DWORD Flags = 0)
{
	QString Path = QDir::toNativeSeparators(Root.Path);
	if (Path.size() >= MAX_PATH && !Path.startsWith("\\\\?\\"))
		Path = Path.startsWith("\\\\") ? "\\\\?\\UNC\\" + Path.mid(2) : "\\\\?\\" + Path;

	// Only follow a box mount registered by the service. Check the handle
	// we actually use for enumeration or notifications.
	if (Root.Mount.isEmpty())
		Flags |= FILE_FLAG_OPEN_REPARSE_POINT;
	HANDLE Directory = CreateFileW((LPCWSTR)Path.utf16(), FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
		FILE_FLAG_BACKUP_SEMANTICS | Flags, NULL);
	if (Directory == INVALID_HANDLE_VALUE)
		return NULL;

	if (!Root.Mount.isEmpty()) {
		WCHAR Target[MAX_PATH];
		DWORD Len = GetFinalPathNameByHandleW(Directory, Target, MAX_PATH, VOLUME_NAME_NT);
		if (!Len || Len >= MAX_PATH || Root.Mount.compare(QString::fromWCharArray(Target, Len), Qt::CaseInsensitive) != 0) {
			CloseHandle(Directory);
			return NULL;
		}
	}
	return Directory;
}

static void ScanFolderSizes(QPromise<SFolderScan>& Scan, const SFolderRoot& Root, const TFolderSizes& Previous, const QSet<QString>& Changes)
{
	SFolderScan Result;
	HANDLE Directory = OpenRootFolder(Root);
	if (Directory) {
		Result.Sizes = ReuseFolderSizes(Root.Path, Previous, Changes);
		ScanFolder(Directory, Root.Path, Result, Scan, Previous);
		CloseHandle(Directory);
	}
	Result.Changed = Result.Sizes != Previous;
	Scan.addResult(std::move(Result));
}

class CFolderChanges : public QWinEventNotifier
{
public:
	CFolderChanges(QTreeView* pView, CFileFilterProxyModel* pModel, const SFolderRoot& Root)
		: QWinEventNotifier(pModel), m_Root(Root), m_Timer(this)
	{
		m_IO.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
		if (m_IO.hEvent) {
			setHandle(m_IO.hEvent);
			m_Batch.setSingleShot(true);
			connect(&m_Batch, &QTimer::timeout, this, &CFolderChanges::Collect);
			connect(this, &QWinEventNotifier::activated, this, [this]() {
				// Let Windows batch the next changes instead of waking the view for each file.
				setEnabled(false);
				m_Batch.start(100);
			});
			setEnabled(false);
		}

		// Sharing locks and replacement of the watched root can go unreported.
		// Reopen the directory before the next full scan to follow the current path.
		m_Recheck.setSingleShot(true);
		connect(&m_Recheck, &QTimer::timeout, this, [this]() {
			m_FullScan = true;
			if (!m_Timer.isActive() && !m_Scan.isRunning())
				m_Timer.start(0);
		});
		m_Timer.setSingleShot(true);
		connect(&m_Timer, &QTimer::timeout, pView, [this, pView, pModel]() {
			if (!pView->isVisible()) {
				m_Timer.start(1000);
				return;
			}
			QSet<QString> Changes;
			if (m_FullScan || !m_Watching) {
				m_Recheck.stop();
				CloseDirectory();
				m_Directory = OpenRootFolder(m_Root, FILE_FLAG_OVERLAPPED);
				if (m_Directory && m_IO.hEvent)
					Read();
				m_Paths.clear();
				m_FullScan = false;
			} else
				Changes.swap(m_Paths);
			m_Start = GetCurTick();
			m_Scan.setFuture(QtConcurrent::run(ScanFolderSizes, m_Root, pModel->GetFolderSizes(), Changes));
		});
		connect(&m_Scan, &QFutureWatcher<SFolderScan>::finished, this, [this, pModel]() {
			const auto Result = m_Scan.result();
			// Releasing a sharing lock doesn't trigger a directory notification.
			m_Paths.unite(Result.Locked);
			quint64 Duration = GetCurTick() - m_Start;
			// Incremental scans must not postpone the next full check.
			if (!m_Recheck.isActive())
				m_Recheck.start((int)qBound(30000ULL, Duration * 100, 1800000ULL));
			quint64 Delay = m_Watching ? 3000 : 30000;
			m_Timer.setInterval((int)qBound(Delay, Duration * 10, 300000ULL));
			if (!m_Watching || m_FullScan || !m_Paths.isEmpty())
				m_Timer.start();
			if (Result.Changed)
				pModel->SetFolderSizes(Result.Sizes);
		});
		m_Timer.start(350);
	}

	~CFolderChanges()
	{
		m_Scan.cancel();
		CloseDirectory();
		if (m_IO.hEvent)
			CloseHandle(m_IO.hEvent);
	}

private:
	void CloseDirectory()
	{
		m_Batch.stop();
		setEnabled(false);
		if (m_Directory) {
			DWORD Bytes;
			if (m_Watching && CancelIoEx(m_Directory, &m_IO))
				GetOverlappedResult(m_Directory, &m_IO, &Bytes, TRUE);
			CloseHandle(m_Directory);
			m_Directory = NULL;
			m_Watching = false;
		}
	}

	void Read()
	{
		ResetEvent(m_IO.hEvent);
		m_Watching = ReadDirectoryChangesW(m_Directory, m_Buffer, sizeof(m_Buffer), TRUE,
			FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_SECURITY, NULL, &m_IO, NULL);
		setEnabled(m_Watching);
	}

	void Collect()
	{
		DWORD Bytes = 0;
		if (!GetOverlappedResult(m_Directory, &m_IO, &Bytes, FALSE) || !Bytes)
			m_FullScan = true;
		for (DWORD Offset = 0; !m_FullScan && Offset < Bytes; ) {
			auto Entry = (FILE_NOTIFY_INFORMATION*)(m_Buffer + Offset);
			QString Name = QString::fromWCharArray(Entry->FileName, Entry->FileNameLength / sizeof(WCHAR));
			m_Paths.insert(m_Root.Path + "/" + QDir::fromNativeSeparators(Name));
			// Fall back on bursts or possible short names.
			if (m_Paths.size() > 1024 || Name.contains('~'))
				m_FullScan = true;
			if (!Entry->NextEntryOffset)
				break;
			Offset += Entry->NextEntryOffset;
		}
		Read();
		if (!m_Timer.isActive() && !m_Scan.isRunning())
			m_Timer.start();
	}

	SFolderRoot m_Root;
	QTimer m_Timer;
	QTimer m_Batch;
	QTimer m_Recheck;
	QFutureWatcher<SFolderScan> m_Scan;
	quint64 m_Start = 0;
	QSet<QString> m_Paths;
	bool m_FullScan = true;
	bool m_Watching = false;
	::HANDLE m_Directory = NULL;
	OVERLAPPED m_IO = {};
	alignas(DWORD) BYTE m_Buffer[65536];
};

static void WatchFolderSizes(QTreeViewEx* pView, CFileFilterProxyModel* pModel, const SFolderRoot& Root)
{
	auto pChanges = pView->isColumnHidden(1) ? nullptr : new CFolderChanges(pView, pModel, Root);
	QObject::connect(pView, &QTreeViewEx::ColumnChanged, pModel, [pView, pModel, Root, pChanges](int Column, bool Visible) mutable {
		if (Column != 1)
			return;
		if (Visible && !pChanges)
			pChanges = new CFolderChanges(pView, pModel, Root);
		else if (!Visible) {
			delete pChanges;
			pChanges = nullptr;
		}
	});
}

QVariant CFileFilterProxyModel::data(const QModelIndex& index, int role) const
{
	if (index.column() == 1 && role == Qt::DisplayRole) {
		auto pModel = qobject_cast<QFileSystemModel*>(sourceModel());
		QModelIndex Source = mapToSource(index);
		if (pModel && pModel->isDir(Source)) {
			qint64 Size = m_FolderSizes.value(pModel->filePath(Source), -1);
			if (Size >= 0)
				return QLocale().formattedDataSize(Size);
		}
	}
	return QSortFilterProxyModel::data(index, role);
}
#endif

CFileFilterProxyModel::CFileFilterProxyModel(QObject* parent)
	: QSortFilterProxyModel(parent)
{
	m_bFilterActive = false;
	setSortCaseSensitivity(Qt::CaseInsensitive);
}

void CFileFilterProxyModel::SetSearchPattern(const QRegularExpression& pattern)
{
    if (pattern == m_SearchPattern)
        return;

    beginFilterUpdate();

    m_SearchPattern = pattern;
    m_bFilterActive = pattern.isValid() && !pattern.pattern().isEmpty();
    if (m_bFilterActive) {
        // Mark search as in progress to prevent filtering until results arrive
        m_bSearchInProgress = true;
    }

    endFilterUpdate();
}

void CFileFilterProxyModel::ClearFilter()
{
    beginFilterUpdate();
    m_SearchPattern = QRegularExpression();
    m_bFilterActive = false;
    m_bSearchInProgress = false;
    m_PathFilter.clear();
    endFilterUpdate();
}

void CFileFilterProxyModel::RefreshFilter()
{
    // Refresh filter state using the version-aware helpers
    beginFilterUpdate();
    endFilterUpdate();
}

void CFileFilterProxyModel::beginFilterUpdate()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
#endif
}

void CFileFilterProxyModel::endFilterUpdate()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    endFilterChange();
#else
    invalidateFilter();
#endif
}

void CFileFilterProxyModel::SetRootPath(const QString& path)
{
	m_RootPath = QString(path).replace("\\", "/");
}

void CFileFilterProxyModel::setSourceModel(QAbstractItemModel* sourceModel)
{
	QSortFilterProxyModel::setSourceModel(sourceModel);
}

void CFileFilterProxyModel::AddPathFilter(const QString& path) 
{ 
    for (QString parentPath = path; !parentPath.isEmpty(); )
    {
        //QDir parentDir(parentPath);
        //parentDir.cdUp();
        //parentPath = parentDir.absolutePath();
        parentPath = Split2(parentPath, "/", true).first;

        QString parentLower = parentPath.toLower();
        if(m_PathFilter.contains(parentLower))
			break;
        m_PathFilter.insert(parentLower);
        if(m_RootPath.compare(parentPath, Qt::CaseInsensitive) == 0)
            break;
    }

    if (!m_bUpdatePending)
    {
        m_bUpdatePending = true;
        QTimer::singleShot(250, [this]() {
            m_bUpdatePending = false;
            // Don't invalidate yet - wait for search to complete
            emit filterUpdated();
		});
    }
}

#ifndef _WIN32
static bool IsDriveLink(const QFileInfo& Info)
{
	return Info.isSymLink() && Info.absoluteDir().dirName().compare("dosdevices", Qt::CaseInsensitive) == 0;
}

// What a program of a box deleted of the files below its layer is kept in the layer as a mark:
// a device file with the numbers 0, 0 under the name of what is gone (the overlay's own way).
// A folder that was deleted and made again has an attribute that hides what was in it below.
// Both are shown for what they are: they are what the box did.
static bool IsDeletionMark(const QFileInfo& Info)
{
	if (Info.isDir() || Info.isFile() || Info.isSymLink())
		return false;
	struct stat Stat;
	return lstat(QFile::encodeName(Info.absoluteFilePath()).constData(), &Stat) == 0 && S_ISCHR(Stat.st_mode) && Stat.st_rdev == 0;
}

static bool IsReplacedFolder(const QFileInfo& Info)
{
	if (!Info.isDir() || Info.isSymLink())
		return false;
	char Value[8];
	return lgetxattr(QFile::encodeName(Info.absoluteFilePath()).constData(), "user.overlay.opaque", Value, sizeof(Value)) > 0 && Value[0] == 'y';
}

QVariant CFileFilterProxyModel::data(const QModelIndex& index, int role) const
{
	if (role == Qt::DisplayRole || role == Qt::ToolTipRole || role == Qt::FontRole || role == Qt::ForegroundRole) {
		if (QFileSystemModel* pModel = qobject_cast<QFileSystemModel*>(sourceModel())) {
			QFileInfo Info = pModel->fileInfo(mapToSource(index).siblingAtColumn(0));
			if (IsDeletionMark(Info)) {
				if (role == Qt::FontRole && index.column() == 0) {
					QFont Font = QSortFilterProxyModel::data(index, role).value<QFont>();
					Font.setStrikeOut(true);
					return Font;
				}
				if (role == Qt::ForegroundRole)
					return QBrush(Qt::gray);
				if (role == Qt::ToolTipRole)
					return tr("%1 was deleted by a program of this box. What the box had of it before is hidden, not gone: Restore brings it back.").arg(Info.fileName());
				if (index.column() == 1)
					return QString();
				if (index.column() == 2)
					return tr("Deleted in this box");
			}
			else if (role == Qt::ToolTipRole && index.column() == 0 && IsReplacedFolder(Info))
				return tr("%1 was deleted and made again by a program of this box: what it held before is hidden.").arg(Info.fileName());
			else if (role == Qt::DisplayRole && index.column() == 2 && IsReplacedFolder(Info))
				return tr("Folder (replaces the one before)");
		}
	}
	if ((role == Qt::DisplayRole && (index.column() == 0 || index.column() == 2)) || (role == Qt::ToolTipRole && index.column() == 0)) {
		if (QFileSystemModel* pModel = qobject_cast<QFileSystemModel*>(sourceModel())) {
			QFileInfo Info = pModel->fileInfo(mapToSource(index).siblingAtColumn(0));
			if (IsDriveLink(Info))
				return index.column() == 0 ? QString("%1 -> %2").arg(Info.fileName(), Info.symLinkTarget()) : tr("Link");
		}
	}
	return QSortFilterProxyModel::data(index, role);
}

bool CFileFilterProxyModel::hasChildren(const QModelIndex& parent) const
{
	if (parent.isValid()) {
		if (QFileSystemModel* pModel = qobject_cast<QFileSystemModel*>(sourceModel())) {
			if (IsDriveLink(pModel->fileInfo(mapToSource(parent).siblingAtColumn(0))))
				return false;
		}
	}
	return QSortFilterProxyModel::hasChildren(parent);
}

bool CFileFilterProxyModel::canFetchMore(const QModelIndex& parent) const
{
	if (parent.isValid()) {
		if (QFileSystemModel* pModel = qobject_cast<QFileSystemModel*>(sourceModel())) {
			if (IsDriveLink(pModel->fileInfo(mapToSource(parent).siblingAtColumn(0))))
				return false;
		}
	}
	return QSortFilterProxyModel::canFetchMore(parent);
}
#endif

bool CFileFilterProxyModel::filterAcceptsRow(int source_row, const QModelIndex& source_parent) const
{
#ifndef _WIN32
	if (QFileSystemModel* pModel = qobject_cast<QFileSystemModel*>(sourceModel())) {
		QModelIndex Index = pModel->index(source_row, 0, source_parent);
		QFileInfo Info = pModel->fileInfo(Index);
		// A prefix's dosdevices holds the links that are its drive letters - c: to its own drive_c,
		// z: to the root of the system, others to drives and devices. The links are shown as what
		// they are; what they lead to is no content of the box and is not gone into.
		if (source_parent.isValid() && IsDriveLink(pModel->fileInfo(source_parent)))
			return false;
	}
#endif

	if (!m_bFilterActive)
		return true;

	// While search is in progress, show everything - don't filter yet
	if (m_bSearchInProgress)
		return true;

    // Nothing to filter against
    if (m_PathFilter.isEmpty() && (!m_SearchPattern.isValid() || m_SearchPattern.pattern().isEmpty()))
        return true;

	QFileSystemModel* fileModel = qobject_cast<QFileSystemModel*>(sourceModel());
	if (!fileModel)
		return true;

	QModelIndex index = fileModel->index(source_row, 0, source_parent);
	if (!index.isValid())
		return false;

    QString filePath = fileModel->filePath(index);
    QString loweredPath = filePath.toLower();
    if (m_PathFilter.contains(loweredPath))
        return true;

	QString fileName = fileModel->fileName(index);
	if (m_SearchPattern.match(fileName).hasMatch())
		return true;

	return false;
}

bool CFileFilterProxyModel::lessThan(const QModelIndex &source_left, const QModelIndex &source_right) const
{
    QFileSystemModel* fileModel = qobject_cast<QFileSystemModel*>(sourceModel());
    if (fileModel) {
        bool leftIsDir = fileModel->isDir(source_left);
        bool rightIsDir = fileModel->isDir(source_right);
        if (leftIsDir != rightIsDir)
            return sortOrder() == Qt::AscendingOrder ? leftIsDir : !leftIsDir;
#ifdef _WIN32
        if (source_left.column() == 1) {
            qint64 Left = leftIsDir ? m_FolderSizes.value(fileModel->filePath(source_left), -1) : fileModel->size(source_left);
            qint64 Right = rightIsDir ? m_FolderSizes.value(fileModel->filePath(source_right), -1) : fileModel->size(source_right);
            if (Left != Right)
                return Left < Right;
            return fileModel->fileName(source_left) < fileModel->fileName(source_right);
        }
#endif
    }

    return QSortFilterProxyModel::lessThan(source_left, source_right);
}

////////////////////////////////////////////////////////////////////////////////////////
// CFileView

QSet<CFileView*> CFileView::s_Instances;

QString CFileView::DocumentationUrl()
{
	return QStringLiteral("sbie://docs/PlusContent/FileBrowser/");
}

CFileView::CFileView(QWidget *parent)
	: QWidget(parent)
{
    m_pMainLayout = new QGridLayout();
	m_pMainLayout->setContentsMargins(0,0,0,0);
	this->setLayout(m_pMainLayout);

    m_pTreeView = new QTreeViewEx();
	setProperty("documentationBackgroundGuide", DocumentationUrl());
	CControlHelp::BindTreeBackground(m_pTreeView, DocumentationUrl());
    m_pTreeView->setColumnFixed(0, true);
    m_pTreeView->setAlternatingRowColors(theConf->GetBool("Options/AltRowColors", false));
    m_pMainLayout->addWidget(m_pTreeView, 0, 0);

    m_pFileModel = NULL;
	m_pProxyModel = NULL;
	m_pFinder = NULL;

    m_pTreeView->setSortingEnabled(true);
    m_pTreeView->setSelectionMode(QAbstractItemView::ExtendedSelection);

    m_pRestoreTimer = new QTimer(this);
    m_pRestoreTimer->setSingleShot(true);
    connect(m_pRestoreTimer, &QTimer::timeout, this,
        &CFileView::FinalizeFocus);

	QStyle* pStyle = QStyleFactory::create("windows");
	m_pTreeView->setStyle(pStyle);
    m_pTreeView->setItemDelegate(new CTreeItemDelegate());

	m_pTreeView->setExpandsOnDoubleClick(false);

	m_pTreeView->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_pTreeView, SIGNAL(customContextMenuRequested( const QPoint& )), this, SLOT(OnFileMenu(const QPoint &)));
	connect(m_pTreeView, SIGNAL(doubleClicked(const QModelIndex &)), this, SLOT(OnFileDblClick(const QModelIndex &)));
	
	m_pFinder = new CFinder(this, this, 0);
	m_pFinder->SetTree(m_pTreeView);
	connect(this, SIGNAL(destroyed()), m_pFinder, SLOT(deleteLater()));
	connect(m_pFinder, SIGNAL(SetFilter(const QRegularExpression&, int, int)),
		this, SLOT(OnSetFilter(const QRegularExpression&, int, int)));

	m_pMainLayout->addWidget(m_pFinder, 1, 0);

    s_Instances.insert(this);
}

CFileView::~CFileView()
{
    s_Instances.remove(this);

    SaveState();

    if (m_pSearchThread) {
        m_pSearchThread->cancel();
        m_pSearchThread->wait();
    }
}

void CFileView::SaveState()
{
    if(m_pFileModel)
        theConf->SetBlob("MainWindow/FileTree_Columns", m_pTreeView->header()->saveState());
}

static bool IsSameOrDescendantPath(const QString& Path, const QString& Parent)
{
    if (Path.compare(Parent, Qt::CaseInsensitive) == 0)
        return true;

    return Path.startsWith(Parent, Qt::CaseInsensitive) &&
        (Parent.endsWith("\\") ||
            (Path.length() > Parent.length() && Path.at(Parent.length()) == '\\'));
}

QStringList CFileView::GetExpandedPaths() const
{
    QStringList Paths;
    if (!m_pFileModel || !m_pProxyModel)
        return Paths;

    QList<QModelIndex> Parents;
    QModelIndex RootIndex = m_pTreeView->rootIndex();
    if (!RootIndex.isValid())
        return Paths;
    Parents.append(RootIndex);

    while (!Parents.isEmpty()) {
        QModelIndex Parent = Parents.takeLast();
        for (int Row = 0; Row < m_pProxyModel->rowCount(Parent); ++Row) {
            QModelIndex Index = m_pProxyModel->index(Row, 0, Parent);
            if (!Index.isValid() || !m_pTreeView->isExpanded(Index))
                continue;

            QModelIndex SourceIndex = m_pProxyModel->mapToSource(Index);
            if (!SourceIndex.isValid())
                continue;

            Paths.append(m_pFileModel->filePath(SourceIndex));
            Parents.append(Index);
        }
    }

    return Paths;
}

QStringList CFileView::GetFocusPaths(const QStringList& RemovedPaths,
    QString& FocusParentPath) const
{
    QStringList Paths;
    FocusParentPath.clear();
    if (!m_pFileModel || !m_pProxyModel || !m_pTreeView->selectionModel())
        return Paths;

    QModelIndex CurrentIndex = m_pTreeView->currentIndex();
    QModelIndexList SelectedIndexes = m_pTreeView->selectionModel()->selectedIndexes();
    if (CurrentIndex.isValid()
        && m_pTreeView->selectionModel()->isSelected(CurrentIndex))
        SelectedIndexes.prepend(CurrentIndex);
    else
        CurrentIndex = SelectedIndexes.isEmpty()
            ? QModelIndex() : SelectedIndexes.first();

    foreach (const QModelIndex& Index, SelectedIndexes) {
        QModelIndex SourceIndex = m_pProxyModel->mapToSource(Index);
        if (!SourceIndex.isValid())
            continue;

        QString Path = m_pFileModel->filePath(SourceIndex);
        if (!Path.isEmpty() && !Paths.contains(Path, Qt::CaseInsensitive))
            Paths.append(Path);
    }

    if (!CurrentIndex.isValid())
        return Paths;

    QStringList NormalizedRemovedPaths;
    foreach (const QString& RemovedPath, RemovedPaths)
        NormalizedRemovedPaths.append(
            QDir::cleanPath(RemovedPath).replace("/", "\\"));

    QModelIndex AnchorIndex = CurrentIndex;
    QModelIndex CurrentSourceIndex = m_pProxyModel->mapToSource(CurrentIndex);
    QString AnchorPath = m_pFileModel->filePath(CurrentSourceIndex);
    QString NormalizedAnchorPath = QDir::cleanPath(AnchorPath).replace("/", "\\");
    foreach (const QString& RemovedPath, NormalizedRemovedPaths) {
        if (!IsSameOrDescendantPath(NormalizedAnchorPath, RemovedPath))
            continue;

        QModelIndex SourceIndex = m_pFileModel->index(RemovedPath);
        QModelIndex RemovedIndex = m_pProxyModel->mapFromSource(SourceIndex);
        if (RemovedIndex.isValid()) {
            AnchorIndex = RemovedIndex;
            AnchorPath = m_pFileModel->filePath(SourceIndex);
        }
        break;
    }

    FocusParentPath = QFileInfo(AnchorPath).absolutePath();
    QModelIndex ParentIndex = AnchorIndex.parent();
    int RowCount = m_pProxyModel->rowCount(ParentIndex);

    auto AppendCandidate = [&](int Row) {
        QModelIndex SourceIndex = m_pProxyModel->mapToSource(
            m_pProxyModel->index(Row, 0, ParentIndex));
        QString Path = m_pFileModel->filePath(SourceIndex);
        QString CandidatePath = QDir::cleanPath(Path).replace("/", "\\");
        foreach (const QString& RemovedPath, NormalizedRemovedPaths) {
            if (IsSameOrDescendantPath(CandidatePath, RemovedPath))
                return;
        }
        if (!Path.isEmpty() && !Paths.contains(Path, Qt::CaseInsensitive))
            Paths.append(Path);
    };

    for (int Row = AnchorIndex.row() + 1; Row < RowCount; ++Row)
        AppendCandidate(Row);
    for (int Row = AnchorIndex.row() - 1; Row >= 0; --Row)
        AppendCandidate(Row);

    return Paths;
}

void CFileView::RestoreExpandedPaths(const QStringList& Paths,
    const QStringList& FocusPaths, const QString& FocusParentPath)
{
    m_ExpandedPaths = Paths;
    m_FocusPaths = FocusPaths;
    m_FocusParentPath = FocusParentPath;
    if ((m_ExpandedPaths.isEmpty() && m_FocusPaths.isEmpty()
        && m_FocusParentPath.isEmpty()) || !m_pFileModel || !m_pProxyModel)
        return;

    RestoreExpandedPaths();
    QTimer::singleShot(0, this, [this]() { RestoreExpandedPaths(); });
}

void CFileView::RestoreExpandedPaths()
{
    if (!m_pFileModel || !m_pProxyModel)
        return;

    for (int i = 0; i < m_ExpandedPaths.count();) {
        const QString Path = m_ExpandedPaths.at(i);
        if (!QFileInfo::exists(Path)) {
            m_ExpandedPaths.removeAt(i);
            continue;
        }

        QModelIndex SourceIndex = m_pFileModel->index(Path);
        if (!SourceIndex.isValid()) {
            QModelIndex SourceParent = m_pFileModel->index(
                QFileInfo(Path).absolutePath());
            if (SourceParent.isValid()
                && m_pFileModel->canFetchMore(SourceParent))
                m_pFileModel->fetchMore(SourceParent);
            ++i;
            continue;
        }

        QModelIndex ProxyIndex = m_pProxyModel->mapFromSource(SourceIndex);
        if (!ProxyIndex.isValid()) {
            QModelIndex SourceParent = m_pFileModel->index(
                QFileInfo(Path).absolutePath());
            if (SourceParent.isValid()
                && m_pFileModel->canFetchMore(SourceParent))
                m_pFileModel->fetchMore(SourceParent);
            ++i;
            continue;
        }

        m_pTreeView->expand(ProxyIndex);
        m_ExpandedPaths.removeAt(i);
    }

    RestoreFocus();
}

void CFileView::RestoreFocus()
{
    if (m_FocusPaths.isEmpty() && m_FocusParentPath.isEmpty())
        return;

    QModelIndex FocusIndex;
    foreach (const QString& Path, m_FocusPaths) {
        if (!QFileInfo::exists(Path))
            continue;

        QModelIndex SourceIndex = m_pFileModel->index(Path);
        FocusIndex = m_pProxyModel->mapFromSource(SourceIndex);
        if (!FocusIndex.isValid()) {
            QModelIndex SourceParent = m_pFileModel->index(
                QFileInfo(Path).absolutePath());
            if (SourceParent.isValid()
                && m_pFileModel->canFetchMore(SourceParent))
                m_pFileModel->fetchMore(SourceParent);
            return;
        }
        break;
    }

    if (!FocusIndex.isValid() && !m_FocusParentPath.isEmpty()) {
        if (!QFileInfo::exists(m_FocusParentPath)) {
            m_RestoreFocusIndex = QPersistentModelIndex();
            FinalizeFocus();
            return;
        }

        QModelIndex SourceParent = m_pFileModel->index(m_FocusParentPath);
        QModelIndex ParentIndex = m_pProxyModel->mapFromSource(SourceParent);

        if (!ParentIndex.isValid())
            return;

        if (ParentIndex != m_pTreeView->rootIndex())
            FocusIndex = ParentIndex;
        else {
            m_RestoreFocusIndex = QPersistentModelIndex();
            FinalizeFocus();
            return;
        }
    }

    if (!FocusIndex.isValid() || !m_pTreeView->selectionModel())
        return;

    m_RestoreFocusIndex = FocusIndex;
    m_pTreeView->setCurrentIndex(FocusIndex);
    m_pTreeView->setFocus(Qt::OtherFocusReason);
    m_pTreeView->scrollTo(FocusIndex, QAbstractItemView::PositionAtCenter);
    m_pTreeView->selectionModel()->select(FocusIndex,
        QItemSelectionModel::ClearAndSelect);
    if (m_ExpandedPaths.isEmpty())
        m_pRestoreTimer->start(250);
}

void CFileView::FinalizeFocus()
{
    m_pRestoreTimer->stop();

    if (m_RestoreFocusIndex.isValid() && m_pTreeView->selectionModel()) {
        m_pTreeView->doItemsLayout();
        m_pTreeView->setCurrentIndex(m_RestoreFocusIndex);
        m_pTreeView->selectionModel()->select(m_RestoreFocusIndex,
            QItemSelectionModel::ClearAndSelect);
        m_pTreeView->setFocus(Qt::OtherFocusReason);
        m_pTreeView->scrollTo(m_RestoreFocusIndex,
            QAbstractItemView::PositionAtCenter);
    }

    m_RestoreFocusIndex = QPersistentModelIndex();
    m_FocusPaths.clear();
    m_FocusParentPath.clear();
}

void CFileView::SetBox(const CSandBoxPtr& pBox)
{
    m_ExpandedPaths.clear();
    m_FocusPaths.clear();
    m_FocusParentPath.clear();
    m_RestoreFocusIndex = QPersistentModelIndex();
    m_pRestoreTimer->stop();

    if (!m_pBox.isNull()) disconnect(m_pBox.data(), SIGNAL(AboutToBeModified()), this, SLOT(OnAboutToBeModified()));

    m_pFinder->Close();

	if (m_pSearchThread) {
        CFileSearchThread* pSearchThread = m_pSearchThread;
        pSearchThread->cancel();
        pSearchThread->wait();
        m_pSearchThread = nullptr;
	}

	m_pBox = pBox;

    if (!m_pBox.isNull()) connect(m_pBox.data(), SIGNAL(AboutToBeModified()), this, SLOT(OnAboutToBeModified()));

    QString Root;
    if (!pBox.isNull() && QFile::exists(pBox->GetFileRoot()))
        Root = pBox->GetFileRoot();
    //if (Root.isEmpty()) {
    //    //Root = theAPI->GetSbiePath();
    //    m_pTreeView->setEnabled(false);
    //}
    //else
    //    m_pTreeView->setEnabled(true);

    if (m_pFileModel) {
        SaveState();

        delete m_pFileModel;
        m_pFileModel = NULL;
    }
	if (m_pProxyModel) {
		delete m_pProxyModel;
		m_pProxyModel = NULL;
	}
    if (!Root.isEmpty()) {
        m_pFileModel = new QFileSystemModel(this);
        connect(m_pFileModel, &QFileSystemModel::directoryLoaded, this,
            [this](const QString&) { RestoreExpandedPaths(); },
            Qt::QueuedConnection);
        m_pFileModel->setFilter(QDir::NoDotAndDotDot | QDir::AllDirs | QDir::Files | QDir::Hidden | QDir::System);

		m_pProxyModel = new CFileFilterProxyModel(this);
		m_pProxyModel->setSourceModel(m_pFileModel);
        connect(m_pProxyModel, &QAbstractItemModel::rowsInserted, this,
            [this]() { RestoreExpandedPaths(); }, Qt::QueuedConnection);
        connect(m_pProxyModel, &QAbstractItemModel::layoutChanged, this,
            [this]() { RestoreExpandedPaths(); }, Qt::QueuedConnection);
        connect(m_pProxyModel, &QAbstractItemModel::modelReset, this,
            [this]() { RestoreExpandedPaths(); }, Qt::QueuedConnection);
        m_pProxyModel->setRecursiveFilteringEnabled(true); // make sure parents stay visible when children match

        // Connect to filterUpdated to restore root index after filter changes
        connect(m_pProxyModel, &CFileFilterProxyModel::filterUpdated, this, [this]() {
            if (!m_RootPath.isEmpty() && m_pFileModel) {
                QModelIndex sourceRoot = m_pFileModel->index(m_RootPath);
                if (sourceRoot.isValid()) {
                    QModelIndex proxyRoot = m_pProxyModel->mapFromSource(sourceRoot);
                    if (proxyRoot.isValid())
                        m_pTreeView->setRootIndex(proxyRoot);
                }
            }
        }, Qt::QueuedConnection);

    }
    m_pTreeView->setModel(m_pProxyModel);

    if (!Root.isEmpty()) {
        QByteArray Columns = theConf->GetBlob("MainWindow/FileTree_Columns");
	    if (!Columns.isEmpty())
		    m_pTreeView->header()->restoreState(Columns);
#ifndef _WIN32
	    else
		    m_pTreeView->setColumnWidth(0, 320); // names here are paths of some depth, and links with their targets
#endif
    }

    if (!Root.isEmpty())
    {
		m_RootPath = Root;
		m_pProxyModel->SetRootPath(Root);
#ifdef _WIN32
		QString Mount = pBox->GetMountRoot();
		if (!Mount.isEmpty())
			Mount += "\\" + (pBox->GetBool("UseRamDisk") ? pBox->GetName() : QString("Sandbox"));
		WatchFolderSizes(m_pTreeView, m_pProxyModel, { QDir::cleanPath(Root), Mount });
#endif
		QModelIndex rootIndex = m_pFileModel->setRootPath(Root);
        m_pTreeView->setRootIndex(m_pProxyModel->mapFromSource(rootIndex));

        m_pTreeView->expand(m_pProxyModel->mapFromSource(m_pFileModel->index(Root + "/drive")));
        m_pTreeView->expand(m_pProxyModel->mapFromSource(m_pFileModel->index(Root + "/share")));
        m_pTreeView->expand(m_pProxyModel->mapFromSource(m_pFileModel->index(Root + "/user")));
        //m_pTreeView->expand(m_pProxyModel->mapFromSource(m_pFileModel->index(Root + "/user/all")));
        //m_pTreeView->expand(m_pProxyModel->mapFromSource(m_pFileModel->index(Root + "/user/current")));
    }
	else
	{
		m_RootPath.clear();
		if (m_pProxyModel)
			m_pProxyModel->SetRootPath(QString());
	}
}

void CFileView::OnAboutToBeModified()
{
    if (sender() == m_pBox.data())
        SetBox(CSandBoxPtr());
}

void CFileView::OnSetFilter(const QRegularExpression& Exp, int iOptions, int Column)
{
	if (!m_pProxyModel || !m_pFileModel)
		return;

	QString pattern = Exp.pattern();

	if (pattern.isEmpty())
	{
		m_pProxyModel->ClearFilter();

		if (!m_RootPath.isEmpty() && m_pFileModel)
		{
			QModelIndex sourceRoot = m_pFileModel->index(m_RootPath);
			if (sourceRoot.isValid())
			{
				QModelIndex proxyRoot = m_pProxyModel->mapFromSource(sourceRoot);
				m_pTreeView->setRootIndex(proxyRoot);
			}
		}
		return;
	}

	QRegularExpression::PatternOptions options = QRegularExpression::NoPatternOption;
	if ((iOptions & CFinder::eCaseSens) == 0)
		options |= QRegularExpression::CaseInsensitiveOption;

	QRegularExpression searchPattern(pattern, options);

	if (!searchPattern.isValid()) {
		m_pProxyModel->ClearFilter();
		return;
	}

	m_pProxyModel->SetSearchPattern(searchPattern);

	// Don't call setRootIndex here - it can trigger premature filtering
	// The search completion will handle the view update

    if (!m_bSearchPending) {
        m_bSearchPending = true;

        QTimer::singleShot(250, this, SLOT(DoSearch()));
    }
}

void CFileView::DoSearch()
{
    m_bSearchPending = false;

    if (!m_pProxyModel || !m_pFileModel)
		return;

	if (m_pSearchThread) {
		m_pSearchThread->cancel();
		m_pSearchThread->wait();
	}

	m_pProxyModel->ClearPathFilter();

	QRegularExpression searchPattern = m_pProxyModel->GetSearchPattern();

	if (!searchPattern.isValid() || searchPattern.pattern().isEmpty())
		return;

    // mark search active so filterAcceptsRow keeps everything visible
    m_pProxyModel->SetSearchInProgress(true);

	m_pSearchThread = new CFileSearchThread(m_RootPath, searchPattern, this);
    CFileSearchThread* pSearchThread = m_pSearchThread;

	connect(m_pSearchThread, &CFileSearchThread::pathFound, m_pProxyModel, &CFileFilterProxyModel::AddPathFilter, Qt::QueuedConnection);

	connect(m_pSearchThread, &CFileSearchThread::progressUpdate, m_pFinder, &CFinder::SetProgress, Qt::QueuedConnection);

	connect(m_pSearchThread, &QThread::finished, this, [this, pSearchThread]() {
        if (m_pSearchThread != pSearchThread) {
            pSearchThread->deleteLater();
            return;
        }

        // Search completed - now activate filtering to show only results
        m_pProxyModel->SetSearchInProgress(false);
        m_pProxyModel->RefreshFilter();

        // restore root after filtering so the tree shows results
        if (!m_RootPath.isEmpty() && m_pFileModel) {
            QModelIndex sourceRoot = m_pFileModel->index(m_RootPath);
            if (sourceRoot.isValid()) {
                QModelIndex proxyRoot = m_pProxyModel->mapFromSource(sourceRoot);
                if (proxyRoot.isValid())
                    m_pTreeView->setRootIndex(proxyRoot);
            }
        }
        
        m_pFinder->HideProgress();
        pSearchThread->deleteLater();
        m_pSearchThread = nullptr;
        m_pTreeView->expandAll();
    }, Qt::QueuedConnection);

    m_pFinder->ShowProgress();
	m_pSearchThread->start();
}

#ifdef _WIN32
#include <windows.h>
#include <Shlobj.h>
#include <sherrors.h>
#include <atlbase.h>
#endif

#define MENU_SANDBOX            -1
#define MENU_RECOVER            1
#define MENU_RECOVER_TO_ANY     2
#define MENU_CREATE_SHORTCUT    3
#define MENU_CHECK_FILE         4
#define MENU_PIN_FILE           5
#define MENU_DELETE_FILE        6

#ifdef _WIN32 // the menu of Windows' shell; here the entries are our own, see OnFileMenu
void addSeparatorToShellContextMenu(HMENU hMenu)
{
    MENUITEMINFO menu_item_info;
    memset(&menu_item_info, 0, sizeof(MENUITEMINFO));
    menu_item_info.cbSize = sizeof(MENUITEMINFO);
    menu_item_info.fType = MFT_SEPARATOR;
    menu_item_info.wID = 0;
    InsertMenuItem(hMenu, 0, TRUE, &menu_item_info);
}
#endif

#ifdef _WIN32 // the menu of Windows' shell; here the entries are our own, see OnFileMenu
void addItemToShellContextMenu(HMENU hMenu, const wchar_t *name, int ID, bool bChecked = false)
{
    MENUITEMINFOW menu_item_info;
    memset(&menu_item_info, 0, sizeof(MENUITEMINFO));
    menu_item_info.cbSize = sizeof(MENUITEMINFO);
    menu_item_info.fMask = MIIM_ID | MIIM_STRING | MIIM_DATA;
    if (bChecked) {
        menu_item_info.fMask |= MIIM_STATE;
        menu_item_info.fState |= MFS_CHECKED;
    }
    menu_item_info.wID = 0xF000 + ID;
    menu_item_info.dwTypeData = (wchar_t*)name;
    InsertMenuItemW(hMenu, 0, TRUE, &menu_item_info);
}
#endif

#ifdef _WIN32 // the menu of Windows' shell; here the entries are our own, see OnFileMenu
void RemoveMenuItemByVerb(HMENU hMenu, IContextMenu* pContextMenu, UINT idCmdFirst, UINT idCmdLast, const std::wstring& verbToRemove)
{
    int itemCount = GetMenuItemCount(hMenu);
    for (int i = itemCount - 1; i >= 0; --i)
    {
        MENUITEMINFO menuItemInfo = { 0 };
        menuItemInfo.cbSize = sizeof(MENUITEMINFO);
        menuItemInfo.fMask = MIIM_ID | MIIM_SUBMENU;

        if (GetMenuItemInfo(hMenu, i, TRUE, &menuItemInfo))
        {
            if (menuItemInfo.hSubMenu)
            {
                // Recursive call for submenus
                RemoveMenuItemByVerb(menuItemInfo.hSubMenu, pContextMenu, idCmdFirst, idCmdLast, verbToRemove);

                // Remove the submenu if it's empty
                if (GetMenuItemCount(menuItemInfo.hSubMenu) == 0)
                {
                    DeleteMenu(hMenu, i, MF_BYPOSITION);
                }
            }
            else
            {
                UINT cmdID = menuItemInfo.wID;
                if (cmdID >= idCmdFirst && cmdID < idCmdLast)
                {
                    // Retrieve the verb associated with this command ID
                    wchar_t verbBuffer[256] = { 0 };
                    HRESULT hr = pContextMenu->GetCommandString(
                        cmdID - idCmdFirst,   // Adjust for idCmdFirst
                        GCS_VERBW,
                        NULL,
                        (LPSTR)verbBuffer,
                        sizeof(verbBuffer) / sizeof(wchar_t)
                    );

                    if (SUCCEEDED(hr))
                    {
                        if (_wcsicmp(verbBuffer, verbToRemove.c_str()) == 0)
                        {
                            // Remove the menu item
                            DeleteMenu(hMenu, i, MF_BYPOSITION);
                        }
                    }
                }
            }
        }
    }
}
#endif

int openShellContextMenu(const QStringList& Files, void* parentWindow, const CSandBoxPtr& pBox, QString* pPin = NULL)
{
#ifdef _WIN32
    CComPtr<IShellFolder> pDesktop;
    if (!SUCCEEDED(SHGetDesktopFolder(&pDesktop)))
        return 0;

    std::list<CComHeapPtr<ITEMIDLIST_ABSOLUTE>> items;
    items.resize(Files.count());
    auto IT = items.begin();
    foreach(QString File, Files) {
        //CComPtr<IShellItem> item;
        //SHCreateItemFromParsingName(File.toStdWString().c_str(), NULL, IID_PPV_ARGS(&item));
        //CComQIPtr<IPersistIDList> idl(item);
        //idl->GetIDList(&*IT++);
        pDesktop->ParseDisplayName((HWND)parentWindow, NULL, (wchar_t*)File.toStdWString().c_str(), NULL, &*IT++, NULL);
    }

    std::vector<LPCITEMIDLIST> list;
    list.resize(items.size());
    LPCITEMIDLIST* listPtr = &list.front();
    for (auto I = items.begin(); I != items.end(); I++)
        *listPtr++ = *I;

    CComPtr<IContextMenu> pContextMenu;
    //CComPtr<IShellItemArray> array;
    //SHCreateShellItemArrayFromIDLists(list.size(), (LPCITEMIDLIST*)&list.front(), &array);
    //array->BindToHandler(NULL, BHID_SFUIObject, IID_PPV_ARGS(&pContextMenu)); // note: this fails when the files have different parent folders
    //if (!pContextMenu) // note: with the below approach properties and delete does not work, so a custom handler would be needed
    //    pDesktop->GetUIObjectOf((HWND)parentWindow, list.size(), (LPCITEMIDLIST*)&list.front(), IID_IContextMenu, NULL, (void**)&pContextMenu); 
    {
        DEFCONTEXTMENU details = { 0 };
        details.hwnd = (HWND)parentWindow;
        //details.pcmcb = pContextMenuCB;
        //details.pidlFolder = NULL;
        details.psf = pDesktop;
        details.cidl = list.size();
        details.apidl = reinterpret_cast<PCUITEMID_CHILD_ARRAY>(&list.front());
        //details.punkAssociationInfo = NULL;
        //details.cKeys = 0;
        //details.aKeys = NULL;
        SHCreateDefaultContextMenu(&details, IID_IContextMenu, reinterpret_cast<LPVOID*>(&pContextMenu));
    }
    if (!pContextMenu)
        return 0;

    HMENU hMenu = CreatePopupMenu();
    if (!hMenu)
        return 0;
    UINT idCmdFirst = 1;
    HRESULT hrMenu = pContextMenu->QueryContextMenu(hMenu, 0, idCmdFirst, 0x7FFF, CMF_NORMAL);
    if (SUCCEEDED(hrMenu))
    {
        UINT nMenuItems = HRESULT_CODE(hrMenu);
        UINT idCmdLast = idCmdFirst + nMenuItems;

        RemoveMenuItemByVerb(hMenu, pContextMenu, idCmdFirst, idCmdLast, L"open");

        addSeparatorToShellContextMenu(hMenu);

        std::wstring Str1 = CFileView::tr("Create Shortcut").toStdWString();
        if (Files.count() == 1) 
        {
            addItemToShellContextMenu(hMenu, Str1.c_str(), MENU_CREATE_SHORTCUT);

            if (pPin)  
            {
                auto pBoxPlus = pBox.objectCast<CSandBoxPlus>();
                QStringList RunOptions = pBox->GetTextList("RunCommand", true);

                QString FoundPin;
                QString FileName = Files.first();
                foreach(const QString & RunOption, RunOptions) {
		            QVariantMap Entry = GetRunEntry(RunOption);
		            QString CmdFile = pBoxPlus->GetCommandFile(Entry["Command"].toString());
		            if(CmdFile.compare(FileName, Qt::CaseInsensitive) == 0) {
                        FoundPin = RunOption;
                        break;
                    }
                }

                *pPin = FoundPin;

                std::wstring Str5 = CFileView::tr("Pin to Box Run Menu").toStdWString();
                addItemToShellContextMenu(hMenu, Str5.c_str(), MENU_PIN_FILE, !FoundPin.isEmpty());
            }

            addSeparatorToShellContextMenu(hMenu);
        }

        std::wstring Str2 = CFileView::tr("Recover to Any Folder").toStdWString();
        addItemToShellContextMenu(hMenu, Str2.c_str(), MENU_RECOVER_TO_ANY);
        std::wstring Str3 = CFileView::tr("Recover to Same Folder").toStdWString();
        addItemToShellContextMenu(hMenu, Str3.c_str(), MENU_RECOVER);
        
        if (!CSandMan::GetFileCheckers(pBox).isEmpty()) {
            std::wstring Str4 = CFileView::tr("Run Recovery Checks").toStdWString();
            addItemToShellContextMenu(hMenu, Str4.c_str(), MENU_CHECK_FILE);
        }

        POINT point;
        GetCursorPos(&point);
        int iCmd = TrackPopupMenuEx(hMenu, TPM_RETURNCMD, point.x, point.y, (HWND)parentWindow, NULL);
        if (iCmd > 0)
        {
            if ((iCmd & 0xF000) == 0xF000) {
                DestroyMenu(hMenu);
                return iCmd & 0x0FFF;
            }

            wchar_t verbBuffer[256] = {0};
            HRESULT hr = pContextMenu->GetCommandString(iCmd - 1, GCS_VERBW, NULL, (LPSTR)verbBuffer, sizeof(verbBuffer) / sizeof(wchar_t));

            if (SUCCEEDED(hr)) {
                qDebug() << verbBuffer;
                if (_wcsicmp(verbBuffer, L"sandbox") == 0) {
                    DestroyMenu(hMenu);
                    return MENU_SANDBOX;
                }
                if (_wcsicmp(verbBuffer, L"delete") == 0) {
                    DestroyMenu(hMenu);
                    return MENU_DELETE_FILE;
                }
            }
            
            CMINVOKECOMMANDINFOEX info = { 0 };
            info.cbSize = sizeof(info);
            info.fMask = CMIC_MASK_UNICODE;
            info.hwnd = (HWND)parentWindow;
            info.lpVerb = MAKEINTRESOURCEA(iCmd - 1);
            info.lpVerbW = MAKEINTRESOURCEW(iCmd - 1);
            info.nShow = SW_SHOWNORMAL;
            pContextMenu->InvokeCommand((LPCMINVOKECOMMANDINFO)&info);
        }
    }
    DestroyMenu(hMenu);

    return 0;
#else
	return {};
#endif
}

#ifdef _WIN32 // the menu of Windows' shell; here the entries are our own, see OnFileMenu
static HRESULT deleteShellItems(const QStringList& Files, HWND parentWindow)
{
    CComPtr<IFileOperation> operation;
    HRESULT hr = operation.CoCreateInstance(CLSID_FileOperation);
    if (FAILED(hr))
        return hr;

    hr = operation->SetOwnerWindow(parentWindow);
    if (FAILED(hr))
        return hr;

    hr = operation->SetOperationFlags(FOF_ALLOWUNDO | FOF_WANTNUKEWARNING);
    if (FAILED(hr))
        return hr;

    foreach(QString File, Files) {
        while (File.length() > 3 && File.endsWith("\\"))
            File.chop(1);

        CComPtr<IShellItem> item;
        hr = SHCreateItemFromParsingName((LPCWSTR)File.utf16(), NULL,
            IID_PPV_ARGS(&item));
        if (FAILED(hr))
            return hr;

        hr = operation->DeleteItem(item, NULL);
        if (FAILED(hr))
            return hr;
    }

    hr = operation->PerformOperations();
    if (FAILED(hr))
        return hr;

    BOOL aborted = FALSE;
    hr = operation->GetAnyOperationsAborted(&aborted);
    return SUCCEEDED(hr) && aborted ? HRESULT_FROM_WIN32(ERROR_CANCELLED) : hr;
}
#endif

void CFileView::OnFileMenu(const QPoint&)
{
#ifdef _WIN32
    if (!m_pFileModel) return;

    QStringList Files;
    foreach(const QModelIndex & Index, m_pTreeView->selectionModel()->selectedIndexes()) {
		QModelIndex sourceIndex = m_pProxyModel ? m_pProxyModel->mapToSource(Index) : Index;
        QString BoxedPath = m_pFileModel->fileInfo(sourceIndex).absoluteFilePath().replace("/", "\\");
        if (m_pFileModel->fileInfo(sourceIndex).isDir())
            BoxedPath += "\\";

        bool bFound = false;
        foreach(const QString & File, Files) {
            if (IsSameOrDescendantPath(BoxedPath, File))
                bFound = true;
            else if (IsSameOrDescendantPath(File, BoxedPath))
                Files.removeOne(File);
        }

        if(!bFound)
            Files.append(BoxedPath);
    }

    if (Files.isEmpty())
        return;

    QString FoundPin;
    int iCmd = openShellContextMenu(Files, (void*)this->winId(), m_pBox, &FoundPin);
    if (iCmd == 0)
        return;

    QString RecoveryFolder;
    switch (iCmd)
    {
        case MENU_SANDBOX:{
            if (!Files.isEmpty()) {
                QString WrkDir = QFileInfo(Files.first()).absoluteDir().path().replace("/", "\\");
                foreach(const QString & Command, Files)
			        theGUI->RunStart(m_pBox->GetName(), Command, CBoxAPI::eStartDefault, WrkDir);
            }
            break;
        }
        case MENU_RECOVER_TO_ANY:
            RecoveryFolder = QFileDialog::getExistingDirectory(this, CFileView::tr("Select Directory")).replace("/", "\\");
            if (RecoveryFolder.isEmpty())
                break;
        case MENU_RECOVER:
        {
            QList<StrPair> AllFiles;
            foreach(const QString& File, Files)
            {
                if (File.right(1) == "\\") {
                    int pos = File.lastIndexOf("\\", File.length()-2) + 1;
                    foreach(QString SubFile, ListDir(File))
                        AllFiles.append({ File.left(pos), (File + SubFile.replace("/", "\\")).mid(pos) });
                }
                else
                {
                    int pos = File.lastIndexOf("\\") + 1;
                    AllFiles.append({ File.left(pos), File.mid(pos) });
                }
            }

            QList<QPair<QString, QString>> FileList;
            foreach(const StrPair& Pair, AllFiles) 
            {
                if (!RecoveryFolder.isEmpty()) {
                    FileList.append(qMakePair(Pair.first + Pair.second, RecoveryFolder + "\\" + Pair.second));
                }
                else {
                    QString RealPath = theAPI->GetRealPath(m_pBox.data(), Pair.first + Pair.second);
                    FileList.append(qMakePair(Pair.first + Pair.second, RealPath));
                }
            }

            SB_PROGRESS Status = theGUI->RecoverFiles(m_pBox->GetName(), FileList, theGUI, 0);
            if (Status.GetStatus() == OP_ASYNC)
                theGUI->AddAsyncOp(Status.GetValue());

            break;
        }
        case MENU_CHECK_FILE:
        {
            SB_PROGRESS Status = theGUI->CheckFiles(m_pBox->GetName(), Files);
            if (Status.GetStatus() == OP_ASYNC)
                theGUI->AddAsyncOp(Status.GetValue());
            break;
        }
        case MENU_DELETE_FILE:
        {
            struct SFileViewState {
                QPointer<CFileView> View;
                CSandBoxPtr Box;
                QStringList ExpandedPaths;
                QStringList FocusPaths;
                QString FocusParentPath;
            };

            CSandBoxPtr pBox = m_pBox;
            QString FileRoot = pBox->GetFileRoot();
            QList<SFileViewState> FileViews;
            foreach(CFileView* pFileView, s_Instances) {
                if (!pFileView->m_pBox.isNull()
                    && pFileView->m_pBox->GetFileRoot().compare(
                        FileRoot, Qt::CaseInsensitive) == 0) {
                    SFileViewState FileView = {
                        QPointer<CFileView>(pFileView), pFileView->m_pBox,
                        pFileView->GetExpandedPaths(),
                        QStringList(), QString() };
                    FileView.FocusPaths = pFileView->GetFocusPaths(Files,
                        FileView.FocusParentPath);
                    FileViews.append(FileView);
                    pFileView->SetBox(CSandBoxPtr());
                }
            }

            HRESULT hr = deleteShellItems(Files, (HWND)window()->winId());

            foreach(const SFileViewState& FileView, FileViews) {
                if (!FileView.View)
                    continue;

                FileView.View->SetBox(FileView.Box);
                FileView.View->RestoreExpandedPaths(FileView.ExpandedPaths,
                    FileView.FocusPaths, FileView.FocusParentPath);
            }

            if (FAILED(hr)
                && hr != HRESULT_FROM_WIN32(ERROR_CANCELLED)
                && hr != COPYENGINE_E_USER_CANCELLED
                && hr != COPYENGINE_E_CANCELLED) {
                QMessageBox::critical(this, tr("Delete Failed"),
                    tr("The selected files could not be deleted.\n\nError: 0x%1")
                    .arg((quint32)hr, 8, 16, QChar('0')));
            }
            break;
        }
        case MENU_PIN_FILE:
        {
            auto pBoxPlus = m_pBox.objectCast<CSandBoxPlus>();
            if (FoundPin.isEmpty())
				pBoxPlus->AppendText("RunCommand", Split2(Files.first(), "\\", true).second + "|" + pBoxPlus->MakeBoxCommand(Files.first()));
            else
				pBoxPlus->DelValue("RunCommand", FoundPin);
            break;
        }
        case MENU_CREATE_SHORTCUT:
        {
            QString BoxName = m_pBox->GetName();
            QString LinkPath = Files.first();
            QString LinkName = LinkPath.mid(LinkPath.lastIndexOf("\\") + 1);

			QString Path = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation).replace("/", "\\");
			//Path = QFileDialog::getExistingDirectory(this, tr("Select Directory to create Shortcut in"), Path).replace("/", "\\");
			//if (Path.isEmpty())
			//	return;

			if (Path.right(1) != "\\")
				Path.append("\\");
			Path += "[" + BoxName + "] " + LinkName;

			Path = QFileDialog::getSaveFileName(this, tr("Create Shortcut to sandbox %1").arg(BoxName), Path, QString("Shortcut files (*.lnk)")).replace("/", "\\");
			if (Path.isEmpty())
				return;

            QString StartExe = theAPI->GetSbiePath() + "\\SandMan.exe";
			QString WrkDir = QFileInfo(LinkPath).absoluteDir().path().replace("/", "\\");
			CSbieUtils::CreateShortcut(StartExe, Path, LinkName, BoxName, LinkPath, LinkPath, 0, WrkDir);

            break;
        }
    }

#elif defined(PRODUCT_WINEBOXIE)
    // No shell to ask for a menu here: the entries are our own. A path is this
    // system's, of a file in the box's folder; a file of the box's layer is, for
    // the programs of the box, in the home folder (see CWineAPI::GetRealPath).
    if (!m_pFileModel || m_pBox.isNull()) return;

    QStringList Files; // folders with a "/" behind them
    foreach(const QModelIndex & Index, m_pTreeView->selectionModel()->selectedIndexes()) {
        QModelIndex sourceIndex = m_pProxyModel ? m_pProxyModel->mapToSource(Index) : Index;
        QFileInfo Info = m_pFileModel->fileInfo(sourceIndex);
        QString BoxedPath = Info.absoluteFilePath();
        if (Info.isDir() && !Info.isSymLink())
            BoxedPath += "/";

        bool bFound = false;
        foreach(const QString & File, Files) {
            if (BoxedPath == File || (File.endsWith("/") && BoxedPath.startsWith(File)))
                bFound = true;
            else if (BoxedPath.endsWith("/") && File.startsWith(BoxedPath))
                Files.removeOne(File);
        }
        if (!bFound)
            Files.append(BoxedPath);
    }
    if (Files.isEmpty())
        return;

    auto pBoxPlus = m_pBox.objectCast<CSandBoxPlus>();
    auto Plain = [](QString File) { while (File.length() > 1 && File.endsWith("/")) File.chop(1); return File; };

    // Marks of what was deleted in the box: nothing to run, recover or throw away - only to take
    // away again, which brings back what the box had before.
    QStringList Marks;
    foreach(const QString & File, Files) {
        if (IsDeletionMark(QFileInfo(File)))
            Marks.append(File);
    }
    if (!Marks.isEmpty()) {
        // A snapshot stays what it was when it was taken: a deletion it holds is shown, not taken back.
        QString Kept = m_pBox->GetFileRoot() + "/snapshots/";
        bool bInSnapshot = false;
        foreach(const QString & Mark, Marks)
            bInSnapshot |= Mark.startsWith(Kept);
        QMenu MarkMenu(this);
        QAction* pRestore = MarkMenu.addAction(Marks.count() == 1 ? tr("Restore (Take the Deletion Back)") : tr("Restore %1 Items (Take the Deletions Back)").arg(Marks.count()));
        if (bInSnapshot) {
            pRestore->setEnabled(false);
            MarkMenu.addAction(tr("Deleted before the snapshot was taken: a snapshot is not changed"))->setEnabled(false);
        }
        QAction* pCopy = MarkMenu.addAction(tr("Copy Path"));
        QAction* pChosen = MarkMenu.exec(QCursor::pos());
        if (pChosen == pCopy)
            QApplication::clipboard()->setText(Marks.join("\n"));
        else if (pChosen == pRestore) {
            // the layer of a box that is up is in use by its overlay
            if (m_pBox->GetActiveProcessCount() > 0) {
                QMessageBox::warning(this, "Sandboxie-Plus", tr("A deletion cannot be taken back while programs of the box run. End them first."));
                return;
            }
            QStringList Failed;
            foreach(const QString & Mark, Marks) {
                // once more, now: only a mark is removed, never a file
                if (Mark.startsWith(Kept) || !IsDeletionMark(QFileInfo(Mark)) || unlink(QFile::encodeName(Mark).constData()) != 0)
                    Failed.append(Mark);
            }
            if (!Failed.isEmpty())
                QMessageBox::critical(this, "Sandboxie-Plus", tr("These could not be restored:\n\n%1").arg(Failed.join("\n")));
        }
        return;
    }
    // the name a program of the box knows the file by
    auto InBox = [&](const QString& File) {
        QString Real = theAPI->GetRealPath(m_pBox.data(), Plain(File));
        return Real.isEmpty() ? Plain(File) : Real;
    };
    bool bSingleFile = Files.count() == 1 && !Files.first().endsWith("/");
    bool bInLayer = true; // only what the box's programs wrote is recovered: a prefix is not taken apart
    foreach(const QString & File, Files) {
        if (theAPI->GetRealPath(m_pBox.data(), Plain(File)).isEmpty())
            bInLayer = false;
    }

    QString FoundPin;
    if (bSingleFile && pBoxPlus) {
        foreach(const QString & RunOption, m_pBox->GetTextList("RunCommand", true)) {
            QVariantMap Entry = GetRunEntry(RunOption);
            QString CmdFile = pBoxPlus->GetCommandFile(Entry["Command"].toString());
            if (CmdFile == InBox(Files.first()) || CmdFile == Plain(Files.first())) {
                FoundPin = RunOption;
                break;
            }
        }
    }

    QMenu Menu(this);
    QAction* pRun = bSingleFile ? Menu.addAction(CSandMan::GetIcon("Start"), tr("Run in Box")) : NULL;
    QAction* pOpen = bSingleFile ? Menu.addAction(tr("Open with the System's Program")) : NULL;
    QAction* pShow = Files.count() == 1 ? Menu.addAction(tr("Show in File Manager")) : NULL;
    Menu.addSeparator();
    QAction* pRecover = Menu.addAction(tr("Recover to Same Folder"));
    QAction* pRecoverAny = Menu.addAction(tr("Recover to Any Folder"));
    pRecover->setEnabled(bInLayer);
    pRecoverAny->setEnabled(bInLayer);
    QAction* pCheck = NULL;
    if (!CSandMan::GetFileCheckers(m_pBox).isEmpty()) {
        pCheck = Menu.addAction(tr("Run Recovery Checks"));
        pCheck->setEnabled(bInLayer);
    }
    QAction* pPin = NULL;
    QAction* pShortcut = NULL;
    if (bSingleFile && pBoxPlus) {
        Menu.addSeparator();
        pPin = Menu.addAction(tr("Pin to Box Run Menu"));
        pPin->setCheckable(true);
        pPin->setChecked(!FoundPin.isEmpty());
        pShortcut = Menu.addAction(tr("Create Shortcut"));
    }
    Menu.addSeparator();
    QAction* pCopyPath = Menu.addAction(tr("Copy Path"));
    QAction* pDelete = Menu.addAction(CSandMan::GetIcon("Remove"), tr("Move to Trash"));

    QAction* pAction = Menu.exec(QCursor::pos());
    if (!pAction)
        return;

    if (pAction == pRun)
    {
        QString Program = InBox(Files.first());
        theGUI->RunStart(m_pBox->GetName(), "\"" + Program + "\"", CBoxAPI::eStartDefault, QFileInfo(Program).absolutePath());
    }
    else if (pAction == pOpen)
        QDesktopServices::openUrl(QUrl::fromLocalFile(Plain(Files.first())));
    else if (pAction == pShow)
        QDesktopServices::openUrl(QUrl::fromLocalFile(Files.first().endsWith("/") ? Plain(Files.first()) : QFileInfo(Files.first()).absolutePath()));
    else if (pAction == pCopyPath)
    {
        QStringList Paths;
        foreach(const QString & File, Files)
            Paths.append(Plain(File));
        QApplication::clipboard()->setText(Paths.join("\n"));
    }
    else if (pAction == pRecover || pAction == pRecoverAny)
    {
        QString RecoveryFolder;
        if (pAction == pRecoverAny) {
            RecoveryFolder = QFileDialog::getExistingDirectory(this, CFileView::tr("Select Directory"));
            if (RecoveryFolder.isEmpty())
                return;
        }

        // every file with the folder it was picked in, and its path from there
        QList<QPair<QString, QString>> FileList;
        foreach(const QString & File, Files)
        {
            QString Parent = QFileInfo(Plain(File)).absolutePath();
            QStringList All;
            if (File.endsWith("/")) {
                QDirIterator I(Plain(File), QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
                while (I.hasNext())
                    All.append(I.next());
            }
            else
                All.append(File);
            foreach(const QString & One, All) {
                if (!RecoveryFolder.isEmpty())
                    FileList.append(qMakePair(One, RecoveryFolder + One.mid(Parent.length())));
                else
                    FileList.append(qMakePair(One, theAPI->GetRealPath(m_pBox.data(), One)));
            }
        }

        SB_PROGRESS Status = theGUI->RecoverFiles(m_pBox->GetName(), FileList, theGUI, 0);
        if (Status.GetStatus() == OP_ASYNC)
            theGUI->AddAsyncOp(Status.GetValue());
    }
    else if (pAction == pCheck)
    {
        QStringList Plains;
        foreach(const QString & File, Files)
            Plains.append(Plain(File));
        SB_PROGRESS Status = theGUI->CheckFiles(m_pBox->GetName(), Plains);
        if (Status.GetStatus() == OP_ASYNC)
            theGUI->AddAsyncOp(Status.GetValue());
    }
    else if (pAction == pPin)
    {
        if (FoundPin.isEmpty())
            pBoxPlus->AppendText("RunCommand", QFileInfo(Files.first()).fileName() + "|" + pBoxPlus->MakeBoxCommand(InBox(Files.first())));
        else
            pBoxPlus->DelValue("RunCommand", FoundPin);
    }
    else if (pAction == pShortcut)
    {
        QString Program = InBox(Files.first());
        CSbieView::CreateShortcutEx("\"" + Program + "\"", m_pBox->GetName(), "", Program, 0, QFileInfo(Program).absolutePath());
    }
    else if (pAction == pDelete)
    {
        // The layer of a box that is up is in use by its overlay: what is taken
        // out from under it is not gone for the programs, or worse.
        if (m_pBox->GetBool("Isolated", false) && m_pBox->GetActiveProcessCount() > 0) {
            QMessageBox::warning(this, "Sandboxie-Plus", tr("Files of a box cannot be deleted from here while its programs run. End them first."));
            return;
        }
        if (QMessageBox::question(this, "Sandboxie-Plus", Files.count() == 1
            ? tr("Move \"%1\" to the trash?").arg(QFileInfo(Plain(Files.first())).fileName())
            : tr("Move the %1 selected items to the trash?").arg(Files.count()), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
        // The user's trash, made where an account never used one: without the
        // folders Qt does not move anything there.
        QString Trash = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash";
        if (!QFileInfo(Trash).exists() && QDir().mkpath(Trash)) {
            QFile::setPermissions(Trash, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            QDir().mkpath(Trash + "/files");
            QDir().mkpath(Trash + "/info");
        }
        QStringList Failed;
        foreach(const QString & File, Files) {
            if (!QFile::moveToTrash(Plain(File)))
                Failed.append(Plain(File));
        }
        if (!Failed.isEmpty())
            QMessageBox::critical(this, tr("Delete Failed"), tr("The selected files could not be deleted.\n\n%1").arg(Failed.join("\n")));
    }
#endif
}

void CFileView::OnFileDblClick(const QModelIndex &)
{
#ifdef _WIN32
    if (!m_pFileModel) return;

	QModelIndex sourceIndex = m_pProxyModel ? m_pProxyModel->mapToSource(m_pTreeView->currentIndex()) : m_pTreeView->currentIndex();
    QString BoxedPath = m_pFileModel->fileInfo(sourceIndex).absoluteFilePath();

    ShellExecuteW(NULL, NULL, BoxedPath.toStdWString().c_str(), NULL, m_pBox->GetFileRoot().toStdWString().c_str(), SW_SHOWNORMAL);
#else
    // A program of Windows is run in the box it is in; anything else is opened
    // by what this system has for it, as a double click in Windows' own
    // file manager would.
    if (!m_pFileModel || m_pBox.isNull()) return;

    QModelIndex sourceIndex = m_pProxyModel ? m_pProxyModel->mapToSource(m_pTreeView->currentIndex()) : m_pTreeView->currentIndex();
    QFileInfo Info = m_pFileModel->fileInfo(sourceIndex);
    if (Info.isDir() || IsDeletionMark(Info))
        return; // the tree opens a folder; a mark of something deleted is nothing to open
    QString BoxedPath = Info.absoluteFilePath();
    static const QStringList Programs = { "exe", "msi", "bat", "cmd", "com", "lnk" };
    if (Programs.contains(Info.suffix().toLower())) {
        QString Real = theAPI->GetRealPath(m_pBox.data(), BoxedPath);
        QString Program = Real.isEmpty() ? BoxedPath : Real;
        theGUI->RunStart(m_pBox->GetName(), "\"" + Program + "\"", CBoxAPI::eStartDefault, QFileInfo(Program).absolutePath());
    }
    else
        QDesktopServices::openUrl(QUrl::fromLocalFile(BoxedPath));
#endif
}


////////////////////////////////////////////////////////////////////////////////////////
// CFileBrowserWindow

CFileBrowserWindow::CFileBrowserWindow(const CSandBoxPtr& pBox, QWidget *parent)
	: QDialog(parent)
{
	Qt::WindowFlags flags = windowFlags();
	flags |= Qt::CustomizeWindowHint;
	//flags &= ~Qt::WindowContextHelpButtonHint;
	//flags &= ~Qt::WindowSystemMenuHint;
	//flags &= ~Qt::WindowMinMaxButtonsHint;
	flags |= Qt::WindowMinimizeButtonHint;
	//flags &= ~Qt::WindowCloseButtonHint;
	setWindowFlags(flags);

	this->setWindowFlag(Qt::WindowStaysOnTopHint, theGUI->IsAlwaysOnTop());

    m_pMainLayout = new QGridLayout(this);
    m_FileView = new CFileView();
    m_FileView->SetBox(pBox);
    m_pMainLayout->addWidget(m_FileView, 0, 0);

	setProperty("documentationBackgroundGuide", CFileView::DocumentationUrl());
	auto* help = CControlHelp::ForWindow(this);
	help->SetF1Fallback([](QWidget*) { return CFileView::DocumentationUrl(); });

	this->setWindowTitle(tr("%1 - Files").arg(CSandMan::GetBoxDisplayName(pBox)));

	
	//statusBar();

	restoreGeometry(theConf->GetBlob("FileBrowserWindow/Window_Geometry"));
}

CFileBrowserWindow::~CFileBrowserWindow()
{
	theConf->SetBlob("FileBrowserWindow/Window_Geometry",saveGeometry());
}

void CFileBrowserWindow::closeEvent(QCloseEvent *e)
{
	emit Closed();
	this->deleteLater();
}
