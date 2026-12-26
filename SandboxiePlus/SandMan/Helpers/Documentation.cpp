#include "stdafx.h"
#include "Documentation.h"
#include <QDir>
#include <QBuffer>
#include "../SandMan.h"
#include <QJsonDocument>
#include <QFileInfo>
#include <QRegularExpression>
#include <QLocale>

// A page is text; this is a generous ceiling that still bounds a single reply.
static const int kMaxPageBytes = 256 * 1024;

CDocumentation::CDocumentation()
{
	m_pFS = NULL;
	m_bOpen = false;
}

CDocumentation::~CDocumentation()
{
	Close();
}

void CDocumentation::Close()
{
	m_Media = OptionalPack();
	m_LocalePacks.clear();
	m_EmbeddedPages.clear();
	m_Languages.clear();
	if (m_pFS) {
		m_pFS->Close();
		delete m_pFS;
		m_pFS = NULL;
	}
	m_Index = QJsonObject();
	m_ByPath.clear();
	m_PackPath.clear();
	m_bOpen = false;
}

static QStringList PackCandidates(const QString& name)
{
	// Same precedence as CScriptManager::GetIssueDir: a pack in the
	// configuration directory wins when it is at least as new as the installed
	// one, so an update can arrive without reinstalling.
	const QString Installed = QApplication::applicationDirPath() + "/" + name;
	const QString Updated = theConf->GetConfigDir() + "/" + name;

	const QFileInfo InstalledInfo(Installed);
	const QFileInfo UpdatedInfo(Updated);

	QStringList paths;
	if (UpdatedInfo.exists() && (!InstalledInfo.exists() || UpdatedInfo.lastModified() >= InstalledInfo.lastModified()))
		paths.append(Updated);
	if (InstalledInfo.exists() && !paths.contains(Installed))
		paths.append(Installed);
	return paths;
}

bool CDocumentation::Open()
{
	for (const QString& path : PackCandidates("docs.7z")) {
		if (Open(path))
			return true;
	}
	Close();
	return false;
}

bool CDocumentation::Open(const QString& Path)
{
	const QDateTime modified = QFileInfo(Path).lastModified();
	if (m_bOpen && Path == m_PackPath && modified.isValid() && modified == m_PackModified)
		return true;
	Close();

	// The scheme has to be unique among mounted archives, or two handlers fight
	// over the same prefix.
	m_pFS = new C7zFileEngineHandler("sbiedocs");
	if (!m_pFS->Open(Path)) {
		delete m_pFS;
		m_pFS = NULL;
		return false;
	}

	QFile IndexFile(m_pFS->Prefix() + "/index.json");
	if (!IndexFile.open(QFile::ReadOnly)) {
		// A pack without its index is not usable as a reference: every lookup
		// here is index-driven, and scanning 600 pages per query is not an
		// answer. Refuse rather than degrade silently.
		m_pFS->Close();
		delete m_pFS;
		m_pFS = NULL;
		return false;
	}

	const QByteArray Raw = IndexFile.readAll();
	IndexFile.close();

	QJsonParseError Error;
	const QJsonDocument Doc = QJsonDocument::fromJson(Raw, &Error);
	if (Error.error != QJsonParseError::NoError || !Doc.isObject()) {
		m_pFS->Close();
		delete m_pFS;
		m_pFS = NULL;
		return false;
	}

	m_Index = Doc.object();
	const QJsonArray pages = Pages();
	if (m_Index.value("schema").toInt() != 1 || pages.isEmpty()
		|| !m_Index.value("settingPage").isObject() || !m_Index.value("settingIndex").isObject()) {
		Close();
		return false;
	}

	for (const QJsonValue& value : pages) {
		const QJsonObject page = value.toObject();
		const QString path = page.value("path").toString();
		if ((!path.startsWith("Content/") && !path.startsWith("PlusContent/"))
			|| !path.endsWith(".md") || path.contains('\\') || path.contains(':')
			|| path.contains(QChar::Null) || path != QDir::cleanPath(path) || m_ByPath.contains(path)) {
			Close();
			return false;
		}
		m_ByPath.insert(path, page);
	}

	m_PackPath = Path;
	m_PackModified = modified;
	m_bOpen = true;
	return true;
}

int CDocumentation::GetPageCount() const
{
	return m_ByPath.count();
}

bool CDocumentation::HasPage(const QString& Path) const
{
	return m_ByPath.contains(Path);
}

QString CDocumentation::ResolvePage(const QString& name) const
{
	// Published URLs include the directory; sbie://docs links use only the stem.
	const QString path = name + ".md";
	if (HasPage(path))
		return path;
	const bool qualified = name.contains('/');
	QString match;
	for (auto it = m_ByPath.constBegin(); it != m_ByPath.constEnd(); ++it) {
		const QString candidate = qualified ? it.key() : it.key().section('/', -1);
		if (candidate.compare(path, Qt::CaseInsensitive) != 0)
			continue;
		if (!match.isEmpty())
			return QString();
		match = it.key();
	}
	return match;
}

QJsonObject CDocumentation::PageEntry(const QString& Path) const
{
	return m_ByPath.value(Path);
}

QStringList CDocumentation::ListKnowledge() const
{
	if (!m_bOpen)
		return QStringList();
	QDir Dir(m_pFS->Prefix() + "/kb");
	if (!Dir.exists())
		return QStringList();
	return Dir.entryList(QStringList() << "*.md", QDir::Files, QDir::Name);
}

QString CDocumentation::ReadKnowledge(const QString& FileName) const
{
	if (!m_bOpen)
		return QString();

	// A bare file name, nothing else. Rejecting separators outright is
	// cheaper to be sure of than sanitising them.
	if (FileName.contains(QChar('/')) || FileName.contains(QChar('\\'))
		|| FileName.contains(QString("..")) || !FileName.endsWith(".md", Qt::CaseInsensitive))
		return QString();

	QFile File(m_pFS->Prefix() + "/kb/" + FileName);
	if (!File.open(QFile::ReadOnly))
		return QString();
	const QByteArray Data = File.read(kMaxPageBytes);
	File.close();
	return QString::fromUtf8(Data);
}

static bool IsMediaPath(const QString& path)
{
	// Optional media is not part of the page index. Accept only canonical
	// archive member names, including subdirectories such as Media/Migration.
	return path.startsWith("Media/") && !path.contains(':') && !path.contains('\\')
		&& !path.contains(QChar::Null) && path == QDir::cleanPath(path);
}

void CDocumentation::OptionalPack::EnsureOpen()
{
	// Open on first use. No global file engine is needed.
	if (!checked) {
		checked = true;
		for (const QString& candidate : candidates) {
			const QFileInfo file(candidate);
			const QDateTime stamp = file.lastModified();
			if (archive && path == candidate && modified == stamp && size == file.size())
				break;
			archive.reset(new CDocumentationArchive(candidate));
			if (stamp.isValid() && archive->Open() == ERR_7Z_OK) {
				path = candidate;
				modified = stamp;
				size = file.size();
				break;
			}
			archive.clear();
		}
	}
}

CDocumentation::Resource CDocumentation::OptionalPack::Find(const QString& member)
{
	EnsureOpen();
	if (archive && archive->MemberSize(member) >= 0)
		return { path, modified, member };
	return {};
}

bool CDocumentation::IsDocumentationLocale(const QString& name)
{
	static const QRegularExpression locale(QStringLiteral("\\A[a-z]{2,3}(?:-[A-Z]{2})?\\z"));
	return locale.match(name).hasMatch();
}

QString CDocumentation::BrowserLanguage()
{
	QString language = theConf->GetString("Options/DocumentationLanguage");
	if (language.isEmpty())
		language = theConf->GetString("Options/UiLanguage");
	if (language.isEmpty())
		language = QLocale::system().name();
	if (language.compare("native", Qt::CaseInsensitive) == 0)
		return QStringLiteral("en");
	return language.replace('_', '-');
}

void CDocumentation::PrepareBrowserResources()
{
	m_Languages.clear();
	const QString locale = BrowserLanguage();
	const QString base = locale.section('-', 0, 0).toLower();
	const QString region = locale.section('-', 1, 1).toUpper();
	if (IsDocumentationLocale(base)) {
		if (base == "zh" && region.isEmpty())
			m_Languages.append("zh-CN");
		const QString exact = base + "-" + region;
		if (IsDocumentationLocale(exact))
			m_Languages.append(exact);
		// The website's generic zh tree is generated from Simplified Chinese.
		if (base != "en" && (base != "zh" || region.isEmpty() || region == "CN" || region == "SG"))
			m_Languages.append(base);
	}
	auto prepare = [](OptionalPack& pack, const QString& name) {
		pack.candidates = PackCandidates(name);
		pack.checked = false;
		if (!pack.candidates.contains(pack.path))
			pack.archive.clear();
	};
	prepare(m_Media, "docs-media.7z");
	for (auto it = m_LocalePacks.begin(); it != m_LocalePacks.end();) {
		if (!m_Languages.contains(it.key()))
			it = m_LocalePacks.erase(it);
		else
			++it;
	}
	for (const QString& code : m_Languages) {
		auto& local = m_LocalePacks[code];
		prepare(local.pages, "docs-" + code + ".7z");
		prepare(local.media, "docs-media-" + code + ".7z");
	}
	// Automatic en-US, en-GB etc. should not create an empty translation index
	// or show the English fallback indicator when only the base pack is present.
	if (base == "en" && !m_Languages.isEmpty()) {
		const QString code = m_Languages.first();
		const auto& local = m_LocalePacks[code];
		if (local.pages.candidates.isEmpty() && local.media.candidates.isEmpty()) {
			auto* main = EmbeddedPages();
			if (!main || !main->HasFolder(code))
				m_Languages.clear();
		}
	}
}

CDocumentation::Resource CDocumentation::ResolveMedia(const QString& path)
{
	if (!m_bOpen || !IsMediaPath(path))
		return {};
	// Check all sources for a locale before falling back to another language.
	CDocumentationArchive* main = EmbeddedPages();
	for (const QString& locale : m_Languages) {
		auto& local = m_LocalePacks[locale];
		for (OptionalPack* pack : { &local.pages, &local.media }) {
			const Resource translated = pack->Find(path);
			if (!translated.pack.isEmpty())
				return translated;
		}
		const QString member = locale + "/" + path;
		if (main && main->MemberSize(member) >= 0)
			return { m_PackPath, m_PackModified, member };
		const Resource media = m_Media.Find(member);
		if (!media.pack.isEmpty())
			return media;
	}
	if (main && main->MemberSize(path) >= 0)
		return { m_PackPath, m_PackModified, path };
	return m_Media.Find(path);
}

int CDocumentationArchive::Open()
{
	const int result = CArchive::Open();
	if (result != ERR_7Z_OK)
		return result;
	// Walk the freshly opened file list once. FileProperty would scan it again per field.
	m_Members.reserve(m_Files.size());
	const auto& files = m_Files;
	for (const SFile& file : files) {
		const QString path = file.Properties.value("Path").toString().replace('\\', '/');
		const int slash = path.indexOf('/');
		if (slash > 0)
			m_Folders.insert(path.left(slash));
		// Like FindByPath, keep the first case-sensitive match, including directories.
		if (!m_Members.contains(path)) {
			const qint64 size = file.Properties.value("IsDir").toBool() ? -1 : file.Properties.value("Size").toLongLong();
			m_Members.insert(path, Member{ file.ArcIndex, size });
		}
	}
	return ERR_7Z_OK;
}

qint64 CDocumentationArchive::MemberSize(const QString& path) const
{
	const auto it = m_Members.constFind(path);
	return it == m_Members.constEnd() ? -1 : it->size;
}

QByteArray CDocumentationArchive::Read(const QString& path, int maxBytes, bool* extractionFailed)
{
	const auto member = m_Members.constFind(path);
	if (member == m_Members.constEnd())
		return QByteArray();
	const qint64 size = member->size;
	if (size <= 0 || size > maxBytes)
		return QByteArray();

	// Enforce the declared size on the output device as well as the archive entry.
	class BoundedBuffer : public QBuffer
	{
	public:
		explicit BoundedBuffer(qint64 limit) : m_Limit(limit) {}
		bool seek(qint64 pos) override
		{
			return pos >= 0 && pos <= m_Limit && QBuffer::seek(pos);
		}
	protected:
		qint64 writeData(const char* data, qint64 length) override
		{
			if (length < 0 || length > m_Limit - pos())
				return -1;
			return QBuffer::writeData(data, length);
		}
	private:
		const qint64 m_Limit;
	};

	BoundedBuffer output(size);
	if (!ExtractFile(member->index, &output) || output.size() != size) {
		if (extractionFailed)
			*extractionFailed = true;
		return QByteArray();
	}
	return output.data();
}

QByteArray CDocumentation::ReadMedia(CDocumentationArchive& archive, const QString& path)
{
	const int slash = path.indexOf('/');
	if (!IsMediaPath(path) && !(slash > 0 && CDocumentation::IsDocumentationLocale(path.left(slash)) && IsMediaPath(path.mid(slash + 1))))
		return QByteArray();
	return archive.Read(path, 16 * 1024 * 1024);
}

CDocumentationArchive* CDocumentation::EmbeddedPages()
{
	if (m_bOpen && !m_EmbeddedPages && QFileInfo(m_PackPath).lastModified() == m_PackModified) {
		m_EmbeddedPages.reset(new CDocumentationArchive(m_PackPath));
		if (m_EmbeddedPages->Open() != ERR_7Z_OK)
			m_EmbeddedPages.clear();
	}
	return m_EmbeddedPages.data();
}

static QStringList InstalledLocales(bool includeMedia)
{
	QStringList languages;
	for (const QString& root : { QApplication::applicationDirPath(), theConf->GetConfigDir() }) {
		if (root.isEmpty())
			continue;
		const QDir dir(root);
		for (const QString& name : dir.entryList(QStringList{ "docs-*.7z" }, QDir::Files | QDir::NoSymLinks | QDir::CaseSensitive)) {
			const bool media = name.startsWith("docs-media-");
			if (media && !includeMedia)
				continue;
			const int prefix = media ? sizeof("docs-media-") - 1 : sizeof("docs-") - 1;
			const QString code = name.mid(prefix, name.size() - prefix - 3);
			if (code != "en" && CDocumentation::IsDocumentationLocale(code) && !languages.contains(code))
				languages.append(code);
		}
	}
	return languages;
}

QStringList CDocumentation::BrowserLanguages()
{
	QStringList languages;
	if (!m_bOpen)
		return languages;
	if (CDocumentationArchive* archive = EmbeddedPages()) {
		for (const QString& member : archive->Members()) {
			const int slash = member.indexOf('/');
			if (slash <= 0 || !HasPage(member.mid(slash + 1)))
				continue;
			const QString locale = member.left(slash);
			if (locale != "en" && IsDocumentationLocale(locale) && !languages.contains(locale)
				&& archive->MemberSize(member) > 0)
				languages.append(locale);
		}
	}
	// Listing languages must not open every translation archive. The package
	// status view checks readability, and the reader opens only the active chain.
	languages.append(InstalledLocales(false));
	languages.removeDuplicates();
	languages.sort();
	return languages;
}

QList<CDocumentation::PackageInfo> CDocumentation::BrowserPackages(const QString& selected)
{
	QList<PackageInfo> packages;
	const QStringList main = PackCandidates("docs.7z");
	packages.append(PackageInfo{ "docs.7z", m_bOpen ? m_PackPath : main.value(0),
		m_Index.value("version").toVariant().toString(), m_bOpen });
	auto append = [&packages](const QString& name, bool showMissing) {
		OptionalPack pack;
		pack.candidates = PackCandidates(name);
		if (!showMissing && pack.candidates.isEmpty())
			return;
		pack.EnsureOpen();
		packages.append(PackageInfo{ name, pack.archive ? pack.path : pack.candidates.value(0), QString(), !pack.archive.isNull() });
	};
	append("docs-media.7z", true);
	QStringList codes = InstalledLocales(true);
	if (selected != "en" && IsDocumentationLocale(selected))
		codes.append(selected);
	codes.removeDuplicates();
	codes.sort();
	for (const QString& code : codes) {
		append("docs-" + code + ".7z", selected == code);
		append("docs-media-" + code + ".7z", selected == code);
	}
	return packages;
}

QString CDocumentation::ReadBrowserPage(const QString& path, QString* error, QString* resolved)
{
	if (resolved)
		*resolved = "en";
	// Only the physical member changes. Links, bookmarks and the MCP index use the English path.
	if (!m_bOpen || !m_ByPath.contains(path))
		return ReadPage(path, error);

	PrepareBrowserResources();
	CDocumentationArchive* main = EmbeddedPages();
	for (const QString& locale : m_Languages) {
		auto& pack = m_LocalePacks[locale].pages;
		pack.EnsureOpen();
		QByteArray data;
		if (pack.archive)
			data = pack.archive->Read(path, kMaxPageBytes);
		if (data.isEmpty() && main)
			data = main->Read(locale + "/" + path, kMaxPageBytes);
		if (!data.isEmpty()) {
			if (resolved)
				*resolved = locale;
			return QString::fromUtf8(data);
		}
	}
	// Use the same bounded reader for English, including untranslated pages.
	if (main) {
		const QByteArray data = main->Read(path, kMaxPageBytes);
		if (!data.isEmpty() || main->MemberSize(path) == 0)
			return QString::fromUtf8(data);
	}
	if (error)
		*error = QObject::tr("'%1' could not be read from the pack").arg(path);
	return QString();
}

QString CDocumentation::ReadPage(const QString& Path, QString* pError) const
{
	if (!m_bOpen) {
		if (pError) *pError = QObject::tr("the documentation pack is not available");
		return QString();
	}

	// The index is the allow-list. Checking membership rather than sanitising
	// the string means a path with traversal in it simply is not a page, and no
	// cleverness about separators can turn it into one.
	if (!m_ByPath.contains(Path)) {
		if (pError) *pError = QObject::tr("'%1' is not a page in the documentation").arg(Path);
		return QString();
	}

	QFile File(m_pFS->Prefix() + "/" + Path);
	if (!File.open(QFile::ReadOnly)) {
		if (pError) *pError = QObject::tr("'%1' could not be read from the pack").arg(Path);
		return QString();
	}
	const QByteArray Data = File.read(kMaxPageBytes);
	File.close();

	return QString::fromUtf8(Data);
}

//
// Ranked rather than filtered: a title hit is worth more than a mention in an
// outline, and an exact setting match is worth most of all, because that is
// what the caller usually has.
//
QJsonArray CDocumentation::Search(const QString& Query, int Limit) const
{
	QJsonArray Results;
	if (!m_bOpen || Query.trimmed().isEmpty())
		return Results;

	const QString Needle = Query.trimmed();
	QList<QPair<int, QJsonObject> > Scored;

	foreach(const QJsonObject& Page, m_ByPath) {
		int Score = 0;
		const QString Title = Page.value("title").toString();
		const QString Path = Page.value("path").toString();
		const QString Documents = Page.value("documents").toString();

		if (!Documents.isEmpty() && Documents.compare(Needle, Qt::CaseInsensitive) == 0)
			Score += 100;	// this page *is* the reference for what was asked
		if (Title.compare(Needle, Qt::CaseInsensitive) == 0)
			Score += 80;
		if (Title.contains(Needle, Qt::CaseInsensitive))
			Score += 30;
		if (Path.contains(Needle, Qt::CaseInsensitive))
			Score += 20;

		foreach(const QJsonValue& S, Page.value("settings").toArray()) {
			if (S.toString().compare(Needle, Qt::CaseInsensitive) == 0) { Score += 40; break; }
		}
		foreach(const QJsonValue& H, Page.value("outline").toArray()) {
			if (H.toString().contains(Needle, Qt::CaseInsensitive)) { Score += 10; break; }
		}

		if (Score > 0)
			Scored.append(qMakePair(Score, Page));
	}

	std::sort(Scored.begin(), Scored.end(),
		[](const QPair<int, QJsonObject>& A, const QPair<int, QJsonObject>& B) {
			if (A.first != B.first)
				return A.first > B.first;
			// Stable, and alphabetical reads better than hash order.
			return A.second.value("path").toString() < B.second.value("path").toString();
		});

	for (int i = 0; i < Scored.count() && i < Limit; i++) {
		const QJsonObject& Page = Scored.at(i).second;
		QJsonObject Hit;
		Hit["path"] = Page.value("path");
		Hit["title"] = Page.value("title");
		if (Page.contains("documents"))
			Hit["documents"] = Page.value("documents");
		if (Page.contains("outline"))
			Hit["outline"] = Page.value("outline");
		Results.append(Hit);
	}
	return Results;
}

QJsonObject CDocumentation::ForSetting(const QString& Setting) const
{
	QJsonObject Out;
	Out["setting"] = Setting;

	if (!m_bOpen)
		return Out;

	// settingPage and settingIndex are both built at pack time against the
	// section names of SbieSettings.ini, so a hit here means the docs really do
	// write about this setting rather than merely containing the word.
	const QJsonObject Pages = m_Index.value("settingPage").toObject();
	const QJsonObject Mentions = m_Index.value("settingIndex").toObject();

	// Case-insensitive, because an agent will not match the docs' capitalisation
	// reliably and the setting names themselves are case-insensitive to the
	// driver.
	QString Key;
	foreach(const QString& Candidate, Mentions.keys()) {
		if (Candidate.compare(Setting, Qt::CaseInsensitive) == 0) { Key = Candidate; break; }
	}
	if (Key.isEmpty()) {
		foreach(const QString& Candidate, Pages.keys()) {
			if (Candidate.compare(Setting, Qt::CaseInsensitive) == 0) { Key = Candidate; break; }
		}
	}
	if (Key.isEmpty())
		return Out;

	Out["setting"] = Key;
	if (Pages.contains(Key)) {
		const QString Path = Pages.value(Key).toString();
		Out["referencePage"] = Path;
		Out["title"] = PageEntry(Path).value("title");
	}

	QJsonArray Also;
	foreach(const QJsonValue& Value, Mentions.value(Key).toArray()) {
		if (Value.toString() != Out.value("referencePage").toString())
			Also.append(Value);
	}
	if (!Also.isEmpty())
		Out["alsoMentionedIn"] = Also;

	return Out;
}
