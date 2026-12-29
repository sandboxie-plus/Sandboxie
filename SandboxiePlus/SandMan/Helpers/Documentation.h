#pragma once
#include <QJsonObject>
#include <QJsonArray>
#include <QHash>
#include <QString>
#include <QDateTime>
#include <QSharedPointer>
#include <QSet>
#include <QStringList>
#include "../../MiscHelpers/Archive/ArchiveFS.h"

// A read-only snapshot. The index is local to the archive used by each reader.
class CDocumentationArchive final : private CArchive
{
public:
	explicit CDocumentationArchive(const QString& path) : CArchive(path) {}
	using CArchive::GetArchivePath;
	int Open();
	qint64 MemberSize(const QString& path) const;
	QStringList Members() const { return m_Members.keys(); }
	bool HasFolder(const QString& name) const { return m_Folders.contains(name); }
	QByteArray Read(const QString& path, int maxBytes, bool* extractionFailed = nullptr);

private:
	Q_DISABLE_COPY(CDocumentationArchive)
	struct Member {
		int index;
		qint64 size;
	};
	QHash<QString, Member> m_Members;
	QSet<QString> m_Folders;
};

//
// CDocumentation - the offline documentation, read out of docs.7z.
//
// The file engine mounts the pack for the index, knowledge base and MCP reads.
// Browser pages, search indexing and media use bounded single-member reads.
// Non-solid compression avoids decoding earlier members to reach one page.
//
// index.json travels inside the pack and is read once. It carries, per page,
// the title, the heading outline, and the settings the page documents - plus
// two reverse maps built at pack time: settingPage, the one page that is a
// setting's reference, and settingIndex, every page that mentions it. An agent
// almost always arrives holding a setting name, so that mapping is the point.
//
// Coverage is partial and the tools must say so: of the settings Sandboxie
// actually has, only about two in five have a documentation page. "No page" is
// therefore not evidence that a setting does not exist, and an agent told
// otherwise will talk a user out of settings that work.
//
class CDocumentation
{
public:
	CDocumentation();
	~CDocumentation();

	// Mounts the newest available pack. Prefers a copy in the configuration
	// directory over the installed one, so an updated pack can be dropped in
	// without reinstalling - the same precedence CScriptManager uses.
	bool			Open();
	// A specific pack, bypassing the search above. Also what the tests use.
	bool			Open(const QString& Path);
	void			Close();
	bool			IsOpen() const		{ return m_bOpen; }

	QString			GetPackPath() const	{ return m_PackPath; }
	QDateTime		GetPackModified() const { return m_PackModified; }
	int				GetPageCount() const;
	QJsonArray		Pages() const { return m_Index.value("pages").toArray(); }

	// Page text, or empty with pError set. Only paths present in the index are
	// served: the index is the allow-list, which keeps a crafted path from
	// reaching an arbitrary archive member.
	QString			ReadPage(const QString& Path, QString* pError) const;
	QString			ReadBrowserPage(const QString& path, QString* error, QString* resolved = nullptr);
	QStringList		BrowserLanguages();
	static bool		IsDocumentationLocale(const QString& name);
	struct PackageInfo {
		QString name, path, version;
		bool available;
	};
	QList<PackageInfo> BrowserPackages(const QString& selected);
	bool			TranslationRequested() const { return !m_Languages.isEmpty(); }
	struct Resource {
		QString pack;
		QDateTime modified;
		QString member;
	};
	static QString	BrowserLanguage();
	void			PrepareBrowserResources();
	Resource		ResolveMedia(const QString& path);
	static QByteArray ReadMedia(CDocumentationArchive& archive, const QString& path);

	// Free-text search over titles, paths, outlines and setting names. Ranked,
	// capped, and never the whole corpus.
	QJsonArray		Search(const QString& Query, int Limit) const;

	// What documents this setting: the reference page first, then any page that
	// merely mentions it. Empty when the setting has no documentation at all,
	// which the caller must report as distinct from "no such setting".
	QJsonObject		ForSetting(const QString& Setting) const;

	bool			HasPage(const QString& Path) const;
	QJsonObject		PageEntry(const QString& Path) const;
	QString			ResolvePage(const QString& name) const;

	// The knowledge-base tree, which is a different thing from the pages and
	// is not in index.json - that index describes documentation. These are
	// restricted by prefix instead: only kb/*.md, and the name may carry no
	// separator, so there is nothing for a crafted entry name to traverse.
	QStringList		ListKnowledge() const;
	QString			ReadKnowledge(const QString& FileName) const;

private:
	Q_DISABLE_COPY(CDocumentation)
	friend class CDocumentationSearch;

	struct OptionalPack {
		QStringList candidates;
		QString path;
		QDateTime modified;
		QSharedPointer<CDocumentationArchive> archive;
		qint64 size = -1;
		bool checked = false;
		void EnsureOpen();
		Resource Find(const QString& member);
	};
	struct LocalePacks {
		OptionalPack pages, media;
	};
	OptionalPack m_Media;
	QHash<QString, LocalePacks> m_LocalePacks;
	QSharedPointer<CDocumentationArchive> m_EmbeddedPages;
	CDocumentationArchive* EmbeddedPages();
	QStringList m_Languages;

	C7zFileEngineHandler*	m_pFS;
	QString					m_PackPath;
	QDateTime				m_PackModified;
	bool					m_bOpen;

	QJsonObject				m_Index;
	// path -> index entry, for lookup without scanning the pages array.
	QHash<QString, QJsonObject>	m_ByPath;
};
