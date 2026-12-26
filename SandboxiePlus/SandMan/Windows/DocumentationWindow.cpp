#include "stdafx.h"
#include "DocumentationWindow.h"
#include "../SandMan.h"
#include "../Helpers/Documentation.h"
#include "../Helpers/DocumentationSearch.h"
#include "../Helpers/IniHighlighter.h"
#include <QAbstractTextDocumentLayout>
#include <QBuffer>
#include <QCache>
#include <QClipboard>
#include <QFontDatabase>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QMessageBox>
#include <QDialog>
#include <QGraphicsView>
#include <QGraphicsPixmapItem>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QTreeView>
#include <QTabBar>
#include <QTabWidget>
#include <QStackedLayout>
#include <QJsonDocument>
#include <QLocale>
#include <QWheelEvent>
#include <QImageReader>
#include <QScopedPointer>
#include <QScreen>
#include <QThread>
#include <QTextImageFormat>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QMenu>
#include <algorithm>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <cmath>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QSplitter>
#include <QSignalBlocker>
#include <QTextBlock>
#include <QScrollBar>
#include <QGroupBox>
#include <QToolBar>
#include <QToolButton>
#include <QTimer>
#include <QDesktopServices>
#include <QRegularExpression>
#include <QStatusBar>
#include <QLineEdit>
#include <QInputDialog>
#include <QLabel>
#include <QStyle>
#include <QTextTable>
#include <QTextList>
#include <QShortcut>
#include <QWindow>
#include <QComboBox>
#include <QAbstractItemView>
#ifdef _WIN32
#include <windows.h>
#endif

namespace {
// Keep both ends of each link local to this document. Only generated numbers,
// not the author's footnote labels, become anchor names.
void PrepareFootnotes(QStringList& lines, const QSet<int>& codeLines)
{
	static const QRegularExpression definition(QStringLiteral(R"(^ {0,3}\[\^([^\]\s]+)\]:[ \t]*(.*)$)"));
	static const QRegularExpression reference(QStringLiteral(R"((`+).*?\1|\\.|(?<!!)\[\^([^\]\s]+)\](?!\())"));
	QHash<QString, QString> notes;
	for (int i = 0; i < lines.size(); ++i) {
		if (codeLines.contains(i))
			continue;
		const auto match = definition.match(lines.at(i));
		if (!match.hasMatch())
			continue;
		const QString key = match.captured(1);
		QString body = match.captured(2);
		lines[i].clear();
		while (i + 1 < lines.size() && !codeLines.contains(i + 1)) {
			const QString& next = lines.at(i + 1);
			if (next.trimmed().isEmpty() || definition.match(next).hasMatch())
				break;
			if (!next.startsWith("    ") && !next.startsWith('\t') && !body.endsWith("  "))
				break;
			body += '\n' + next.mid(next.startsWith("    ") ? 4 : next.startsWith('\t') ? 1 : 0);
			lines[++i].clear();
		}
		if (!notes.contains(key))
			notes.insert(key, body);
	}
	if (notes.isEmpty())
		return;

	QHash<QString, int> numbers;
	QStringList order;
	QVector<int> uses;
	for (int i = 0; i < lines.size(); ++i) {
		const QString& line = lines.at(i);
		if (codeLines.contains(i) || !line.contains("[^") || line.startsWith("    ") || line.startsWith('\t'))
			continue;
		QString result;
		int start = 0;
		auto matches = reference.globalMatch(line);
		while (matches.hasNext()) {
			const auto match = matches.next();
			const QString key = match.captured(2);
			if (!notes.contains(key))
				continue;
			if (!numbers.contains(key)) {
				order.append(key);
				numbers.insert(key, order.size());
				uses.append(0);
			}
			const int number = numbers.value(key);
			result += line.mid(start, match.capturedStart() - start);
			result += QStringLiteral("[%1](footnote:note-%1#ref-%1-%2)").arg(number).arg(++uses[number - 1]);
			start = match.capturedEnd();
		}
		if (start)
			lines[i] = result + line.mid(start);
	}
	if (order.isEmpty())
		return;

	lines << QString() << "## " + CDocumentationWindow::tr("Footnotes");
	for (int i = 0; i < order.size(); ++i) {
		QString label = QStringLiteral("**%1.**").arg(i + 1);
		for (int j = 1; j <= uses.at(i); ++j) {
			label += QStringLiteral(" [\u21a9%1](footnote:ref-%2-%3%4)")
				.arg(j == 1 ? QString() : QString::number(j)).arg(i + 1).arg(j)
				.arg(j == 1 ? QStringLiteral("#note-%1").arg(i + 1) : QString());
		}
		lines << QString() << label + " " + notes.value(order.at(i));
	}
}

QString SettingAt(const QTextCursor& cursor)
{
	const QString line = cursor.block().text().trimmed();
	const int equals = line.indexOf('=');
	if (equals <= 0 || CIniHighlighter::IsCommentLine(line))
		return QString();
	return CIniHighlighter::DocumentationKey(line.left(equals).trimmed(), line.mid(equals + 1));
}
}

class CSettingHelp : public QObject
{
public:
	CSettingHelp(QTextEdit* editor, char context)
		: QObject(editor), m_Editor(editor), m_Context(context)
	{
		editor->installEventFilter(this);
		editor->viewport()->installEventFilter(this);
		editor->viewport()->setMouseTracking(true);
		auto* shortcut = new QShortcut(QKeySequence(Qt::Key_F1), editor);
		shortcut->setContext(Qt::WidgetShortcut);
		connect(shortcut, &QShortcut::activated, this, [this]() {
			QString name = HoveredSetting();
			if (name.isEmpty())
				name = SettingAt(m_Editor->textCursor());
			if (!name.isEmpty())
				theGUI->OpenSettingDocumentation(name, m_Context, false);
		});
	}

	bool FollowTarget(const QPoint& pos, QString& name, bool& keyboard) const
	{
		keyboard = m_Editor->hasFocus() && m_PreferCaret && pos == m_KeyboardPosition;
		if (keyboard)
			name = SettingAt(m_Editor->textCursor());
		else if (QApplication::widgetAt(pos) == m_Editor->viewport())
			name = HoveredSetting();
		else
			return false;
		// A comment or blank line must not fall through to an unrelated control.
		return true;
	}

protected:
	bool eventFilter(QObject* watched, QEvent* event) override
	{
		// A stationary pointer should not override keyboard navigation.
		const auto reason = event->type() == QEvent::FocusIn
			? static_cast<QFocusEvent*>(event)->reason() : Qt::OtherFocusReason;
		if (watched == m_Editor && (event->type() == QEvent::KeyPress
			|| reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason)) {
			m_KeyboardPosition = QCursor::pos();
			m_PreferCaret = true;
		}
		if (watched == m_Editor->viewport() && m_PreferCaret
			&& (event->type() == QEvent::MouseButtonPress
				|| (event->type() == QEvent::MouseMove && QCursor::pos() != m_KeyboardPosition)))
			m_PreferCaret = false;
		if (watched != m_Editor->viewport() || event->type() != QEvent::ContextMenu)
			return false;
		auto* request = static_cast<QContextMenuEvent*>(event);
		const bool keyboard = request->reason() == QContextMenuEvent::Keyboard;
		const QPoint pos = keyboard ? m_Editor->cursorRect().center() : request->pos();
		const QString name = SettingAt(keyboard ? m_Editor->textCursor() : m_Editor->cursorForPosition(pos));
		QMenu* menu = m_Editor->createStandardContextMenu(pos);
		menu->setAttribute(Qt::WA_DeleteOnClose);
		menu->addSeparator();
		QAction* help = menu->addAction(CDocumentationWindow::tr("Open Documentation") + "\tF1");
		help->setEnabled(!name.isEmpty());
		connect(help, &QAction::triggered, this, [this, name]() {
			theGUI->OpenSettingDocumentation(name, m_Context);
		});
		menu->popup(m_Editor->viewport()->mapToGlobal(pos));
		return true;
	}

private:
	QString HoveredSetting() const
	{
		const QPoint global = QCursor::pos();
		if ((m_PreferCaret && global == m_KeyboardPosition) || QApplication::widgetAt(global) != m_Editor->viewport())
			return QString();

		// cursorForPosition snaps blank space to the nearest text. Require a real character.
		QPoint pos = m_Editor->viewport()->mapFromGlobal(global);
		const QScrollBar* horizontal = m_Editor->horizontalScrollBar();
		pos.rx() += m_Editor->isRightToLeft() ? horizontal->maximum() - horizontal->value() : horizontal->value();
		pos.ry() += m_Editor->verticalScrollBar()->value();
		QTextDocument* document = m_Editor->document();
		const int hit = document->documentLayout()->hitTest(pos, Qt::ExactHit);
		if (hit < 0 || document->characterAt(hit).isSpace())
			return QString();
		return SettingAt(QTextCursor(document->findBlock(hit)));
	}

	QTextEdit* m_Editor;
	char m_Context;
	bool m_PreferCaret = false;
	QPoint m_KeyboardPosition;
};

void CControlHelp::AttachEditor(QTextEdit* editor)
{
	m_EditorHelp = new CSettingHelp(editor, m_Context);
}

CControlHelp::CControlHelp(QWidget* dialog, char context)
	: QObject(dialog), m_Context(context)
{
	// Handle unconsumed F1 from other controls without competing with the INI editor shortcut.
	dialog->installEventFilter(this);
}

CControlHelp* CControlHelp::ForWindow(QWidget* window)
{
	auto* help = window->findChild<CControlHelp*>("FollowSettings", Qt::FindDirectChildrenOnly);
	if (!help) {
		help = new CControlHelp(window, 'g');
		help->EnableFollowing();
	}
	return help;
}

QAction* CControlHelp::CreateGuide(const QString& title, const QString& path)
{
	auto* guide = new QAction(title, this);
	guide->setData(QStringLiteral("https://sandboxie-plus.github.io/sandboxie-docs/%1/").arg(path));
	connect(guide, &QAction::triggered, this, [guide]() { theGUI->OpenUrl(guide->data().toUrl()); });
	return guide;
}

QAction* CControlHelp::BoxPresetGuide()
{
	if (!m_BoxPresetGuide)
		m_BoxPresetGuide = CreateGuide(CDocumentationWindow::tr("Box Preset Comparison"), "PlusContent/box-preset-comparison");
	return m_BoxPresetGuide;
}

QAction* CControlHelp::VirtualizationGuide()
{
	if (!m_VirtualizationGuide)
		m_VirtualizationGuide = CreateGuide(CDocumentationWindow::tr("Virtualization Scheme V1 and V2"), "Content/Delete-V2");
	return m_VirtualizationGuide;
}

void CControlHelp::BindVirtualizationScheme(QWidget* selector, QWidget* label)
{
	const QStringList topics = { "UseFileDeleteV2", "UseRegDeleteV2" };
	BindTopics(selector, topics, 0, VirtualizationGuide());
	BindTopics(label, topics, 0, VirtualizationGuide());
	if (auto* combo = qobject_cast<QComboBox*>(selector)) {
		BindCombo(combo, [topics](int row) {
			return row == 1 ? topics : QStringList();
		});
	}
}

void CControlHelp::BindCombo(QComboBox* combo, ComboTopics resolve)
{
	m_Combos.insert(combo, resolve);
	combo->installEventFilter(this);
	combo->view()->installEventFilter(this);
	combo->view()->window()->installEventFilter(this);
	connect(combo, &QObject::destroyed, this, [this, combo]() { m_Combos.remove(combo); });
}

CControlHelp::Topics CControlHelp::PopupTopics(QComboBox* combo, const QPoint& pos, bool& keyboard) const
{
	Topics topics{ QStringList(), m_Context };
	auto it = m_Combos.constFind(combo);
	if (it == m_Combos.constEnd() || combo->view()->window() != QApplication::activePopupWidget())
		return topics;
	auto* view = combo->view();
	keyboard = m_KeyboardCombo == combo && pos == m_PopupKeyPosition;
	// The highlighted index is independent of the value committed to the editor.
	const QModelIndex index = keyboard ? view->currentIndex() : view->indexAt(view->viewport()->mapFromGlobal(pos));
	if (!index.isValid() || !(index.flags() & Qt::ItemIsEnabled))
		return topics;
	topics.names = it.value()(index.row());
	if (topics.names.isEmpty()) {
		topics.guide = m_Topics.value(combo).guide;
		topics.overview = combo->property("documentationGuide").toString();
	}
	return topics;
}

void CControlHelp::BindTreeBackground(QTreeView* tree, const QString& url)
{
	tree->viewport()->setProperty("documentationBackgroundGuide", url);
	tree->header()->viewport()->setProperty("documentationBackgroundGuide", url);
}

void CControlHelp::Bind(QWidget* widget, const QString& setting)
{
	BindTopics(widget, { setting });
}

void CControlHelp::BindTopics(QWidget* widget, const QStringList& names, char context, QAction* guide)
{
	if (!m_Topics.contains(widget)) {
		widget->installEventFilter(this);
		connect(widget, &QObject::destroyed, this, [this, widget]() { m_Topics.remove(widget); });
	}
	m_Topics.insert(widget, Topics{ names, context ? context : m_Context, guide });
}

void CControlHelp::BindTree(QTreeWidget* tree, RowSetting resolve, char context)
{
	BindTreeTopics(tree, [resolve](QTreeWidgetItem* item) {
		const QString name = resolve(item);
		return name.isEmpty() ? QStringList() : QStringList{ name };
	}, context);
}

void CControlHelp::BindTreeTopics(QTreeWidget* tree, RowTopics resolve, char context)
{
	if (!tree) // Reduced layouts omit some option trees.
		return;
	m_Trees.insert(tree, TreeBinding{ resolve, context ? context : m_Context });
	connect(tree, &QObject::destroyed, this, [this, tree]() { m_Trees.remove(tree); });
	tree->installEventFilter(this);
	tree->viewport()->installEventFilter(this);
}

bool CControlHelp::Resolve(QWidget* widget, const QPoint* hover, Topics& topics) const
{
	if (!widget || widget->window() != parent() || !widget->isVisible())
		return false;
	// Tab headers and the alternate options tree refer to the same page widgets.
	QWidget* page = nullptr;
	if (auto* bar = qobject_cast<QTabBar*>(widget)) {
		if (auto* tabs = qobject_cast<QTabWidget*>(bar->parentWidget()))
			page = tabs->widget(hover ? bar->tabAt(bar->mapFromGlobal(*hover)) : bar->currentIndex());
	} else if (m_NavigationTree && m_NavigationPages && (widget == m_NavigationTree || widget == m_NavigationTree->viewport())) {
		auto* item = hover ? m_NavigationTree->itemAt(m_NavigationTree->viewport()->mapFromGlobal(*hover)) : m_NavigationTree->currentItem();
		// A top-level leaf is a standalone page. Group parents alias their first child.
		if (item && !item->childCount())
			page = m_NavigationPages->widget(item->data(0, Qt::UserRole).toInt());
	}
	if (page) {
		topics.overview = page->property("documentationGuide").toString();
		if (!topics.overview.isEmpty())
			return true;
	}
	for (; widget && widget != parent(); widget = widget->parentWidget()) {
		if (auto* tree = qobject_cast<QTreeWidget*>(widget)) {
			auto it = m_Trees.constFind(tree);
			if (it != m_Trees.constEnd()) {
				auto* item = hover ? tree->itemAt(tree->viewport()->mapFromGlobal(*hover)) : tree->currentItem();
				if (item)
					topics = Topics{ it->resolve(item), it->context };
				else if (m_Topics.contains(tree))
					topics = m_Topics.value(tree);
				else {
					for (QWidget* p = tree; p && p != parent() && topics.overview.isEmpty(); p = p->parentWidget())
						topics.overview = p->property("documentationGuide").toString();
				}
				topics.blankList = !item;
				return true; // Blank tree areas suppress fallback to another row.
			}
		}
		auto it = m_Topics.constFind(widget);
		if (it != m_Topics.constEnd()) {
			topics = it.value();
			return true;
		}
	}
	return false;
}

void CControlHelp::BindNavigationTree(QTreeWidget* tree, QStackedLayout* pages)
{
	m_NavigationTree = tree;
	m_NavigationPages = pages;
	tree->installEventFilter(this);
	tree->viewport()->installEventFilter(this);
}

void CControlHelp::LinkHovered(const QString& link)
{
	m_LinkLabel = qobject_cast<QLabel*>(sender());
	m_Link = link;
}

QString CControlHelp::FollowTarget(const QPoint& pos, char& context, bool& multiple, QString& article, bool& keyboard, bool& background) const
{
	background = false;
	if (auto* popup = QApplication::activePopupWidget()) {
		const Topics highlighted = PopupTopics(qobject_cast<QComboBox*>(popup->parentWidget()), pos, keyboard);
		context = highlighted.context;
		multiple = highlighted.names.size() > 1;
		article = highlighted.guide ? highlighted.guide->data().toString() : highlighted.overview;
		return highlighted.names.value(0);
	}
	Topics topics{ QStringList(), m_Context };
	keyboard = m_PreferFocus && pos == m_KeyboardPosition && QApplication::activeWindow() == parent();
	const bool focusedControl = keyboard && Resolve(QApplication::focusWidget(), nullptr, topics);
	if (!focusedControl && m_EditorHelp) {
		QString name;
		bool caret = false;
		if (m_EditorHelp->FollowTarget(pos, name, caret)) {
			keyboard = caret;
			context = m_Context;
			multiple = false;
			return name;
		}
	}
	QWidget* target = keyboard ? QApplication::focusWidget() : QApplication::widgetAt(pos);
	if (!target || target->window() != parent())
		return QString();
	if (keyboard && topics.blankList && topics.names.isEmpty() && !topics.guide)
		topics.overview.clear();
	if (!keyboard) {
		if (target == m_LinkLabel && !m_Link.isEmpty()) {
			article = m_Link;
			return QString();
		}
		Resolve(target, &pos, topics);
		// A tree's header and scroll bars are not empty list space.
		if (topics.blankList) {
			auto* tree = qobject_cast<QTreeWidget*>(target->parentWidget());
			if (!tree || target != tree->viewport())
				return QString();
		}
		background = topics.blankList || (topics.names.isEmpty() && !topics.guide && topics.overview.isEmpty());
		if (background) {
			// Keep passive previews out of Resolve(), which also handles explicit F1 requests.
			QWidget* surface = target;
			if (auto* bar = qobject_cast<QTabBar*>(target)) {
				if (auto* tabs = qobject_cast<QTabWidget*>(bar->parentWidget()))
					surface = tabs->widget(bar->tabAt(bar->mapFromGlobal(pos)));
			}
			if (surface)
				article = surface->property("documentationBackgroundGuide").toString();
			if (!article.isEmpty()) {
				auto* tree = qobject_cast<QTreeView*>(target->parentWidget());
				if (tree && target == tree->viewport() && tree->indexAt(target->mapFromGlobal(pos)).isValid()) {
					article.clear();
					return QString();
				}
			}
		} else if (!topics.names.isEmpty() && !topics.guide)
			article = target->property("documentationGuide").toString();
	}
	if (!topics.overview.isEmpty())
		article = topics.overview;
	if (topics.guide || topics.names.isEmpty()) {
		// Guide actions can open a browser or prompt. Only read their offline target.
		if (target == parent() && article.isEmpty())
			article = target->property("documentationWindowGuide").toString();
		if (topics.guide)
			article = topics.guide->data().toString();
		for (; target && target != parent() && article.isEmpty(); target = target->parentWidget()) {
			article = target->property("documentationGuide").toString();
			// Only passive layout surfaces may inherit a section guide.
			const auto* group = qobject_cast<QGroupBox*>(target);
			if (keyboard || (target->metaObject() != &QWidget::staticMetaObject
				&& target->metaObject() != &QFrame::staticMetaObject && (!group || group->isCheckable())))
				break;
		}
	}
	context = topics.context;
	if (background && m_HasPendingChanges && m_HasPendingChanges()) {
		article.clear();
		return QString();
	}
	multiple = topics.names.size() > 1 || (topics.guide && !topics.names.isEmpty());
	return topics.names.value(0);
}

bool CControlHelp::eventFilter(QObject* watched, QEvent* event)
{
	// The key that opens the list arrives on the combo, before the popup exists.
	if (auto* combo = qobject_cast<QComboBox*>(watched)) {
		if (m_Combos.contains(combo)) {
			if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() != Qt::Key_F1) {
				m_KeyboardCombo = combo;
				m_PopupKeyPosition = QCursor::pos();
			} else if (event->type() == QEvent::MouseButtonPress)
				m_KeyboardCombo.clear();
		}
	}
	if (auto* popup = QApplication::activePopupWidget()) {
		auto* combo = qobject_cast<QComboBox*>(popup->parentWidget());
		if (m_Combos.contains(combo) && (watched == popup || watched == combo->view() || watched == combo)) {
			if (event->type() != QEvent::KeyPress)
				return false;
			auto* key = static_cast<QKeyEvent*>(event);
			const QPoint pos = QCursor::pos();
			if (key->key() != Qt::Key_F1) {
				m_PopupKeyPosition = pos;
				m_KeyboardCombo = combo;
				return false;
			}
			if (key->modifiers() != Qt::NoModifier)
				return false;
			bool keyboard = false;
			const Topics topics = PopupTopics(combo, pos, keyboard);
			if (topics.names.isEmpty() && !topics.guide && topics.overview.isEmpty())
				return false;
			key->accept();
			if (!key->isAutoRepeat()) {
				const QPoint anchor = keyboard ? combo->mapToGlobal(combo->rect().bottomLeft()) : pos;
				// Dismiss without activating the highlighted item before opening help.
				QTimer::singleShot(0, this, [this, topics, anchor]() {
					if (!topics.overview.isEmpty())
						theGUI->OpenUrl(QUrl(topics.overview));
					else
						ShowTopics(topics.names, anchor, topics.context, topics.guide);
				});
				combo->hidePopup();
			}
			return true;
		}
	}
	if (watched == parent() && event->type() == QEvent::Show) {
		for (auto* label : parent()->findChildren<QLabel*>()) {
			// Rich-text message rows remain clickable, but must not preview their links on hover.
			auto* viewport = label->parentWidget();
			if (viewport && qobject_cast<QTreeView*>(viewport->parentWidget()) && viewport->property("documentationBackgroundGuide").isValid())
				continue;
			connect(label, &QLabel::linkHovered, this, &CControlHelp::LinkHovered, Qt::UniqueConnection);
		}
	}
	if (event->type() == QEvent::FocusIn) {
		const auto reason = static_cast<QFocusEvent*>(event)->reason();
		if (reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason || reason == Qt::ShortcutFocusReason) {
			m_KeyboardPosition = QCursor::pos();
			m_PreferFocus = true;
		}
	} else if (event->type() == QEvent::MouseButtonPress) {
		m_PreferFocus = false;
	} else if (event->type() == QEvent::KeyPress) {
		auto* key = static_cast<QKeyEvent*>(event);
		if (key->key() != Qt::Key_F1) {
			if (watched != parent()) {
				m_KeyboardPosition = QCursor::pos();
				m_PreferFocus = true;
			}
			return false;
		}
		if (key->modifiers() != Qt::NoModifier)
			return false;

		const QPoint pos = QCursor::pos();
		Topics topics{ QStringList(), m_Context };
		auto* target = (!m_PreferFocus || pos != m_KeyboardPosition) ? QApplication::widgetAt(pos) : nullptr;
		if (target == parent())
			topics.overview = target->property("documentationWindowGuide").toString();
		const bool hovered = !topics.overview.isEmpty() || Resolve(target, &pos, topics);
		auto* focus = QApplication::focusWidget();
		if (!hovered)
			Resolve(focus, nullptr, topics);
		// View context is keyboard-only. Explicit control bindings always take precedence.
		if (watched == parent() && m_F1Fallback && topics.names.isEmpty() && !topics.guide && topics.overview.isEmpty()
			&& (!focus || focus->window() == parent()))
			topics.overview = m_F1Fallback(focus);
		if (watched == parent() && topics.names.isEmpty() && !topics.guide && topics.overview.isEmpty())
			topics.overview = parent()->property("documentationWindowGuide").toString();
		if (topics.names.isEmpty() && !topics.guide && topics.overview.isEmpty())
			return false;
		key->accept();
		if (key->isAutoRepeat())
			return true;
		if (!topics.overview.isEmpty())
			theGUI->OpenUrl(QUrl(topics.overview));
		else
			ShowTopics(topics.names, hovered ? pos : focus->mapToGlobal(focus->rect().bottomLeft()), topics.context, topics.guide);
		return true;
	}
	return false;
}

void CControlHelp::ShowTopics(const QStringList& names, const QPoint& position, char context, QAction* guide)
{
	if (names.isEmpty()) {
		if (guide)
			guide->trigger();
		return;
	}
	if (!context)
		context = m_Context;
	if (names.size() == 1 && !guide) {
		theGUI->OpenSettingDocumentation(names.first(), context, false);
		return;
	}
	auto* menu = new QMenu(qobject_cast<QWidget*>(parent()));
	menu->setAttribute(Qt::WA_DeleteOnClose);
	if (guide)
		menu->addAction(guide);
	for (const QString& name : names) {
		const QString label = name.startsWith("Template_") ? "Template=" + name.mid(9) : name;
		connect(menu->addAction(label), &QAction::triggered, this, [name, context]() {
			theGUI->OpenSettingDocumentation(name, context, false);
		});
	}
	menu->popup(position);
}

// Never let the rich text engine fall back to opening a file or a URL
// supplied by a document. Only explicitly registered images are visible.
// This archive belongs exclusively to the image thread. It never registers
// a second file engine or waits on the mounted page reader's mutex.
class CMediaReader : public QObject
{
public:
	QScopedPointer<CDocumentationArchive> archive;
	QDateTime modified;
};

namespace {
const int QuoteBarColor = QTextFormat::UserProperty + 2;
const int MetadataTable = QTextFormat::UserProperty + 3;
const int CodeHeaderGap = 8;
const int CodePadding = 10;
const int CodeStart = QTextFormat::UserProperty + 5;
const int CodeEnd = QTextFormat::UserProperty + 6;

QColor BlendDocumentationColor(const QColor& base, const QColor& ink, int percent)
{
	auto blend = [percent](int a, int b) { return (a * (100 - percent) + b * percent + 50) / 100; };
	return QColor(blend(base.red(), ink.red()), blend(base.green(), ink.green()), blend(base.blue(), ink.blue()));
}

double DocumentationLuminance(const QColor& color)
{
	auto linear = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
	return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
}

// Keep the palette's hue where possible, especially on custom dark backgrounds.
QColor DocumentationAccent(const QColor& base, const QColor& accent, const QColor& text, int tint = 0)
{
	for (int amount = 0; amount < 100; amount += 10) {
		const QColor ink = BlendDocumentationColor(accent, text, amount);
		const double a = DocumentationLuminance(ink) + 0.05;
		const double b = DocumentationLuminance(BlendDocumentationColor(base, ink, tint)) + 0.05;
		if (qMax(a, b) >= 4.5 * qMin(a, b))
			return ink;
	}
	return text;
}

class CDocumentationBrowser : public QTextBrowser
{
public:
	explicit CDocumentationBrowser(QWidget* parent) : QTextBrowser(parent)
	{
		settled.setSingleShot(true);
		settled.setInterval(90);
		connect(&settled, &QTimer::timeout, this, &CDocumentationBrowser::CancelAnchor);
		connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this]() {
			if (!m_Depth)
				CancelAnchor();
		});
	}

	QTimer settled;
	bool rendering = false;
	bool Reflowing() const { return rendering || m_Depth || settled.isActive(); }

	void SetComfortableWidth(bool enabled)
	{
		BeginReflow();
		m_Comfortable = enabled;
		UpdateGutters();
		EndReflow();
	}

	void CancelAnchor()
	{
		settled.stop();
		m_Anchor = QTextCursor();
	}

	void BeginReflow()
	{
		if (++m_Depth != 1 || rendering || !isVisible() || document()->isEmpty())
			return;
		// Keep the original character through a resize drag, not each newly wrapped line start.
		if (settled.isActive() && !m_Anchor.isNull())
			return;
		QScrollBar* bar = verticalScrollBar();
		m_Edge = bar->value() == 0 ? -1 : (bar->value() == bar->maximum() ? 1 : 0);
		// Use the same reading edge as the outline, including headings jumped to at +8.
		m_Anchor = cursorForPosition(QPoint(int(document()->documentMargin()), 12));
		m_Offset = cursorRect(m_Anchor).top();
	}

	void EndReflow()
	{
		if (m_Depth == 1 && !rendering && !m_Anchor.isNull() && isVisible()) {
			QScrollBar* bar = verticalScrollBar();
			const int delta = cursorRect(m_Anchor).top() - m_Offset;
			bar->setValue(m_Edge < 0 ? 0 : m_Edge > 0 ? bar->maximum() : bar->value() + delta);
			// Only the outline is deferred. Never post a scroll that could undo user input.
			settled.start();
		}
		--m_Depth;
	}
	struct AlertCard {
		QTextBlock first;
		QTextBlock last;
		QColor color;
		QString icon;
	};
	QVector<AlertCard> cards;

	void MarkTarget(const QTextBlock& block)
	{
		m_Target = block;
		viewport()->update();
	}

	QTextBlock VisibleTargetAtEnd() const
	{
		const QScrollBar* scroll = verticalScrollBar();
		if (scroll->value() == scroll->maximum() && m_Target.isValid() && m_Target.isVisible()
			&& viewport()->rect().intersects(cursorRect(QTextCursor(m_Target))))
			return m_Target;
		return QTextBlock();
	}

private:
	QTextBlock m_Target;
	void UpdateGutters()
	{
		// Limit the viewport, not the document margin: vertical spacing stays unchanged.
		const int gutter = m_Comfortable ? qMax(0, (contentsRect().width() - 920) / 2) : 0;
		if (viewportMargins().left() != gutter)
			setViewportMargins(gutter, 0, gutter, 0);
	}

	bool m_Comfortable = false;
	QTextCursor m_Anchor;
	int m_Depth = 0;
	int m_Edge = 0;
	int m_Offset = 0;

protected:
	void wheelEvent(QWheelEvent* event) override
	{
		const bool zoom = event->modifiers().testFlag(Qt::ControlModifier);
		if (zoom)
			BeginReflow();
		QTextBrowser::wheelEvent(event);
		if (zoom)
			EndReflow();
	}

	void resizeEvent(QResizeEvent* event) override
	{
		BeginReflow();
		QTextBrowser::resizeEvent(event);
		UpdateGutters();
		const int margin = qBound(12, viewport()->width() / 24, 28);
		if (document()->documentMargin() != margin)
			document()->setDocumentMargin(margin);
		EndReflow();
	}

	void paintEvent(QPaintEvent* event) override
	{
		QTextBrowser::paintEvent(event);
		QPainter painter(viewport());
		// Draw in the quote margin without inserting characters into copied text.
		const int top = verticalScrollBar()->value();
		auto* layout = document()->documentLayout();
		painter.setRenderHint(QPainter::Antialiasing);
		const qreal margin = document()->documentMargin();
		// A short page can leave several jump targets at the same scroll position.
		if (m_Target.isValid() && m_Target.isVisible()) {
			const QRectF row = layout->blockBoundingRect(m_Target).translated(0, -top);
			if (row.intersects(viewport()->rect())) {
				// Hover previews normally appear while another window has focus.
				const QColor accent = palette().color(QPalette::Active, QPalette::Highlight);
				QColor tint = accent;
				tint.setAlpha(32);
				const QRectF band(margin - 6, row.top(), viewport()->width() - 2 * margin + 6, row.height());
				painter.fillRect(band, tint);
				painter.fillRect(QRectF(band.left(), band.top(), 4, band.height()), accent);
			}
		}
		for (const AlertCard& card : cards) {
			if (!card.first.isValid() || !card.last.isValid() || !card.first.isVisible())
				continue;
			const QRectF title = layout->blockBoundingRect(card.first).translated(0, -top);
			if (title.top() - 8 > viewport()->height())
				break;
			const qreal bottom = layout->blockBoundingRect(card.last).bottom() - top + 10;
			if (bottom < 0)
				continue;
			const QRectF box(margin - horizontalScrollBar()->value(), title.top() - 8,
				viewport()->width() - 2 * margin, bottom - title.top() + 8);
			if (box.width() <= 0)
				continue;
			QPainterPath outline;
			outline.addRoundedRect(box, 6, 6);
			painter.save();
			painter.setClipPath(outline, Qt::IntersectClip);
			QColor tint = card.color;
			tint.setAlpha(28);
			painter.fillRect(QRectF(box.left(), box.top(), box.width(), title.height() + 16), tint);
			painter.fillRect(QRectF(box.left(), box.top(), 4, box.height()), card.color);
			painter.setPen(QPen(card.color, 1.5));
			const int diameter = qBound(12, int(title.height() * 0.72), 20);
			const QRectF icon(box.left() + 21 - diameter / 2.0, title.center().y() - diameter / 2.0, diameter, diameter);
			painter.drawEllipse(icon);
			QFont font = painter.font();
			font.setBold(true);
			font.setPixelSize(diameter - 3);
			painter.setFont(font);
			painter.drawText(icon, Qt::AlignCenter, card.icon);
			painter.restore();
			painter.setPen(QPen(card.color, 1));
			painter.drawPath(outline);
		}
		for (QTextBlock block = cursorForPosition(QPoint(0, 0)).block(); block.isValid(); block = block.next()) {
			if (!block.isVisible())
				continue;
			const QRectF rect = layout->blockBoundingRect(block).translated(0, -top);
			const QTextBlockFormat format = block.blockFormat();
			if (rect.top() - format.topMargin() > viewport()->height())
				break;
			if (format.hasProperty(CodeStart)) {
				// Extend the code background into the padding without painting over the text.
				const QBrush fill = format.background();
				const qreal width = viewport()->width() - 2 * margin;
				if (format.boolProperty(CodeStart)) {
					const qreal height = format.topMargin() - 6;
					painter.fillRect(QRectF(margin, rect.top() - height, width, height), fill);
				}
				const int gutter = CodePadding - horizontalScrollBar()->value();
				if (gutter > 0) {
					const QColor shade = BlendDocumentationColor(fill.color(), palette().color(QPalette::Text), 7);
					painter.fillRect(QRectF(margin, rect.top(), gutter, rect.height()), shade);
				}
				if (format.boolProperty(CodeEnd))
					painter.fillRect(QRectF(margin, rect.bottom(), width, CodePadding), fill);
			}
			if (format.hasProperty(QuoteBarColor))
				painter.fillRect(QRectF(cursorRect(QTextCursor(block)).left() - 12, rect.top(), 4, rect.height()),
					format.property(QuoteBarColor).value<QColor>());
		}
	}
};
}

class CDocumentationImageView : public QGraphicsView
{
public:
	explicit CDocumentationImageView(const QImage& image, QWidget* parent)
		: QGraphicsView(parent)
	{
		setScene(new QGraphicsScene(this));
		scene()->addPixmap(QPixmap::fromImage(image))->setTransformationMode(Qt::SmoothTransformation);
		setDragMode(ScrollHandDrag);
		setTransformationAnchor(AnchorUnderMouse);
	}

	void Fit()
	{
		m_Fit = true;
		resetTransform();
		if (sceneRect().width() > viewport()->width() || sceneRect().height() > viewport()->height())
			fitInView(sceneRect(), Qt::KeepAspectRatio);
	}

	void Zoom(qreal factor)
	{
		m_Fit = false;
		if (!factor)
			resetTransform();
		else if ((factor > 1 && transform().m11() < 16) || (factor < 1 && transform().m11() > 0.01))
			scale(factor, factor);
	}

protected:
	void mouseReleaseEvent(QMouseEvent* event) override
	{
		if (event->button() == Qt::RightButton && sceneRect().contains(mapToScene(event->pos()))) {
			event->accept();
			window()->close();
			return;
		}
		QGraphicsView::mouseReleaseEvent(event);
	}

	void wheelEvent(QWheelEvent* event) override
	{
		if (event->angleDelta().y())
			Zoom(event->angleDelta().y() > 0 ? 1.25 : 0.8);
		event->accept();
	}

	void resizeEvent(QResizeEvent* event) override
	{
		QGraphicsView::resizeEvent(event);
		if (m_Fit)
			QTimer::singleShot(0, this, [this]() { if (m_Fit) Fit(); });
	}

private:
	bool m_Fit = true;
};

static void ShowDocumentationImage(QWidget* parent, const QImage& image)
{
	auto* dialog = new QDialog(parent, Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint
		| Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->setWindowTitle(CDocumentationWindow::tr("Image Preview"));
	auto* layout = new QVBoxLayout(dialog);
	auto* bar = new QToolBar(dialog);
	auto* view = new CDocumentationImageView(image, dialog);
	layout->addWidget(bar);
	layout->addWidget(view);
	bar->addAction(CDocumentationWindow::tr("Zoom Out"), view, [view]() { view->Zoom(0.8); });
	bar->addAction(CDocumentationWindow::tr("Zoom In"), view, [view]() { view->Zoom(1.25); });
	bar->addAction(CDocumentationWindow::tr("Actual Size"), view, [view]() { view->Zoom(0); });
	bar->addAction(CDocumentationWindow::tr("Fit to Window"), view, &CDocumentationImageView::Fit);
	auto* resizeToImage = bar->addAction(CDocumentationWindow::tr("Resize Window to Image"), dialog, [dialog, view, bar]() {
		const QRect available = dialog->screen()->availableGeometry();
		const QPoint center = dialog->frameGeometry().center();
		if (dialog->isMaximized())
			dialog->showNormal();
		// Exclude scroll bars left over from zooming when measuring the window chrome.
		const QSize frame = dialog->frameGeometry().size() - dialog->size();
		const QSize chrome = dialog->size() - view->maximumViewportSize();
		const QSize wanted = view->sceneRect().size().toSize() + chrome;
		dialog->resize(wanted.expandedTo(QSize(bar->sizeHint().width() + chrome.width(), 0))
			.boundedTo(available.size() - frame));
		QRect bounds = dialog->frameGeometry();
		bounds.moveCenter(center);
		bounds.moveLeft(qMax(available.left(), qMin(bounds.left(), available.right() - bounds.width() + 1)));
		bounds.moveTop(qMax(available.top(), qMin(bounds.top(), available.bottom() - bounds.height() + 1)));
		dialog->move(bounds.topLeft());
		view->Fit();
	});
	// Minimizing the preview must not block the documentation browser.
	dialog->show();
	// Measure the actual window frame and toolbar after the dialog has been laid out.
	resizeToImage->trigger();
}

static QString CodeLanguage(const QTextBlock& block)
{
	return block.blockFormat().stringProperty(QTextFormat::BlockCodeLanguage).simplified().section(' ', 0, 0).toLower();
}

class CDocumentationHighlighter : public CIniHighlighter
{
public:
	CDocumentationHighlighter(bool dark, QTextDocument* document)
		: CIniHighlighter(dark, document, false)
	{
		m_Keyword = dark ? QColor("#79c0ff") : QColor("#0550ae");
		m_String = dark ? QColor("#a5d6ff") : QColor("#0a3069");
		m_Comment = dark ? QColor("#8ddb8c") : QColor("#116329");
		m_Value = dark ? QColor("#d2a8ff") : QColor("#6639ba");
	}

protected:
	void highlightBlock(const QString& text) override
	{
		const QString language = CodeLanguage(currentBlock());
		if (language == "ini") {
			CIniHighlighter::highlightBlock(text);
			return;
		}
		const bool batch = language == "cmd" || language == "batch" || language == "bat";
		if (!batch && language != "c")
			return;

		// Match comments and quoted strings as units so their contents aren't parsed as commands.
		static const QRegularExpression command(QStringLiteral(R"rx((^\s*@?(?:rem\b|::).*)|("[^"]*")|(%[^%\s]+%|%[0-9*]|![^!\s]+!)|(^\s*@?[\w.-]+|/[a-zA-Z]+|&&?|\|\|?))rx"),
			QRegularExpression::CaseInsensitiveOption);
		static const QRegularExpression c(QStringLiteral(R"rx((//.*|/\*.*?\*/)|("(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')|(\b(?:0[xX][\da-fA-F]+|\d+)\b)|(#\w+|\b(?:void|const|static|int|long|char|unsigned|return|if|else|struct|typedef|__declspec|__stdcall|[A-Z][A-Z_0-9]+)\b))rx"));
		auto matches = (batch ? command : c).globalMatch(text);
		while (matches.hasNext()) {
			const auto match = matches.next();
			const QColor color = match.capturedStart(1) >= 0 ? m_Comment : match.capturedStart(2) >= 0 ? m_String
				: match.capturedStart(3) >= 0 ? m_Value : m_Keyword;
			setFormat(match.capturedStart(), match.capturedLength(), color);
		}
	}

private:
	QColor m_Keyword, m_String, m_Comment, m_Value;
};

class CDocumentationText : public QTextDocument
{
public:
	explicit CDocumentationText(CDocumentationBrowser* browser = nullptr, QAction* indicator = nullptr)
		: QTextDocument(browser), m_Browser(browser), m_Indicator(indicator)
	{
		if (!browser)
			return; // Temporary document for locating Markdown anchors.
		m_Timer.setSingleShot(true);
		connect(&m_Timer, &QTimer::timeout, this, &CDocumentationText::LoadNext);
		connect(browser->verticalScrollBar(), &QScrollBar::valueChanged, this, [this]() { Schedule(); });
		connect(browser->verticalScrollBar(), &QScrollBar::valueChanged, this, &CDocumentationText::PositionCopyButtons);
		connect(documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, &CDocumentationText::PositionCopyButtons, Qt::QueuedConnection);
		browser->viewport()->installEventFilter(this);
	}

	~CDocumentationText() override
	{
		m_Thread.quit();
		m_Thread.wait();
	}

	void ClearImages()
	{
		for (const auto& item : folds) {
			item.second->hide();
			item.second->deleteLater();
		}
		folds.clear();
		++m_Generation;
		m_Timer.stop();
		m_Pending.clear();
		m_Sources.clear();
		m_Loaded.clear();
		m_PressedImage.clear();
		m_Missing.clear();
		m_Pixels = 32 * 1024 * 1024;
		m_Indicator->setVisible(false);
		// QTextDocument keeps explicitly added resources across page changes.
		while (m_ImageCount > 0)
			addResource(ImageResource, ImageUrl(--m_ImageCount), QVariant());
	}

	void ResetMediaCache()
	{
		m_Cache.clear();
		if (m_Reader) {
			// Queue behind any in-flight extraction, before requests for the new pack.
			CMediaReader* reader = m_Reader;
			QMetaObject::invokeMethod(reader, [reader]() { reader->archive.reset(); }, Qt::QueuedConnection);
		}
	}

	void ClearCopyButtons()
	{
		delete m_Highlighter;
		m_Highlighter = nullptr;
		for (const auto& item : m_CopyButtons)
			delete item.second;
		m_CopyButtons.clear();
	}

	void HighlightExamples(bool dark)
	{
		for (const auto& item : m_CopyButtons) {
			const QString language = CodeLanguage(item.first);
			if (language == "ini" || language == "cmd" || language == "batch" || language == "bat" || language == "c") {
				m_Highlighter = new CDocumentationHighlighter(dark, this);
				m_Highlighter->rehighlight();
				break;
			}
		}
	}

	int AddCopyButton(const QTextBlock& first, const QString& text, const QString& codeLanguage)
	{
		auto* button = new QToolButton(m_Browser->viewport());
		button->setAutoRaise(true);
		button->setCursor(Qt::PointingHandCursor);
		const QString language = codeLanguage.toUpper().left(24).replace("&", "&&");
		const QString copy = CDocumentationWindow::tr("Copy code");
		button->setText(copy);
		button->setProperty("codeLanguage", language);
		button->setToolTip(CDocumentationWindow::tr("Copy this code block to the clipboard"));
		button->adjustSize();
		connect(button, &QToolButton::clicked, this, [text]() { QApplication::clipboard()->setText(text); });
		m_CopyButtons.append(qMakePair(first, button));
		return button->height() + CodeHeaderGap + 4 + 6;
	}

	QVector<QPair<QTextBlock, QToolButton*>> folds;

	void PositionCopyButtons()
	{
		for (const auto& item : folds) {
			const QRect line = m_Browser->cursorRect(QTextCursor(item.first));
			QToolButton* button = item.second;
			button->move(line.left() - 22, line.center().y() - button->height() / 2);
			button->setVisible(line.bottom() >= 0 && line.top() < m_Browser->viewport()->height());
		}
		for (const auto& item : m_CopyButtons) {
			QToolButton* button = item.second;
			const int available = qMax(1, m_Browser->viewport()->width() - 2 * int(documentMargin()));
			const QString language = button->property("codeLanguage").toString();
			const QString copy = CDocumentationWindow::tr("Copy code");
			const QString full = language.isEmpty() ? copy : language + "  |  " + copy;
			const QString label = button->fontMetrics().horizontalAdvance(full) + 24 <= available ? full : copy;
			if (button->text() != label) {
				button->setText(label);
				button->adjustSize();
			}
			const int y = m_Browser->cursorRect(QTextCursor(item.first)).top() - button->height() - CodeHeaderGap;
			button->move(qMax(0, m_Browser->viewport()->width() - int(documentMargin()) - button->width() - 5), y);
			button->setVisible(y + button->height() > 0 && y < m_Browser->viewport()->height());
		}
	}

	void PrepareImages(CDocumentation* docs, const QString& page, bool showMissing, bool preview);
	void SetShowMissing(bool enabled);
	void Schedule()
	{
		if (!m_Pending.isEmpty() && !m_Busy && !m_Timer.isActive())
			m_Timer.start(30);
	}

private:
	struct PendingImage {
		QTextCursor cursor;
		QString path;
		QString label;
	};
	struct MissingImage {
		QTextCursor start;
		QString text;
		int length;
	};
	void LoadNext();
	void ApplyImage(const QString& path, const QImage& image);
	void SizeImage(QTextCursor cursor, QTextImageFormat format, const QSize& size);
	QString ImageAt(const QPoint& point) const;
	QVector<QPair<QTextCursor, QSize>> m_Loaded;
	QString m_PressedImage;
	QPoint m_PressPoint;
	void ReplaceMissing(QTextCursor cursor, const QString& label);
	void UpdatePlaceholder(MissingImage& item);
	void ShowMissingCount();
	CDocumentationBrowser* m_Browser;
	QAction* m_Indicator;
	QVector<PendingImage> m_Pending;
	QVector<QPair<QTextBlock, QToolButton*>> m_CopyButtons;
	CDocumentationHighlighter* m_Highlighter = nullptr;
	QTimer m_Timer;
	QThread m_Thread;
	CMediaReader* m_Reader = nullptr;
	QCache<QString, QImage> m_Cache{ 64 * 1024 * 1024 };
	QHash<QString, CDocumentation::Resource> m_Sources;
	quint64 m_Generation = 0;
	qint64 m_Pixels = 0;
	QVector<MissingImage> m_Missing;
	bool m_ShowMissing = false;
	bool m_Busy = false;
	static QUrl ImageUrl(int index) { return QUrl(QStringLiteral("sbie-image:%1").arg(index)); }
	int m_ImageCount = 0;

protected:
	bool eventFilter(QObject* watched, QEvent* event) override
	{
		if (event->type() == QEvent::Resize || event->type() == QEvent::Show) {
			Schedule();
			PositionCopyButtons();
			if (!m_Loaded.isEmpty())
				QTimer::singleShot(0, this, [this]() {
					if (m_Loaded.isEmpty())
						return;
					m_Browser->BeginReflow();
					for (const auto& item : m_Loaded) {
						QTextCursor cursor = item.first;
						cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
						if (cursor.charFormat().isImageFormat())
							SizeImage(cursor, cursor.charFormat().toImageFormat(), item.second);
					}
					m_Browser->EndReflow();
				});
		} else if (event->type() == QEvent::MouseButtonPress) {
			auto* mouse = static_cast<QMouseEvent*>(event);
			m_PressPoint = mouse->pos();
			m_PressedImage = mouse->button() == Qt::LeftButton ? ImageAt(m_PressPoint) : QString();
		} else if (event->type() == QEvent::MouseButtonRelease && !m_PressedImage.isEmpty()) {
			auto* mouse = static_cast<QMouseEvent*>(event);
			const QString name = m_PressedImage;
			m_PressedImage.clear();
			if (mouse->button() == Qt::LeftButton && (mouse->pos() - m_PressPoint).manhattanLength() < QApplication::startDragDistance()
				&& ImageAt(mouse->pos()) == name) {
				const QImage image = resource(ImageResource, QUrl(name)).value<QImage>();
				if (!image.isNull())
					ShowDocumentationImage(m_Browser, image);
			}
		}
		return QTextDocument::eventFilter(watched, event);
	}

	QVariant loadResource(int type, const QUrl&) override
	{
		if (type == QTextDocument::ImageResource) {
			QImage placeholder(1, 1, QImage::Format_ARGB32);
			placeholder.fill(Qt::transparent);
			return placeholder;
		}
		return QByteArray();
	}
};

static QString MediaPath(const QString& page, const QString& source)
{
	const QUrl url(source, QUrl::StrictMode);
	if (!url.isValid() || !url.isRelative() || !url.authority().isEmpty() || url.hasQuery() || url.hasFragment())
		return QString();
	const QString path = url.path(QUrl::FullyDecoded);
	if (path.isEmpty() || path.startsWith('/') || path.contains('\\') || path.contains(':') || path.contains(QChar::Null))
		return QString();
	const QString resolved = QDir::cleanPath(page.left(page.lastIndexOf('/') + 1) + path);
	return resolved.startsWith("Media/") ? resolved : QString();
}

static QImage ReadDocumentationImage(CMediaReader* readerState, const QString& pack, const QDateTime& modified,
	const QString& path, qint64 remainingPixels)
{
	const QByteArray format = path.section('.', -1).toLower().toLatin1();
	if (format != "png" && format != "gif" && format != "ico")
		return QImage();
	if (!readerState->archive || readerState->archive->GetArchivePath() != pack || readerState->modified != modified) {
		readerState->archive.reset(new CDocumentationArchive(pack));
		if (QFileInfo(pack).lastModified() != modified || readerState->archive->Open() != ERR_7Z_OK) {
			readerState->archive.reset();
			return QImage();
		}
		readerState->modified = modified;
	}
	QByteArray data = CDocumentation::ReadMedia(*readerState->archive, path);
	QBuffer input(&data);
	if (data.isEmpty() || !input.open(QIODevice::ReadOnly))
		return QImage();
	QImageReader reader(&input, format);
	reader.setAutoDetectImageFormat(false);
	const QSize size = reader.size();
	const qint64 pixels = qint64(size.width()) * size.height();
	if (size.isEmpty() || size.width() > 8192 || size.height() > 8192
		|| pixels > 16 * 1024 * 1024 || pixels > remainingPixels)
		return QImage();
	const QImage image = reader.read();
	if (image.size() != size)
		return QImage();
	return image;
}

static QString ImageFileLabel(const QString& source)
{
	QString label = QUrl(source).fileName(QUrl::FullyDecoded);
	if (label.lastIndexOf('.') > 0)
		label.truncate(label.lastIndexOf('.'));
	label.replace('_', ' ').replace('-', ' ');
	return label.simplified();
}

void CDocumentationText::PrepareImages(CDocumentation* docs, const QString& page, bool showMissing, bool preview)
{
	m_ShowMissing = showMissing;

	// Keep cursors rather than integer offsets: template metadata can be
	// inserted before the article, and failed images can turn into text.
	QVector<PendingImage> missing;
	for (QTextBlock block = begin(); block.isValid(); block = block.next()) {
		for (auto it = block.begin(); !it.atEnd(); ++it) {
			const QTextFragment fragment = it.fragment();
			if (!fragment.charFormat().isImageFormat())
				continue;
			const QTextImageFormat format = fragment.charFormat().toImageFormat();
			const QString path = MediaPath(page, format.name());
			if (!path.isEmpty() && !m_Sources.contains(path) && m_Sources.size() < 64) {
				if (m_Sources.isEmpty())
					docs->PrepareBrowserResources();
				m_Sources.insert(path, docs->ResolveMedia(path));
			}
			QString label = format.stringProperty(QTextFormat::ImageAltText).simplified();
			if (label.isEmpty())
				label = ImageFileLabel(format.name());
			for (int i = 0; i < fragment.length(); ++i) {
				QTextCursor cursor(this);
				cursor.setPosition(fragment.position() + i);
				PendingImage item{ cursor, path, label.left(160) };
				if (!m_Sources.value(path).pack.isEmpty())
					m_Pending.append(item);
				else
					missing.append(item);
			}
		}
	}
	if (!missing.isEmpty()) {
		// Comparison tables use external images solely as color swatches.
		static const QRegularExpression swatch(QStringLiteral(
			R"(^https://placeholder\.antonshell\.me/img\?width=15&color_bg=(?:([0-9a-fA-F]{6})|([a-zA-Z]+))&text=\+$)"));
		// Avoid laying out a large table again for every missing image.
		QTextCursor edit(this);
		edit.beginEditBlock();
		for (int i = missing.size() - 1; i >= 0; --i) {
			const PendingImage& item = missing.at(i);
			QTextCursor cursor = item.cursor;
			cursor.setPosition(cursor.position() + 1, QTextCursor::KeepAnchor);
			const auto match = swatch.match(cursor.charFormat().toImageFormat().name());
			QColor color;
			if (match.hasMatch())
				color = QColor(match.captured(1).isEmpty() ? match.captured(2) : "#" + match.captured(1));
			if (color.isValid()) {
				QTextCharFormat style;
				style.setForeground(color);
				style.setToolTip(item.label);
				cursor.insertText(QString(QChar(0x25A0)), style);
			} else
				ReplaceMissing(item.cursor, item.label);
		}
		edit.endEditBlock();
	}
	ShowMissingCount();
	if (!m_Pending.isEmpty())
		m_Timer.start(preview ? 350 : 30);
}

void CDocumentationText::ReplaceMissing(QTextCursor cursor, const QString& label)
{
	const QString text = label.isEmpty() ? CDocumentationWindow::tr("[Image unavailable offline]")
		: CDocumentationWindow::tr("[%1: Image unavailable offline]").arg(label);
	m_Missing.append(MissingImage{ cursor, text, 1 });
	UpdatePlaceholder(m_Missing.last());
}

void CDocumentationText::UpdatePlaceholder(MissingImage& item)
{
	QTextCursor cursor = item.start;
	const int pos = cursor.position();
	cursor.setPosition(pos + item.length, QTextCursor::KeepAnchor);
	// A zero-width marker keeps adjacent missing images independently addressable.
	const QString replacement = m_ShowMissing ? item.text : QString(QChar(0x200B));
	QTextCharFormat style;
	style.setBackground(m_Browser->palette().brush(QPalette::AlternateBase));
	style.setFontItalic(true);
	cursor.insertText(replacement, style);
	item.start.setPosition(pos);
	item.length = replacement.size();
	if (!cursor.currentTable()) {
		QTextBlock block = cursor.block();
		block.setVisible(m_ShowMissing || !block.text().remove(QChar(0x200B)).trimmed().isEmpty());
		markContentsDirty(block.position(), block.length());
	}
}

void CDocumentationText::SetShowMissing(bool enabled)
{
	m_ShowMissing = enabled;
	if (m_Missing.isEmpty())
		return;
	m_Browser->BeginReflow();
	QTextCursor edit(this);
	edit.beginEditBlock();
	for (MissingImage& item : m_Missing)
		UpdatePlaceholder(item);
	edit.endEditBlock();
	m_Browser->EndReflow();
	Schedule();
}

void CDocumentationText::ShowMissingCount()
{
	if (m_Missing.isEmpty())
		return;
	m_Indicator->setText(m_Missing.size() == 1 ? CDocumentationWindow::tr("1 missing image")
		: CDocumentationWindow::tr("%1 missing images").arg(m_Missing.size()));
	m_Indicator->setVisible(true);
}

void CDocumentationText::LoadNext()
{
	if (m_Busy || m_Pending.isEmpty() || !m_Browser->isVisible() || m_Browser->window()->isMinimized())
		return;

	// Prefer the visible article, then prefetch up to half a viewport away.
	const int height = m_Browser->viewport()->height();
	QString path;
	for (const PendingImage& item : m_Pending) {
		const QRect rect = m_Browser->cursorRect(item.cursor);
		if (rect.bottom() >= 0 && rect.top() < height) {
			path = item.path;
			break;
		}
		if (path.isEmpty() && rect.bottom() >= -height / 2 && rect.top() < height + height / 2)
			path = item.path;
	}
	if (path.isEmpty())
		return;
	const auto source = m_Sources.value(path);
	const QString cacheKey = source.pack + QChar(QChar::Null) + QString::number(source.modified.toMSecsSinceEpoch())
		+ QChar(QChar::Null) + source.member;
	if (const QImage* cached = m_Cache.object(cacheKey)) {
		ApplyImage(path, *cached);
		return;
	}
	if (!m_Pixels) {
		ApplyImage(path, QImage());
		return;
	}

	if (!m_Reader) {
		m_Reader = new CMediaReader();
		m_Reader->moveToThread(&m_Thread);
		connect(&m_Thread, &QThread::finished, m_Reader, &QObject::deleteLater);
		m_Thread.start();
	}
	// Only one request can be in flight. A page switch drops the remaining
	// queue immediately, and the completed request cannot update another page.
	m_Busy = true;
	const quint64 generation = m_Generation;
	const qint64 pixels = m_Pixels;
	CMediaReader* reader = m_Reader;
	QMetaObject::invokeMethod(reader, [this, reader, source, cacheKey, path, pixels, generation]() {
		const QImage image = ReadDocumentationImage(reader, source.pack, source.modified, source.member, pixels);
		QMetaObject::invokeMethod(this, [this, generation, cacheKey, path, image]() {
			m_Busy = false;
			if (m_Generation == generation) {
				if (!image.isNull() && image.sizeInBytes() <= m_Cache.maxCost())
					m_Cache.insert(cacheKey, new QImage(image), int(image.sizeInBytes()));
				ApplyImage(path, image);
			} else
				Schedule();
		}, Qt::QueuedConnection);
	}, Qt::QueuedConnection);
}

QString CDocumentationText::ImageAt(const QPoint& point) const
{
	if (m_Loaded.isEmpty() || !m_Browser->anchorAt(point).isEmpty())
		return QString();
	const QPoint offset(m_Browser->horizontalScrollBar()->value(), m_Browser->verticalScrollBar()->value());
	const QString name = documentLayout()->imageAt(point + offset);
	return name.startsWith("sbie-image:") ? name : QString();
}

void CDocumentationText::SizeImage(QTextCursor cursor, QTextImageFormat format, const QSize& size)
{
	const int available = qMax(1, m_Browser->viewport()->width() - int(2 * documentMargin()) - 2);
	const int width = qMin(size.width(), available);
	format.setWidth(width);
	format.setHeight(qreal(width) * size.height() / size.width());
	if (cursor.charFormat() != format)
		cursor.setCharFormat(format);
}

void CDocumentationText::ApplyImage(const QString& path, const QImage& image)
{
	m_Browser->BeginReflow();
	const qint64 pixels = qint64(image.width()) * image.height();
	QUrl resource;
	if (!image.isNull() && pixels <= m_Pixels) {
		m_Pixels -= pixels;
		resource = ImageUrl(m_ImageCount++);
		addResource(ImageResource, resource, image);
	}
	for (int i = m_Pending.size() - 1; i >= 0; --i) {
		if (m_Pending.at(i).path != path)
			continue;
		PendingImage item = m_Pending.takeAt(i);
		if (resource.isEmpty()) {
			ReplaceMissing(item.cursor, item.label);
			continue;
		}
		item.cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
		QTextImageFormat format = item.cursor.charFormat().toImageFormat();
		format.setName(resource.toString());
		SizeImage(item.cursor, format, image.size());
		// Keep only the start so adjacent placeholder edits cannot extend the selection.
		item.cursor.setPosition(item.cursor.selectionStart());
		m_Loaded.append(qMakePair(item.cursor, image.size()));
	}
	ShowMissingCount();
	m_Browser->EndReflow();
	Schedule();
}

namespace {
// Qt can omit the image object entirely when there is no alt text. Give
// inline images a plain label before parsing, without changing their URLs.
void LabelEmptyImages(QString& line)
{
	if (!line.contains("![](") || line.startsWith("    ") || line.startsWith('\t'))
		return;
	static const QRegularExpression image(QStringLiteral(R"rx((\x60+).*?\1|\\.|!\[\]\((?:<([^>]+)>|([^\s)]+))(?=[\s)]))rx"));
	static const QRegularExpression punctuation(QStringLiteral("[^\\p{L}\\p{N} ]"));
	auto matches = image.globalMatch(line);
	QString result;
	int start = 0;
	while (matches.hasNext()) {
		const auto match = matches.next();
		if (match.capturedStart(2) < 0 && match.capturedStart(3) < 0)
			continue;
		QString label = ImageFileLabel(match.capturedStart(2) >= 0 ? match.captured(2) : match.captured(3));
		label = label.left(160).replace(punctuation, " ").simplified();
		const int insert = match.capturedStart() + 2;
		result += line.mid(start, insert - start);
		result += label.isEmpty() ? CDocumentationWindow::tr("Image") : label;
		start = insert;
	}
	if (start)
		line = result + line.mid(start);
}

// Keep raw HTML disabled. Only standalone, empty ID markers and heading IDs
// are navigation metadata; fenced and indented examples remain literal.
QTextBlock RenderMarkdown(QTextDocument* document, QStringList& lines, const QSet<int>& codeLines,
	const QString& fragment, QHash<int, QString>& headingIds)
{
	static const QRegularExpression alias(QStringLiteral(R"rx(^ {0,3}<div\s+id\s*=\s*(["'])([^"'\s<>]+)\1\s*>\s*</div>\s*$)rx"));
	static const QRegularExpression heading(QStringLiteral(R"(^ {0,3}#{1,6}[ \t]+)"));
	int target = -1;
	int previous = -1;
	int headingNumber = 0;
	for (int i = 0; i < lines.size(); ++i) {
		QString& line = lines[i];
		if (codeLines.contains(i)) {
			previous = i;
			continue;
		}
		LabelEmptyImages(line);
		const auto marker = alias.match(line);
		if (marker.hasMatch()) {
			if (target < 0 && marker.captured(2) == fragment) {
				int next = i + 1;
				while (next < lines.size() && (lines.at(next).trimmed().isEmpty() || alias.match(lines.at(next)).hasMatch()))
					++next;
				const bool beforeHeading = next < lines.size() && heading.match(lines.at(next)).hasMatch();
				const bool afterHeading = previous >= 0 && heading.match(lines.at(previous)).hasMatch();
				target = afterHeading && !beforeHeading ? previous : i;
			}
			line.clear();
			continue;
		}
		if (heading.match(line).hasMatch()) {
			++headingNumber;
			const QString id = CDocumentationSearch::TakeHeadingId(line);
			if (!id.isEmpty()) {
				headingIds.insert(headingNumber, id);
				if (target < 0 && id == fragment)
					target = i;
			}
		}
		if (!line.trimmed().isEmpty())
			previous = i;
	}

	const auto features = QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) | QTextDocument::MarkdownNoHTML;
	const QString markdown = lines.join('\n');
	document->setMarkdown(markdown, features);
	// Markdown needs escaped pipes to keep table cells intact. Qt can leave
	// that escape visible inside inline code, so remove it only after parsing.
	if (markdown.contains("\\|")) {
		for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
			const QString text = block.text();
			if (!text.contains("\\|"))
				continue;
			QTextCursor cursor(block);
			if (!cursor.currentTable())
				continue;
			for (int pos = text.size() - 2; pos >= 0; --pos) {
				if (text.at(pos) == '\\' && text.at(pos + 1) == '|' && (!pos || text.at(pos - 1) != '\\')) {
					cursor.setPosition(block.position() + pos);
					cursor.deleteChar();
				}
			}
		}
	}
	if (target < 0)
		return QTextBlock();

	// Count rendered blocks, not source lines: a paragraph can span several
	// lines, and a legacy ID can point to a list or paragraph, not a heading.
	const QString prefix = QStringList(lines.mid(0, target)).join('\n');
	if (prefix.trimmed().isEmpty())
		return document->begin();
	CDocumentationText before;
	before.setMarkdown(prefix, features);
	const QTextBlock block = document->findBlockByNumber(before.blockCount());
	return block.isValid() ? block : document->lastBlock();
}

QString HeadingSlug(QString text, bool ascii)
{
	if (ascii) {
		text = text.normalized(QString::NormalizationForm_KD);
		text.remove(QRegularExpression(QStringLiteral("[^\\x00-\\x7f]")));
	}
	text.remove(QRegularExpression(QStringLiteral("[^\\p{L}\\p{N}_\\s-]")));
	return text.trimmed().toLower().replace(QRegularExpression(QStringLiteral("[\\s-]+")), "-");
}

QString NextHeadingSlug(const QTextBlock& block, QSet<QString>& used, QHash<QString, int>& next)
{
	const QString base = HeadingSlug(block.text(), true);
	QString slug = base;
	while (slug.isEmpty() || used.contains(slug))
		slug = base + "_" + QString::number(++next[base]);
	used.insert(slug);
	return slug;
}

QTextBlock FindHeading(QTextDocument* document, const QString& fragment, const QHash<int, QString>& headingIds)
{
	// MkDocs numbers repeated slugs with _1, _2, etc. Keep Unicode links
	// working as a fallback when the published ASCII slug differs.
	QTextBlock fallback;
	QSet<QString> used;
	for (const QString& id : headingIds)
		used.insert(id);
	int headingNumber = 0;
	QHash<QString, int> next;
	for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
		if (!block.blockFormat().headingLevel())
			continue;
		if (headingIds.contains(++headingNumber))
			continue;
		const QString slug = NextHeadingSlug(block, used, next);
		if (slug == fragment)
			return block;
		if (!fallback.isValid() && HeadingSlug(block.text(), false) == fragment)
			fallback = block;
	}
	return fallback;
}
}

void CDocumentationWindow::FillLanguages(QComboBox* combo, const QString& preference)
{
	const QSignalBlocker blocker(combo);
	combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	combo->setMinimumContentsLength(11);
	combo->clear();
	const QString uiLanguage = theConf->GetString("Options/UiLanguage");
	const QLocale locale = uiLanguage.isEmpty() ? QLocale::system() : QLocale(uiLanguage);
	const QString automaticCode = uiLanguage == "native" || locale.language() == QLocale::C
		? QStringLiteral("en") : locale.name().section('_', 0, 0);
	combo->addItem(tr("Automatic (%1)").arg(automaticCode), QString());
	combo->addItem(tr("English"), "en");
	for (const QString& code : theGUI->GetDocumentation()->BrowserLanguages()) {
		const QString name = QLocale(code).nativeLanguageName();
		combo->addItem(name.isEmpty() ? code : name + " (" + code + ")", code);
	}
	if (combo->findData(preference) < 0)
		combo->addItem(tr("%1 (unavailable)").arg(preference), preference);
	combo->setCurrentIndex(combo->findData(preference));
}

static QString SearchCacheDirectory()
{
	return theConf->GetConfigDir() + "/Documentation/SearchCache";
}

static QFileInfoList SearchCacheFiles()
{
	const QDir directory(SearchCacheDirectory());
	if (QFileInfo(directory.absolutePath()).isSymLink())
		return {};
	static const QRegularExpression name(QStringLiteral(R"(^docs-[a-z]{2,3}(?:-[A-Z]{2})?\.cache$)"));
	QFileInfoList files;
	for (const auto& file : directory.entryInfoList(QDir::Files | QDir::NoSymLinks)) {
		if (name.match(file.fileName()).hasMatch())
			files.append(file);
	}
	return files;
}

CDocumentationWindow::CDocumentationWindow()
	: QMainWindow(nullptr, Qt::Window)
{
	setWindowTitle(tr("Sandboxie-Plus Offline Documentation"));
	resize(850, 650);

	QToolBar* bar = addToolBar(tr("Navigation"));
	bar->setMovable(false);
	// Keep shortcut actions on the window. Only the toolbar presentation is hidden.
	auto shortcutButton = [this](QToolBar* toolbar, const QString& label, const QKeySequence& shortcut,
		const std::function<void()>& callback, const QIcon& icon = QIcon()) {
		auto* action = new QAction(icon, label, this);
		action->setShortcut(shortcut);
		connect(action, &QAction::triggered, this, callback);
		addAction(action);
		auto* button = new QToolButton(toolbar);
		button->setDefaultAction(action);
		if (icon.isNull())
			button->setToolButtonStyle(Qt::ToolButtonTextOnly);
		return toolbar->addWidget(button);
	};
	auto* back = shortcutButton(bar, tr("Back"), QKeySequence::Back, [this]() {
		Display(HasPreview() ? m_Current : m_Current - 1);
	}, style()->standardIcon(QStyle::SP_ArrowBack));
	auto* forward = shortcutButton(bar, tr("Forward"), QKeySequence::Forward, [this]() {
		Display(m_Current + 1);
	}, style()->standardIcon(QStyle::SP_ArrowForward));
	for (auto* item : { back, forward }) {
		auto* button = static_cast<QToolButton*>(bar->widgetForAction(item));
		const int direction = item == back ? -1 : 1;
		if (direction < 0)
			m_Back = button->defaultAction();
		else
			m_Forward = button->defaultAction();
		auto* menu = new QMenu(button);
		button->setMenu(menu);
		button->setPopupMode(QToolButton::MenuButtonPopup);
		connect(menu, &QMenu::aboutToShow, this, [this, menu, direction]() {
			PopulateHistory(menu, direction);
		});
	}
	auto* home = bar->addAction(style()->standardIcon(QStyle::SP_DirHomeIcon), tr("Home"), this, [this]() { Navigate(Location()); });
	home->setShortcut(QKeySequence("Alt+Home"));
	auto* messages = bar->addAction(tr("SBIE Messages"), this, [this]() {
		if (!ShowMessageIndex())
			statusBar()->showMessage(tr("The SBIE message index is not available offline."));
	});
	bar->addSeparator();
	m_Search = new QLineEdit(bar);
	m_Search->setPlaceholderText(tr("Search documentation (Ctrl+K)"));
	m_Search->setClearButtonEnabled(true);
	auto* history = m_Search->addAction(style()->standardIcon(QStyle::SP_ArrowDown), QLineEdit::TrailingPosition);
	history->setText(tr("Recent searches"));
	history->setToolTip(tr("Recent searches (Down Arrow)"));
	history->setEnabled(false);
	m_Search->setToolTip(tr("Search by page title, path, heading, setting, description or syntax. Once indexed, page content is also searched and all words must match.\n\n"
		"Whole word or phrase: \"Port\" or \"Block Port\"\n"
		"Include the quotation marks: \"\"Program Files\"\"\n"
		"Exclude a word or phrase: Internet -Firewall or Internet -\"Block Port\"\n"
		"Literal command-line switch: \"-autorun\"\n\n"
		"Enter a message code such as SBIE1321 to open its offline page."));
	auto* search = bar->addWidget(m_Search);
	auto* scope = m_ScopeButton = new QToolButton(bar);
	scope->setText(tr("All"));
	scope->setToolTip(tr("Search scope and index management"));
	scope->setPopupMode(QToolButton::InstantPopup);
	auto* scopeMenu = new QMenu(scope);
	scope->setMenu(scopeMenu);
	auto* scopeItem = bar->addWidget(scope);
	const auto addScope = [this, scope, scopeMenu](const QString& label, SearchScope value) {
		auto* action = scopeMenu->addAction(label);
		action->setData(int(value));
		action->setCheckable(true);
		connect(scopeMenu, &QMenu::aboutToShow, this, [this, action, value]() {
			action->setChecked(m_SearchScope == value);
		});
		connect(action, &QAction::triggered, this, [this, scope, label, value]() {
			m_SearchScope = value;
			scope->setText(label);
			if (m_Current >= 0 && !HasPreview() && !CurrentLocation().query.isEmpty()) {
				const QString draft = m_Search->text();
				CurrentLocation().scope = value;
				CurrentLocation().excerpts.clear();
				CurrentLocation().scroll = -1;
				Display(m_Current);
				m_Search->setText(draft);
			}
		});
	};
	addScope(tr("All"), AllResults);
	addScope(tr("Titles"), TitlesOnly);
	addScope(tr("Settings"), SettingsOnly);
	addScope(tr("Content"), ContentOnly);
	scopeMenu->addSeparator();
	auto* indexStatus = scopeMenu->addAction(QString());
	auto* cacheStatus = scopeMenu->addAction(QString());
	indexStatus->setEnabled(false);
	cacheStatus->setEnabled(false);
	auto* rebuild = scopeMenu->addAction(tr("Rebuild search index"));
	auto* clear = scopeMenu->addAction(tr("Clear disk cache..."));
	connect(scopeMenu, &QMenu::aboutToShow, this, [this, indexStatus, cacheStatus, rebuild, clear]() {
		const bool enabled = theConf->GetBool("Options/DocumentationIndex", false)
			&& m_Source->currentIndex() != CSandMan::MetadataOnly;
		indexStatus->setText(!enabled ? tr("Index disabled") : m_IndexJob ? tr("Indexing...")
			: m_SearchText.isEmpty() ? tr("Index unavailable") : tr("Indexed pages: %1").arg(m_SearchText.size()));
		const QFileInfoList files = SearchCacheFiles();
		qint64 bytes = 0;
		for (const auto& file : files)
			bytes += file.size();
		const QString size = QLocale().formattedDataSize(bytes);
		cacheStatus->setText((theConf->GetBool("Options/DocumentationCache", false)
			? tr("Disk cache: %1 files, %2") : tr("Disk cache off: %1 files, %2")).arg(files.size()).arg(size));
		rebuild->setEnabled(enabled && !m_IndexJob && theGUI->GetDocumentation()->IsOpen());
		clear->setEnabled(!m_IndexJob && !files.isEmpty());
	});
	connect(rebuild, &QAction::triggered, this, [this]() {
		if (!m_IndexJob) {
			UpdateSearchIndex(IndexChange::Rebuild);
			RefreshSearchResults();
		}
	});
	connect(clear, &QAction::triggered, this, [this]() {
		if (m_IndexJob)
			return;
		if (QMessageBox::question(this, tr("Clear search cache"),
			tr("Remove cached documentation indexes for all languages? The current in-memory index will remain available."),
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
			return;
		// A settings change can start indexing while the confirmation dialog is open.
		if (m_IndexJob)
			return;
		int failures = 0;
		for (const auto& file : SearchCacheFiles()) {
			if (!QFile::remove(file.absoluteFilePath()))
				++failures;
		}
		statusBar()->showMessage(failures ? tr("Could not remove %1 cache files.").arg(failures)
			: tr("Documentation disk cache cleared."), 5000);
	});
	auto runSearch = [this, history](const QString& query) {
		Location results;
		results.query = query.trimmed();
		if (!results.query.isEmpty()) {
			results.scope = m_SearchScope;
			m_RecentQueries.removeAll(results.query);
			m_RecentQueries.prepend(results.query);
			history->setEnabled(true);
			if (m_RecentQueries.size() > 15)
				m_RecentQueries.removeLast();
		}
		static const QRegularExpression code("^SBIE[0-9]{4,5}$", QRegularExpression::CaseInsensitiveOption);
		if (m_SearchScope == AllResults && code.match(results.query).hasMatch()) {
			const QString topic = results.query.toUpper();
			const QString path = theGUI->GetDocumentation()->ResolvePage(topic);
			if ((!path.isEmpty() && ShowPage(path, QString())) || ShowMessageIndex(topic))
				return;
			Navigate(results);
			statusBar()->showMessage(tr("%1 and the SBIE message index are not available offline.").arg(topic));
			return;
		}
		Navigate(results);
	};
	auto* recentQueries = new QMenu(m_Search);
	auto* showRecent = new QShortcut(QKeySequence(Qt::Key_Down), m_Search);
	showRecent->setContext(Qt::WidgetShortcut);
	connect(showRecent, &QShortcut::activated, history, &QAction::trigger);
	connect(history, &QAction::triggered, this, [this, recentQueries, runSearch, history]() {
		recentQueries->clear();
		recentQueries->setMinimumWidth(m_Search->width());
		for (const QString& query : m_RecentQueries) {
			const QString label = fontMetrics().elidedText(query, Qt::ElideRight, qMax(180, m_Search->width() - 40));
			recentQueries->addAction(QString(label).replace("&", "&&"), this, [runSearch, query]() { runSearch(query); });
		}
		recentQueries->addSeparator();
		recentQueries->addAction(tr("Clear recent searches"), this, [this, history]() {
			m_RecentQueries.clear();
			history->setEnabled(false);
		});
		recentQueries->popup(m_Search->mapToGlobal(QPoint(0, m_Search->height())));
	});
	connect(m_Search, &QLineEdit::returnPressed, this, [this, runSearch]() { runSearch(m_Search->text()); });
	connect(new QShortcut(QKeySequence("Ctrl+K"), this), &QShortcut::activated, this, [this, runSearch]() {
		if (m_Search->isVisible()) {
			m_Search->setFocus();
			m_Search->selectAll();
			return;
		}
		bool ok = false;
		const QString query = QInputDialog::getText(this, tr("Search documentation"), tr("Search:"),
			QLineEdit::Normal, m_Search->text(), &ok);
		if (ok)
			runSearch(query);
	});
	m_Source = new QComboBox(bar);
	m_Source->setToolTip(tr("Documentation source"));
	m_Source->addItems({ tr("Combined"), tr("Documentation only"), tr("Metadata only") });
	m_Source->setCurrentIndex(theGUI->GetDocumentationSource());
	auto* sourceChoice = bar->addWidget(m_Source);
	connect(m_Source, QOverload<int>::of(&QComboBox::activated), theGUI, &CSandMan::SetDocumentationSource);
	connect(theGUI, &CSandMan::DocumentationSourceChanged, this, [this](int source) {
		m_Source->setCurrentIndex(source);
		UpdateSearchIndex();
		InvalidateLocations(false);
		RefreshDocumentationView();
	});
	m_IdleCleanup = new QTimer(this);
	m_IdleCleanup->setSingleShot(true);
	m_IdleCleanup->setTimerType(Qt::PreciseTimer);
	connect(m_IdleCleanup, &QTimer::timeout, this, [this]() {
		if (isVisible() || isMinimized())
			return;

		// Keep the saved location, not the empty document's scroll position.
		m_RenderPending = m_Current >= 0;
		m_Preview = Location();
		UpdateTabTitle(m_ActiveTab);
		ResetRenderedPage();
		m_ArticleText.clear();
		m_Outline->clear();
		m_Browser->clear();
		static_cast<CDocumentationBrowser*>(m_Browser)->rendering = false;
		static_cast<CDocumentationText*>(m_Browser->document())->ResetMediaCache();
	});

	m_Tracking = new QTimer(this);
	m_Tracking->setInterval(100);
	connect(m_Tracking, &QTimer::timeout, this, &CDocumentationWindow::UpdatePreview);
	addToolBarBreak();
	auto* view = addToolBar(tr("View"));
	view->setMovable(false);
	m_Language = new QComboBox(view);
	m_Language->setMaximumWidth(m_Language->fontMetrics().horizontalAdvance(QLatin1Char('M')) * 16);
	m_Language->setToolTip(tr("Documentation language. Automatic follows the SandMan interface language."));
	FillLanguages(m_Language, theConf->GetString("Options/DocumentationLanguage"));
	connect(m_Language, QOverload<int>::of(&QComboBox::activated), this, [this]() {
		theGUI->SetDocumentationLanguage(m_Language->currentData().toString());
	});
	auto* fallback = new QLabel(tr("English fallback"), view);
	fallback->setToolTip(tr("This page has no usable translation in the requested language."));
	connect(theGUI, &CSandMan::DocumentationChanged, this, [this](bool reloaded) {
		m_MetadataLabels.reset();
		UpdateSearchIndex(reloaded ? IndexChange::Rebuild : IndexChange::Language);
		m_PageHeadings.clear();
		if (reloaded)
			static_cast<CDocumentationText*>(m_Browser->document())->ResetMediaCache();
		InvalidateLocations(true);
		if (isVisible())
			FillLanguages(m_Language, theConf->GetString("Options/DocumentationLanguage"));
		RefreshDocumentationView();
	});
	connect(theGUI, &CSandMan::DocumentationIndexChanged, this, [this]() {
		UpdateSearchIndex(IndexChange::Preferences);
		if (m_SearchText.isEmpty())
			RefreshSearchResults();
	});
	auto* contents = new QToolButton(view);
	contents->setText(tr("Contents"));
	contents->setToolTip(tr("Jump to a heading on the current page"));
	contents->setPopupMode(QToolButton::InstantPopup);
	auto* sections = new QMenu(contents);
	contents->setMenu(sections);
	auto* contentsItem = view->addWidget(contents);
	auto* outline = new QAction(tr("Show Document Outline"), this);
	outline->setCheckable(true);
	outline->setChecked(theConf->GetBool("DocumentationWindow/ShowOutline", false));
	outline->setShortcut(QKeySequence("Ctrl+Shift+O"));
	addAction(outline);
	auto* breadcrumbs = new QAction(tr("Show Breadcrumbs"), this);
	breadcrumbs->setCheckable(true);
	breadcrumbs->setChecked(theConf->GetBool("DocumentationWindow/ShowBreadcrumbs", true));
	connect(sections, &QMenu::aboutToShow, this, [this, sections, outline, breadcrumbs]() {
		sections->clear();
		sections->addAction(outline);
		sections->addAction(breadcrumbs);
		if (!m_Foldable.isEmpty()) {
			sections->addSeparator();
			auto* collapse = sections->addAction(tr("Collapse All Sections"));
			auto* expand = sections->addAction(tr("Expand All Sections"));
			collapse->setEnabled(CurrentLocation().collapsed != m_Foldable);
			expand->setEnabled(!CurrentLocation().collapsed.isEmpty());
			connect(collapse, &QAction::triggered, this, [this]() { SetSections(m_Foldable); });
			connect(expand, &QAction::triggered, this, [this]() { SetSections({}); });
		}
		sections->addSeparator();
		connect(sections->addAction(tr("Top of Page")), &QAction::triggered, this, &CDocumentationWindow::JumpToTop);
		sections->addSeparator();
		bool hasHeadings = false;
		// Use block positions so repeated or translated headings remain distinct.
		for (QTextBlock block = m_Browser->document()->begin(); block.isValid(); block = block.next()) {
			const int level = block.blockFormat().headingLevel();
			if (level <= 0)
				continue;
			QString title = block.text().simplified();
			if (title.isEmpty())
				continue;
			const QString indent((level - 1) * 3, QLatin1Char(' '));
			hasHeadings = true;
			auto* action = sections->addAction(indent + title.replace("&", "&&"));
			connect(action, &QAction::triggered, this, [this, block]() {
				JumpToHeading(block);
			});
		}
		if (!hasHeadings)
			sections->addAction(tr("No headings on this page"))->setEnabled(false);
	});
	auto* bookmarks = new QToolButton(view);
	bookmarks->setText(tr("Bookmarks"));
	bookmarks->setPopupMode(QToolButton::InstantPopup);
	auto* saved = new QMenu(bookmarks);
	bookmarks->setMenu(saved);
	auto* bookmarksItem = view->addWidget(bookmarks);
	bookmarks->setToolTip(tr("Bookmarks and recently visited pages. Ctrl+D toggles the current bookmark."));
	connect(new QShortcut(QKeySequence("Ctrl+D"), this), &QShortcut::activated, this, [this]() {
		if (m_Current >= 0)
			ToggleBookmark(BookmarkKey(CurrentLocation()));
	});
	auto* recent = new QMenu(tr("Recently Visited"), bookmarks);
	auto* remove = new QMenu(tr("Remove Bookmark"), bookmarks);
	connect(saved, &QMenu::aboutToShow, this, [this, saved, recent, remove]() {
		PopulateBookmarks(saved, recent, remove);
	});
	view->addSeparator();
	m_Follow = view->addAction(tr("Follow Documentation"));
	m_Follow->setCheckable(true);
	m_Follow->setToolTip(tr("Preview settings, wizard guides and documentation links offline after a short pause. Press F1 for help."));
	m_Follow->setChecked(theConf->GetBool("Options/DocumentationFollowSettings", false));
	connect(m_Follow, &QAction::toggled, this, [this](bool enabled) {
		theConf->SetValue("Options/DocumentationFollowSettings", enabled);
		m_FollowPaused = false;
		UpdateTracking();
	});
	bar->addSeparator();
	m_OpenOnline = bar->addAction(tr("Open Online"), this, &CDocumentationWindow::OpenOnline);
	m_CopyOnlineLink = new QAction(tr("Copy Online Markdown Link"), this);
	m_CopyOnlineLink->setShortcut(QKeySequence("Ctrl+Shift+C"));
	addAction(m_CopyOnlineLink);
	connect(m_CopyOnlineLink, &QAction::triggered, this, [this]() {
		if (m_Current < 0 || !CurrentLocation().query.isEmpty())
			return;
		const Location& page = CurrentLocation();
		CDocumentation* docs = theGUI->GetDocumentation();
		const QString path = page.setting.isEmpty() ? page.path : SettingPage(docs, page.setting);
		CopyMarkdownLink(CSandMan::OnlineDocumentationUrl(path, page.fragment, page.setting.section('=', 0, 0)),
			NavigationTitle(page, docs));
	});

	auto* browser = new CDocumentationBrowser(this);
	m_Browser = browser;
	connect(&browser->settled, &QTimer::timeout, this, &CDocumentationWindow::UpdateOutline);
	m_MissingImages = new QAction(style()->standardIcon(QStyle::SP_MessageBoxWarning), tr("Missing images"), this);
	m_MissingImages->setToolTip(tr("Some images are unavailable offline. Click to open this article online."));
	m_MissingImages->setVisible(false);
	connect(m_MissingImages, &QAction::triggered, this, &CDocumentationWindow::OpenOnline);
	m_Browser->setDocument(new CDocumentationText(browser, m_MissingImages));
	m_Browser->document()->setDocumentMargin(24);
	m_Browser->setOpenLinks(false);
	m_Browser->setOpenExternalLinks(false);
	m_Browser->setAcceptDrops(false);
	connect(m_Browser, &QTextBrowser::anchorClicked, this, [this](const QUrl& link) { Follow(link); });
	m_ExcerptTimer = new QTimer(this);
	m_ExcerptTimer->setSingleShot(true);
	connect(m_ExcerptTimer, &QTimer::timeout, this, &CDocumentationWindow::LoadVisibleExcerpt);
	connect(m_Browser->verticalScrollBar(), &QScrollBar::valueChanged, this, [this]() {
		if (!m_PendingExcerpts.isEmpty())
			m_ExcerptTimer->start(100);
	});
	auto* split = new QSplitter(Qt::Horizontal, this);
	m_Outline = new QTreeWidget(split);
	m_Outline->setHeaderLabel(tr("Document Outline"));
	m_Outline->setIndentation(14);
	m_Outline->setMinimumWidth(120);
	m_Outline->setUniformRowHeights(true);
	m_Outline->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_Outline->setTextElideMode(Qt::ElideRight);
	m_Outline->setExpandsOnDoubleClick(false);
	split->addWidget(m_Outline);
	auto* page = new QWidget(split);
	auto* pageLayout = new QVBoxLayout(page);
	pageLayout->setContentsMargins(0, 0, 0, 0);
	pageLayout->setSpacing(0);
	m_Breadcrumbs = new QToolBar(tr("Breadcrumbs"), page);
	m_Breadcrumbs->setToolButtonStyle(Qt::ToolButtonTextOnly);
	m_Breadcrumbs->setVisible(breadcrumbs->isChecked());
	pageLayout->addWidget(m_Breadcrumbs);
	pageLayout->addWidget(m_Browser, 1);
	split->addWidget(page);
	connect(breadcrumbs, &QAction::toggled, this, [this, browser](bool visible) {
		theConf->SetValue("DocumentationWindow/ShowBreadcrumbs", visible);
		browser->BeginReflow();
		m_Breadcrumbs->setVisible(visible);
		browser->EndReflow();
		BuildOutline();
	});
	split->setChildrenCollapsible(false);
	split->setStretchFactor(0, 0);
	split->setStretchFactor(1, 1);
	auto* central = new QWidget(this);
	auto* layout = new QVBoxLayout(central);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	auto* row = new QHBoxLayout();
	row->setSpacing(2);
	m_TabBar = new QTabBar(central);
	m_TabBar->setExpanding(false);
	m_TabBar->setElideMode(Qt::ElideRight);
	m_TabBar->setUsesScrollButtons(true);
	m_TabBar->setDocumentMode(true);
	m_TabBar->setMovable(true);
	m_TabBar->setTabsClosable(true);
	m_TabBar->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_TabBar, &QTabBar::customContextMenuRequested, this, &CDocumentationWindow::ShowTabMenu);
	connect(m_TabBar, &QTabBar::tabMoved, this, [this](int from, int to) {
		// The active slot is a placeholder for the live history, not a tab to reload.
		m_Tabs.move(from, to);
		if (m_ActiveTab == from)
			m_ActiveTab = to;
		else if (from < m_ActiveTab && m_ActiveTab <= to)
			--m_ActiveTab;
		else if (to <= m_ActiveTab && m_ActiveTab < from)
			++m_ActiveTab;
	});
	m_TabBar->addTab(tr("Home"));
	m_Tabs.append(DocumentTab());
	row->addWidget(m_TabBar, 1);
	auto* plus = new QToolButton(central);
	plus->setAutoRaise(true);
	plus->setText("+");
	plus->setToolTip(tr("New tab (Ctrl+T). You can also double-click empty space on the tab bar."));
	plus->setAccessibleName(tr("New tab"));
	row->addWidget(plus);
	layout->addLayout(row);
	layout->addWidget(split, 1);
	setCentralWidget(central);
	connect(m_TabBar, &QTabBar::currentChanged, this, &CDocumentationWindow::SwitchTab);
	connect(m_TabBar, &QTabBar::tabCloseRequested, this, &CDocumentationWindow::CloseTab);
	connect(plus, &QToolButton::clicked, this, [this]() { AddTab({ { Location() }, 0 }, true); });
	connect(m_TabBar, &QTabBar::tabBarDoubleClicked, this, [plus](int index) {
		if (index == -1)
			plus->click();
	});
	plus->setShortcut(QKeySequence("Ctrl+T"));
	for (int digit = 1; digit <= 9; ++digit) {
		connect(new QShortcut(QKeySequence(QString("Ctrl+%1").arg(digit)), this), &QShortcut::activated, this, [this, digit]() {
			const int index = digit == 9 ? m_TabBar->count() - 1 : digit - 1;
			if (index < m_TabBar->count())
				m_TabBar->setCurrentIndex(index);
		});
	}
	m_TabBar->setToolTip(tr("Ctrl+1 to Ctrl+8: select tab. Ctrl+9: last tab. Ctrl+W: close tab or return to Home on the last tab. Ctrl+Shift+T: reopen closed tab."));
	connect(new QShortcut(QKeySequence("Ctrl+W"), this), &QShortcut::activated, this, [this]() { CloseTab(m_ActiveTab); });
	connect(new QShortcut(QKeySequence("Ctrl+Shift+T"), this), &QShortcut::activated, this, [this]() {
		if (!m_ClosedTabs.isEmpty())
			AddTab(m_ClosedTabs.takeLast(), true);
	});
	for (int step : { -1, 1 }) {
		auto* shortcut = new QShortcut(QKeySequence(step > 0 ? "Ctrl+Tab" : "Ctrl+Shift+Tab"), this);
		connect(shortcut, &QShortcut::activated, this, [this, step]() {
			const int count = m_TabBar->count();
			m_TabBar->setCurrentIndex((m_ActiveTab + step + count) % count);
		});
	}
	auto restoreOutlineWidth = [this, split]() {
		const int saved = theConf->GetInt("DocumentationWindow/OutlineWidth", 230);
		const int desired = qBound(120, saved, qMax(120, width() - 200));
		split->setSizes({ desired, qMax(1, width() - desired) });
	};
	m_Outline->setVisible(outline->isChecked());
	connect(split, &QSplitter::splitterMoved, this, [this]() {
		if (m_Outline->isVisible())
			theConf->SetValue("DocumentationWindow/OutlineWidth", m_Outline->width());
	});
	connect(outline, &QAction::toggled, this, [this, browser, restoreOutlineWidth](bool visible) {
		theConf->SetValue("DocumentationWindow/ShowOutline", visible);
		browser->BeginReflow();
		m_Outline->setVisible(visible);
		if (visible)
			restoreOutlineWidth();
		browser->EndReflow();
		BuildOutline();
	});
	auto jump = [this](QTreeWidgetItem* item) {
		const int index = item->data(0, Qt::UserRole).toInt();
		if (index >= 0 && index < m_Headings.size() && m_Headings.at(index).second == item)
			JumpToHeading(m_Headings.at(index).first);
	};
	connect(m_Outline, &QTreeWidget::itemClicked, this, jump);
	connect(m_Outline, &QTreeWidget::itemActivated, this, jump);
	connect(m_Outline, &QTreeWidget::itemExpanded, this, &CDocumentationWindow::UpdateOutline);
	connect(m_Outline, &QTreeWidget::itemCollapsed, this, &CDocumentationWindow::UpdateOutline);
	connect(m_Browser->verticalScrollBar(), &QScrollBar::valueChanged, this, &CDocumentationWindow::UpdateOutline);
	connect(m_Browser->document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged,
		this, &CDocumentationWindow::UpdateOutline, Qt::QueuedConnection);

	m_ScrollMarker = new QLabel(m_Browser);
	m_ScrollMarker->setAttribute(Qt::WA_TransparentForMouseEvents);
	m_ScrollMarker->setAlignment(Qt::AlignCenter);
	m_ScrollMarker->setFixedSize(28, 28);
	m_ScrollMarker->setStyleSheet("background: palette(base); color: palette(text); border: 1px solid palette(text); border-radius: 14px;");
	m_ScrollMarker->hide();
	m_AutoScroll = new QTimer(this);
	m_Browser->viewport()->installEventFilter(this);
	m_AutoScroll->setInterval(16);
	connect(m_AutoScroll, &QTimer::timeout, this, [this]() {
		const QPoint distance = QCursor::pos() - m_ScrollOrigin;
		auto step = [](int pixels) {
			const int speed = qMin(48, (qMax(0, qAbs(pixels) - 10) + 11) / 12);
			return pixels < 0 ? -speed : speed;
		};
		QScrollBar* horizontal = m_Browser->horizontalScrollBar();
		QScrollBar* vertical = m_Browser->verticalScrollBar();
		const int dx = step(distance.x());
		horizontal->setValue(horizontal->value() + (m_Browser->isRightToLeft() ? -dx : dx));
		vertical->setValue(vertical->value() + step(distance.y()));
	});

	view->addSeparator();
	auto* zoomLabel = new QLabel(view);
	auto* zoomItem = view->addWidget(zoomLabel);
	const QFont baseFont = m_Browser->document()->defaultFont();
	m_BasePointSize = baseFont.pointSizeF();
	const int zoom = theConf->GetInt("DocumentationWindow/ZoomPercent", 100);
	if (m_BasePointSize > 0 && zoom != 100 && zoom > 0 && zoom <= 1000) {
		QFont font = baseFont;
		font.setPointSizeF(qMax(1.0, m_BasePointSize * zoom / 100.0));
		m_Browser->setFont(font);
		m_Browser->document()->setDefaultFont(font);
	}
	auto updateZoom = [this, zoomLabel, baseFont]() {
		const QFont font = m_Browser->document()->defaultFont();
		const int percent = baseFont.pointSizeF() > 0
			? qRound(100 * font.pointSizeF() / baseFont.pointSizeF())
			: qRound(100.0 * font.pixelSize() / qMax(1, baseFont.pixelSize()));
		zoomLabel->setText(tr("Zoom (%1%):").arg(percent));
	};
	updateZoom();
	// Also reflect zoom changes made with Ctrl+wheel.
	connect(m_Browser->document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, zoomLabel, updateZoom);
	auto* zoomOut = shortcutButton(view, tr("Out"), QKeySequence::ZoomOut, [browser, updateZoom]() {
		browser->BeginReflow();
		browser->zoomOut();
		browser->EndReflow();
		updateZoom();
	});
	auto* zoomIn = shortcutButton(view, tr("In"), QKeySequence::ZoomIn, [browser, updateZoom]() {
		browser->BeginReflow();
		browser->zoomIn();
		browser->EndReflow();
		updateZoom();
	});
	auto* zoomReset = shortcutButton(view, tr("Reset"), QKeySequence("Ctrl+0"), [browser, baseFont, updateZoom]() {
		browser->BeginReflow();
		browser->setFont(baseFont);
		browser->document()->setDefaultFont(baseFont);
		browser->EndReflow();
		updateZoom();
	});
	view->addAction(m_MissingImages);
	if (auto* button = qobject_cast<QToolButton*>(view->widgetForAction(m_MissingImages)))
		button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	auto* stretch = new QWidget(view);
	stretch->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	auto* languageStretch = view->addWidget(stretch);
	m_EnglishFallback = view->addWidget(fallback);
	m_EnglishFallback->setVisible(false);
	auto* languageItem = view->addWidget(m_Language);

	auto* findBar = m_FindBar = new QToolBar(tr("Find in page"), this);
	findBar->setMovable(false);
	addToolBar(Qt::BottomToolBarArea, findBar);
	m_Find = new QLineEdit(findBar);
	m_Find->setPlaceholderText(tr("Find in current page"));
	m_Find->setToolTip(tr("Enter or F3: next match. Shift+Enter or Shift+F3: previous match. Esc: close."));
	m_Find->setClearButtonEnabled(true);
	findBar->addWidget(m_Find);
	connect(m_Find, &QLineEdit::textChanged, this, [this]() {
		if (m_ResultFind && m_Current >= 0)
			CurrentLocation().matchQuery.clear();
		m_ResultFind = false;
		m_Browser->setExtraSelections({});
		FindInPage(false, true);
	});
	connect(m_Find, &QLineEdit::returnPressed, this, [this]() {
		FindInPage(QApplication::keyboardModifiers().testFlag(Qt::ShiftModifier));
	});
	findBar->addAction(tr("Previous"), this, [this]() { FindInPage(true); })->setShortcut(QKeySequence("Shift+F3"));
	findBar->addAction(tr("Next"), this, [this]() { FindInPage(false); })->setShortcut(QKeySequence("F3"));
	findBar->addAction(tr("Close"), this, [this, findBar]() {
		if (m_ResultFind) {
			QTextCursor cursor = m_Browser->textCursor();
			cursor.clearSelection();
			m_Browser->setTextCursor(cursor);
		}
		m_ResultFind = false;
		m_Browser->setExtraSelections({});
		if (m_Current >= 0)
			CurrentLocation().matchQuery.clear();
		findBar->hide();
		statusBar()->clearMessage();
		m_Browser->setFocus();
	})->setShortcut(QKeySequence(Qt::Key_Escape));
	findBar->hide();
	auto* find = shortcutButton(bar, tr("Find in Page"), QKeySequence::Find, [this, findBar]() {
		findBar->show();
		m_Find->setFocus();
		m_Find->selectAll();
	});
	auto* customize = new QMenu(this);
	auto* navigation = customize->addMenu(tr("Customize Navigation Toolbar"));
	auto* reading = customize->addMenu(tr("Customize View Toolbar"));
	const QString preference = "DocumentationWindow/HiddenToolbarItems";
	const QStringList hidden = theConf->GetStringList(preference);
	auto choice = [&hidden, preference](QMenu* menu, const QString& id, const QString& label, const QList<QAction*>& items) {
		auto* toggle = menu->addAction(label);
		toggle->setCheckable(true);
		toggle->setChecked(!hidden.contains(id));
		for (auto* item : items)
			item->setVisible(toggle->isChecked());
		connect(toggle, &QAction::toggled, menu, [items, preference, id](bool visible) {
			for (auto* item : items)
				item->setVisible(visible);
			QStringList disabled = theConf->GetStringList(preference);
			disabled.removeAll(id);
			if (!visible)
				disabled.append(id);
			theConf->SetValue(preference, disabled);
		});
	};
	choice(navigation, "Back", tr("Back"), { back });
	choice(navigation, "Forward", tr("Forward"), { forward });
	choice(navigation, "Home", home->text(), { home });
	choice(navigation, "Messages", messages->text(), { messages });
	choice(navigation, "Search", tr("Search"), { search, scopeItem });
	choice(navigation, "Source", tr("Documentation Source"), { sourceChoice });
	choice(navigation, "Online", m_OpenOnline->text(), { m_OpenOnline });
	choice(navigation, "Find", tr("Find in Page"), { find });
	choice(reading, "Contents", contents->text(), { contentsItem });
	choice(reading, "Language", tr("Documentation Language"), { languageStretch, languageItem });
	choice(reading, "Bookmarks", bookmarks->text(), { bookmarksItem });
	choice(reading, "Follow", m_Follow->text(), { m_Follow });
	choice(reading, "Zoom", tr("Zoom Controls"), { zoomItem, zoomOut, zoomIn, zoomReset });
	const auto visibilityChoices = reading->actions();
	reading->addSeparator();
	reading->addAction(outline);
	reading->addAction(breadcrumbs);
	reading->addAction(m_CopyOnlineLink);
	auto* comfortable = reading->addAction(tr("Comfortable Reading Width"));
	comfortable->setCheckable(true);
	comfortable->setToolTip(tr("Center the article and limit its width on wide windows."));
	comfortable->setChecked(theConf->GetBool("DocumentationWindow/ComfortableWidth", false));
	browser->SetComfortableWidth(comfortable->isChecked());
	connect(comfortable, &QAction::toggled, this, [browser](bool enabled) {
		theConf->SetValue("DocumentationWindow/ComfortableWidth", enabled);
		browser->SetComfortableWidth(enabled);
	});
	m_RememberPositions = reading->addAction(tr("Remember Reading Positions"));
	m_RememberPositions->setCheckable(true);
	m_RememberPositions->setToolTip(tr("Resume up to 50 recent pages. Turning this off clears saved page positions."));
	m_RememberPositions->setChecked(theConf->GetBool("DocumentationWindow/RememberPositions", false));
	if (m_RememberPositions->isChecked())
		m_Positions = QJsonDocument::fromJson(theConf->GetBlob("DocumentationWindow/PagePositions")).array();
	connect(m_RememberPositions, &QAction::toggled, this, [this](bool enabled) {
		theConf->SetValue("DocumentationWindow/RememberPositions", enabled);
		if (!enabled) {
			m_Positions = QJsonArray();
			theConf->SetBlob("DocumentationWindow/PagePositions", QByteArray());
		}
	});
	m_RestoreTabs = reading->addAction(tr("Restore Tabs on Startup"));
	m_RestoreTabs->setCheckable(true);
	m_RestoreTabs->setChecked(theConf->GetBool("DocumentationWindow/RestoreTabs", false));
	m_RestoreTabs->setToolTip(tr("Remember open documentation pages, searches and reading positions between sessions."));
	connect(m_RestoreTabs, &QAction::toggled, this, [](bool enabled) {
		theConf->SetValue("DocumentationWindow/RestoreTabs", enabled);
		if (!enabled)
			theConf->SetBlob("DocumentationWindow/TabSession", QByteArray());
	});
	m_LoadImages = reading->addAction(tr("Load Offline Images"));
	m_LoadImages->setCheckable(true);
	m_LoadImages->setChecked(theConf->GetBool("DocumentationWindow/LoadImages", true));
	m_LoadImages->setToolTip(tr("Display images included in the offline documentation pack."));
	connect(m_LoadImages, &QAction::toggled, this, [this](bool enabled) {
		theConf->SetValue("DocumentationWindow/LoadImages", enabled);
		if (m_Current >= 0) {
			if (!m_RenderPending)
				CurrentLocation().scroll = m_Browser->verticalScrollBar()->value();
			Render(CurrentLocation());
		}
	});
	m_ShowMissingImages = reading->addAction(tr("Show Missing Image Placeholders"));
	m_ShowMissingImages->setCheckable(true);
	m_ShowMissingImages->setChecked(theConf->GetBool("DocumentationWindow/ShowMissingImages", false));
	connect(m_ShowMissingImages, &QAction::toggled, this, [this](bool enabled) {
		theConf->SetValue("DocumentationWindow/ShowMissingImages", enabled);
		static_cast<CDocumentationText*>(m_Browser->document())->SetShowMissing(enabled);
	});
	customize->addSeparator();
	connect(customize->addAction(tr("Restore Defaults")), &QAction::triggered, this, [this, navigation, visibilityChoices, outline, breadcrumbs, comfortable]() {
		comfortable->setChecked(false);
		m_RememberPositions->setChecked(false);
		breadcrumbs->setChecked(true);
		m_RestoreTabs->setChecked(false);
		outline->setChecked(false);
		theConf->SetValue("DocumentationWindow/OutlineWidth", 230);
		for (auto* toggle : navigation->actions())
			toggle->setChecked(true);
		for (auto* toggle : visibilityChoices)
			toggle->setChecked(true);
		m_ShowMissingImages->setChecked(false);
		m_LoadImages->setChecked(true);
	});
	for (auto* toolbar : { bar, view }) {
		// Keep a right-click target even if every item has been hidden.
		toolbar->setMinimumHeight(toolbar->iconSize().height());
		auto updateSeparators = [toolbar]() {
			QAction* separator = nullptr;
			bool hasItem = false;
			for (auto* action : toolbar->actions()) {
				if (action->isSeparator()) {
					action->setVisible(false);
					if (hasItem)
						separator = action;
				} else if (action->isVisible()) {
					if (separator)
						separator->setVisible(true);
					separator = nullptr;
					hasItem = true;
				}
			}
		};
		updateSeparators();
		for (auto* toggle : (toolbar == bar ? navigation : reading)->actions())
			connect(toggle, &QAction::toggled, toolbar, updateSeparators);
		toolbar->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(toolbar, &QToolBar::customContextMenuRequested, customize, [toolbar, customize](const QPoint& pos) {
			customize->popup(toolbar->mapToGlobal(pos));
		});
	}
	restoreGeometry(theConf->GetBlob("DocumentationWindow/Window_Geometry"));
	if (outline->isChecked())
		restoreOutlineWidth();
}

QString CDocumentationWindow::BookmarkKey(const Location& entry)
{
	// Store the setting identity, not the page selected by the current source mode.
	QUrl key;
	if (!entry.setting.isEmpty()) {
		key.setScheme("setting");
		key.setPath(entry.setting);
		if (entry.context)
			key.setQuery(QString(QChar::fromLatin1(entry.context)));
	} else if (!entry.path.isEmpty()) {
		key.setScheme("page");
		key.setPath(entry.path);
	} else
		return QString();
	if (!entry.fragment.isEmpty())
		key.setFragment(entry.fragment);
	return key.toString(QUrl::FullyEncoded);
}

bool CDocumentationWindow::DecodeBookmark(const QString& key, Location& entry)
{
	const QUrl url(key);
	if (!url.isValid() || !url.authority().isEmpty() || url.path().isEmpty())
		return false;
	entry.fragment = url.fragment();
	if (url.scheme() == "setting") {
		entry.setting = url.path();
		if (url.query().size() == 1)
			entry.context = url.query().at(0).toLatin1();
	} else if (url.scheme() == "page")
		entry.path = url.path();
	else
		return false;
	return true;
}

QString CDocumentationWindow::NavigationTitle(const Location& entry, CDocumentation*& docs) const
{
	if (!entry.query.isEmpty())
		return tr("Search: %1").arg(entry.query);
	if (entry.setting.isEmpty() && entry.path.isEmpty())
		return tr("Home");

	QString title;
	if (entry.setting.isEmpty() || m_Source->currentIndex() != CSandMan::MetadataOnly) {
		if (!docs)
			docs = theGUI->GetDocumentation();
		const QString path = entry.setting.isEmpty() ? entry.path : SettingPage(docs, entry.setting);
		if (!path.isEmpty()) {
			title = m_PageHeadings.value(path);
			if (title.isEmpty())
				title = docs->PageEntry(path).value("title").toString().simplified();
			if (title.isEmpty())
				title = path;
		}
	}
	if (title.isEmpty())
		title = entry.setting;
	else if (!entry.setting.isEmpty() && !title.contains(entry.setting, Qt::CaseInsensitive))
		title += " (" + entry.setting + ")";
	if (entry.context)
		title += QString(" (%1)").arg(QChar::fromLatin1(entry.context));
	if (!entry.fragment.isEmpty())
		title += " #" + entry.fragment;
	return title;
}

void CDocumentationWindow::ToggleBookmark(const QString& key)
{
	if (key.isEmpty())
		return;
	QStringList entries = theConf->GetStringList("DocumentationWindow/Bookmarks");
	const bool removed = entries.removeAll(key) != 0;
	if (removed) {
		QJsonObject folders = QJsonDocument::fromJson(theConf->GetBlob("DocumentationWindow/BookmarkFolders")).object();
		folders.remove(key);
		theConf->SetBlob("DocumentationWindow/BookmarkFolders", QJsonDocument(folders).toJson(QJsonDocument::Compact));
	} else
		entries.prepend(key);
	theConf->SetValue("DocumentationWindow/Bookmarks", entries);
	statusBar()->showMessage(removed ? tr("Bookmark removed.") : tr("Bookmark added."), 2000);
}

void CDocumentationWindow::PopulateBookmarks(QMenu* menu, QMenu* recent, QMenu* remove)
{
	qDeleteAll(menu->findChildren<QMenu*>("BookmarkFolder", Qt::FindDirectChildrenOnly));
	menu->clear();
	recent->clear();
	remove->clear();
	const QString preference = "DocumentationWindow/Bookmarks";
	const QStringList saved = theConf->GetStringList(preference);
	const QString current = m_Current >= 0 ? BookmarkKey(CurrentLocation()) : QString();
	const bool bookmarked = saved.contains(current);
	auto* toggle = menu->addAction(bookmarked ? tr("Remove Current Bookmark") : tr("Bookmark This Page"));
	toggle->setEnabled(!current.isEmpty());
	connect(toggle, &QAction::triggered, this, [this, current]() { ToggleBookmark(current); });
	const QJsonObject folders = QJsonDocument::fromJson(theConf->GetBlob("DocumentationWindow/BookmarkFolders")).object();
	QStringList names;
	for (const QString& key : saved) {
		const QString folder = folders.value(key).toString();
		if (!folder.isEmpty() && !names.contains(folder))
			names.append(folder);
	}
	names.sort(Qt::CaseInsensitive);
	auto* organize = menu->addAction(bookmarked ? tr("Move Bookmark to Folder...") : tr("Bookmark in Folder..."));
	organize->setEnabled(!current.isEmpty());
	connect(organize, &QAction::triggered, this, [this, current, names, folders]() {
		QStringList choices = names;
		choices.prepend(QString());
		bool ok = false;
		const int selected = choices.indexOf(folders.value(current).toString());
		const QString name = QInputDialog::getItem(this, tr("Bookmark Folder"),
			tr("Select or type a folder name. Leave blank for the top level:"), choices, qMax(0, selected), true, &ok).trimmed();
		if (!ok)
			return;
		if (!theConf->GetStringList("DocumentationWindow/Bookmarks").contains(current))
			ToggleBookmark(current);
		QJsonObject updated = QJsonDocument::fromJson(theConf->GetBlob("DocumentationWindow/BookmarkFolders")).object();
		if (name.isEmpty())
			updated.remove(current);
		else
			updated.insert(current, name);
		theConf->SetBlob("DocumentationWindow/BookmarkFolders", QJsonDocument(updated).toJson(QJsonDocument::Compact));
	});

	CDocumentation* docs = nullptr;
	QHash<QString, QMenu*> groups;
	auto addEntries = [this, &docs, &groups, &folders, menu, remove](QMenu* target, const QStringList& entries) {
		for (const QString& key : entries) {
			Location entry;
			if (!DecodeBookmark(key, entry))
				continue;
			QString title = NavigationTitle(entry, docs);
			QMenu* group = target == menu ? groups.value(folders.value(key).toString(), menu) : target;
			auto* action = group->addAction(title.replace("&", "&&"));
			if (target == menu) {
				connect(remove->addAction(title), &QAction::triggered, this, [this, key]() { ToggleBookmark(key); });
			}
			connect(action, &QAction::triggered, this, [this, entry]() {
				if (!entry.path.isEmpty() && !theGUI->GetDocumentation()->HasPage(entry.path)) {
					statusBar()->showMessage(tr("This page is not available offline."), 5000);
					return;
				}
				Location page = entry;
				RestorePosition(page);
				Navigate(page);
			});
		}
	};

	menu->addMenu(recent);
	recent->setEnabled(!m_Recent.isEmpty());
	addEntries(recent, m_Recent);
	recent->addSeparator();
	connect(recent->addAction(tr("Clear Recent Pages")), &QAction::triggered, this, [this]() { m_Recent.clear(); });
	if (!saved.isEmpty())
		menu->addMenu(remove);
	menu->addSeparator();
	for (const QString& name : names) {
		auto* folder = menu->addMenu(QString(name).replace("&", "&&"));
		folder->setObjectName("BookmarkFolder");
		groups.insert(name, folder);
	}
	addEntries(menu, saved);
}

void CDocumentationWindow::PopulateHistory(QMenu* menu, int direction)
{
	menu->clear();
	// Back from a preview returns to the last explicit page, not the one before it.
	const int first = direction < 0 && HasPreview() ? m_Current : m_Current + direction;
	CDocumentation* docs = nullptr;
	for (int i = first; i >= 0 && i < m_History.size(); i += direction) {
		const Location& entry = m_History.at(i);
		QString title = NavigationTitle(entry, docs);
		auto* action = menu->addAction(title.simplified().replace("&", "&&"));
		connect(action, &QAction::triggered, this, [this, i]() { Display(i); });
	}
}

namespace {
struct SearchTerm
{
	QString text;
	QRegularExpression pattern;
	bool whole;

	SearchTerm(const QString& value, bool quoted = false) : text(value), whole(quoted)
	{
		if (!whole)
			return;
		// Only word edges need boundaries. Keep punctuation and path separators literal.
		static const QRegularExpression firstWord(QStringLiteral(R"(\A[\p{L}\p{M}\p{N}_])"));
		static const QRegularExpression lastWord(QStringLiteral(R"([\p{L}\p{M}\p{N}_]\z)"));
		QString escaped = QRegularExpression::escape(text);
		if (firstWord.match(text).hasMatch())
			escaped.prepend(QStringLiteral(R"((?<![\p{L}\p{M}\p{N}_]))"));
		if (lastWord.match(text).hasMatch())
			escaped.append(QStringLiteral(R"((?![\p{L}\p{M}\p{N}_]))"));
		pattern = QRegularExpression(escaped, QRegularExpression::CaseInsensitiveOption);
	}

	int find(const QString& field, int start = 0) const
	{
		return whole ? int(field.indexOf(pattern, start)) : int(field.indexOf(text, start, Qt::CaseInsensitive));
	}

	bool matches(const QStringList& fields) const
	{
		return std::any_of(fields.cbegin(), fields.cend(), [this](const QString& field) { return find(field) >= 0; });
	}
};

using SearchTerms = QVector<SearchTerm>;

struct SearchQuery
{
	SearchTerms required;
	SearchTerms excluded;
	bool structured = false;

	explicit SearchQuery(const QString& query)
	{
		// With doubled quotes, keep the inner pair as part of the search text.
		static const QRegularExpression token(QStringLiteral(R"re((-?)"("[^"]+"|[^"]+)"(?=\s|$)|\S+)re"));
		auto matches = token.globalMatch(query);
		QSet<QString> seen;
		while (matches.hasNext()) {
			const auto match = matches.next();
			const QString raw = match.captured();
			const QString key = raw.toCaseFolded();
			if (seen.contains(key))
				continue;
			seen.insert(key);
			const bool quoted = !match.captured(2).trimmed().isEmpty();
			const bool negative = raw.size() > 1 && raw.startsWith('-');
			const QString value = quoted ? match.captured(2) : negative ? raw.mid(1) : raw;
			(negative ? excluded : required).append(SearchTerm(value, quoted));
			structured |= quoted;
		}
		// With no positive search, command-line switches such as -autorun are literal.
		if (required.isEmpty() && !excluded.isEmpty()) {
			for (const auto& term : excluded)
				required.append(SearchTerm("-" + term.text, term.whole));
			excluded.clear();
		}
		structured |= !excluded.isEmpty();
	}

	bool rejects(const QString& field) const
	{
		for (const auto& term : excluded)
			if (term.find(field) >= 0)
				return true;
		return false;
	}
};

QRegularExpression ResultPattern(const QString& query)
{
	SearchTerms terms = SearchQuery(query).required;
	std::stable_sort(terms.begin(), terms.end(), [](const SearchTerm& a, const SearchTerm& b) { return a.text.size() > b.text.size(); });
	QStringList patterns;
	for (const auto& term : terms)
		patterns.append(term.whole ? term.pattern.pattern() : QRegularExpression::escape(term.text));
	return QRegularExpression(patterns.join('|'), QRegularExpression::CaseInsensitiveOption);
}
}

void CDocumentationWindow::FindInPage(bool backward, bool restart)
{
	static_cast<CDocumentationBrowser*>(m_Browser)->CancelAnchor();
	const QString query = m_Find->text();
	if (!query.isEmpty() && m_Current >= 0 && !CurrentLocation().collapsed.isEmpty())
		SetSections({});
	QTextCursor cursor = m_Browser->textCursor();
	cursor.clearSelection();
	if (query.isEmpty()) {
		statusBar()->clearMessage();
		m_Browser->setTextCursor(cursor);
		return;
	}

	QTextDocument::FindFlags flags;
	if (backward)
		flags |= QTextDocument::FindBackward;
	QTextDocument* document = m_Browser->document();
	const auto find = [&](const QTextCursor& from) {
		return m_ResultFind ? document->find(ResultPattern(query), from, flags) : document->find(query, from, flags);
	};
	QTextCursor match = find(restart ? QTextCursor(document) : m_Browser->textCursor());
	if (match.isNull() && !restart) {
		QTextCursor edge(document);
		if (backward)
			edge.movePosition(QTextCursor::End);
		match = find(edge);
	}
	if (match.isNull()) {
		m_Browser->setTextCursor(cursor);
		statusBar()->showMessage(tr("No matches on this page."), 2000);
		return;
	}
	statusBar()->clearMessage();
	m_Browser->setTextCursor(match);
}

CDocumentationWindow::~CDocumentationWindow()
{
	if (m_IndexJob) {
		m_IndexJob->requestInterruption();
		m_IndexJob->wait();
	}
	StopAutoScroll();
	if (isVisible())
		SaveReadingState();
	theConf->SetBlob("DocumentationWindow/Window_Geometry", saveGeometry());
}

void CDocumentationWindow::RememberPosition()
{
	if (!m_RememberPositions->isChecked() || m_Current < 0 || HasPreview() || m_RenderPending)
		return;
	const Location& page = m_History.at(m_Current);
	const QString key = BookmarkKey(page);
	if (key.isEmpty() || !page.fragment.isEmpty() || !page.matchQuery.isEmpty() || !page.collapsed.isEmpty())
		return;
	const QString language = CDocumentation::BrowserLanguage();
	const int source = m_Source->currentIndex();
	for (int i = m_Positions.size() - 1; i >= 0; --i) {
		const QJsonObject saved = m_Positions.at(i).toObject();
		if (saved.value("key").toString() == key && saved.value("language").toString() == language
			&& saved.value("source").toInt() == source)
			m_Positions.removeAt(i);
	}
	const int scroll = m_Browser->verticalScrollBar()->value();
	if (scroll > 0)
		m_Positions.prepend(QJsonObject{ { "key", key }, { "language", language }, { "source", source }, { "scroll", scroll } });
	while (m_Positions.size() > 50)
		m_Positions.removeLast();
}

void CDocumentationWindow::RestorePosition(Location& entry) const
{
	if (!m_RememberPositions->isChecked() || !entry.fragment.isEmpty() || !entry.matchQuery.isEmpty() || entry.scroll >= 0)
		return;
	const QString key = BookmarkKey(entry);
	const QString language = CDocumentation::BrowserLanguage();
	for (const auto& value : m_Positions) {
		const QJsonObject saved = value.toObject();
		if (saved.value("key").toString() == key && saved.value("language").toString() == language
			&& saved.value("source").toInt() == m_Source->currentIndex()) {
			entry.scroll = qMax(-1, saved.value("scroll").toInt(-1));
			break;
		}
	}
}

void CDocumentationWindow::SaveReadingState()
{
	if (m_BasePointSize > 0) {
		const int zoom = qRound(100 * m_Browser->document()->defaultFont().pointSizeF() / m_BasePointSize);
		theConf->SetValue("DocumentationWindow/ZoomPercent", zoom);
	}
	if (m_Current < 0)
		return;
	// Previews never replace the explicit page or its saved scroll offset.
	RememberPosition();
	if (m_RememberPositions->isChecked())
		theConf->SetBlob("DocumentationWindow/PagePositions", QJsonDocument(m_Positions).toJson(QJsonDocument::Compact));
	Location& entry = m_History[m_Current];
	if (!HasPreview() && !m_RenderPending)
		entry.scroll = m_Browser->verticalScrollBar()->value();
	const QString key = BookmarkKey(entry);
	QStringList state;
	if (!key.isEmpty())
		state << key << QString::number(entry.scroll) << QString::number(m_Source->currentIndex()) << CDocumentation::BrowserLanguage();
	theConf->SetValue("DocumentationWindow/ReadingState", state);
	if (!m_RestoreTabs->isChecked())
		return;

	QJsonArray tabs;
	for (int i = 0; i < m_Tabs.size(); ++i) {
		const DocumentTab& tab = m_Tabs.at(i);
		const Location& page = i == m_ActiveTab ? entry : tab.history.at(tab.current);
		QJsonObject saved;
		saved["key"] = BookmarkKey(page);
		saved["query"] = page.query;
		if (!page.query.isEmpty())
			saved["scope"] = int(page.scope);
		saved["scroll"] = page.scroll;
		QJsonArray folded;
		for (int section : page.collapsed)
			folded.append(section);
		saved["folded"] = folded;
		tabs.append(saved);
	}
	QJsonObject session;
	session["tabs"] = tabs;
	session["active"] = m_ActiveTab;
	session["source"] = m_Source->currentIndex();
	session["language"] = CDocumentation::BrowserLanguage();
	theConf->SetBlob("DocumentationWindow/TabSession", QJsonDocument(session).toJson(QJsonDocument::Compact));
}

bool CDocumentationWindow::RestoreTabs()
{
	if (m_Current >= 0 || !m_RestoreTabs->isChecked())
		return false;
	const QJsonObject session = QJsonDocument::fromJson(theConf->GetBlob("DocumentationWindow/TabSession")).object();
	const QJsonArray tabs = session.value("tabs").toArray();
	const int active = session.value("active").toInt();
	const bool sameLayout = session.value("source").toInt(-1) == m_Source->currentIndex()
		&& session.value("language").toString() == CDocumentation::BrowserLanguage();
	int selected = 0;
	QVector<Location> pages;
	for (int i = 0; i < tabs.size(); ++i) {
		const QJsonObject saved = tabs.at(i).toObject();
		if (!saved.value("key").isString())
			continue;
		Location page;
		const QString key = saved.value("key").toString();
		QString path;
		if (!key.isEmpty()) {
			if (!DecodeBookmark(key, page) || !CanRestore(page, path))
				continue;
		} else {
			page.query = saved.value("query").toString();
			const int scope = saved.value("scope").toInt();
			if (scope >= AllResults && scope <= ContentOnly)
				page.scope = SearchScope(scope);
		}
		if (sameLayout) {
			page.scroll = qMax(-1, saved.value("scroll").toInt(-1));
			for (const auto& section : saved.value("folded").toArray()) {
				if (section.toInt(-1) >= 0)
					page.collapsed.insert(section.toInt());
			}
		}
		if (i == active)
			selected = int(pages.size());
		pages.append(page);
	}
	if (pages.isEmpty())
		return false;

	// Populate inactive tabs without reading their Markdown or extracting media.
	const QSignalBlocker blocker(m_TabBar);
	m_Tabs[0] = DocumentTab{ { pages.first() }, 0 };
	for (int i = 1; i < pages.size(); ++i)
		AddTab({ { pages.at(i) }, 0 }, false);
	m_ActiveTab = selected;
	m_TabBar->setCurrentIndex(selected);
	m_History.swap(m_Tabs[selected].history);
	Display(0);
	UpdateTabTitle(0);
	return true;
}

bool CDocumentationWindow::RestoreReadingState()
{
	if (RestoreTabs())
		return true;
	const QStringList state = theConf->GetStringList("DocumentationWindow/ReadingState");
	Location entry;
	if ((state.size() != 3 && state.size() != 4) || !DecodeBookmark(state.first(), entry))
		return false;
	// Legacy entries identify the page but not the language of its saved offset.
	if (state.at(2) == QString::number(m_Source->currentIndex()) && state.value(3) == CDocumentation::BrowserLanguage())
		entry.scroll = qMax(-1, state.at(1).toInt());

	QString path;
	if (!CanRestore(entry, path))
		return false;
	QString text;
	if (!path.isEmpty()) {
		QString error;
		text = theGUI->GetDocumentation()->ReadBrowserPage(path, &error, &entry.resolvedLanguage);
		if (!error.isEmpty())
			return false;
	}
	Navigate(entry, path.isEmpty() ? nullptr : &text);
	return true;
}

bool CDocumentationWindow::CanRestore(const Location& entry, QString& path) const
{
	const bool metadataOnly = m_Source->currentIndex() == CSandMan::MetadataOnly;
	path = entry.path;
	if (!entry.setting.isEmpty()) {
		if (!metadataOnly)
			path = SettingPage(theGUI->GetDocumentation(), entry.setting);
		if (path.isEmpty()) {
			if (m_Source->currentIndex() == CSandMan::DocumentationOnly
				|| !CIniHighlighter::EnsureSettingsLoaded()
				|| CIniHighlighter::DocumentationKey(entry.setting.section('=', 0, 0), entry.setting.section('=', 1)).isEmpty())
				return false;
		}
	}
	return path.isEmpty() || theGUI->GetDocumentation()->HasPage(path);
}

void CDocumentationWindow::ShowDocumentation(bool home)
{
	if (home || m_Current < 0) {
		if (home || !RestoreReadingState())
			Navigate(Location());
	} else if (!isVisible()) {
		m_Preview = Location();
		UpdateTabTitle(m_ActiveTab);
		m_Back->setEnabled(m_Current > 0);
		// Start any pending indexing before rendering the restored search status.
		m_RenderPending = true;
	} else {
		if (!m_RenderPending)
			CurrentLocation().scroll = m_Browser->verticalScrollBar()->value();
		Render(CurrentLocation());
	}
	ShowWindow();
}

bool CDocumentationWindow::ShowMessageIndex(const QString& missingTopic)
{
	const QString path = theGUI->GetDocumentation()->ResolvePage("SBIEMessages");
	return !path.isEmpty() && ShowPage(path, QString(), missingTopic);
}

bool CDocumentationWindow::ShowPage(const QString& path, const QString& fragment, const QString& missingTopic)
{
	// Read before changing history so a failed lookup can fall back online.
	QString error;
	Location entry{ path, fragment, -1, QString(), QString(), 0, missingTopic };
	const QString text = theGUI->GetDocumentation()->ReadBrowserPage(path, &error, &entry.resolvedLanguage);
	if (!error.isEmpty())
		return false;
	RestorePosition(entry);
	Navigate(entry, &text);
	ShowWindow();
	return true;
}

QString CDocumentationWindow::SettingPage(CDocumentation* docs, const QString& name)
{
	if (!docs)
		return QString();
	QString path = docs->ForSetting(name.section('=', 0, 0)).value("referencePage").toString();
	if (!docs->HasPage(path) && name.startsWith("Template_"))
		path = docs->ForSetting("Template").value("referencePage").toString();
	return docs->HasPage(path) ? path : QString();
}

void CDocumentationWindow::ShowSetting(const QString& name, char context, bool activate, const QString& fragment)
{
	Location entry{ QString(), fragment, -1, QString(), name, context };
	RestorePosition(entry);
	Navigate(entry);
	ShowWindow(activate);
}

void CDocumentationWindow::ShowWindow(bool activate)
{
	// Keep the viewer independent of SandMan. Only a modal caller needs a
	// transient relationship for input, not ownership of the viewer.
	QWidget* modal = QApplication::activeModalWidget();
	if (modal != m_ModalCaller && modal != this && (!modal || !isAncestorOf(modal))) {
		if (m_ModalCaller)
			m_ModalCaller->removeEventFilter(this);
		m_ModalCaller = modal;
		if (modal)
			modal->installEventFilter(this);
		winId();
		windowHandle()->setTransientParent(modal ? modal->windowHandle() : nullptr);
	}
	if (!activate && isVisible() && !isMinimized())
		return;
	if (!activate)
		setAttribute(Qt::WA_ShowWithoutActivating, true);
	if (isMinimized())
		setWindowState(windowState() & ~Qt::WindowMinimized);
	if (!isVisible())
		CSandMan::SafeShow(this);
	if (activate) {
		raise();
		activateWindow();
	} else {
#ifdef _WIN32
		SetWindowPos((HWND)winId(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#endif
		setAttribute(Qt::WA_ShowWithoutActivating, false);
	}
}

void CDocumentationWindow::StartAutoScroll()
{
	const bool horizontal = m_Browser->horizontalScrollBar()->maximum() > 0;
	const bool vertical = m_Browser->verticalScrollBar()->maximum() > 0;
	if (!horizontal && !vertical)
		return;
	m_ScrollOrigin = QCursor::pos();
	m_ScrollMarker->setText(horizontal && vertical ? QStringLiteral("\u2194\u2195")
		: horizontal ? QStringLiteral("\u2194") : QStringLiteral("\u2195"));
	m_ScrollMarker->move(m_Browser->mapFromGlobal(m_ScrollOrigin) - m_ScrollMarker->rect().center());
	m_ScrollMarker->show();
	m_ScrollMarker->raise();
	// Catch cancellation even when the pointer leaves the article or Find has focus.
	qApp->installEventFilter(this);
	m_AutoScroll->start();
}

void CDocumentationWindow::StopAutoScroll()
{
	if (!m_AutoScroll || !m_AutoScroll->isActive())
		return;
	m_AutoScroll->stop();
	qApp->removeEventFilter(this);
	m_ScrollMarker->hide();
}

bool CDocumentationWindow::eventFilter(QObject* watched, QEvent* event)
{
	if (watched == m_Browser->viewport() && event->type() == QEvent::ContextMenu && m_Current >= 0) {
		auto* request = static_cast<QContextMenuEvent*>(event);
		const QPoint pos = request->reason() == QContextMenuEvent::Keyboard
			? m_Browser->cursorRect().center() : request->pos();
		const QUrl link(m_Browser->anchorAt(pos));
		if (link.isValid() && !link.isEmpty() && link.scheme() != "footnote") {
			ShowLinkMenu(pos, link);
			return true;
		}
		if (link.isEmpty() && !BookmarkKey(CurrentLocation()).isEmpty()) {
			PauseFollowing();
			QScopedPointer<QMenu> menu(m_Browser->createStandardContextMenu(pos));
			AddPageActions(menu.data(), CurrentLocation(), false);
			menu->exec(m_Browser->viewport()->mapToGlobal(pos));
			return true;
		}
	}
	if (watched == m_Browser->viewport() && event->type() == QEvent::Resize && !m_PendingExcerpts.isEmpty())
		m_ExcerptTimer->start(100);
	if (m_AutoScroll->isActive()) {
		if ((event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress)
			&& static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
			event->accept();
			if (event->type() == QEvent::KeyPress)
				StopAutoScroll();
			return true;
		}
		// Wait for widget delivery so the viewport can consume the cancellation click.
		if ((event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick)
			&& watched->isWidgetType()) {
			StopAutoScroll();
			if (watched == m_Browser->viewport()) {
				m_CancelButton = static_cast<QMouseEvent*>(event)->button();
				return true;
			}
		}
	}
	if (watched == m_Browser->viewport() && (event->type() == QEvent::MouseButtonPress
		|| event->type() == QEvent::MouseButtonDblClick || event->type() == QEvent::MouseButtonRelease)) {
		const auto button = static_cast<QMouseEvent*>(event)->button();
		if (event->type() == QEvent::MouseButtonRelease && button == m_CancelButton) {
			m_CancelButton = Qt::NoButton;
			return true;
		}
		if (event->type() != QEvent::MouseButtonRelease)
			m_CancelButton = Qt::NoButton;
		if (button == Qt::MiddleButton) {
			if (event->type() == QEvent::MouseButtonPress) {
				const QString href = m_Browser->anchorAt(static_cast<QMouseEvent*>(event)->pos());
				if (href.isEmpty())
					StartAutoScroll();
				else
					Follow(QUrl(href), true);
			}
			return true;
		}
		if (button == Qt::BackButton || button == Qt::ForwardButton) {
			if (event->type() != QEvent::MouseButtonRelease)
				(button == Qt::BackButton ? m_Back : m_Forward)->trigger();
			event->accept();
			return true;
		}
	}
	if (watched == m_ModalCaller && event->type() == QEvent::Hide) {
		if (windowHandle())
			windowHandle()->setTransientParent(nullptr);
		watched->removeEventFilter(this);
		m_ModalCaller.clear();
	}
	return QMainWindow::eventFilter(watched, event);
}

void CDocumentationWindow::ShowTabMenu(const QPoint& position)
{
	const int index = m_TabBar->tabAt(position);
	QMenu menu(this);
	menu.addAction(tr("New Tab"), this, [this]() { AddTab({ { Location() }, 0 }, true); });
	if (index >= 0) {
		const bool active = index == m_ActiveTab;
		const auto& history = active ? m_History : m_Tabs.at(index).history;
		const int current = active ? m_Current : m_Tabs.at(index).current;
		if (current >= 0 && current < history.size())
			AddPageActions(&menu, history.at(current), true);
		menu.addSeparator();
		menu.addAction(tr("Duplicate Tab"), this, [this, index]() {
			if (index == m_ActiveTab) {
				if (HasPreview())
					PromotePreview();
				DocumentTab copy{ m_History, m_Current };
				if (!m_RenderPending)
					copy.history[copy.current].scroll = m_Browser->verticalScrollBar()->value();
				AddTab(copy, true);
			} else {
				const DocumentTab copy = m_Tabs.at(index);
				AddTab(copy, true);
			}
		});
		menu.addSeparator();
		menu.addAction(tr("Close Tab"), this, [this, index]() { CloseTab(index); });
		menu.addAction(tr("Close Other Tabs"), this, [this, index]() {
			m_TabBar->setCurrentIndex(index);
			for (int i = int(m_Tabs.size()) - 1; i >= 0; --i) {
				if (i != index)
					CloseTab(i);
			}
		})->setEnabled(m_Tabs.size() > 1);
		menu.addAction(tr("Close Tabs to the Right"), this, [this, index]() {
			if (m_ActiveTab > index)
				m_TabBar->setCurrentIndex(index);
			while (m_Tabs.size() > index + 1)
				CloseTab(int(m_Tabs.size()) - 1);
		})->setEnabled(index + 1 < m_Tabs.size());
	}
	menu.addAction(tr("Reopen Closed Tab"), this, [this]() {
		if (!m_ClosedTabs.isEmpty())
			AddTab(m_ClosedTabs.takeLast(), true);
	})->setEnabled(!m_ClosedTabs.isEmpty());
	auto* closed = menu.addMenu(tr("Recently Closed Tabs"));
	closed->setEnabled(!m_ClosedTabs.isEmpty());
	CDocumentation* docs = nullptr;
	for (int i = m_ClosedTabs.size() - 1; i >= 0; --i) {
		const DocumentTab& tab = m_ClosedTabs.at(i);
		if (tab.current < 0 || tab.current >= tab.history.size())
			continue;
		const QString title = NavigationTitle(tab.history.at(tab.current), docs);
		closed->addAction(QString(title).replace("&", "&&"), this, [this, i]() {
			if (i < m_ClosedTabs.size())
				AddTab(m_ClosedTabs.takeAt(i), true);
		});
	}
	closed->addSeparator();
	closed->addAction(tr("Clear Closed Tabs"), this, [this]() { m_ClosedTabs.clear(); });
	menu.addSeparator();
	menu.addAction(m_RestoreTabs);
	menu.exec(m_TabBar->mapToGlobal(position));
}

void CDocumentationWindow::AddTab(const DocumentTab& tab, bool activate)
{
	const int index = m_Tabs.size();
	m_Tabs.append(tab);
	m_TabBar->addTab(QString());
	UpdateTabTitle(index);
	if (activate)
		m_TabBar->setCurrentIndex(index);
}

void CDocumentationWindow::SwitchTab(int index)
{
	if (index < 0 || index >= m_Tabs.size() || index == m_ActiveTab)
		return;
	// Inactive tabs hold navigation state only. Keep one renderer and one media cache.
	RememberPosition();
	if (m_Current >= 0 && !HasPreview() && !m_RenderPending)
		m_History[m_Current].scroll = m_Browser->verticalScrollBar()->value();
	if (HasPreview())
		PromotePreview();
	m_Tabs[m_ActiveTab] = DocumentTab{ m_History, m_Current };
	m_ActiveTab = index;
	const int current = m_Tabs[index].current;
	m_History.clear();
	m_History.swap(m_Tabs[index].history);
	m_Current = -1;
	Display(current);
}

void CDocumentationWindow::CloseTab(int index)
{
	if (index < 0 || index >= m_Tabs.size())
		return;
	if (m_Tabs.size() == 1) {
		// Keep a live tab and let the normal switch save the closing tab for Ctrl+Shift+T.
		if (m_Current < 0 || (!HasPreview() && m_History.size() == 1 && SameLocation(m_History.first(), Location())))
			return;
		AddTab({ { Location() }, 0 }, true);
	}
	if (index == m_ActiveTab)
		m_TabBar->setCurrentIndex(index > 0 ? index - 1 : 1);
	const QSignalBlocker blocker(m_TabBar);
	m_ClosedTabs.append(m_Tabs.takeAt(index));
	if (m_ClosedTabs.size() > 10)
		m_ClosedTabs.removeFirst();
	if (index < m_ActiveTab)
		--m_ActiveTab;
	m_TabBar->removeTab(index);
	m_TabBar->setCurrentIndex(m_ActiveTab);
}

void CDocumentationWindow::UpdateTabTitle(int index)
{
	const bool active = index == m_ActiveTab;
	const auto& history = active ? m_History : m_Tabs.at(index).history;
	const int current = active ? m_Current : m_Tabs.at(index).current;
	if (current < 0 || current >= history.size())
		return;
	CDocumentation* docs = nullptr;
	const bool preview = active && HasPreview();
	QString title = NavigationTitle(preview ? m_Preview : history.at(current), docs).simplified();
	m_TabBar->setTabToolTip(index, title);
#ifndef QT_NO_ACCESSIBILITY
	m_TabBar->setAccessibleTabName(index, title);
#endif
	// QTabBar has no per-tab font. Reserve the side opposite the native close button.
	if (active && m_PreviewLabel) {
		for (auto side : { QTabBar::LeftSide, QTabBar::RightSide }) {
			if (m_TabBar->tabButton(index, side) == m_PreviewLabel.data())
				m_TabBar->setTabButton(index, side, nullptr);
		}
	}
	if (preview) {
		if (!m_PreviewLabel) {
			m_PreviewLabel = new QLabel(m_TabBar);
			m_PreviewLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
			m_PreviewLabel->setTextFormat(Qt::PlainText);
		}
		QFont font = m_TabBar->font();
		font.setItalic(true);
		m_PreviewLabel->setFont(font);
		m_PreviewLabel->setText(m_PreviewLabel->fontMetrics().elidedText(title, Qt::ElideRight, 210));
		m_PreviewLabel->adjustSize();
		m_TabBar->setTabText(index, QString());
		const auto side = m_TabBar->tabButton(index, QTabBar::LeftSide) ? QTabBar::RightSide : QTabBar::LeftSide;
		m_TabBar->setTabButton(index, side, m_PreviewLabel.data());
		return;
	}
	title = m_TabBar->fontMetrics().elidedText(title, Qt::ElideRight, 210);
	m_TabBar->setTabText(index, title.replace("&", "&&"));
}

QString CDocumentationWindow::CurrentSectionId() const
{
	// Use article headings even when both the outline and breadcrumbs are hidden.
	const QScrollBar* scroll = m_Browser->verticalScrollBar();
	const QTextBlock target = static_cast<CDocumentationBrowser*>(m_Browser)->VisibleTargetAtEnd();
	if (target.isValid() && (target == m_MetadataBlock
		|| (target.blockFormat().headingLevel() && !m_Sections.contains(target))))
		return QString();
	const bool bottom = scroll->maximum() > 0 && scroll->value() == scroll->maximum();
	int current = -1;
	for (int i = 0; i < m_Sections.size(); ++i) {
		if (!m_SectionIds.contains(i))
			continue;
		const QTextBlock& block = m_Sections.at(i);
		if (!block.isVisible())
			continue;
		if (target.isValid() ? block.position() > target.position()
			: !bottom && current >= 0 && m_Browser->cursorRect(QTextCursor(block)).top() > 12)
			break;
		current = i;
	}
	return m_SectionIds.value(current);
}

void CDocumentationWindow::AddPageActions(QMenu* menu, const Location& page, bool tab)
{
	const QString key = BookmarkKey(page);
	if (key.isEmpty())
		return;
	CDocumentation* docs = theGUI->GetDocumentation();
	const QString path = page.setting.isEmpty() ? page.path : SettingPage(docs, page.setting);
	const QString setting = page.setting.section('=', 0, 0);
	const QString fragment = page.fragment;
	const QUrl online = CSandMan::OnlineDocumentationUrl(path, fragment, setting);
	const QString title = NavigationTitle(page, docs);
	menu->addSeparator();
	menu->addAction(tab ? tr("Open Online") : tr("Open Current Page Online"), this, [path, fragment, setting]() {
		theGUI->OpenOnlineDocumentation(path, fragment, setting);
	})->setEnabled(!online.isEmpty());
	menu->addAction(tr("Copy Online URL"), this, [online]() {
		QApplication::clipboard()->setText(online.toString(QUrl::FullyEncoded));
	})->setEnabled(!online.isEmpty());
	menu->addAction(tr("Copy Markdown Link"), this, [this, online, title]() { CopyMarkdownLink(online, title); })->setEnabled(!online.isEmpty());
	if (!tab) {
		const QString section = path.isEmpty() ? QString() : CurrentSectionId();
		menu->addAction(tr("Copy Link to Current Section"), this, [path, section]() {
			const QUrl url = CSandMan::OnlineDocumentationUrl(path, section);
			QApplication::clipboard()->setText(url.toString(QUrl::FullyEncoded));
		})->setEnabled(!online.isEmpty() && !section.isEmpty());
	}
	const bool saved = theConf->GetStringList("DocumentationWindow/Bookmarks").contains(key);
	const QString label = saved ? tr("Remove Bookmark") : (tab ? tr("Bookmark Tab") : tr("Bookmark This Page"));
	menu->addAction(label, this, [this, key]() { ToggleBookmark(key); });
}

void CDocumentationWindow::CopyMarkdownLink(const QUrl& url, QString title)
{
	title = title.simplified().replace("\\", "\\\\").replace("[", "\\[").replace("]", "\\]");
	const QString target = url.toString(QUrl::FullyEncoded).replace("(", "%28").replace(")", "%29");
	QApplication::clipboard()->setText("[" + title + "](" + target + ")");
	statusBar()->showMessage(tr("Markdown link copied."), 2000);
}

bool CDocumentationWindow::ResolveLink(const QUrl& link, Location& destination)
{
	const Location& current = CurrentLocation();
	if (link.scheme() == "setting" && link.authority().isEmpty() && !link.hasQuery()) {
		SettingInfo info;
		if (!CIniHighlighter::GetSettingInfo(link.path(), &info))
			return false;
		destination.setting = info.name.isEmpty() ? link.path() : info.name;
		destination.matchQuery = current.query;
		return true;
	}
	if (!link.isRelative() || !link.authority().isEmpty() || link.hasQuery())
		return false;
	QUrl base;
	base.setScheme("sbiedocs");
	base.setPath("/" + current.path);
	const QUrl target = base.resolved(link);
	const QString path = target.path().mid(1);
	if (!theGUI->GetDocumentation()->HasPage(path))
		return false;
	if (path == current.path)
		destination = current;
	destination.path = path;
	destination.matchQuery = current.query;
	destination.fragment = target.fragment();
	destination.collapsed.clear();
	destination.scroll = -1;
	return true;
}

void CDocumentationWindow::ShowLinkMenu(const QPoint& pos, const QUrl& link)
{
	PauseFollowing();
	QScopedPointer<QMenu> menu(m_Browser->createStandardContextMenu(pos));
	Location destination;
	const bool local = ResolveLink(link, destination);
	if (!local && link.scheme() != "https" && link.scheme() != "http") {
		menu->exec(m_Browser->viewport()->mapToGlobal(pos));
		return;
	}
	QUrl online = link;
	QString onlinePath;
	QString title;
	if (local) {
		CDocumentation* docs = theGUI->GetDocumentation();
		title = NavigationTitle(destination, docs);
		onlinePath = destination.setting.isEmpty() ? destination.path : SettingPage(docs, destination.setting);
		online = CSandMan::OnlineDocumentationUrl(onlinePath, destination.fragment, destination.setting.section('=', 0, 0));
	} else {
		const QTextBlock block = m_Browser->cursorForPosition(pos).block();
		for (auto it = block.begin(); !it.atEnd(); ++it) {
			const QTextFragment span = it.fragment();
			if (QUrl(span.charFormat().anchorHref()) == link)
				title += span.text();
			else if (!title.isEmpty())
				break;
		}
		if (title.isEmpty())
			title = link.toDisplayString();
	}
	menu->addSeparator();
	if (local) {
		menu->addAction(tr("Open in New Tab"), this, [this, link]() { Follow(link, true); });
		menu->addAction(tr("Open Online"), this, [onlinePath, destination]() {
			theGUI->OpenOnlineDocumentation(onlinePath, destination.fragment, destination.setting.section('=', 0, 0));
		})->setEnabled(!online.isEmpty());
	} else
		menu->addAction(tr("Open in Browser"), this, [this, link]() { Follow(link); });
	menu->addAction(tr("Copy Online URL"), this, [online]() {
		QApplication::clipboard()->setText(online.toString(QUrl::FullyEncoded));
	})->setEnabled(!online.isEmpty());
	menu->addAction(tr("Copy Online Markdown Link"), this, [this, online, title]() { CopyMarkdownLink(online, title); })->setEnabled(!online.isEmpty());
	menu->exec(m_Browser->viewport()->mapToGlobal(pos));
}

void CDocumentationWindow::Follow(const QUrl& link, bool newTab)
{
	if (!link.isValid() || link.isEmpty())
		return;

	if (link.scheme() == "footnote") {
		if (!CurrentLocation().collapsed.isEmpty())
			SetSections({});
		static_cast<CDocumentationBrowser*>(m_Browser)->CancelAnchor();
		PromotePreview();
		m_Browser->scrollToAnchor(link.path());
		return;
	}
	if (link.scheme() == "https" || link.scheme() == "http") {
		QDesktopServices::openUrl(link);
		return;
	}

	Location destination;
	if (!ResolveLink(link, destination)) {
		if (link.isRelative() && link.authority().isEmpty() && !link.hasQuery())
			statusBar()->showMessage(tr("This page is not available offline."), 5000);
		return;
	}
	RestorePosition(destination);
	if (newTab) {
		AddTab({ { destination }, 0 }, false);
		return;
	}
	PromotePreview();
	Navigate(destination);
	if (link.scheme() == "setting")
		ShowWindow();
}

bool CDocumentationWindow::SameLocation(const Location& current, const Location& target)
{
	return (!target.setting.isEmpty() || current.path == target.path)
		&& current.query == target.query && current.scope == target.scope && current.setting == target.setting
		&& current.context == target.context && current.missingTopic == target.missingTopic
		&& current.fragment == target.fragment;
}

void CDocumentationWindow::Navigate(const Location& location, const QString* text)
{
	// An explicit first request (for example F1) must not discard the saved session.
	if (m_Current < 0 && RestoreTabs() && !SameLocation(CurrentLocation(), location)) {
		AddTab({ { location }, 0 }, true);
		return;
	}
	if (HasPreview() && SameLocation(m_Preview, location)) {
		PromotePreview();
		return;
	}
	if (m_Current >= 0 && SameLocation(m_History.at(m_Current), location)) {
		m_History[m_Current].collapsed = location.collapsed;
		m_History[m_Current].matchQuery = location.matchQuery;
		m_History[m_Current].resolvedLanguage = location.resolvedLanguage;
		m_History[m_Current].scroll = -1;
		Display(m_Current, text);
		return;
	}
	AppendHistory(location);
	Display(m_Current + 1, text);
}

void CDocumentationWindow::AppendHistory(const Location& location)
{
	m_History.resize(m_Current + 1);
	if (m_History.size() == 100) {
		m_History.removeFirst();
		--m_Current;
	}
	m_History.append(location);
}

void CDocumentationWindow::PromotePreview()
{
	PauseFollowing();
	if (!HasPreview())
		return;
	// Commit the visible source without re-rendering or invalidating a Contents block.
	m_Preview.scroll = m_Browser->verticalScrollBar()->value();
	if (SameLocation(m_History.at(m_Current), m_Preview))
		m_History[m_Current] = m_Preview;
	else {
		AppendHistory(m_Preview);
		++m_Current;
	}
	m_Preview = Location();
	RememberCurrent();
}

void CDocumentationWindow::Display(int index, const QString* loadedText)
{
	if (index < 0 || index >= m_History.size())
		return;
	if (index != m_Current)
		RememberPosition();
	if (!HasPreview() && !m_RenderPending && m_Current >= 0 && (index != m_Current || m_History[m_Current].scroll >= 0))
		m_History[m_Current].scroll = m_Browser->verticalScrollBar()->value();
	m_Preview = Location();
	m_Current = index;
	PauseFollowing();
	Render(m_History[index], loadedText);
	RememberCurrent();
}

void CDocumentationWindow::RememberCurrent()
{
	UpdateTabTitle(m_ActiveTab);
	m_Back->setEnabled(m_Current > 0);
	m_Forward->setEnabled(m_Current + 1 < m_History.size());
	const QString key = BookmarkKey(m_History.at(m_Current));
	if (!key.isEmpty()) {
		m_Recent.removeAll(key);
		m_Recent.prepend(key);
		if (m_Recent.size() > 15)
			m_Recent.removeLast();
	}
}

void CDocumentationWindow::SetSections(const QSet<int>& collapsed, int heading)
{
	PromotePreview();
	Location& page = CurrentLocation();
	page.collapsed = collapsed;
	QScrollBar* scroll = m_Browser->verticalScrollBar();
	page.scroll = scroll->value();
	const int offset = heading < 0 ? 0 : m_Browser->cursorRect(QTextCursor(m_Sections.at(heading))).top();
	Render(page, &m_ArticleText);
	if (heading >= 0 && heading < m_Sections.size() && m_Sections.at(heading).isValid())
		scroll->setValue(scroll->value() + m_Browser->cursorRect(QTextCursor(m_Sections.at(heading))).top() - offset);
}

void CDocumentationWindow::PrepareSections(const QSet<int>& collapsed, const QHash<int, QString>& headingIds)
{
	auto* document = static_cast<CDocumentationText*>(m_Browser->document());
	for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
		if (block.blockFormat().headingLevel() && !QTextCursor(block).currentTable())
			m_Sections.append(block);
	}
	// Use the full article's heading order, including repeated titles and hidden descendants.
	QSet<QString> used;
	for (const QString& id : headingIds)
		used.insert(id);
	QHash<QString, int> next;
	QVector<int> ends;
	for (int i = 0; i < m_Sections.size(); ++i) {
		const QTextBlock block = m_Sections.at(i);
		m_SectionIds.insert(i, headingIds.contains(i + 1) ? headingIds.value(i + 1) : NextHeadingSlug(block, used, next));
		const int level = block.blockFormat().headingLevel();
		int end = i + 1;
		while (end < m_Sections.size() && m_Sections.at(end).blockFormat().headingLevel() > level)
			++end;
		ends.append(end);
		if (i == 0 && level == 1 && m_Sections.size() > 1)
			continue;
		if (block.next().isValid() && (end == m_Sections.size() || block.next() != m_Sections.at(end)))
			m_Foldable.insert(i);
	}
	for (int i = 0; i < m_Sections.size(); ++i) {
		if (!m_Foldable.contains(i))
			continue;
		const QTextBlock block = m_Sections.at(i);
		const bool folded = collapsed.contains(i);
		auto* button = new QToolButton(m_Browser->viewport());
		button->setAutoRaise(true);
		button->setFixedSize(20, 20);
		button->setArrowType(folded ? Qt::RightArrow : Qt::DownArrow);
		button->setToolTip(folded ? tr("Expand section") : tr("Collapse section"));
		button->setAccessibleName(button->toolTip() + ": " + block.text());
		connect(button, &QToolButton::clicked, this, [this, i]() {
			QSet<int> sections = CurrentLocation().collapsed;
			if (!sections.remove(i))
				sections.insert(i);
			SetSections(sections, i);
		});
		document->folds.append(qMakePair(block, button));
		QTextCursor cursor(block);
		QTextBlockFormat indent;
		indent.setLeftMargin(22);
		cursor.mergeBlockFormat(indent);
		if (!folded)
			continue;
		// Remove whole frames before image registration, not just text inside table cells.
		const int end = ends.at(i);
		for (int child = i + 1; child < end; ++child)
			m_SectionIds.remove(child);
		cursor.movePosition(QTextCursor::EndOfBlock);
		const int stop = end < m_Sections.size() ? m_Sections.at(end).position() - 1 : document->characterCount() - 1;
		cursor.setPosition(stop, QTextCursor::KeepAnchor);
		cursor.removeSelectedText();
		i = end - 1;
	}
}

void CDocumentationWindow::JumpToTop()
{
	auto* browser = static_cast<CDocumentationBrowser*>(m_Browser);
	browser->CancelAnchor();
	PromotePreview();
	if (m_Current >= 0)
		CurrentLocation().targetHeading.clear();
	browser->MarkTarget(QTextBlock());
	browser->moveCursor(QTextCursor::Start);
	browser->verticalScrollBar()->setValue(0);
	UpdateOutline();
}

void CDocumentationWindow::JumpToHeading(const QTextBlock& block)
{
	if (!block.isValid())
		return;
	static_cast<CDocumentationBrowser*>(m_Browser)->CancelAnchor();
	PromotePreview();
	CurrentLocation().targetHeading = m_SectionIds.value(m_Sections.indexOf(block));
	static_cast<CDocumentationBrowser*>(m_Browser)->MarkTarget(block);
	m_Browser->setTextCursor(QTextCursor(block));
	QScrollBar* scroll = m_Browser->verticalScrollBar();
	scroll->setValue(scroll->value() + m_Browser->cursorRect().top() - 8);
	// Two headings can share a scroll position, so valueChanged may not fire.
	UpdateOutline();
}

void CDocumentationWindow::BuildOutline()
{
	m_BreadcrumbIndex = -2;
	m_Headings.clear();
	m_Outline->clear();
	if (m_Outline->isHidden() && m_Breadcrumbs->isHidden())
		return;

	QVector<QTreeWidgetItem*> parents;
	for (QTextBlock block = m_Browser->document()->begin(); block.isValid(); block = block.next()) {
		const bool metadata = block == m_MetadataBlock;
		const int level = metadata ? (parents.isEmpty() ? 1 : 2) : block.blockFormat().headingLevel();
		if (!level)
			continue;
		const QString title = metadata ? tr("Setting metadata")
			: block.text().remove(QChar(QChar::ObjectReplacementCharacter)).simplified();
		if (title.isEmpty())
			continue;
		while (!parents.isEmpty() && parents.last()->data(0, Qt::UserRole + 1).toInt() >= level)
			parents.removeLast();
		auto* item = new QTreeWidgetItem(parents.isEmpty() ? m_Outline->invisibleRootItem() : parents.last());
		item->setText(0, title);
		item->setToolTip(0, title);
		item->setData(0, Qt::UserRole, int(m_Headings.size()));
		item->setData(0, Qt::UserRole + 1, level);
		parents.append(item);
		m_Headings.append(qMakePair(block, item));
	}
	if (m_Headings.isEmpty()) {
		auto* empty = new QTreeWidgetItem(m_Outline);
		empty->setText(0, tr("No headings on this page"));
		empty->setDisabled(true);
	}
	{
		const QSignalBlocker blocker(m_Outline);
		m_Outline->expandAll();
	}
	UpdateOutline();
}

void CDocumentationWindow::UpdateBreadcrumbs(int index)
{
	if (m_Breadcrumbs->isHidden() || m_Current < 0 || index == m_BreadcrumbIndex)
		return;
	m_BreadcrumbIndex = index;
	for (QAction* action : m_Breadcrumbs->actions()) {
		m_Breadcrumbs->removeAction(action);
		action->deleteLater();
	}
	auto add = [this](const QString& title) {
		if (!m_Breadcrumbs->actions().isEmpty())
			m_Breadcrumbs->addSeparator();
		QString label = m_Breadcrumbs->fontMetrics().elidedText(title, Qt::ElideRight, 220);
		auto* action = m_Breadcrumbs->addAction(label.replace("&", "&&"));
		action->setToolTip(title);
		return action;
	};
	connect(add(tr("Home")), &QAction::triggered, this, [this]() { Navigate(Location()); });
	Location page = CurrentLocation();
	page.fragment.clear();
	const bool home = page.path.isEmpty() && page.setting.isEmpty() && page.query.isEmpty();
	CDocumentation* docs = nullptr;
	const QString title = NavigationTitle(page, docs);
	if (!home)
		connect(add(title), &QAction::triggered, this, &CDocumentationWindow::JumpToTop);
	QList<QTreeWidgetItem*> path;
	for (auto* item = index < 0 ? nullptr : m_Headings.at(index).second; item; item = item->parent())
		path.prepend(item);
	for (auto* item : path) {
		const int target = item->data(0, Qt::UserRole).toInt();
		if (item == path.first() && (item->text(0) == title || (target == 0 && item->data(0, Qt::UserRole + 1).toInt() == 1
			&& m_Headings.at(target).first != m_MetadataBlock)))
			continue;
		const QTextBlock block = m_Headings.at(target).first;
		connect(add(item->text(0)), &QAction::triggered, this, [this, block]() { JumpToHeading(block); });
	}
}

void CDocumentationWindow::UpdateOutline()
{
	auto* browser = static_cast<CDocumentationBrowser*>(m_Browser);
	if ((m_Outline->isHidden() && m_Breadcrumbs->isHidden()) || browser->Reflowing())
		return;
	if (m_Headings.isEmpty()) {
		UpdateBreadcrumbs(-1);
		return;
	}
	QScrollBar* scroll = m_Browser->verticalScrollBar();
	int index = 0;
	// At the scroll limit the requested heading may be anywhere in the viewport.
	const QTextBlock target = browser->VisibleTargetAtEnd();
	const bool atEnd = scroll->value() == scroll->maximum();
	const bool useTarget = target.isValid();
	if (atEnd && scroll->maximum() > 0 && !useTarget)
		index = int(m_Headings.size()) - 1;
	else {
		// A legacy anchor may point inside a section rather than at its heading.
		int end = int(m_Headings.size());
		while (index + 1 < end) {
			const int mid = (index + end) / 2;
			const QTextBlock& heading = m_Headings.at(mid).first;
			if (useTarget ? heading.position() <= target.position() : browser->cursorRect(QTextCursor(heading)).top() <= 12)
				index = mid;
			else
				end = mid;
		}
	}
	UpdateBreadcrumbs(index);
	if (!m_Outline->isVisible())
		return;
	auto* item = m_Headings.at(index).second;
	for (auto* parent = item->parent(); parent; parent = parent->parent()) {
		if (!parent->isExpanded())
			item = parent;
	}
	if (m_Outline->currentItem() != item) {
		m_Outline->setCurrentItem(item);
		m_Outline->scrollToItem(item);
	}
}

namespace {
// Preserve the existing index's ranking for whole-query matches.
QJsonArray IndexedResults(CDocumentation* docs, const QHash<QString, QString>& index,
	const QHash<QString, QString>& titles, const QString& query, const SearchQuery& search)
{
	const auto& terms = search.required;
	QJsonArray results;
	// The metadata fast path does not enforce word boundaries or exclusions.
	if (!search.structured)
		results = docs->Search(query, docs->GetPageCount());
	if ((!search.structured && index.isEmpty()) || terms.isEmpty())
		return results;
	QSet<QString> included;
	for (const auto& result : results)
		included.insert(result.toObject().value("path").toString());
	QMap<int, QJsonArray> ranked;
	for (const auto& value : docs->Pages()) {
		const QJsonObject page = value.toObject();
		const QString path = page.value("path").toString();
		if (included.contains(path))
			continue;
		const QString body = index.value(path);
		const QString indexedTitle = titles.value(path);
		if (!search.structured && terms.size() == 1 && terms.first().text == query) {
			if (terms.first().find(indexedTitle) >= 0)
				ranked[-5].append(page);
			else if (terms.first().find(body) >= 0)
				ranked[-1].append(page);
			continue;
		}
		const QString title = page.value("title").toString();
		const QString setting = page.value("documents").toString();
		QStringList headings;
		for (const auto& heading : page.value("outline").toArray())
			headings.append(heading.toString());
		QStringList settings;
		for (const auto& name : page.value("settings").toArray())
			settings.append(name.toString());
		if (search.rejects(title) || search.rejects(indexedTitle) || search.rejects(path) || search.rejects(setting) || search.rejects(body)
			|| std::any_of(search.excluded.cbegin(), search.excluded.cend(),
				[&](const SearchTerm& term) { return term.matches(headings) || term.matches(settings); }))
			continue;
		int score = 0;
		for (const auto& term : terms) {
			if (setting.compare(term.text, Qt::CaseInsensitive) == 0)
				score += 10;
			else if (term.find(title) >= 0 || term.find(indexedTitle) >= 0 || settings.contains(term.text, Qt::CaseInsensitive))
				score += 5;
			else if (term.find(path) >= 0 || term.matches(headings))
				score += 3;
			else if (term.find(body) >= 0)
				score += 1;
			else {
				score = 0;
				break;
			}
		}
		if (score)
			ranked[-score].append(page);
	}
	for (const auto& group : ranked)
		for (const auto& page : group)
			results.append(page);
	return results;
}

// Match before escaping so punctuation such as '&' cannot split an HTML entity.
QString HighlightTerms(const QString& text, const SearchTerms& terms, int start = 0, int end = -1)
{
	QString html;
	if (end < 0)
		end = int(text.size());
	for (;;) {
		int hit = -1, length = 0;
		for (const auto& term : terms) {
			if (term.text.isEmpty())
				continue;
			const int pos = term.find(text, start);
			if (pos >= 0 && term.text.size() <= end - pos && (hit < 0 || pos < hit || (pos == hit && term.text.size() > length))) {
				hit = pos;
				length = int(term.text.size());
			}
		}
		if (hit < 0)
			return html + text.mid(start, end - start).toHtmlEscaped();
		html += text.mid(start, hit - start).toHtmlEscaped() + "<b>"
			+ text.mid(hit, length).toHtmlEscaped() + "</b>";
		start = hit + length;
	}
}

QString SearchExcerpt(const QString& text, const SearchTerms& terms)
{
	QString query;
	int hit = -1;
	for (const auto& term : terms) {
		query = term.text;
		hit = term.find(text);
		if (hit >= 0)
			break;
	}
	const int length = qMax(160, int(query.size()));
	int start = qMax(0, qMin(hit - 48, int(text.size()) - length));
	if (hit >= 0 && hit + query.size() > start + length)
		start = hit;
	int end = qMin(int(text.size()), start + length);
	if (start && text.at(start).isLowSurrogate())
		--start;
	if (end < text.size() && text.at(end).isLowSurrogate())
		++end;
	// Match against the original text so clipping cannot create a word boundary.
	return (start ? QStringLiteral("\u2026") : QString()) + HighlightTerms(text, terms, start, end)
		+ (end < text.size() ? QStringLiteral("\u2026") : QString());
}

QString PagePreview(const QJsonObject& page, const SearchTerms& terms)
{
	// Use the existing index only. Reading every matching 7z entry would block navigation.
	QStringList headings;
	for (const auto& value : page.value("outline").toArray()) {
		const QString heading = value.toString();
		if (std::any_of(terms.cbegin(), terms.cend(), [&heading](const SearchTerm& term) { return term.find(heading) >= 0; }))
			return CDocumentationWindow::tr("Section: %1").toHtmlEscaped().arg(SearchExcerpt(heading, terms));
		if (!heading.isEmpty() && headings.size() < 3)
			headings.append(heading);
	}
	for (const auto& value : page.value("settings").toArray()) {
		const QString setting = value.toString();
		if (std::any_of(terms.cbegin(), terms.cend(), [&setting](const SearchTerm& term) { return term.find(setting) >= 0; }))
			return CDocumentationWindow::tr("Setting: %1").toHtmlEscaped().arg(HighlightTerms(setting, terms));
	}
	return SearchExcerpt(headings.join(QStringLiteral(" \u00b7 ")), terms);
}
}

void CDocumentationWindow::LoadVisibleExcerpt()
{
	if (m_Current < 0 || !isVisible() || HasPreview() || CurrentLocation().query.isEmpty() || m_SearchText.isEmpty())
		return;
	const int height = m_Browser->viewport()->height();
	const QTextBlock top = m_Browser->cursorForPosition(QPoint(0, 0)).block();
	for (QTextBlock block = top; block.isValid(); block = block.next()) {
		if (m_Browser->cursorRect(QTextCursor(block)).top() >= height)
			break;
		const auto first = block.begin();
		if (first.atEnd())
			continue;
		const QString path = QUrl(first.fragment().charFormat().anchorHref()).path();
		if (!m_PendingExcerpts.contains(path))
			continue;
		m_PendingExcerpts.remove(path);
		const QString text = m_SearchText.value(path);
		Location& results = CurrentLocation();
		const SearchQuery search(results.query);
		if (!search.rejects(text) && std::any_of(search.required.cbegin(), search.required.cend(),
			[&text](const SearchTerm& term) { return term.find(text) >= 0; })) {
			const QString preview = SearchExcerpt(text, search.required);
			results.excerpts.insert(path, preview);
			QTextCursor cursor(block);
			const int split = block.text().indexOf(QChar::LineSeparator);
			cursor.movePosition(QTextCursor::EndOfBlock);
			if (split >= 0)
				cursor.setPosition(block.position() + split, QTextCursor::KeepAnchor);
			cursor.insertHtml("<br>" + preview);
		}
		if (!m_PendingExcerpts.isEmpty())
			m_ExcerptTimer->start(20);
		return;
	}
}

void CDocumentationWindow::ResetRenderedPage()
{
	m_ExcerptTimer->stop();
	m_PendingExcerpts.clear();
	m_Browser->setExtraSelections({});
	auto* browser = static_cast<CDocumentationBrowser*>(m_Browser);
	browser->CancelAnchor();
	browser->MarkTarget(QTextBlock());
	browser->rendering = true;
	m_EnglishFallback->setVisible(false);
	m_Headings.clear();
	m_MetadataBlock = QTextBlock();
	m_Sections.clear();
	m_SectionIds.clear();
	m_Foldable.clear();
	StopAutoScroll();
	auto* document = static_cast<CDocumentationText*>(m_Browser->document());
	document->ClearCopyButtons();
	document->ClearImages();
	static_cast<CDocumentationBrowser*>(m_Browser)->cards.clear();
}

void CDocumentationWindow::Render(Location& entry, const QString* loadedText, bool preserveSearch)
{
	// Restored search tabs can arrive before showEvent starts the index worker.
	if (!isVisible() && !entry.query.isEmpty()) {
		m_RenderPending = true;
		return;
	}
	m_RenderPending = false;
	ResetRenderedPage();
	const bool hasOnlinePage = !CSandMan::OnlineDocumentationUrl(entry.path, entry.fragment).isEmpty();
	m_OpenOnline->setEnabled(hasOnlinePage);
	m_CopyOnlineLink->setEnabled(hasOnlinePage);
	if (m_ResultFind) {
		m_FindBar->hide();
		const QSignalBlocker blocker(m_Find);
		m_Find->clear();
	}
	m_ResultFind = false;
	if (!entry.query.isEmpty()) {
		m_SearchScope = entry.scope;
		for (QAction* action : m_ScopeButton->menu()->actions()) {
			if (action->isCheckable() && action->data().toInt() == entry.scope) {
				m_ScopeButton->setText(action->text());
				break;
			}
		}
	}
	auto* browser = static_cast<CDocumentationBrowser*>(m_Browser);
	if (loadedText != &m_ArticleText)
		m_ArticleText.clear();
	auto* document = static_cast<CDocumentationText*>(m_Browser->document());
	statusBar()->clearMessage();

	// Explicit guides and message articles are not setting lookups.
	int source = m_Source->currentIndex();
	QString pageSetting;
	if (entry.setting.isEmpty() && !entry.path.isEmpty()) {
		pageSetting = theGUI->GetDocumentation()->PageEntry(entry.path).value("documents").toString();
		if (pageSetting.isEmpty())
			source = CSandMan::DocumentationOnly;
	}
	const bool metadata = source != CSandMan::DocumentationOnly;
	CDocumentation* docs = source == CSandMan::MetadataOnly ? nullptr : theGUI->GetDocumentation();
	if (metadata)
		CIniHighlighter::EnsureSettingsLoaded();
	// Store the setting identity independently of the currently available pack.
	if (!entry.setting.isEmpty())
		entry.path = SettingPage(docs, entry.setting);
	Location location = entry;
	QTextBlock anchor;
	QHash<int, QString> headingIds;
	if (location.setting.isEmpty())
		location.setting = pageSetting;
	if (!HasPreview() && !preserveSearch)
		m_Search->setText(location.query);
	if (!metadata && !docs->IsOpen()) {
		m_Browser->setPlainText(tr("Offline documentation is unavailable. Place a valid docs.7z next to SandMan.exe or in the configuration directory, then reopen Offline Documentation."));
		browser->rendering = false;
		BuildOutline();
		return;
	}

	if ((!docs || location.path.isEmpty()) && !location.setting.isEmpty()) {
		m_Browser->clear();
	} else if (location.path.isEmpty()) {
		const bool home = location.query.isEmpty();
		const SearchQuery search(location.query);
		const SearchTerms literal{ SearchTerm(location.query) };
		const auto& terms = !search.structured && m_SearchText.isEmpty() && m_SearchScope == AllResults
			? literal : search.required;
		QJsonArray pages;
		if (docs && (home || m_SearchScope == AllResults))
			pages = home ? docs->Pages() : IndexedResults(docs, m_SearchText, m_SearchTitles, location.query, search);
		else if (docs && !terms.isEmpty()) {
			QJsonArray exact;
			for (const auto& value : docs->Pages()) {
				const QJsonObject page = value.toObject();
				const QString path = page.value("path").toString();
				QStringList fields;
				if (m_SearchScope == TitlesOnly) {
					// Visiting a page must not change which titles can be searched.
					fields << page.value("title").toString(path);
					const QString heading = m_SearchTitles.value(path);
					if (!heading.isEmpty() && heading != fields.first())
						fields << heading;
				} else if (m_SearchScope == ContentOnly)
					fields << m_SearchText.value(path);
				else {
					fields << page.value("documents").toString();
					for (const auto& setting : page.value("settings").toArray())
						fields << setting.toString();
				}
				if (std::any_of(search.excluded.cbegin(), search.excluded.cend(),
					[&fields](const SearchTerm& term) { return term.matches(fields); }))
					continue;
				if (!std::all_of(terms.cbegin(), terms.cend(),
					[&fields](const SearchTerm& term) { return term.matches(fields); }))
					continue;
				const QString& needle = search.structured && terms.size() == 1 ? terms.first().text : location.query;
				if (fields.first().compare(needle, Qt::CaseInsensitive) == 0
					|| (m_SearchScope == TitlesOnly && fields.contains(needle, Qt::CaseInsensitive)))
					exact.append(page);
				else
					pages.append(page);
			}
			for (const auto& page : pages)
				exact.append(page);
			pages = exact;
		}
		const QString heading = home ? tr("Sandboxie-Plus Offline Documentation") : tr("Search results for “%1”").arg(location.query);
		QString html = "<h1>" + heading.toHtmlEscaped() + "</h1>";
		if (home)
			html += "<p>" + tr("Browse the index or press Ctrl+K to search.").toHtmlEscaped() + "</p>";
		if (docs && !docs->IsOpen())
			html += "<p>" + tr("The documentation package is unavailable. Showing setting metadata.").toHtmlEscaped() + "</p>";
		if (!home && !docs && (m_SearchScope == ContentOnly || m_SearchScope == TitlesOnly))
			html += "<p>" + tr("Select Combined or Documentation only to search pages.").toHtmlEscaped() + "</p>";
		else if (!home && m_SearchScope == ContentOnly && m_SearchText.isEmpty()) {
			const QString notice = !theConf->GetBool("Options/DocumentationIndex", false)
				? tr("Enable background indexing in Documentation settings to search page content.")
				: m_IndexJob ? tr("Content results will appear when indexing finishes.")
				: tr("The content index is unavailable. Check the documentation packages or rebuild the search index.");
			html += "<p>" + notice.toHtmlEscaped() + "</p>";
		}
		if (metadata && !home && (m_SearchScope == AllResults || m_SearchScope == SettingsOnly))
			html += MetadataIndex(location.query);
		if (docs && docs->IsOpen() && !home)
			html += "<h2>" + tr("Matching pages: %1").arg(pages.size()).toHtmlEscaped() + "</h2>";
		QString previous;
		for (const QJsonValue& value : pages) {
			const QJsonObject page = value.toObject();
			const QString path = page.value("path").toString();
			const QString canonical = page.value("title").toString(path);
			const QString indexed = m_SearchTitles.value(path);
			const QString title = home ? m_PageHeadings.value(path, indexed.isEmpty() ? canonical : indexed)
				: indexed.isEmpty() ? canonical : indexed;
			const QString group = path.section('/', 0, 0);
			if (home && previous != group) {
				previous = group;
				html += "<h2>" + (group == "PlusContent" ? tr("Sandboxie Plus") : tr("Sandboxie")).toHtmlEscaped() + "</h2>";
			}
			QUrl link;
			link.setPath(path);
			const QString item = "<a href=\"" + link.toString(QUrl::FullyEncoded).toHtmlEscaped()
				+ "\">" + (home ? title.toHtmlEscaped() : HighlightTerms(title, terms)) + "</a>";
			if (home)
				html += item + "<br>";
			else {
				QString preview = m_SearchText.isEmpty() ? QString() : entry.excerpts.value(path);
				if (preview.isEmpty() && !m_SearchText.isEmpty() && (m_SearchScope == AllResults || m_SearchScope == ContentOnly)) {
					const QString body = m_SearchText.value(path);
					for (const auto& term : terms) {
						if (term.find(body) < 0)
							continue;
						m_PendingExcerpts.insert(path);
						break;
					}
				}
				if (preview.isEmpty())
					preview = PagePreview(docs->PageEntry(path), search.structured ? terms : literal);
				html += "<p>" + item + " &nbsp; <small>" + HighlightTerms(path, terms) + "</small>";
				if (!preview.isEmpty())
					html += "<br>" + preview;
				html += "</p>";
			}
		}
		if (home && metadata)
			html += MetadataIndex(location.query);
		m_Browser->setHtml(html);
	} else {
		QString error;
		const QString text = loadedText ? *loadedText : docs->ReadBrowserPage(location.path, &error, &entry.resolvedLanguage);
		if (!error.isEmpty())
			m_Browser->setPlainText(error);
		else {
			m_EnglishFallback->setVisible(entry.resolvedLanguage == "en" && docs->TranslationRequested());
			if (!location.missingTopic.isEmpty())
				statusBar()->showMessage(tr("%1 is not available offline. Showing the SBIE message index.").arg(location.missingTopic));
			// Keep alert bodies in Markdown so links, emphasis and code still work.
			static const QRegularExpression notice("^!!! (warning|note|tip|important|danger)\\s*$");
			static const QRegularExpression alert("^ {0,3}>\\s*\\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\\]\\s*$");
			QStringList lines = text.split('\n');
			bool inNotice = false;
			QSet<int> codeLines;
			CDocumentationSearch::PrepareMarkdown(lines, codeLines);
			for (int i = 0; i < lines.size(); ++i) {
				QString& line = lines[i];
				if (codeLines.contains(i)) {
					inNotice = false;
					continue;
				}
				const auto marker = alert.match(line);
				if (marker.hasMatch()) {
					line = "> **[!" + marker.captured(1) + "]**\n>";
					inNotice = false;
					continue;
				}
				if (inNotice && line.startsWith("    ")) {
					line = "> " + line.mid(4);
					continue;
				}
				if (inNotice && line.trimmed().isEmpty() && i + 1 < lines.size() && lines.at(i + 1).startsWith("    ")) {
					line = ">";
					continue;
				}
				const auto match = notice.match(line);
				inNotice = match.hasMatch();
				if (inNotice)
					line = "> **[!" + match.captured(1).toUpper() + "]**\n>";
			}
			if (text.contains("[^"))
				PrepareFootnotes(lines, codeLines);
			anchor = RenderMarkdown(m_Browser->document(), lines, codeLines,
				location.scroll < 0 ? location.fragment : QString(), headingIds);
			m_ArticleText = text;
			PrepareSections(location.collapsed, headingIds);
			// Visited headings are for display only, never for matching search results.
			const QString heading = CDocumentationSearch::PageHeading(*document);
			if (!heading.isEmpty())
				m_PageHeadings.insert(location.path, heading);
			if (m_LoadImages->isChecked())
				document->PrepareImages(docs, location.path, m_ShowMissingImages->isChecked(), HasPreview());
		}
	}
	if (!location.setting.isEmpty())
		AppendSettingInfo(location);
	FormatPage();

	// A document edit can leave the browser cursor at the end. Align it before
	// the first layout so revealing the cursor cannot undo the initial scroll.
	m_Browser->moveCursor(QTextCursor::Start);
	m_Browser->verticalScrollBar()->setValue(qMax(0, location.scroll));
	// A placeholder or partial result list can clamp a restored offset before indexing finishes.
	if (m_IndexJob && m_SearchText.isEmpty() && !location.query.isEmpty() && location.scope != SettingsOnly
		&& location.scroll > m_Browser->verticalScrollBar()->maximum())
		m_RenderPending = true;
	if (location.scroll < 0 && !location.fragment.isEmpty()) {
		if (!anchor.isValid())
			anchor = FindHeading(m_Browser->document(), location.fragment, headingIds);
		if (anchor.isValid()) {
			entry.targetHeading = m_SectionIds.value(m_Sections.indexOf(anchor));
			browser->MarkTarget(anchor);
			m_Browser->setTextCursor(QTextCursor(anchor));
			QScrollBar* scroll = m_Browser->verticalScrollBar();
			scroll->setValue(scroll->value() + m_Browser->cursorRect().top() - 8);
		} else
			m_Browser->scrollToAnchor(location.fragment);
	} else if (!location.targetHeading.isEmpty()) {
		const int target = m_SectionIds.key(location.targetHeading, -1);
		if (target >= 0)
			browser->MarkTarget(m_Sections.at(target));
	}
	browser->rendering = false;
	BuildOutline();
	if (!m_PendingExcerpts.isEmpty())
		m_ExcerptTimer->start(50);
	if (!location.matchQuery.isEmpty() && !HasPreview()) {
		const QRegularExpression pattern = ResultPattern(location.matchQuery);
		QList<QTextEdit::ExtraSelection> marks;
		QTextCursor match(document);
		// Bound painting cost for common words. F3 still traverses the entire page.
		while (marks.size() < 1000) {
			match = document->find(pattern, match);
			if (match.isNull() || !match.hasSelection())
				break;
			QTextEdit::ExtraSelection mark;
			mark.cursor = match;
			mark.format.setBackground(QColor(255, 193, 7, 100));
			marks.append(mark);
		}
		if (!marks.isEmpty()) {
			m_ResultFind = true;
			const QSignalBlocker blocker(m_Find);
			m_Find->setText(location.matchQuery);
			m_FindBar->show();
			m_Browser->setExtraSelections(marks);
			if (location.scroll < 0 && location.fragment.isEmpty()) {
				m_Browser->setTextCursor(marks.first().cursor);
				m_Browser->ensureCursorVisible();
				entry.scroll = m_Browser->verticalScrollBar()->value();
			}
		}
	}
}

static QString MetadataLanguage()
{
	// The browser uses BCP 47 tags; metadata keys use underscores.
	return theConf->GetString("Options/DocumentationLanguage").replace('-', '_');
}

QString CDocumentationWindow::MetadataIndex(const QString& query) const
{
	if (!CIniHighlighter::IsSettingsLoaded())
		return "<p>" + tr("Setting metadata is unavailable.").toHtmlEscaped() + "</p>";

	const QString preference = MetadataLanguage();
	const QString language = preference.isEmpty() ? CIniHighlighter::getCurrentLanguage()
		: CIniHighlighter::normalizeLanguage(preference);
	const QStringList names = CIniHighlighter::GetSettingNames();
	SearchQuery search(query);
	if (!search.structured)
		search.required = SearchTerms{ SearchTerm(query) };
	const auto& terms = search.required;
	QString exact, matches;
	int count = 0;
	for (const QString& name : names) {
		QString preview;
		if (!query.isEmpty()) {
			if (search.rejects(name))
				continue;
			SettingInfo info;
			const bool nameMatch = std::all_of(terms.cbegin(), terms.cend(),
				[&name](const SearchTerm& term) { return term.find(name) >= 0; });
			if (m_SearchScope == SettingsOnly && !nameMatch)
				continue;
			if (CIniHighlighter::GetSettingInfo(name, &info)) {
				QStringList fields = {
					CIniHighlighter::selectLocalizedContentOptimized(info.description, info.localizedDescriptions, language),
					CIniHighlighter::selectLocalizedContentOptimized(info.syntax, info.localizedSyntax, language)
				};
				// IniHighlighter escapes literal angle brackets before adding tooltip markup.
				// Search the visible text, not generated style declarations.
				static const QRegularExpression tags(QStringLiteral(R"(<[^>]+>|\[/?(?:b|i|u|s|code|color|url)(?:=[^\]]*)?\])"),
					QRegularExpression::CaseInsensitiveOption);
				for (QString& field : fields) {
					field.remove(tags).replace("&lt;", "<").replace("&gt;", ">").replace("&nbsp;", " ");
					field = field.replace("[sn]", name).simplified();
				}
				if (m_SearchScope != SettingsOnly && std::any_of(search.excluded.cbegin(), search.excluded.cend(),
					[&fields](const SearchTerm& term) { return term.matches(fields); }))
					continue;
				bool matchesAll = true;
				for (const auto& term : terms) {
					bool found = term.find(name) >= 0;
					for (const QString& field : fields) {
						if (term.find(field) >= 0) {
							if (preview.isEmpty())
								preview = field;
							found = true;
							break;
						}
					}
					if (!found) {
						matchesAll = false;
						break;
					}
				}
				if (!matchesAll)
					continue;
				if (preview.isEmpty() && nameMatch)
					preview = fields.at(0).isEmpty() ? fields.at(1) : fields.at(0);
			}
			if (!nameMatch && preview.isEmpty())
				continue;
		}
		QUrl link;
		link.setScheme("setting");
		link.setPath(name);
		QString item = "<a href=\"" + link.toString(QUrl::FullyEncoded).toHtmlEscaped()
			+ "\">" + HighlightTerms(name, terms) + "</a>";
		if (query.isEmpty())
			item += "<br>";
		else {
			if (!preview.isEmpty())
				item += "<br>" + SearchExcerpt(preview, terms);
			item = "<p>" + item + "</p>";
		}
		if (name.compare(search.structured && terms.size() == 1 ? terms.first().text : query, Qt::CaseInsensitive) == 0)
			exact += item;
		else
			matches += item;
		++count;
	}
	const QString heading = query.isEmpty() ? tr("Setting metadata") : tr("Matching settings: %1").arg(count);
	return "<h2>" + heading.toHtmlEscaped() + "</h2>" + exact + matches;
}

void CDocumentationWindow::AppendSettingInfo(const Location& location)
{
	QTextCursor cursor(m_Browser->document());
	cursor.movePosition(QTextCursor::End);
	if (m_Source->currentIndex() != CSandMan::DocumentationOnly) {
		const QString language = MetadataLanguage();
		if (!language.isEmpty() && !m_MetadataLabels) {
			// A null translator follows the UI. An empty one selects English source labels.
			m_MetadataLabels.reset(new QTranslator);
			if (CDocumentation::IsDocumentationLocale(QString(language).replace('_', '-'))
				&& !CIniHighlighter::normalizeLanguage(language).isEmpty()) {
				const QString catalog = language == "zh" ? QStringLiteral("zh_CN") : language;
				theGUI->LoadTranslation(*m_MetadataLabels, catalog, "sandman");
			}
		}
		QString metadata = CIniHighlighter::BuildTooltipCore(location.setting.section('=', 0, 0), true, true, 2048, true,
			location.setting.section('=', 1), location.context, true, language, m_MetadataLabels.data());
		// Tooltips prefix the value with ": ". Keep the separator with the browser's label instead.
		static const QRegularExpression separator(QStringLiteral("(</td><td(?: [^>]*)?>): "));
		metadata.replace(separator, QStringLiteral(":\\1"));
		const bool prepend = !metadata.isEmpty() && location.setting.startsWith("Template_") && !location.path.isEmpty()
			&& location.path == SettingPage(theGUI->GetDocumentation(), "Template")
			&& !m_Browser->document()->isEmpty();
		if (prepend) {
			cursor.movePosition(QTextCursor::Start);
			cursor.insertBlock();
			cursor.movePosition(QTextCursor::Start);
			cursor.setBlockFormat(QTextBlockFormat());
			cursor.setCharFormat(QTextCharFormat());
		} else if (!m_Browser->document()->isEmpty())
			cursor.insertBlock(QTextBlockFormat(), QTextCharFormat());
		if (metadata.isEmpty())
			cursor.insertText(tr("No metadata is available for %1.").arg(location.setting));
		else {
			// Track the insertion point without adding a heading to the article or its anchor list.
			const int start = cursor.position();
			cursor.insertHtml(metadata);
			m_MetadataBlock = cursor.document()->findBlock(start);
			// Tag only the inserted tooltip table, never a neighboring Markdown table.
			for (QTextBlock row = m_MetadataBlock; row.isValid() && row.position() < cursor.position(); row = row.next()) {
				QTextTable* table = QTextCursor(row).currentTable();
				if (!table)
					continue;
				QTextTableFormat card = table->format();
				card.setProperty(MetadataTable, true);
				table->setFormat(card);
				break;
			}
		}
		if (prepend)
			cursor.movePosition(QTextCursor::End);
	}
	if (m_Source->currentIndex() == CSandMan::MetadataOnly)
		return;

	CDocumentation* docs = theGUI->GetDocumentation();
	const QJsonArray references = docs->ForSetting(location.setting.section('=', 0, 0)).value("alsoMentionedIn").toArray();
	QString links;
	for (const QJsonValue& reference : references) {
		const QString path = reference.toString();
		if (!docs->HasPage(path))
			continue;
		QUrl link;
		link.setPath("/" + path);
		links += "<li><a href=\"" + link.toString(QUrl::FullyEncoded).toHtmlEscaped() + "\">"
			+ m_PageHeadings.value(path, docs->PageEntry(path).value("title").toString(path)).toHtmlEscaped() + "</a></li>";
	}
	if (!links.isEmpty()) {
		cursor.insertBlock(QTextBlockFormat(), QTextCharFormat());
		cursor.insertHtml("<h2>" + tr("Related documentation").toHtmlEscaped() + "</h2><ul>" + links + "</ul>");
	} else if (m_Browser->document()->isEmpty())
		cursor.insertText(tr("No documentation is available for %1.").arg(location.setting));
}

bool CDocumentationWindow::IsFollowing() const
{
	return m_Follow->isChecked() && isVisible() && !isMinimized();
}

void CDocumentationWindow::UpdateTracking()
{
	m_PendingTarget = PreviewTarget();
	if (IsFollowing())
		m_Tracking->start();
	else
		m_Tracking->stop();
}

void CDocumentationWindow::InvalidateLocations(bool languageChanged)
{
	auto invalidate = [languageChanged](Location& page) {
		page.scroll = -1;
		if (languageChanged) {
			page.excerpts.clear();
			page.collapsed.clear();
			page.resolvedLanguage.clear();
		}
	};
	for (Location& page : m_History)
		invalidate(page);
	for (auto* tabs : { &m_Tabs, &m_ClosedTabs }) {
		for (DocumentTab& tab : *tabs) {
			for (Location& page : tab.history)
				invalidate(page);
		}
	}
	invalidate(m_Preview);
}

void CDocumentationWindow::RefreshDocumentationView()
{
	if (!isVisible()) {
		// Invalidate old image requests now, but don't read and lay out an invisible page.
		if (!m_TabsPending)
			static_cast<CDocumentationText*>(m_Browser->document())->ClearImages();
		m_TabsPending = true;
		m_RenderPending = m_Current >= 0;
		return;
	}
	if (m_Current >= 0)
		Render(CurrentLocation(), nullptr, true);
	for (int i = 0; i < m_Tabs.size(); ++i)
		UpdateTabTitle(i);
}

void CDocumentationWindow::RefreshSearchResults()
{
	if (m_Current < 0 || HasPreview())
		return;
	Location& results = CurrentLocation();
	if (!results.path.isEmpty() || !results.setting.isEmpty())
		return;
	if (!results.query.isEmpty() && results.scope != ContentOnly && results.scope != AllResults && results.scope != TitlesOnly)
		return;
	if (!isVisible()) {
		m_RenderPending = true;
		return;
	}
	// Refresh Home or the submitted query without navigating or replacing an unfinished edit.
	if (!m_RenderPending)
		results.scroll = m_Browser->verticalScrollBar()->value();
	Render(results, nullptr, true);
}

void CDocumentationWindow::UpdateSearchIndex(IndexChange change)
{
	const bool enabled = theConf->GetBool("Options/DocumentationIndex", false)
		&& m_Source->currentIndex() != CSandMan::MetadataOnly;
	m_RebuildIndex |= change == IndexChange::Rebuild;
	if (change == IndexChange::Language || change == IndexChange::Rebuild || !enabled) {
		m_PersistIndex = false;
		m_PendingExcerpts.clear();
		m_SearchText.clear();
		m_SearchTitles.clear();
		m_Language->setToolTip(tr("Documentation language. Automatic follows the SandMan interface language."));
	} else if (change == IndexChange::Preferences) {
		// Keep searchable text while the worker prepares separate English and localized disk records.
		m_PersistIndex = !m_SearchText.isEmpty() && theConf->GetBool("Options/DocumentationCache", false);
		if (!m_SearchText.isEmpty() && !m_PersistIndex)
			m_Language->setToolTip(tr("Documentation language. Automatic follows the SandMan interface language.")
				+ "\n\n" + tr("Search index ready in memory. Disk cache disabled."));
	}
	if (m_IndexJob) {
		if (change != IndexChange::None || !enabled) {
			m_IndexCancelled = true;
			m_IndexJob->requestInterruption();
		}
		return;
	}
	if (!enabled || !isVisible() || (!m_SearchText.isEmpty() && !m_PersistIndex))
		return;
	CDocumentation* docs = theGUI->GetDocumentation();
	if (!docs->IsOpen())
		return;
	QString directory;
	if (theConf->GetBool("Options/DocumentationCache", false))
		directory = SearchCacheDirectory();
	auto* job = new CDocumentationSearch(docs, directory, m_RebuildIndex, this);
	m_IndexJob = job;
	m_IndexCancelled = false;
	auto* progressLabel = new QLabel(tr("Indexing documentation..."), statusBar());
	statusBar()->addPermanentWidget(progressLabel);
	job->progress = [this, job, progressLabel](int done, int total) {
		if (m_IndexJob == job && !m_IndexCancelled)
			progressLabel->setText(tr("Indexing documentation: %1 / %2").arg(done).arg(total));
	};
	connect(job, &QThread::finished, this, [this, job, progressLabel]() {
		m_IndexJob = nullptr;
		statusBar()->removeWidget(progressLabel);
		progressLabel->deleteLater();
		job->deleteLater();
		if (m_IndexCancelled) {
			// Coalesce changes and let the previous writer exit before starting its replacement.
			UpdateSearchIndex();
			return;
		}
		m_PersistIndex = false;
		const bool current = job->SourcesCurrent();
		QStringList details = job->diagnostics;
		if (!current)
			details << tr("The search index is out of date.");
		m_Language->setToolTip(tr("Documentation language. Automatic follows the SandMan interface language.")
			+ "\n\n" + details.join("\n"));
		if (!job->complete || !current) {
			if (m_Current >= 0 && !CurrentLocation().query.isEmpty())
				RefreshSearchResults();
			statusBar()->showMessage(tr("Documentation indexing stopped. Existing search remains available."), 4000);
			return;
		}
		m_RebuildIndex = false;
		m_SearchText.swap(job->pages);
		m_SearchTitles.swap(job->titles);
		RefreshSearchResults();
		statusBar()->showMessage(job->cacheWriteFailed
			? tr("Search index ready in memory. Cache not saved. Hover over the language selector for details.")
			: tr("Search index ready: %1 pages").arg(m_SearchText.size()), 4000);
	}, Qt::QueuedConnection);
	job->start(QThread::LowPriority);
}

void CDocumentationWindow::showEvent(QShowEvent* event)
{
	m_IdleCleanup->stop();
	QMainWindow::showEvent(event);
	UpdateSearchIndex();
	if (m_TabsPending)
		FillLanguages(m_Language, theConf->GetString("Options/DocumentationLanguage"));
	if (m_RenderPending && m_Current >= 0)
		Render(CurrentLocation());
	if (m_TabsPending) {
		m_TabsPending = false;
		for (int i = 0; i < m_Tabs.size(); ++i)
			UpdateTabTitle(i);
	}
	if (!m_PendingExcerpts.isEmpty())
		m_ExcerptTimer->start(50);
	UpdateOutline();
	static_cast<CDocumentationText*>(m_Browser->document())->Schedule();
	if (m_Current >= 0) {
		const Location& entry = CurrentLocation();
		if (entry.scroll >= 0 || (entry.fragment.isEmpty() && !m_ResultFind))
			m_Browser->verticalScrollBar()->setValue(qMax(0, entry.scroll));
	}
	UpdateTracking();
}

void CDocumentationWindow::hideEvent(QHideEvent* event)
{
	StopAutoScroll();
	m_Tracking->stop();
	SaveReadingState();
	if (!event->spontaneous() && !isVisible() && !isMinimized())
		m_IdleCleanup->start(60000);
	QMainWindow::hideEvent(event);
}

void CDocumentationWindow::PauseFollowing()
{
	if (!m_Follow->isChecked() || !isVisible())
		return;
	m_FollowPaused = true;
	m_HoverRearmed = false;
	m_PausedTarget = m_PendingTarget;
	m_PausePosition = QCursor::pos();
	m_StableTicks = 0;
}

void CDocumentationWindow::UpdatePreview()
{
	QWidget* window = QApplication::activeWindow();
	const QPoint pos = QCursor::pos();
	if (window == this) {
		QWidget* hovered = QApplication::widgetAt(pos);
		window = hovered ? hovered->window() : nullptr;
	}
	if (auto* popup = QApplication::activePopupWidget()) {
		auto* combo = qobject_cast<QComboBox*>(popup->parentWidget());
		window = combo ? combo->window() : nullptr;
	}
	auto* help = window
		? window->findChild<CControlHelp*>("FollowSettings", Qt::FindDirectChildrenOnly) : nullptr;
	char context = 0;
	bool multiple = false;
	QString article;
	bool keyboard = false;
	bool background = false;
	const QString name = help ? help->FollowTarget(pos, context, multiple, article, keyboard, background) : QString();
	const PreviewTarget target{ help, name, article, context };
	// Leaving the paused target rearms mouse previews, not stationary keyboard focus.
	if (m_FollowPaused && !keyboard && !QApplication::activePopupWidget()
		&& !(target == m_PausedTarget) && (pos != m_PausePosition || window == this))
		m_HoverRearmed = true;
	if ((name.isEmpty() && article.isEmpty()) || m_Current < 0) {
		m_StableTicks = 0;
		m_BackgroundDwell = false;
		return;
	}
	if (m_FollowPaused && (keyboard ? target == m_PausedTarget
		: !m_HoverRearmed && (target == m_PausedTarget || pos == m_PausePosition))) {
		m_StableTicks = 0;
		return;
	}
	if (!(target == m_PendingTarget) || background != m_BackgroundDwell) {
		m_PendingTarget = target;
		m_BackgroundDwell = background;
		m_DwellOrigin = pos;
		m_StableTicks = 0;
		return;
	}
	const int dwellTicks = background ? 10 : 5;
	if (m_StableTicks == dwellTicks)
		return;
	// Measure from the start of the dwell so slow movement across a list also resets it.
	if (background && (pos - m_DwellOrigin).manhattanLength() > 4) {
		m_DwellOrigin = pos;
		m_StableTicks = 0;
		return;
	}
	if (++m_StableTicks < dwellTicks)
		return;
	Location preview;
	QString text;
	if (!article.isEmpty()) {
		const QUrl url(article);
		QString key;
		if (!CSandMan::DocumentationName(url, key) || key.isEmpty())
			return;
		CDocumentation* docs = theGUI->GetDocumentation();
		preview.path = docs->ResolvePage(key);
		preview.fragment = url.fragment();
		if (!preview.path.isEmpty()) {
			m_FollowPaused = false;
			if (CurrentLocation().path == preview.path && CurrentLocation().fragment == preview.fragment)
				return;
			QString error;
			text = docs->ReadBrowserPage(preview.path, &error, &preview.resolvedLanguage);
			if (!error.isEmpty() || text.isEmpty())
				return;
		}
	}
	// Older offline packs may not yet contain the overview. Keep the setting fallback.
	if (preview.path.isEmpty()) {
		if (name.isEmpty())
			return;
		m_FollowPaused = false;
		if (CurrentLocation().setting == name && CurrentLocation().context == context)
			return;
		preview.setting = name;
		preview.context = context;
	}

	// Keep the last explicit page and its forward history intact during previews.
	if (!HasPreview() && !m_RenderPending)
		m_History[m_Current].scroll = m_Browser->verticalScrollBar()->value();
	RememberPosition();
	m_Preview = preview;
	m_Back->setEnabled(true);
	Render(m_Preview, preview.path.isEmpty() ? nullptr : &text);
	UpdateTabTitle(m_ActiveTab);
	if (multiple)
		statusBar()->showMessage(tr("Press F1 on the control for all related topics."));
}

void CDocumentationWindow::changeEvent(QEvent* event)
{
	QMainWindow::changeEvent(event);
	if ((event->type() == QEvent::ActivationChange && !isActiveWindow())
		|| (event->type() == QEvent::WindowStateChange && isMinimized()))
		StopAutoScroll();
	if (event->type() == QEvent::WindowStateChange)
		UpdateTracking();
	if (event->type() == QEvent::PaletteChange && m_Current >= 0)
		FormatPage();
}

static bool IsDocumentationCode(const QTextBlock& block)
{
	if (!block.isValid())
		return false;
	const QTextBlockFormat format = block.blockFormat();
	return format.hasProperty(CodeStart) || format.nonBreakableLines() || format.hasProperty(QTextFormat::BlockCodeLanguage)
		|| format.hasProperty(QTextFormat::BlockCodeFence);
}

static bool LooksLikeIni(const QString& example)
{
	static const QRegularExpression assignment(QStringLiteral(R"(^[A-Za-z_][A-Za-z0-9_.-]*\s*=(?!=|>))"));
	static const QRegularExpression section(QStringLiteral(R"(^\[[^\[\]]+\]\s*(?:[;#].*)?$)"));
	bool hasSetting = false;
	for (const QString& raw : example.split('\n')) {
		const QString line = raw.trimmed();
		// Older examples mark omitted lines with a vertical or horizontal ellipsis.
		if (line == "." || line == "...")
			continue;
		if (line.isEmpty() || line.startsWith(';') || line.startsWith('#') || section.match(line).hasMatch())
			continue;
		if (!assignment.match(line).hasMatch())
			return false;
		hasSetting = true;
	}
	return hasSetting;
}

void CDocumentationWindow::FormatPage()
{
	struct Alert { QString marker; QString label; QColor light; QColor dark; QString icon; };
	const Alert alerts[] = {
		{ "[!NOTE]", tr("Note"), QColor("#0969da"), QColor("#58a6ff"), "i" },
		{ "[!TIP]", tr("Tip"), QColor("#1a7f37"), QColor("#3fb950"), QStringLiteral("\u2713") },
		{ "[!IMPORTANT]", tr("Important"), QColor("#8250df"), QColor("#bc8cff"), "*" },
		{ "[!WARNING]", tr("Warning"), QColor("#946200"), QColor("#d29922"), "!" },
		{ "[!CAUTION]", tr("Caution"), QColor("#cf222e"), QColor("#ff7b72"), QStringLiteral("\u00d7") },
		{ "[!DANGER]", tr("Danger"), QColor("#cf222e"), QColor("#ff7b72"), "!" }
	};
	const int alertProperty = QTextFormat::UserProperty + 1;
	auto& cards = static_cast<CDocumentationBrowser*>(m_Browser)->cards;
	cards.clear();
	bool inCard = false;
	auto* document = static_cast<CDocumentationText*>(m_Browser->document());
	document->ClearCopyButtons();
	const QPalette colors = m_Browser->palette();
	const QString monospace = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
	const QColor base = colors.color(QPalette::Base);
	const QColor text = colors.color(QPalette::Text);
	const bool dark = base.lightness() < 128;
	const QColor code = BlendDocumentationColor(base, text, dark ? 8 : 5);
	const QColor inlineCode = BlendDocumentationColor(base, text, dark ? 14 : 9);
	const QColor inlineInk = DocumentationAccent(inlineCode, dark ? QColor("#ffb4ce") : QColor("#98234e"), text);
	const QColor stripe = BlendDocumentationColor(base, text, dark ? 6 : 3);
	const QColor border = BlendDocumentationColor(base, text, dark ? 30 : 21);
	const QColor accent = DocumentationAccent(base, colors.color(QPalette::Link), text);
	const QColor external = DocumentationAccent(base, dark ? QColor("#bca8ff") : QColor("#6342ad"), text);
	const QColor header = BlendDocumentationColor(base, accent, dark ? 21 : 12);
	const QColor labelInk = DocumentationAccent(stripe, accent, text);
	const QColor headingInk = DocumentationAccent(base, BlendDocumentationColor(text, accent, 40), text);
	const QColor quote = BlendDocumentationColor(base, accent, dark ? 10 : 5);
	const QColor quoteBar = BlendDocumentationColor(base, accent, 65);
	QTextCursor edit(document);
	edit.beginEditBlock();
	document->setIndentWidth(24);
	QSet<QTextTable*> tables;
	QSet<QTextList*> lists;
	int lastCodeLine = -1;
	QString exampleLanguage;
	for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
		QTextCursor cursor(block);
		QTextTable* table = cursor.currentTable();
		if (table)
			tables.insert(table);
		const bool metadata = table && table->format().boolProperty(MetadataTable);
		QTextList* list = block.textList();
		if (list && !lists.contains(list)) {
			lists.insert(list);
			QTextListFormat bullets = list->format();
			const auto type = bullets.style();
			if (type == QTextListFormat::ListDisc || type == QTextListFormat::ListCircle || type == QTextListFormat::ListSquare) {
				const int depth = bullets.indent();
				bullets.setStyle(depth <= 1 ? QTextListFormat::ListDisc :
					depth == 2 ? QTextListFormat::ListCircle : QTextListFormat::ListSquare);
				list->setFormat(bullets);
			}
		}
		QTextBlockFormat format = block.blockFormat();
		const int level = format.headingLevel();
		if (!format.intProperty(QTextFormat::BlockQuoteLevel) || table || level || IsDocumentationCode(block))
			inCard = false;
		if (level) {
			format.setTopMargin(block == document->begin() ? 0 : (level <= 2 ? 28 : 18));
			format.setBottomMargin(level <= 2 ? 12 : 8);
			format.setLineHeight(120, QTextBlockFormat::ProportionalHeight);
			// Relative sizes follow the browser's zoom and the user's default font.
			QTextCharFormat heading;
			heading.setProperty(QTextFormat::FontSizeAdjustment, qMax(0, 4 - level));
			heading.setFontWeight(level <= 3 ? QFont::Bold : QFont::DemiBold);
			heading.setForeground(level == 2 ? headingInk : text);
			if (level == 6)
				heading.setFontItalic(true);
			cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
			cursor.mergeCharFormat(heading);
			cursor.clearSelection();
		} else if (format.hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth)) {
			format.setTopMargin(16);
			format.setBottomMargin(16);
			format.setBackground(border);
		} else if (IsDocumentationCode(block) && !table) {
			format.setBackground(code);
			// Markdown preformatted lines can exceed the panel. Wrap visually, not in the copied text.
			format.setNonBreakableLines(false);
			format.setLeftMargin(CodePadding);
			// Let Qt paint the trailing edge underneath glyphs on long lines.
			format.setRightMargin(0);
			format.setLineHeight(110, QTextBlockFormat::ProportionalHeight);
			format.setProperty(CodeStart, block.blockNumber() > lastCodeLine);
			format.setTopMargin(0);
			if (block.blockNumber() > lastCodeLine) {
				exampleLanguage = CodeLanguage(block);
				QStringList lines;
				for (QTextBlock line = block; IsDocumentationCode(line) && CodeLanguage(line) == exampleLanguage; line = line.next()) {
					lastCodeLine = line.blockNumber();
					lines.append(line.text().replace(QChar(QChar::LineSeparator), QLatin1Char('\n')));
				}
				const QString example = lines.join('\n');
				if (exampleLanguage.isEmpty() && LooksLikeIni(example))
					exampleLanguage = QStringLiteral("ini");
				format.setTopMargin(document->AddCopyButton(block, example, exampleLanguage));
			}
			if (exampleLanguage == "ini" && CodeLanguage(block).isEmpty())
				format.setProperty(QTextFormat::BlockCodeLanguage, exampleLanguage);
			format.setProperty(CodeEnd, block.blockNumber() == lastCodeLine);
			format.setBottomMargin(block.blockNumber() == lastCodeLine ? CodePadding + 6 : 0);
			QTextCharFormat fixed;
			fixed.setFontFamilies({ monospace });
			cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
			cursor.mergeCharFormat(fixed);
			cursor.clearSelection();
		} else {
			format.setLineHeight(table ? 122 : list ? 135 : 145, QTextBlockFormat::ProportionalHeight);
			if (table) {
				format.setTopMargin(0);
				format.setBottomMargin(0);
				const QTextTableCell cell = table->cellAt(cursor);
				const bool label = metadata && cell.column() == 0 && cell.columnSpan() == 1;
				if (cell.row() == 0 || label) {
					QTextCharFormat emphasis;
					emphasis.setFontWeight(label ? QFont::DemiBold : QFont::Bold);
					emphasis.setForeground(label ? labelInk : text);
					cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
					cursor.mergeCharFormat(emphasis);
					cursor.clearSelection();
				}
			} else if (!block.text().isEmpty()) {
				format.setTopMargin(0);
				format.setBottomMargin(list && block.next().isValid() && block.next().textList() ? 5 : 12);
			}
			const int depth = format.intProperty(QTextFormat::BlockQuoteLevel);
			if (depth > 0) {
				format.setBackground(quote);
				format.setLeftMargin(20 + 16 * (depth - 1));
				format.setRightMargin(8);
				const bool continuation = block.previous().isValid()
					&& block.previous().blockFormat().intProperty(QTextFormat::BlockQuoteLevel) == depth;
				format.setTopMargin(continuation ? 4 : 10);
				format.setBottomMargin(10);
				format.setProperty(QuoteBarColor, quoteBar);
				// Remember the kind after replacing the marker, including across palette changes.
				for (const Alert& alert : alerts) {
					const bool existing = format.stringProperty(alertProperty) == alert.marker;
					if (!existing && !block.text().startsWith(alert.marker))
						continue;
					const QColor color = DocumentationAccent(base, base.lightness() < 128 ? alert.dark : alert.light, text, 11);
					format.setProperty(alertProperty, alert.marker);
					cards.append(CDocumentationBrowser::AlertCard{ block, block, color, alert.icon });
					inCard = true;
					QTextCharFormat label;
					label.setForeground(color);
					label.setFontWeight(QFont::Bold);
					label.setProperty(QTextFormat::FontSizeAdjustment, 1);
					cursor.setPosition(block.position() + (existing ? alert.label.size() : alert.marker.size()), QTextCursor::KeepAnchor);
					if (existing)
						cursor.mergeCharFormat(label);
					else
						cursor.insertText(alert.label, label);
					break;
				}
				if (inCard) {
					auto& card = cards.last();
					const bool title = card.first == block;
					card.last = block;
					format.clearProperty(QuoteBarColor);
					format.clearBackground();
					format.setLeftMargin(title ? 36 : 16);
					format.setRightMargin(14);
					format.setTopMargin(title ? 22 : 8);
					format.setBottomMargin(20);
					if (!title && block.previous() != card.first) {
						QTextCursor previous(block.previous());
						QTextBlockFormat spacing;
						spacing.setBottomMargin(8);
						previous.mergeBlockFormat(spacing);
					}
				}
			}
		}
		cursor.setBlockFormat(format);

		// Applying a character format may merge adjacent fragments.
		struct Span { int start; int end; bool link; QString href; };
		QVector<Span> spans;
		for (auto it = block.begin(); !it.atEnd(); ++it) {
			const QTextFragment fragment = it.fragment();
			const QTextCharFormat original = fragment.charFormat();
			const bool link = !original.anchorHref().isEmpty();
			if (link || original.fontFixedPitch() || original.property(QTextFormat::FontFamilies).toStringList().contains(monospace))
				spans.append(Span{ fragment.position(), fragment.position() + fragment.length(), link, original.anchorHref() });
		}
		for (const Span& span : spans) {
			QTextCharFormat style;
			if (span.link) {
				const QUrl url(span.href);
				const bool online = url.scheme() == "https" || url.scheme() == "http";
				style.setForeground(online ? external : accent);
				style.setUnderlineStyle(online ? QTextCharFormat::DashUnderline : QTextCharFormat::SingleUnderline);
				if (online)
					style.setToolTip(tr("Open in web browser: %1").arg(url.toDisplayString()).toHtmlEscaped());
				if (span.href.startsWith("footnote:")) {
					const QUrl link(span.href);
					if (link.hasFragment())
						style.setAnchorNames({ link.fragment() });
					style.setFontWeight(QFont::DemiBold);
					style.setFontUnderline(false);
					style.setBackground(inlineCode);
					if (link.path().startsWith("note-")) {
						style.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
						style.setToolTip(tr("Go to footnote %1").arg(link.path().mid(5)));
					} else if (link.path().startsWith("ref-")) {
						style.setToolTip(tr("Return to reference %1").arg(link.path().section('-', 2, 2)));
						if (link.hasFragment()) {
							QTextBlockFormat note;
							note.setLeftMargin(24);
							note.setTextIndent(-20);
							note.setBottomMargin(6);
							cursor.mergeBlockFormat(note);
						}
					}
				}
			} else if (!IsDocumentationCode(block)) {
				style.setFontFamilies({ monospace });
				style.setForeground(inlineInk);
				style.setBackground(inlineCode);
			}
			cursor.setPosition(span.start);
			cursor.setPosition(span.end, QTextCursor::KeepAnchor);
			cursor.mergeCharFormat(style);
		}
	}
	for (QTextTable* table : tables) {
		QTextTableFormat format = table->format();
		const bool metadata = format.boolProperty(MetadataTable);
		format.setWidth(QTextLength(QTextLength::PercentageLength, 100));
		format.setTopMargin(metadata ? 16 : 10);
		format.setBottomMargin(16);
		format.setCellPadding(table->columns() > 4 ? 5 : 8);
		format.setCellSpacing(0);
		format.setBorderCollapse(true);
		format.setBorder(1);
		format.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
		format.setBorderBrush(metadata ? BlendDocumentationColor(base, accent, 45) : border);
		format.setHeaderRowCount(1);
		table->setFormat(format);
		for (int row = 0; row < table->rows(); ++row) {
			for (int column = 0; column < table->columns(); ++column) {
				QTextTableCell cell = table->cellAt(row, column);
				if (cell.row() != row || cell.column() != column)
					continue;
				QTextCharFormat style = cell.format();
				const bool label = metadata && column == 0 && cell.columnSpan() == 1;
				const bool shaded = label || (!metadata && row % 2 == 0);
				style.setBackground(row == 0 ? header : shaded ? stripe : base);
				cell.setFormat(style);
			}
		}
	}
	edit.endEditBlock();
	document->HighlightExamples(dark);
	document->PositionCopyButtons();
}

void CDocumentationWindow::OpenOnline()
{
	const Location& location = CurrentLocation();
	theGUI->OpenOnlineDocumentation(location.path, location.fragment, location.setting.section('=', 0, 0));
}
