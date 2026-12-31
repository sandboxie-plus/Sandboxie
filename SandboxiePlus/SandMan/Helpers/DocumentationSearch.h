#pragma once
#include <QThread>
#include <QCoreApplication>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QDateTime>
#include <functional>

class CDocumentation;
class QTextDocument;

// One immutable pack snapshot per job. Only consume results after the worker finishes.
class CDocumentationSearch : public QThread
{
	Q_DECLARE_TR_FUNCTIONS(CDocumentationSearch)
public:
	CDocumentationSearch(CDocumentation* docs, const QString& directory, bool rebuild, QObject* parent);
	static QString TakeHeadingId(QString& line);
	static QString PageHeading(const QTextDocument& document);
	static void PrepareMarkdown(QStringList& lines, QSet<int>& codeLines);
	bool SourcesCurrent() const;
	std::function<void(int, int)> progress;
	QHash<QString, QString> pages, titles;
	bool complete = false;
	bool cacheWriteFailed = false;
	QStringList diagnostics;

protected:
	void run() override;

private:
	struct Pack {
		QString path;
		QDateTime modified;
		qint64 size = 0;
		bool Current() const;
	};
	Pack m_Main;
	QHash<QString, Pack> m_Local;
	QStringList m_Paths, m_Languages;
	QString m_Directory;
	bool m_Rebuild;
	bool Index(bool translated);
};
