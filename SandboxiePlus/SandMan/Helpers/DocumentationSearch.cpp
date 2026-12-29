#include "stdafx.h"
#include "DocumentationSearch.h"
#include "Documentation.h"
#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSharedPointer>
#include <QTextBlock>
#include <QTextDocument>
#include <QUrl>

QString CDocumentationSearch::TakeHeadingId(QString& line)
{
	static const QRegularExpression attribute(QStringLiteral(R"([ \t]+\{#([^{}\s]+)\}[ \t]*$)"));
	const auto match = attribute.match(line);
	if (!match.hasMatch())
		return QString();
	const QString id = match.captured(1);
	line.truncate(match.capturedStart());
	return id;
}

// Keep source line numbers stable for fragment lookup. Only translate plain
// HTTPS links to Markdown, leaving HTML disabled in both document readers.
void CDocumentationSearch::PrepareMarkdown(QStringList& lines, QSet<int>& codeLines)
{
	// Skip inline code and escapes before recognizing markup.
	static const QRegularExpression token(QStringLiteral(
		R"rx((\x60+)|\\.|<!--|)rx"
		R"rx(<a[ \t]+href=(["'])(https://[^\s<>"'\\]+)\2>([\p{L}\p{M}\p{N} .,-]+)</a>)rx"),
		QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression ticks(QStringLiteral(R"(\x60+)"));
	static const QRegularExpression boundary(QStringLiteral(R"(^\s*(?:>\s*)*(?:$|\x60{3}|~{3}|#{1,6}\s))"));
	QString fence;
	int fenceDepth = 0;
	int inlineTicks = 0, paragraphEnd = 0;
	QHash<int, QPair<int, int>> lastTicks;
	bool comment = false;
	for (int i = 0; i < lines.size(); ++i) {
		QString& line = lines[i];
		if (line.endsWith('\r'))
			line.chop(1);
		if (!comment) {
			int depth = 0, offset = 0;
			while (offset < line.size()) {
				if (line.at(offset) == '>')
					++depth;
				else if (!line.at(offset).isSpace())
					break;
				++offset;
			}
			if (depth < fenceDepth)
				fence.clear();
			const QString trimmed = line.mid(offset).trimmed();
			int run = 0;
			if (trimmed.startsWith('`') || trimmed.startsWith('~')) {
				while (run < trimmed.size() && trimmed.at(run) == trimmed.at(0))
					++run;
			}
			if (!fence.isEmpty()) {
				codeLines.insert(i);
				if (depth == fenceDepth && run == trimmed.size() && trimmed.startsWith(fence))
					fence.clear();
				continue;
			}
			if (run >= 3 && (trimmed.startsWith('~') || trimmed.indexOf('`', run) < 0)) {
				codeLines.insert(i);
				fence = trimmed.left(run);
				fenceDepth = depth;
				continue;
			}
			if (!inlineTicks && (line.startsWith("    ") || line.startsWith('\t')
				|| (!line.contains('<') && !line.contains('`'))))
				continue;
		}

		QString result;
		int start = 0, pos = 0;
		while (pos < line.size()) {
			if (inlineTicks) {
				const auto close = ticks.match(line, pos);
				if (!close.hasMatch())
					break;
				pos = close.capturedEnd();
				if (close.capturedLength() == inlineTicks)
					inlineTicks = 0;
				continue;
			}
			if (comment) {
				const int end = line.indexOf("-->", pos);
				comment = end < 0;
				start = pos = comment ? line.size() : end + 3;
				continue;
			}
			const auto match = token.match(line, pos);
			if (!match.hasMatch())
				break;
			pos = match.capturedEnd();
			if (match.capturedStart(1) >= 0) {
				// Only enter a code span when a matching run exists in this paragraph.
				if (i >= paragraphEnd) {
					lastTicks.clear();
					paragraphEnd = i;
					do {
						auto runs = ticks.globalMatch(lines.at(paragraphEnd));
						while (runs.hasNext()) {
							const auto run = runs.next();
							lastTicks.insert(run.capturedLength(), qMakePair(paragraphEnd, int(run.capturedEnd())));
						}
						++paragraphEnd;
					} while (paragraphEnd < lines.size() && !boundary.match(lines.at(paragraphEnd)).hasMatch());
				}
				const int length = match.capturedLength();
				if (lastTicks.value(length) > qMakePair(i, pos))
					inlineTicks = length;
			} else if (match.captured(0) == "<!--") {
				result += line.mid(start, match.capturedStart() - start);
				start = pos;
				comment = true;
			} else if (match.capturedStart(3) >= 0) {
				// A comment may have separated '!' from the link in the source.
				if (match.capturedStart() == start ? result.endsWith('!') : line.at(match.capturedStart() - 1) == '!')
					continue;
				const QUrl url(match.captured(3), QUrl::StrictMode);
				if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty())
					continue;
				result += line.mid(start, match.capturedStart() - start);
				result += "[" + match.captured(4) + "](<" + url.toString(QUrl::FullyEncoded) + ">)";
				start = pos;
			}
		}
		if (start)
			line = result + line.mid(start);
	}
}

namespace {
const int MaxPage = 256 * 1024;
const int MaxCache = 32 * 1024 * 1024;
const int DigestSize = 32;

// qUncompress treats the declared size as a hint. Bound compressed input
// per block too, rather than passing a whole cache to the decoder.
const int BlockSize = 8192;

QByteArray CompressRecords(const QByteArray& records, const QByteArray& identity)
{
	QByteArray data = identity;
	QDataStream out(&data, QIODevice::WriteOnly | QIODevice::Append);
	out.setVersion(QDataStream::Qt_5_15);
	for (int pos = 0; pos < records.size(); pos += BlockSize) {
		const QByteArray block = qCompress(records.mid(pos, BlockSize));
		if (block.isEmpty() || data.size() + 4 + block.size() + DigestSize > MaxCache)
			return {};
		out << quint32(block.size());
		out.writeRawData(block.constData(), int(block.size()));
	}
	return out.status() == QDataStream::Ok ? data : QByteArray();
}

// Never load a referenced image or other resource while converting Markdown.
class SearchDocument : public QTextDocument
{
	QVariant loadResource(int, const QUrl&) override { return QByteArray(); }
public:
	QString Extract(QString markdown)
	{
		if (markdown.contains("<!--") || markdown.contains("<a", Qt::CaseInsensitive) || markdown.contains("{#")) {
			QStringList lines = markdown.split('\n');
			QSet<int> codeLines;
			CDocumentationSearch::PrepareMarkdown(lines, codeLines);
			static const QRegularExpression heading(QStringLiteral(R"(^ {0,3}#{1,6}[ \t]+)"));
			for (int i = 0; i < lines.size(); ++i) {
				if (!codeLines.contains(i) && heading.match(lines.at(i)).hasMatch())
					CDocumentationSearch::TakeHeadingId(lines[i]);
			}
			markdown = lines.join('\n');
		}
		setMarkdown(markdown, QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) | QTextDocument::MarkdownNoHTML);
		return toPlainText();
	}
};

QByteArray Digest(const QByteArray& bytes)
{
	return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
}

// The ordered canonical path list is part of the identity, not read from disk.
// Lengths are checked before allocating, including for truncated or damaged files.
bool LoadCache(const QString& path, const QByteArray& identity, const QStringList& paths,
	bool translated, QHash<QString, QString>& pages, QHash<QString, QString>& titles)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly) || file.size() > MaxCache || file.size() < 2 * DigestSize)
		return false;
	QByteArray data = file.read(MaxCache + 1);
	if (data.size() != file.size() || !data.startsWith(identity))
		return false;
	const QByteArray checksum = data.right(DigestSize);
	data.chop(DigestSize);
	if (Digest(data) != checksum)
		return false;
	QDataStream blocks(data);
	blocks.setVersion(QDataStream::Qt_5_15);
	blocks.skipRawData(DigestSize);
	QByteArray records;
	while (!blocks.atEnd()) {
		quint32 size = 0;
		blocks >> size;
		if (blocks.status() != QDataStream::Ok || size <= 4 || size > BlockSize + 128)
			return false;
		QByteArray block(int(size), '\0');
		if (blocks.readRawData(block.data(), int(size)) != int(size))
			return false;
		QDataStream header(block);
		quint32 expected = 0;
		header >> expected;
		if (!expected || expected > BlockSize || (!blocks.atEnd() && expected != BlockSize)
			|| records.size() > MaxCache - int(expected))
			return false;
		const QByteArray plain = qUncompress(block);
		if (plain.size() != int(expected))
			return false;
		records += plain;
	}
	QDataStream in(records);
	in.setVersion(QDataStream::Qt_5_15);
	QHash<QString, QString> loaded, headings;
	for (const QString& key : paths) {
		qint32 length = 0;
		in >> length;
		if (in.status() != QDataStream::Ok || length < -1 || length > MaxPage)
			return false;
		if (length == -1 && translated)
			continue;
		if (length < 0)
			return false;
		QByteArray text(length, '\0');
		if (length && in.readRawData(text.data(), length) != length)
			return false;
		qint32 titleLength = 0;
		in >> titleLength;
		if (in.status() != QDataStream::Ok || titleLength < 0 || titleLength > MaxPage)
			return false;
		QByteArray title(titleLength, '\0');
		if (titleLength && in.readRawData(title.data(), titleLength) != titleLength)
			return false;
		loaded.insert(key, QString::fromUtf8(text));
		headings.insert(key, QString::fromUtf8(title));
	}
	if (!in.atEnd())
		return false;
	// Publish only complete records. Sparse locale caches leave English fallbacks intact.
	for (auto it = loaded.cbegin(); it != loaded.cend(); ++it) {
		pages.insert(it.key(), it.value());
		titles.insert(it.key(), headings.value(it.key()));
	}
	return true;
}
}

CDocumentationSearch::CDocumentationSearch(CDocumentation* docs, const QString& directory, bool rebuild, QObject* parent)
	: QThread(parent), m_Directory(directory), m_Rebuild(rebuild)
{
	docs->PrepareBrowserResources();
	m_Main = { docs->m_PackPath, docs->m_PackModified, QFileInfo(docs->m_PackPath).size() };
	m_Paths = docs->m_ByPath.keys();
	m_Paths.sort();
	m_Languages = docs->m_Languages;
	for (const QString& locale : m_Languages) {
		auto& local = docs->m_LocalePacks[locale].pages;
		local.EnsureOpen();
		if (local.archive)
			m_Local.insert(locale, Pack{ local.path, local.modified, local.size });
	}
}

QString CDocumentationSearch::PageHeading(const QTextDocument& document)
{
	QString first;
	for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
		const int level = block.blockFormat().headingLevel();
		if (!level)
			continue;
		const QString heading = block.text().remove(QChar(QChar::ObjectReplacementCharacter)).simplified();
		if (heading.isEmpty())
			continue;
		if (level == 1)
			return heading;
		if (first.isEmpty())
			first = heading;
	}
	return first;
}

bool CDocumentationSearch::Pack::Current() const
{
	if (path.isEmpty())
		return true;
	const QFileInfo file(path);
	return file.isFile() && file.size() == size && file.lastModified() == modified;
}

bool CDocumentationSearch::SourcesCurrent() const
{
	for (const Pack& pack : m_Local) {
		if (!pack.Current())
			return false;
	}
	return m_Main.Current();
}

void CDocumentationSearch::run()
{
	diagnostics << tr("Search language: %1").arg(m_Languages.isEmpty() ? QStringLiteral("en") : m_Languages.first());
	if (m_Directory.isEmpty())
		diagnostics << tr("Disk cache disabled. Indexing in memory only.");
	complete = SourcesCurrent() && Index(false) && (m_Languages.isEmpty() || Index(true))
		&& !isInterruptionRequested() && SourcesCurrent();
	if (!SourcesCurrent())
		diagnostics << tr("Documentation packages changed during indexing.");
}

bool CDocumentationSearch::Index(bool translated)
{
	if (isInterruptionRequested())
		return false;
	const QString language = translated ? m_Languages.first() : QStringLiteral("en");
	QString fileName;
	QByteArray identity;
	if (!m_Directory.isEmpty()) {
		fileName = QDir(m_Directory).filePath("docs-" + language + ".cache");
		diagnostics << QDir::toNativeSeparators(fileName);
		QByteArray header;
		QDataStream out(&header, QIODevice::WriteOnly);
		out.setVersion(QDataStream::Qt_5_15);
		// Bump the format or extractor revision when records or Markdown processing change.
		out << quint32(3) << quint32(6) << m_Main.path << m_Main.modified.toMSecsSinceEpoch() << m_Main.size << m_Paths;
		if (translated) {
			// Keep the English cache compatible. Locale archives follow the browser's fallback order.
			out << quint32(1) << m_Languages;
			for (const QString& locale : m_Languages) {
				const Pack pack = m_Local.value(locale);
				out << pack.path << (pack.path.isEmpty() ? qint64(0) : pack.modified.toMSecsSinceEpoch()) << pack.size;
			}
		}
		identity = Digest(header);
		if (!m_Rebuild && LoadCache(fileName, identity, m_Paths, translated, pages, titles)) {
			diagnostics << tr("Loaded from disk.");
			return true;
		}
	}

	CDocumentationArchive main(m_Main.path);
	if (main.Open() != ERR_7Z_OK) {
		diagnostics << tr("Cannot open package: %1").arg(m_Main.path);
		return false;
	}
	QHash<QString, QSharedPointer<CDocumentationArchive>> local;
	if (translated) {
		for (auto it = m_Local.cbegin(); it != m_Local.cend(); ++it) {
			auto archive = QSharedPointer<CDocumentationArchive>::create(it->path);
			if (archive->Open() != ERR_7Z_OK) {
				diagnostics << tr("Cannot open package: %1").arg(it->path);
				return false;
			}
			local.insert(it.key(), archive);
		}
	}

	SearchDocument document;
	document.setUndoRedoEnabled(false);
	QByteArray records;
	QDataStream stream(&records, QIODevice::WriteOnly);
	stream.setVersion(QDataStream::Qt_5_15);
	const int count = int(m_Paths.size());
	int bytes = 0;
	QString failedMember;
	for (int i = 0; i < count; ++i) {
		if (isInterruptionRequested())
			return false;
		const QString& path = m_Paths.at(i);
		QByteArray markdown;
		if (translated) {
			for (const QString& locale : m_Languages) {
				bool failed = false;
				const auto archive = local.constFind(locale);
				if (archive != local.constEnd()) {
					markdown = archive.value()->Read(path, MaxPage, &failed);
					if (failed && failedMember.isEmpty())
						failedMember = m_Local.value(locale).path + ": " + path;
				}
				if (markdown.isEmpty()) {
					const QString member = locale + "/" + path;
					failed = false;
					markdown = main.Read(member, MaxPage, &failed);
					if (failed && failedMember.isEmpty())
						failedMember = m_Main.path + ": " + member;
				}
				if (!markdown.isEmpty())
					break;
			}
		} else {
			markdown = main.Read(path, MaxPage);
			if (markdown.isEmpty()) {
				// An empty placeholder is valid; an extraction failure must not become a cache hit.
				if (main.MemberSize(path) != 0) {
					diagnostics << tr("Cannot read page: %1").arg(path);
					return false;
				}
			}
		}

		if (translated && markdown.isEmpty()) {
			// Keep the English entry in memory without duplicating it in the locale cache.
			if (!fileName.isEmpty())
				stream << qint32(-1);
		} else {
			const QString text = document.Extract(QString::fromUtf8(markdown));
			const QByteArray utf8 = text.toUtf8();
			const QString heading = PageHeading(document);
			const QByteArray title = heading.toUtf8();
			bytes += int(utf8.size() + title.size());
			if (utf8.size() > MaxPage || title.size() > MaxPage || bytes > MaxCache) {
				diagnostics << tr("Index size limit reached at: %1").arg(path);
				return false;
			}
			pages.insert(path, text);
			titles.insert(path, heading);
			if (!fileName.isEmpty()) {
				stream << qint32(utf8.size());
				stream.writeRawData(utf8.constData(), int(utf8.size()));
				stream << qint32(title.size());
				stream.writeRawData(title.constData(), int(title.size()));
			}
		}
		if (i % 25 == 0 || i + 1 == count) {
			const int done = (translated ? count : 0) + i + 1;
			const int total = m_Languages.isEmpty() ? count : 2 * count;
			QMetaObject::invokeMethod(this, [this, done, total]() {
				if (progress)
					progress(done, total);
			}, Qt::QueuedConnection);
		}
	}
	if (isInterruptionRequested() || !SourcesCurrent())
		return false;
	if (!fileName.isEmpty()) {
		// A transient error can use fallback text for this session, but not for later sessions.
		if (!failedMember.isEmpty()) {
			diagnostics << tr("Not saved. First extraction failure: %1").arg(failedMember);
			cacheWriteFailed = true;
			return true;
		}
		QSaveFile file(fileName);
		const QByteArray data = records.size() <= MaxCache ? CompressRecords(records, identity) : QByteArray();
		const QByteArray checksum = Digest(data);
		if (stream.status() != QDataStream::Ok)
			diagnostics << tr("Cannot serialize the search index.");
		else if (data.isEmpty())
			diagnostics << tr("Cache size limit exceeded.");
		else if (!QDir().mkpath(m_Directory))
			diagnostics << tr("Cannot create the cache directory.");
		else if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || file.write(checksum) != checksum.size())
			diagnostics << tr("Cannot write cache: %1").arg(file.errorString());
		else if (isInterruptionRequested() || !SourcesCurrent())
			diagnostics << tr("Cache write interrupted.");
		else if (!file.commit())
			diagnostics << tr("Cannot commit cache: %1").arg(file.errorString());
		else {
			diagnostics << tr("Saved to disk.");
			return true;
		}
		cacheWriteFailed = true;
	}
	return true;
}
