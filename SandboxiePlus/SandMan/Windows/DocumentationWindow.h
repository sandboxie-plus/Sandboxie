#pragma once
#include <QMainWindow>
#include <QScopedPointer>
#include <QTranslator>
#include <QAction>
#include <QPointer>
#include <QVector>
#include <QHash>
#include <QJsonArray>
#include <QTextBlock>
#include <QSet>
#include <QStringList>
#include <functional>

class QStackedLayout;
class QTreeView;
class QTreeWidget;
class QTreeWidgetItem;

class CDocumentation;
class CDocumentationSearch;
class QTextBrowser;
class QLineEdit;
class QTextEdit;
class QComboBox;
class QTimer;
class QLabel;
class QMenu;
class QToolBar;
class QToolButton;
class QTabBar;
class CSettingHelp;

class CControlHelp : public QObject
{
	Q_OBJECT
public:
	CControlHelp(QWidget* dialog, char context);
	static CControlHelp* ForWindow(QWidget* window);
	static void BindTreeBackground(QTreeView* tree, const QString& url);
	void EnableFollowing() { setObjectName("FollowSettings"); }
	void SetF1Fallback(std::function<QString(QWidget*)> resolve) { m_F1Fallback = resolve; }
	void SetPendingCheck(std::function<bool()> check) { m_HasPendingChanges = check; }
	using ComboTopics = std::function<QStringList(int)>;
	void BindCombo(QComboBox* combo, ComboTopics resolve);
	void AttachEditor(QTextEdit* editor);
	void BindNavigationTree(QTreeWidget* tree, QStackedLayout* pages);
	QAction* BoxPresetGuide();
	QAction* VirtualizationGuide();
	QAction* CreateGuide(const QString& title, const QString& path);
	void BindVirtualizationScheme(QWidget* selector, QWidget* label);
	QString FollowTarget(const QPoint& pos, char& context, bool& multiple, QString& article, bool& keyboard, bool& background) const;
	void Bind(QWidget* widget, const QString& setting);
	void BindTopics(QWidget* widget, const QStringList& names, char context = 0, QAction* guide = nullptr);
	void ShowTopics(const QStringList& names, const QPoint& position, char context = 0, QAction* guide = nullptr);
	using RowSetting = std::function<QString(QTreeWidgetItem*)>;
	void BindTree(QTreeWidget* tree, RowSetting resolve, char context = 0);
	using RowTopics = std::function<QStringList(QTreeWidgetItem*)>;
	void BindTreeTopics(QTreeWidget* tree, RowTopics resolve, char context = 0);

private:
	bool eventFilter(QObject* watched, QEvent* event) override;
	struct Topics {
		QStringList names;
		char context;
		QPointer<QAction> guide;
		QString overview;
		bool blankList = false;
	};
	bool Resolve(QWidget* widget, const QPoint* hover, Topics& topics) const;
	Topics PopupTopics(QComboBox* combo, const QPoint& pos, bool& keyboard) const;
	QHash<QComboBox*, ComboTopics> m_Combos;
	std::function<bool()> m_HasPendingChanges;
	std::function<QString(QWidget*)> m_F1Fallback;
	QPoint m_PopupKeyPosition;
	QPointer<QComboBox> m_KeyboardCombo;
	void LinkHovered(const QString& link);
	QPointer<QTreeWidget> m_NavigationTree;
	QPointer<QStackedLayout> m_NavigationPages;
	QPointer<QWidget> m_LinkLabel;
	QString m_Link;
	QHash<QWidget*, Topics> m_Topics;
	QPointer<CSettingHelp> m_EditorHelp;
	QAction* m_BoxPresetGuide = nullptr;
	QAction* m_VirtualizationGuide = nullptr;

	struct TreeBinding {
		RowTopics resolve;
		char context;
	};
	QHash<QTreeWidget*, TreeBinding> m_Trees;

	char m_Context;
	QPoint m_KeyboardPosition;
	bool m_PreferFocus = false;
};

class CDocumentationWindow : public QMainWindow
{
	Q_OBJECT

public:
	CDocumentationWindow();
	~CDocumentationWindow();
	static QString SettingPage(CDocumentation* docs, const QString& name);
	static void FillLanguages(QComboBox* combo, const QString& preference);

	bool IsFollowing() const;
	void ShowDocumentation(bool home = false);
	bool ShowPage(const QString& path, const QString& fragment, const QString& missingTopic = QString());
	bool ShowMessageIndex(const QString& missingTopic = QString());
	void ShowSetting(const QString& name, char context, bool activate, const QString& fragment = QString());

private:
	enum SearchScope { AllResults, TitlesOnly, SettingsOnly, ContentOnly };
	struct Location {
		QString path;
		QString fragment;
		int scroll = -1;
		QString query;
		QString setting;
		char context = 0;
		QString missingTopic;
		QSet<int> collapsed;
		QString resolvedLanguage;
		QString matchQuery;
		SearchScope scope = AllResults;
		QHash<QString, QString> excerpts;
		QString targetHeading;
	};

	struct DocumentTab {
		QVector<Location> history;
		int current = 0;
	};
	void AddTab(const DocumentTab& tab, bool activate);
	void SwitchTab(int index);
	void CloseTab(int index);
	void ShowTabMenu(const QPoint& position);
	bool RestoreTabs();
	bool CanRestore(const Location& entry, QString& path) const;
	void UpdateTabTitle(int index);
	void Follow(const QUrl& link, bool newTab = false);
	bool ResolveLink(const QUrl& link, Location& destination);
	void ShowLinkMenu(const QPoint& pos, const QUrl& link);
	void AddPageActions(QMenu* menu, const Location& page, bool tab);
	QString CurrentSectionId() const;
	void CopyMarkdownLink(const QUrl& url, QString title);
	void FindInPage(bool backward, bool restart = false);
	void LoadVisibleExcerpt();
	static QString BookmarkKey(const Location& entry);
	static bool DecodeBookmark(const QString& key, Location& entry);
	void SaveReadingState();
	void RememberPosition();
	void RestorePosition(Location& entry) const;
	void ToggleBookmark(const QString& key);
	bool RestoreReadingState();
	void PopulateBookmarks(QMenu* menu, QMenu* recent, QMenu* remove);
	void PopulateHistory(QMenu* menu, int direction);
	QString NavigationTitle(const Location& entry, CDocumentation*& docs) const;
	void ShowWindow(bool activate = true);
	void Navigate(const Location& location, const QString* text = nullptr);
	static bool SameLocation(const Location& current, const Location& target);
	void AppendHistory(const Location& location);
	void PromotePreview();
	void RememberCurrent();
	void PauseFollowing();
	void Display(int index, const QString* text = nullptr);
	void ResetRenderedPage();
	void Render(Location& entry, const QString* text = nullptr, bool preserveSearch = false);
	void InvalidateLocations(bool languageChanged);
	void RefreshDocumentationView();
	void RefreshSearchResults();
	void UpdatePreview();
	void UpdateTracking();
	enum class IndexChange { None, Preferences, Language, Rebuild };
	void UpdateSearchIndex(IndexChange change = IndexChange::None);
	void StartAutoScroll();
	void StopAutoScroll();
	bool HasPreview() const { return !m_Preview.setting.isEmpty() || !m_Preview.path.isEmpty(); }
	Location& CurrentLocation() { return HasPreview() ? m_Preview : m_History[m_Current]; }
	void OpenOnline();
	void FormatPage();
	void JumpToHeading(const QTextBlock& block);
	void JumpToTop();
	void SetSections(const QSet<int>& collapsed, int heading = -1);
	void PrepareSections(const QSet<int>& collapsed, const QHash<int, QString>& headingIds);
	void BuildOutline();
	void UpdateOutline();
	void UpdateBreadcrumbs(int index);
	void AppendSettingInfo(const Location& location);
	QString MetadataIndex(const QString& query) const;
	void changeEvent(QEvent* event) override;
	void showEvent(QShowEvent* event) override;
	void hideEvent(QHideEvent* event) override;
	bool eventFilter(QObject* watched, QEvent* event) override;

	QLineEdit* m_Search;
	QLineEdit* m_Find;
	QToolBar* m_FindBar;
	QToolButton* m_ScopeButton;
	QTimer* m_ExcerptTimer;
	QSet<QString> m_PendingExcerpts;
	QStringList m_RecentQueries;
	bool m_ResultFind = false;
	QComboBox* m_Source;
	QComboBox* m_Language;
	QScopedPointer<QTranslator> m_MetadataLabels;
	QAction* m_EnglishFallback;
	QPointer<QWidget> m_ModalCaller;
	QTextBrowser* m_Browser;
	QTreeWidget* m_Outline;
	QToolBar* m_Breadcrumbs;
	int m_BreadcrumbIndex = -2;
	QTextBlock m_MetadataBlock;
	QString m_ArticleText;
	QVector<QTextBlock> m_Sections;
	QHash<int, QString> m_SectionIds;
	QSet<int> m_Foldable;
	QVector<QPair<QTextBlock, QTreeWidgetItem*>> m_Headings;
	qreal m_BasePointSize = 0;
	QAction* m_Back;
	QAction* m_Forward;
	QAction* m_Follow;
	QAction* m_OpenOnline;
	QAction* m_CopyOnlineLink;
	QAction* m_MissingImages;
	QAction* m_ShowMissingImages;
	QAction* m_LoadImages;
	QTimer* m_IdleCleanup;
	QTimer* m_Tracking;
	CDocumentationSearch* m_IndexJob = nullptr;
	SearchScope m_SearchScope = AllResults;
	QHash<QString, QString> m_SearchText, m_SearchTitles;
	bool m_IndexCancelled = false;
	bool m_RebuildIndex = false;
	bool m_PersistIndex = false;
	bool m_RenderPending = false;
	bool m_TabsPending = false;
	QTimer* m_AutoScroll = nullptr;
	QLabel* m_ScrollMarker;
	QPoint m_ScrollOrigin;
	Qt::MouseButton m_CancelButton = Qt::NoButton;
	struct PreviewTarget {
		QPointer<CControlHelp> help;
		QString setting;
		QString article;
		char context = 0;

		bool operator==(const PreviewTarget& other) const {
			return help == other.help && setting == other.setting && article == other.article && context == other.context;
		}
	};
	PreviewTarget m_PendingTarget;
	PreviewTarget m_PausedTarget;
	int m_StableTicks = 0;
	QPoint m_DwellOrigin;
	bool m_BackgroundDwell = false;
	bool m_FollowPaused = false;
	bool m_HoverRearmed = false;
	QPoint m_PausePosition;
	Location m_Preview;
	QStringList m_Recent;
	QHash<QString, QString> m_PageHeadings;
	QVector<Location> m_History;
	QTabBar* m_TabBar;
	QPointer<QLabel> m_PreviewLabel;
	QAction* m_RestoreTabs;
	QAction* m_RememberPositions;
	QJsonArray m_Positions;
	QVector<DocumentTab> m_Tabs;
	QVector<DocumentTab> m_ClosedTabs;
	int m_ActiveTab = 0;
	int m_Current = -1;
};
