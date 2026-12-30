#pragma once


//#include "../../MiscHelpers/Common/PanelView.h"
#include "../../MiscHelpers/Common/TreeViewEx.h"
#include "../../MiscHelpers/Common/Finder.h"
#include "SbiePlusAPI.h"
#include <QFileSystemModel>
#include <QSortFilterProxyModel>
#include <QItemSelectionModel>
#include <QPersistentModelIndex>
#include <QTimer>
#include <QThread>

////////////////////////////////////////////////////////////////////////////////////////
// CFileSearchThread

class CFileSearchThread : public QThread
{
	Q_OBJECT

public:
	CFileSearchThread(const QString& rootPath, const QRegularExpression& pattern, QObject* parent = nullptr);

	void cancel() { m_bCancelled = true; }

protected:
	void run() override;

private:
	void searchDirectory(const QString& dirPath, double baseProgress, double availableProgress);

signals:
	void pathFound(const QString& path);
	void progressUpdate(int current, int total);

private:
	QString m_RootPath;
	QRegularExpression m_SearchPattern;
	bool m_bCancelled = false;
};

////////////////////////////////////////////////////////////////////////////////////////
// CFileFilterProxyModel

class CFileFilterProxyModel : public QSortFilterProxyModel
{
	Q_OBJECT

public:
	CFileFilterProxyModel(QObject* parent = nullptr);

	void SetSearchPattern(const QRegularExpression& pattern);
	QRegularExpression GetSearchPattern() const { return m_SearchPattern; }
	void ClearFilter();
	void ClearPathFilter() { m_PathFilter.clear(); }
	void SetRootPath(const QString& path);
	void RefreshFilter();
	bool IsFilterActive() const { return m_bFilterActive; }

	void setSourceModel(QAbstractItemModel* sourceModel) override;

signals:
	void filterUpdated();

public slots:
	void AddPathFilter(const QString& path);
	void SetSearchInProgress(bool inProgress) { m_bSearchInProgress = inProgress; }

public:
	QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
#ifdef _WIN32
	const QHash<QString, qint64>& GetFolderSizes() const { return m_FolderSizes; }
	void SetFolderSizes(const QHash<QString, qint64>& Sizes) { m_FolderSizes = Sizes; invalidate(); }
#else
	// a prefix's drive letters are links: shown as what they are, "z: -> /", and not gone into
	bool hasChildren(const QModelIndex& parent = QModelIndex()) const override;
	bool canFetchMore(const QModelIndex& parent) const override;
#endif

protected:
	bool filterAcceptsRow(int source_row, const QModelIndex& source_parent) const override;
	bool lessThan(const QModelIndex &source_left, const QModelIndex &source_right) const override;

private:
	void beginFilterUpdate();
	void endFilterUpdate();

	QRegularExpression m_SearchPattern;
	bool m_bFilterActive;
	bool m_bSearchInProgress = false;
	QString m_RootPath;

#ifdef _WIN32
	QHash<QString, qint64> m_FolderSizes;
#endif
	QSet<QString> m_PathFilter;
	bool m_bUpdatePending = false;
};

////////////////////////////////////////////////////////////////////////////////////////
// CFileView

class CFileView : public QWidget
{
	Q_OBJECT

public:
	CFileView(QWidget *parent = Q_NULLPTR);
	~CFileView();
	static QString DocumentationUrl();

	virtual void				SaveState();

	void SetBox(const CSandBoxPtr& pBox);
	const CSandBoxPtr& GetBox() const { return m_pBox; }
	
	virtual QTreeView*		GetTree() { return m_pTreeView; }

private slots:
	void				OnFileMenu(const QPoint &);
	void				OnFileDblClick(const QModelIndex &);

	void				OnAboutToBeModified();
	void				OnSetFilter(const QRegularExpression& Exp, int iOptions, int Column);

	void				DoSearch();

protected:
	CSandBoxPtr			m_pBox;

private:
	static QSet<CFileView*>	s_Instances;

	QStringList		GetFocusPaths(const QStringList& RemovedPaths,
				QString& FocusParentPath) const;
	void			RestoreExpandedPaths(const QStringList& Paths,
				const QStringList& FocusPaths, const QString& FocusParentPath);
	void			RestoreFocus();
	void			FinalizeFocus();
	QStringList		GetExpandedPaths() const;
	void			RestoreExpandedPaths();

	QGridLayout*		m_pMainLayout;
	QTreeViewEx*		m_pTreeView;
	QFileSystemModel*	m_pFileModel;
	CFileFilterProxyModel* m_pProxyModel;
	CFinder*			m_pFinder;
	QString				m_RootPath;
	bool				m_bSearchPending = false;
	CFileSearchThread*	m_pSearchThread = nullptr;
	QStringList		m_ExpandedPaths;
	QStringList		m_FocusPaths;
	QString			m_FocusParentPath;
	QPersistentModelIndex m_RestoreFocusIndex;
	QTimer*			m_pRestoreTimer;
};


////////////////////////////////////////////////////////////////////////////////////////
// CFileBrowserWindow

class CFileBrowserWindow : public QDialog
{
	Q_OBJECT

public:
	CFileBrowserWindow(const CSandBoxPtr& pBox, QWidget *parent = Q_NULLPTR);
	~CFileBrowserWindow();

	virtual void accept() {}
	virtual void reject() { this->close(); }

signals:
	void Closed();

protected:
	void closeEvent(QCloseEvent *e);

private:

	QGridLayout* m_pMainLayout;
	CFileView* m_FileView;
};
