#include "stdafx.h"
#include "OptionsWindow.h"
#include "DocumentationWindow.h"
#include "SandMan.h"
#include "SettingsWindow.h"
#include "../MiscHelpers/Common/Settings.h"
#include "../MiscHelpers/Common/Common.h"
#include "../MiscHelpers/Common/ComboInputDialog.h"
#include "../MiscHelpers/Common/SettingsWidgets.h"
#include "Helpers/WinAdmin.h"
#include <QDialogButtonBox>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <limits>

int COptionsWindow__GetBoolConfig(const QString& Value);

namespace {

const char kRuleExtensionsPrevStateProperty[] = "SbiePrevCheckState";
const char kBreakoutUseTargetDirPrevStateProperty[] = "SbieBreakoutUseTargetDirPrevState";
const char kBreakoutUseTargetDirInheritedStateProperty[] = "SbieBreakoutUseTargetDirInheritedState";

const int kRulePriorityColumn = 2;
const int kRuleRecursiveColumn = 3;
const int kRuleTargetBoxColumn = 4;
const int kRuleOriginalRuleRole = Qt::UserRole + 10;
const int kRuleActualTypeRole = Qt::UserRole + 11;
const qlonglong kRulePriorityMax = 9999;

struct RuleExtensionsUi
{
	QString baseRule;
	QString priority;
	QString recursive;
	QString targetBox;
};

class CRuleTreeItem : public QTreeWidgetItem
{
public:
	using QTreeWidgetItem::QTreeWidgetItem;

	bool operator<(const QTreeWidgetItem& other) const override
	{
		QTreeWidget* pTree = treeWidget();
		int sortColumn = pTree ? pTree->sortColumn() : -1;

		if (sortColumn == kRulePriorityColumn) {
			auto toPriorityRank = [](const QString& text) -> qlonglong {
				QString value = text.trimmed();
				if (value.isEmpty() || value == "-")
					return (std::numeric_limits<qlonglong>::max)();

				bool ok = false;
				qlonglong parsed = value.toLongLong(&ok);
				if (!ok)
					return (std::numeric_limits<qlonglong>::max)();

				return parsed;
			};

			qlonglong leftRank = toPriorityRank(data(sortColumn, Qt::DisplayRole).toString());
			qlonglong rightRank = toPriorityRank(other.data(sortColumn, Qt::DisplayRole).toString());

			if (leftRank != rightRank)
				return leftRank < rightRank;
		}

		return QTreeWidgetItem::operator<(other);
	}
};

static bool RuleTypeSupportsPriority(int type)
{
	return (type == COptionsWindow::eProcess || type == COptionsWindow::ePath || type == COptionsWindow::eText || type == COptionsWindow::eParent);
}

static bool RuleTypeSupportsRecursive(int type)
{
	return (type == COptionsWindow::ePath);
}

static bool RuleTypeSupportsTargetBox(bool breakoutTree, int type)
{
	return (breakoutTree && (type == COptionsWindow::eProcess || type == COptionsWindow::ePath || type == COptionsWindow::eText));
}

static bool ParseLongValue(const QString& value, qlonglong* out)
{
	if (!out)
		return false;

	bool ok = false;
	qlonglong parsed = value.trimmed().toLongLong(&ok);
	if (!ok)
		return false;

	*out = parsed;
	return true;
}

static int GetUnscopedBoolConfig(const QStringList& values)
{
	foreach(const QString& value, values) {
		if (value.contains(","))
			continue;

		int result = COptionsWindow__GetBoolConfig(value);
		if (result != -1)
			return result;
	}
	return -1;
}

static int GetTemplateBoolConfig(const QSharedPointer<CSbieIni>& pBox, const QString& setting)
{
	if (pBox.isNull())
		return -1;

	foreach(const QString& Template, pBox->GetTemplates()) {
		if (Template.compare("GlobalSettings", Qt::CaseInsensitive) == 0)
			continue;

		int result = GetUnscopedBoolConfig(pBox->GetTextListTmpl(setting, Template));
		if (result != -1)
			return result;
	}
	return -1;
}

static int GetGlobalBoolConfig(const QSharedPointer<CSbieIni>& pBox, const QString& setting)
{
	if (pBox.isNull() || !pBox->GetAPI())
		return -1;
	QSharedPointer<CSbieIni> pGlobal = pBox->GetAPI()->GetGlobalSettings();
	return pGlobal.isNull() ? -1 : GetUnscopedBoolConfig(pGlobal->GetTextList(setting, false));
}

static int GetEffectiveBoolConfig(const QSharedPointer<CSbieIni>& pBox, const QString& setting)
{
	if (pBox.isNull())
		return -1;
	return GetUnscopedBoolConfig(pBox->GetTextList(setting, true, false, true));
}

static bool ParseRulePriorityValue(const QString& value, qlonglong* out)
{
	qlonglong parsed = -1;
	if (!ParseLongValue(value, &parsed))
		return false;

	if (parsed < 0 || parsed > kRulePriorityMax)
		return false;

	if (out)
		*out = parsed;
	return true;
}

static Qt::CheckState EffectiveBoolToCheckState(int value, bool defaultValue)
{
	if (value == 1)
		return Qt::Checked;
	if (value == 0)
		return Qt::Unchecked;
	return defaultValue ? Qt::Checked : Qt::Unchecked;
}

static Qt::CheckState GetInheritedBreakoutUseTargetDirState(const QSharedPointer<CSbieIni>& pBox, bool defaultValue)
{
	return EffectiveBoolToCheckState(GetEffectiveBoolConfig(pBox, "BreakoutUseTargetDir"), defaultValue);
}

static SB_STATUS ClearUnscopedBoolConfig(const QSharedPointer<CSbieIni>& pBox, const QString& setting)
{
	if (pBox.isNull())
		return SB_ERR(SB_ConfigFailed);

	QStringList values = pBox->GetTextList(setting, false);
	foreach(const QString& value, values) {
		if (value.contains(","))
			continue;
		SB_STATUS status = pBox->DelValue(setting, value);
		if (!status) {
			pBox->RestoreTextList(setting, values);
			return status;
		}
	}
	return SB_OK;
}

// Pending assignments have no driver-merged list yet. Visit sources breadth first,
// keeping the first occurrence for boolean precedence and target detection.
static QStringList PendingRuleTemplates(const QSharedPointer<CSbieIni>& box, const QStringList& assignments)
{
	QStringList names;
	QStringList pending = assignments;
	QSet<QString> visited;
	for (int i = 0; i < pending.size(); ++i) {
		const QString name = pending.at(i).trimmed();
		const QString key = name.toLower();
		if (name.isEmpty() || visited.contains(key))
			continue;
		visited.insert(key);
		names.append(name);
		pending.append(box->GetTextListTmpl("Template", name));
	}
	return names;
}

static Qt::CheckState GetInheritedRuleExtensionsCheckState(const QSharedPointer<CSbieIni>& pBox, bool defaultValue,
	const QStringList* assignments = nullptr)
{
	// Direct box values precede inherited values in the driver's merged list.
	const QString setting = "UseForceBreakoutRuleExtensions";
	if (assignments) {
		for (const QString& name : PendingRuleTemplates(pBox, *assignments)) {
			int mode = GetUnscopedBoolConfig(pBox->GetTextListTmpl(setting, name));
			if (mode >= 0)
				return EffectiveBoolToCheckState(mode, defaultValue);
		}
		return EffectiveBoolToCheckState(GetUnscopedBoolConfig(pBox->GetTextListTmpl(setting, "GlobalSettings")), defaultValue);
	}
	const auto localCount = pBox->GetTextList(setting, false).size();
	const QStringList inheritedValues = pBox->GetTextList(setting, true, false, true).mid(localCount);
	return EffectiveBoolToCheckState(GetUnscopedBoolConfig(inheritedValues), defaultValue);
}

static QString GetRuleKey(const QString& token)
{
	int eqPos = token.indexOf('=');
	return eqPos >= 0 ? token.left(eqPos) : token;
}

static QString BuildRuleWithBaseAndTokens(const QString& baseRule, const QStringList& tokens)
{
	QStringList out;
	out.reserve(tokens.size() + 1);
	out.append(baseRule);
	out.append(tokens);
	return out.join("|");
}

static bool ParseRecursiveExtensionSpec(const QString& rawValue, QString* pDepthValue, bool* pAnchorFromLast, bool* pHasExplicitAnchor)
{
	QString value = rawValue.trimmed();
	QString depthValue;
	bool anchorFromLast = true;
	bool hasExplicitAnchor = false;

	if (value.isEmpty())
		return false;

	int anchorPos = value.indexOf(';');
	if (anchorPos >= 0) {
		depthValue = value.left(anchorPos).trimmed();
		QString anchorValue = value.mid(anchorPos + 1).trimmed().toLower();
		if (depthValue.isEmpty())
			return false;
		if (anchorValue == "first") {
			anchorFromLast = false;
			hasExplicitAnchor = true;
		}
		else if (anchorValue == "last") {
			anchorFromLast = true;
			hasExplicitAnchor = true;
		}
		else {
			return false;
		}
	}
	else {
		depthValue = value;
	}

	QString lower = depthValue.toLower();
	QString normalizedDepth;
	if (lower == "*" || lower == "y" || lower == "yes" || lower == "true")
		normalizedDepth = "y";
	else if (lower == "n" || lower == "no" || lower == "false" || lower == "0")
		normalizedDepth = "n";
	else {
		int rangePos = depthValue.indexOf('-');
		if (rangePos > 0 && rangePos + 1 < depthValue.length()) {
			QString left = depthValue.left(rangePos).trimmed();
			QString right = depthValue.mid(rangePos + 1).trimmed();
			bool minOk = false;
			bool maxOk = false;
			int minDepth = left.toInt(&minOk);
			int maxDepth = right.toInt(&maxOk);
			bool unlimited = right == "*" || right.compare("y", Qt::CaseInsensitive) == 0;
			if (unlimited) {
				maxOk = true;
				maxDepth = -1;
			}
			else if (right.compare("n", Qt::CaseInsensitive) == 0) {
				maxOk = true;
				maxDepth = 0;
			}
			if (!minOk || !maxOk || minDepth < 0 || (!unlimited && maxDepth < minDepth))
				return false;
			normalizedDepth = QString::number(minDepth) + "-" + (unlimited ? QString("*") : QString::number(maxDepth));
		}
		else {
			bool ok = false;
			int depth = depthValue.toInt(&ok);
			if (!ok || depth < 0)
				return false;
			normalizedDepth = QString::number(depth);
		}
	}

	if (pDepthValue)
		*pDepthValue = normalizedDepth;
	if (pAnchorFromLast)
		*pAnchorFromLast = anchorFromLast;
	if (pHasExplicitAnchor)
		*pHasExplicitAnchor = hasExplicitAnchor;
	return true;
}

static QString NormalizeRecursiveExtensionValue(const QString& rawValue)
{
	QString depthValue;
	bool anchorFromLast = true;
	bool hasExplicitAnchor = false;

	if (!ParseRecursiveExtensionSpec(rawValue, &depthValue, &anchorFromLast, &hasExplicitAnchor))
		return QString();

	return hasExplicitAnchor ? (depthValue + ";" + (anchorFromLast ? "last" : "first")) : depthValue;
}

static QString FormatRecursiveDisplayValue(const QString& value)
{
	QString normalized = NormalizeRecursiveExtensionValue(value);
	QString depthValue;
	bool anchorFromLast = true;
	bool hasExplicitAnchor = false;
	QString display;

	if (normalized.isEmpty() || !ParseRecursiveExtensionSpec(normalized, &depthValue, &anchorFromLast, &hasExplicitAnchor))
		return value.trimmed();

	if (depthValue == "n")
		display = QObject::tr("no (0)");
	else if (depthValue == "y")
		display = QObject::tr("yes (unlimited)");
	else
		display = QObject::tr("depth %1").arg(depthValue);

	if (hasExplicitAnchor)
		display += QObject::tr(" (%1)").arg(anchorFromLast ? QObject::tr("last") : QObject::tr("first"));

	return display;
}

static QString FormatRuleDisplayValue(bool enabled, bool supported, const QString& value, bool formatZeroAsNo = false)
{
	if (!supported)
		return "N/A";
	if (!enabled)
		return "-";
	if (value.isEmpty())
		return "-";
	if (formatZeroAsNo) {
		return FormatRecursiveDisplayValue(value);
	}
	return value;
}

static bool GetWildcardAnchor(const QString& baseRule, bool anchorFromLast, QString* pAnchor, QChar* pWildcardChar = nullptr)
{
	QString rule = baseRule.trimmed();
	if (rule.isEmpty())
		return false;

	int lastSlash = -1;
	int anchorSlash = -1;
	int wildcardPos = -1;
	QChar wildcardChar;
	for (int i = 0; i < rule.length(); ++i) {
		QChar ch = rule[i];
		if (ch == '\\' || ch == '/') {
			lastSlash = i;
		}
		else if (ch == '*' || ch == '?') {
			wildcardPos = i;
			wildcardChar = ch;
			anchorSlash = lastSlash;
			if (!anchorFromLast)
				break;
		}
	}

	if (wildcardPos < 0 || anchorSlash < 0)
		return false;

	if (pAnchor)
		*pAnchor = rule.left(anchorSlash + 1).trimmed();
	if (pWildcardChar)
		*pWildcardChar = wildcardChar;

	return true;
}

static QString AnnotateWildcardDepths(const QString& baseRule, bool anchorFromLast)
{
	QString rule = baseRule.trimmed();
	if (rule.contains('/'))
		return QString();
	int lastSeparator = -1;
	int anchorSeparator = -1;
	int wildcardPosition = -1;
	for (int index = 0; index < rule.length(); ++index) {
		QChar ch = rule[index];
		if (ch == '\\')
			lastSeparator = index;
		else if (ch == '*' || ch == '?') {
			wildcardPosition = index;
			anchorSeparator = lastSeparator;
			if (!anchorFromLast)
				break;
		}
	}
	if (wildcardPosition < 0 || anchorSeparator < 0)
		return QString();

	QString annotated;
	int componentStart = anchorSeparator + 1;
	int depth = 0;
	for (int index = componentStart; index <= rule.length(); ++index) {
		if (index < rule.length() && rule[index] != '\\')
			continue;
		if (index > componentStart) {
			annotated += rule.mid(componentStart, index - componentStart);
			annotated += QString("(%1)").arg(depth++);
		}
		if (index < rule.length())
			annotated += rule[index];
		componentStart = index + 1;
	}
	return annotated.isEmpty() ? QString() : rule.left(anchorSeparator + 1) + annotated;
}

static bool IsRecursiveFolderRuleMissingTerminalWildcard(const QString& baseRule,
	const QString& recursiveValue)
{
	QString normalized = NormalizeRecursiveExtensionValue(recursiveValue);
	QString depthValue;
	if (normalized.isEmpty() || !ParseRecursiveExtensionSpec(normalized,
		&depthValue, nullptr, nullptr))
		return false;
	if (depthValue == "n" || depthValue == "0" || depthValue == "0-0")
		return false;
	if (depthValue != "y") {
		if (depthValue.contains('-')) {
			QStringList parts = depthValue.split('-', Qt::KeepEmptyParts);
			if (parts.size() != 2 || parts[1].trimmed() == "0")
				return false;
		}
		else {
			bool ok = false;
			int depth = depthValue.toInt(&ok);
			if (!ok || depth <= 0)
				return false;
		}
	}

	QString rule = baseRule.trimmed();
	if (rule.isEmpty())
		return false;
	while (!rule.isEmpty() && (rule.endsWith('\\') || rule.endsWith('/')))
		rule.chop(1);
	int componentStart = rule.length();
	while (componentStart > 0 && rule[componentStart - 1] != '\\' && rule[componentStart - 1] != '/')
		--componentStart;
	QString terminalComponent = rule.mid(componentStart);
	return !terminalComponent.endsWith('*') && !terminalComponent.endsWith('?');
}

static QString BuildRecursiveRuleAdvisory(const QString& baseRule)
{
	return QObject::tr("Advisory: the recursive folder rule \"%1\" does not end with a wildcard. "
		"Review whether this pattern should apply to descendant folders. This does not mean the rule cannot match.")
		.arg(baseRule.trimmed());
}

static QString BuildRecursiveTooltip(const QString& baseRule, const QString& recursiveValue)
{
	QString normalized = NormalizeRecursiveExtensionValue(recursiveValue);
	QString depthValue;
	bool anchorFromLast = true;
	bool hasExplicitAnchor = false;
	QString modeText;
	QString trimmedRule = baseRule.trimmed();

	if (normalized.isEmpty() || !ParseRecursiveExtensionSpec(normalized, &depthValue, &anchorFromLast, &hasExplicitAnchor))
		return QString();

	if (depthValue == "n")
		modeText = QObject::tr("Recursion: no (0). Only the matched folder itself is used.");
	else if (depthValue == "y")
		modeText = QObject::tr("Recursion: yes (unlimited). All subfolder levels are used.");
	else if (depthValue.contains('-')) {
		QStringList parts = depthValue.split('-', Qt::KeepEmptyParts);
		if (parts.size() == 2)
			modeText = QObject::tr("Recursion depth range: %1..%2 (inclusive).").arg(parts[0].trimmed(), parts[1].trimmed());
	}
	else
		modeText = QObject::tr("Recursion depth: %1. Includes up to %1 subfolder level(s).").arg(depthValue);

	QString anchor;
	QChar wildcardChar;
	bool hasWildcardAnchor = GetWildcardAnchor(baseRule, anchorFromLast, &anchor, &wildcardChar);
	QString anchorMode = anchorFromLast ? QObject::tr("last") : QObject::tr("first");
	if (hasWildcardAnchor && !anchor.isEmpty()) {
		if (!modeText.isEmpty())
			modeText += "\n";
		modeText += QObject::tr("Wildcard anchor (%1 wildcard): %2 (anchor folder depth is 0)").arg(anchorMode, anchor);
		QString annotatedRule = AnnotateWildcardDepths(baseRule, anchorFromLast);
		if (!annotatedRule.isEmpty()) {
			modeText += "\n" + QObject::tr("Wildcard component offsets from the selected anchor (illustration only, not Recursive depths): %1")
				.arg(annotatedRule);
			modeText += "\n" + QObject::tr("Runtime Recursive depth starts at the anchor folder (depth 0); the first matched folder component is depth 1.");
		}
		if (hasExplicitAnchor)
			modeText += "\n" + QObject::tr("Explicit anchor mode: %1").arg(anchorMode);
		modeText += "\n" + QObject::tr("Wildcard operator: %1").arg(QString(wildcardChar));
	}
	else {
		if (!modeText.isEmpty())
			modeText += "\n";
		modeText += QObject::tr("Wildcard anchor: not applicable (exact path, no '*' or '?').");
	}

	if (trimmedRule.endsWith("\\*") || trimmedRule.endsWith("/*")) {
		if (!modeText.isEmpty())
			modeText += "\n";
		modeText += QObject::tr("Rule ends with '\\*': matching starts beyond the anchor folder, so the anchor folder itself is not matched. This is legacy behavior.");
	}
	if (IsRecursiveFolderRuleMissingTerminalWildcard(baseRule, recursiveValue))
		modeText += "\n" + BuildRecursiveRuleAdvisory(baseRule);

	return modeText;
}

static QString CanonicalizeBoxNameCase(const QString& boxName)
{
	if (boxName.isEmpty())
		return boxName;

	QMap<QString, CSandBoxPtr> allBoxes = theAPI->GetAllBoxes();
	for (auto it = allBoxes.constBegin(); it != allBoxes.constEnd(); ++it) {
		if (!it.value() || !it.value()->IsEnabled())
			continue;

		QString existingName = it.value()->GetName();
		if (existingName.compare(boxName, Qt::CaseInsensitive) == 0)
			return existingName;
	}

	return boxName;
}

static void RefreshRuleExtensionsDisplayForTree(QTreeWidget* pTree, bool breakoutTree, bool enabled)
{
	if (!pTree)
		return;

	bool sortingEnabled = pTree->isSortingEnabled();
	if (sortingEnabled)
		pTree->setSortingEnabled(false);

	for (int i = 0; i < pTree->topLevelItemCount(); ++i) {
		QTreeWidgetItem* pItem = pTree->topLevelItem(i);
		if (!pItem)
			continue;

		int type = pItem->data(0, Qt::UserRole).toInt();
		int actualType = pItem->data(0, kRuleActualTypeRole).toInt();
		if (actualType == 0)
			actualType = type;

		QString priority = pItem->data(kRulePriorityColumn, Qt::UserRole).toString();
		QString recursive = pItem->data(kRuleRecursiveColumn, Qt::UserRole).toString();
		QString targetBox = CanonicalizeBoxNameCase(pItem->data(kRuleTargetBoxColumn, Qt::UserRole).toString());
		pItem->setData(kRuleTargetBoxColumn, Qt::UserRole, targetBox);

		if (kRulePriorityColumn < pTree->columnCount())
			pItem->setText(kRulePriorityColumn, FormatRuleDisplayValue(enabled, RuleTypeSupportsPriority(actualType), priority));
		if (kRuleRecursiveColumn < pTree->columnCount())
			pItem->setText(kRuleRecursiveColumn, FormatRuleDisplayValue(enabled, RuleTypeSupportsRecursive(actualType), recursive, true));
		if (kRuleRecursiveColumn < pTree->columnCount()) {
			if (enabled && RuleTypeSupportsRecursive(actualType) && !recursive.trimmed().isEmpty()) {
				QString baseRule = pItem->data(1, Qt::UserRole).toString();
				pItem->setToolTip(kRuleRecursiveColumn, BuildRecursiveTooltip(baseRule, recursive));
			}
			else {
				pItem->setToolTip(kRuleRecursiveColumn, QString());
			}
		}
		if (kRuleTargetBoxColumn < pTree->columnCount()) {
			pItem->setText(kRuleTargetBoxColumn, FormatRuleDisplayValue(enabled, RuleTypeSupportsTargetBox(breakoutTree, actualType), targetBox));
			if (enabled && RuleTypeSupportsTargetBox(breakoutTree, actualType) && !targetBox.isEmpty())
				pItem->setToolTip(kRuleTargetBoxColumn, targetBox);
			else
				pItem->setToolTip(kRuleTargetBoxColumn, QString());
		}
	}

	if (sortingEnabled)
		pTree->setSortingEnabled(true);
}

static int GetActualRuleType(const QTreeWidgetItem* pItem)
{
	if (!pItem)
		return 0;

	int type = pItem->data(0, Qt::UserRole).toInt();
	int actualType = pItem->data(0, kRuleActualTypeRole).toInt();
	if (actualType == 0)
		actualType = type;

	return actualType;
}

static void RefreshRuleExtensionTooltipsForItem(QTreeWidgetItem* pItem, bool breakoutTree, bool enabled)
{
	if (!pItem)
		return;

	QTreeWidget* pTree = pItem->treeWidget();
	if (!pTree)
		return;

	int actualType = GetActualRuleType(pItem);

	if (kRulePriorityColumn < pTree->columnCount()) {
		QString priority = pItem->data(kRulePriorityColumn, Qt::UserRole).toString().trimmed();
		if (enabled && RuleTypeSupportsPriority(actualType) && !priority.isEmpty() && priority != "-1")
			pItem->setToolTip(kRulePriorityColumn, QObject::tr("Priority: %1").arg(priority));
		else
			pItem->setToolTip(kRulePriorityColumn, QString());
	}

	if (kRuleRecursiveColumn < pTree->columnCount()) {
		QString recursive = pItem->data(kRuleRecursiveColumn, Qt::UserRole).toString().trimmed();
		if (enabled && RuleTypeSupportsRecursive(actualType) && !recursive.isEmpty()) {
			QString baseRule = pItem->data(1, Qt::UserRole).toString();
			pItem->setToolTip(kRuleRecursiveColumn, BuildRecursiveTooltip(baseRule, recursive));
		}
		else {
			pItem->setToolTip(kRuleRecursiveColumn, QString());
		}
	}

	if (kRuleTargetBoxColumn < pTree->columnCount()) {
		QString targetBox = CanonicalizeBoxNameCase(pItem->data(kRuleTargetBoxColumn, Qt::UserRole).toString());
		pItem->setData(kRuleTargetBoxColumn, Qt::UserRole, targetBox);
		if (enabled && RuleTypeSupportsTargetBox(breakoutTree, actualType) && !targetBox.isEmpty())
			pItem->setToolTip(kRuleTargetBoxColumn, targetBox);
		else
			pItem->setToolTip(kRuleTargetBoxColumn, QString());
	}
}

static RuleExtensionsUi ParseRuleExtensionsForUi(const QString& rule)
{
	// Match the runtime grammar without activating ignored metadata through trimming.
	static const QRegularExpression prioritySyntax("\\A[+-]?[0-9]+\\z");
	static const QRegularExpression recursiveSyntax(
		"\\A(?:[yn*]|\\+?[0-9]+(?:-(?:\\+?[0-9]+|[yn*]))?)(?:;(?:first|last))?\\z",
		QRegularExpression::CaseInsensitiveOption);
	RuleExtensionsUi out;
	QStringList parts = rule.split("|", Qt::KeepEmptyParts);

	if (!parts.isEmpty())
		out.baseRule = parts.takeFirst();

	for (const QString& token : parts) {
		if (token.isEmpty())
			break;

		int eqPos = token.indexOf('=');
		QString key = GetRuleKey(token);
		QString value = (eqPos >= 0) ? token.mid(eqPos + 1) : QString();

		if (key.compare("TargetBox", Qt::CaseInsensitive) == 0 && !value.isEmpty())
			out.targetBox = value;
		else if (key.compare("Priority", Qt::CaseInsensitive) == 0 && !value.isEmpty()) {
			qlonglong priority = -1;
			if (prioritySyntax.match(value).hasMatch() && ParseRulePriorityValue(value, &priority))
				out.priority = QString::number(priority);
		}
		else if (key.compare("Recursive", Qt::CaseInsensitive) == 0) {
			if (eqPos < 0) {
				bool anchorFromLast = true;
				ParseRecursiveExtensionSpec(out.recursive, nullptr, &anchorFromLast, nullptr);
				out.recursive = anchorFromLast ? "y" : "y;first";
			}
			else if (recursiveSyntax.match(value).hasMatch()) {
				QString normalized = NormalizeRecursiveExtensionValue(value);
				if (!normalized.isEmpty())
					out.recursive = normalized;
			}
		}
	}

	return out;
}

static void ApplyRuleExtensionsToItem(QTreeWidgetItem* pItem, bool breakoutTree, int type, const RuleExtensionsUi& ext, bool showValues)
{
	if (!pItem)
		return;

	if (RuleTypeSupportsPriority(type)) {
		qlonglong priority = -1;
		QString priorityText = ParseRulePriorityValue(ext.priority, &priority) ? QString::number(priority) : QString();
		pItem->setData(kRulePriorityColumn, Qt::UserRole, priorityText);
		pItem->setText(kRulePriorityColumn, FormatRuleDisplayValue(showValues, true, priorityText));
	}
	else {
		pItem->setData(kRulePriorityColumn, Qt::UserRole, QString());
		pItem->setText(kRulePriorityColumn, FormatRuleDisplayValue(showValues, false, QString()));
	}

	if (RuleTypeSupportsRecursive(type)) {
		pItem->setData(kRuleRecursiveColumn, Qt::UserRole, ext.recursive);
		pItem->setText(kRuleRecursiveColumn, FormatRuleDisplayValue(showValues, true, ext.recursive, true));
		if (showValues && !ext.recursive.trimmed().isEmpty())
			pItem->setToolTip(kRuleRecursiveColumn, BuildRecursiveTooltip(pItem->data(1, Qt::UserRole).toString(), ext.recursive));
		else
			pItem->setToolTip(kRuleRecursiveColumn, QString());
	}
	else {
		pItem->setData(kRuleRecursiveColumn, Qt::UserRole, QString());
		pItem->setText(kRuleRecursiveColumn, FormatRuleDisplayValue(showValues, false, QString(), true));
		pItem->setToolTip(kRuleRecursiveColumn, QString());
	}

	if (RuleTypeSupportsTargetBox(breakoutTree, type)) {
		QString targetBox = CanonicalizeBoxNameCase(ext.targetBox);
		pItem->setData(kRuleTargetBoxColumn, Qt::UserRole, targetBox);
		pItem->setText(kRuleTargetBoxColumn, FormatRuleDisplayValue(showValues, true, targetBox));
		if (showValues && !targetBox.isEmpty())
			pItem->setToolTip(kRuleTargetBoxColumn, targetBox);
		else
			pItem->setToolTip(kRuleTargetBoxColumn, QString());
	}
	else {
		pItem->setData(kRuleTargetBoxColumn, Qt::UserRole, QString());
		pItem->setText(kRuleTargetBoxColumn, FormatRuleDisplayValue(showValues, false, QString()));
		pItem->setToolTip(kRuleTargetBoxColumn, QString());
	}
}

static QString BuildRuleWithEditedExtensions(const QString& originalRule, RuleExtensionsUi current,
	bool supportsPriority, bool supportsRecursive, bool supportsTargetBox)
{
	RuleExtensionsUi original = ParseRuleExtensionsForUi(originalRule);
	qlonglong priority = -1;
	current.priority = ParseRulePriorityValue(current.priority, &priority) ? QString::number(priority) : QString();
	current.recursive = NormalizeRecursiveExtensionValue(current.recursive);
	bool priorityChanged = supportsPriority && current.priority != original.priority;
	bool recursiveChanged = supportsRecursive && current.recursive != original.recursive;
	bool targetBoxChanged = supportsTargetBox
		&& current.targetBox.compare(original.targetBox, Qt::CaseInsensitive) != 0;
	if (current.baseRule == original.baseRule.trimmed() && !priorityChanged && !recursiveChanged && !targetBoxChanged)
		return originalRule;

	// Place edited fields before any empty token, which terminates runtime parsing.
	QStringList tokens;
	if (targetBoxChanged && !current.targetBox.isEmpty())
		tokens.append("TargetBox=" + current.targetBox);
	if (recursiveChanged && !current.recursive.isEmpty())
		tokens.append("Recursive=" + current.recursive);
	if (priorityChanged && !current.priority.isEmpty())
		tokens.append("Priority=" + current.priority);

	QStringList originalParts = originalRule.split("|", Qt::KeepEmptyParts);
	originalParts.removeFirst();
	bool active = true;
	for (const QString& token : originalParts) {
		if (token.isEmpty())
			active = false;
		QString key = GetRuleKey(token);
		if (active && ((priorityChanged && key.compare("Priority", Qt::CaseInsensitive) == 0)
			|| (recursiveChanged && key.compare("Recursive", Qt::CaseInsensitive) == 0)
			|| (targetBoxChanged && key.compare("TargetBox", Qt::CaseInsensitive) == 0)))
			continue;
		tokens.append(token);
	}
	return BuildRuleWithBaseAndTokens(current.baseRule, tokens);
}

static QString BuildRuleWithExtensionsFromItem(QTreeWidgetItem* pItem, bool breakoutTree, int type, bool useExtensions)
{
	RuleExtensionsUi current;
	current.baseRule = pItem->data(1, Qt::UserRole).toString().trimmed();
	if (current.baseRule.isEmpty())
		return current.baseRule;
	current.priority = pItem->data(kRulePriorityColumn, Qt::UserRole).toString();
	current.recursive = pItem->data(kRuleRecursiveColumn, Qt::UserRole).toString();
	current.targetBox = pItem->data(kRuleTargetBoxColumn, Qt::UserRole).toString();
	QString originalRule = pItem->data(1, kRuleOriginalRuleRole).toString();
	if (originalRule.isEmpty())
		originalRule = current.baseRule;
	QString finalRule = BuildRuleWithEditedExtensions(originalRule, current,
		useExtensions && RuleTypeSupportsPriority(type), useExtensions && RuleTypeSupportsRecursive(type),
		useExtensions && RuleTypeSupportsTargetBox(breakoutTree, type));
	pItem->setData(1, kRuleOriginalRuleRole, finalRule);
	return finalRule;
}

static bool HasEnabledBreakoutTarget(const CSbieIni& ini, bool inheritedOnly)
{
	for (const QString& setting : { QStringLiteral("BreakoutProcess"), QStringLiteral("BreakoutFolder"), QStringLiteral("BreakoutDocument") }) {
		// The editor already accounts for local changes, including removals and disables.
		const auto skip = inheritedOnly ? ini.GetTextList(setting, false).size() : 0;
		const bool withTemplates = inheritedOnly || ini.GetName().startsWith("Template_", Qt::CaseInsensitive);
		const QStringList rules = ini.GetTextList(setting, withTemplates, false, inheritedOnly).mid(skip);
		for (const QString& rule : rules) {
			const RuleExtensionsUi parsed = ParseRuleExtensionsForUi(rule);
			if (!parsed.baseRule.trimmed().isEmpty() && !parsed.targetBox.trimmed().isEmpty())
				return true;
		}
	}
	return false;
}

// Use the driver's merged template order, with editor values replacing their saved source.
static bool ConfirmRuleExtensionsChange(QWidget* parent, const QSharedPointer<CSbieIni>& source,
	int previousMode, int nextMode, QMap<QString, int> modes, QMap<QString, bool> targets,
	int disableBreakout = -1, const QStringList* assignments = nullptr)
{
	if (!source || !source->GetAPI() || previousMode == nextMode || previousMode == 0 || nextMode == 1)
		return true;

	CBoxAPI* api = source->GetAPI();
	const QString changed = source->GetName().toLower();
	const QString setting = "UseForceBreakoutRuleExtensions";
	const QString global = "globalsettings";
	auto sections = [&](const QSharedPointer<CSbieIni>& ini) {
		QStringList names = { ini->GetName().toLower() };
		const QStringList templates = assignments && names.first() == changed
			? PendingRuleTemplates(ini, *assignments) : ini->GetTextList("Template", true);
		for (const QString& name : templates)
			names.append("template_" + name.trimmed().toLower());
		return names;
	};
	QStringList globals = sections(api->GetGlobalSettings());
	CSbieIni defaults("DefaultTemplates", api);
	for (const QString& name : defaults.GetTextList("Template", true))
		globals.append("template_" + name.trimmed().toLower());

	const auto boxes = api->GetAllBoxes();
	for (const CSandBoxPtr& box : boxes) {
		if (!box || !box->IsEnabled())
			continue;
		const QString boxName = box->GetName().toLower();
		if (changed != global && !changed.startsWith("template_") && changed != boxName)
			continue;
		const QStringList sources = sections(box) + globals;
		if (!sources.contains(changed))
			continue;

		int before = -1, after = -1;
		for (const QString& name : sources) {
			if (name != changed && !modes.contains(name)) {
				CSbieIni ini(name, api);
				modes.insert(name, GetUnscopedBoolConfig(ini.GetTextList(setting, name.startsWith("template_"))));
			}
			if (before < 0)
				before = name == changed ? previousMode : modes.value(name);
			if (after < 0)
				after = name == changed ? nextMode : modes.value(name);
			if (before >= 0 && after >= 0)
				break;
		}
		if (before != 1 || after == 1)
			continue;
		bool breakoutDisabled = box->GetBool("DisableBreakoutRules", false, true, true);
		if (disableBreakout >= 0 || assignments) {
			// Unchecking removes the setting, so a later source can still disable breakout.
			breakoutDisabled = false;
			for (const QString& name : sources) {
				int mode = disableBreakout ? 1 : -1;
				if (name != changed || disableBreakout < 0) {
					CSbieIni ini(name, api);
					mode = GetUnscopedBoolConfig(ini.GetTextList("DisableBreakoutRules", name.startsWith("template_")));
				}
				if (mode >= 0) {
					breakoutDisabled = mode == 1;
					break;
				}
			}
		}
		if (breakoutDisabled)
			continue;

		for (const QString& name : sources) {
			if (!targets.contains(name)) {
				CSbieIni ini(name, api);
				targets.insert(name, HasEnabledBreakoutTarget(ini, false));
			}
			if (targets.value(name))
				return QMessageBox::warning(parent, COptionsWindow::tr("Disable Force/Breakout rule extensions?"),
					COptionsWindow::tr("Some enabled Breakout rules specify a target sandbox. Disabling rule extensions will prevent these rules from routing applications to their target sandbox. Matching applications will remain in their original sandbox.\n\nDo you want to continue?"),
					QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
		}
	}
	return true;
}

}


bool COptionsWindow::ConfirmDisableGlobalRuleExtensions(QWidget* parent)
{
	// Unchecking the global setting removes the direct value.
	return ConfirmRuleExtensionsChange(parent, theAPI->GetGlobalSettings(), 1, -1, {}, {});
}

static constexpr int RuleHelpTypeRole = Qt::UserRole + 104;

void COptionsWindow::BindRuleHelp()
{
	m_pControlHelp->BindTree(ui.treeForced, [](QTreeWidgetItem* item) -> QString {
		switch (item->data(0, RuleHelpTypeRole).toInt()) {
		case eProcess: return "ForceProcess";
		case ePath: return "ForceFolder";
		case eParent: return "ForceChildren";
		default: return QString();
		}
	});
	m_pControlHelp->BindTree(ui.treeBreakout, [](QTreeWidgetItem* item) -> QString {
		switch (item->data(0, RuleHelpTypeRole).toInt()) {
		case eProcess: return "BreakoutProcess";
		case ePath: return "BreakoutFolder";
		case eText: return "BreakoutDocument";
		default: return QString();
		}
	});
}

void COptionsWindow::LoadForced()
{
	ui.treeForced->clear();

	foreach(const QString& Value, m_pBox->GetTextList("ForceProcess", m_Template))
		AddForcedEntry(Value, (int)eProcess);

	foreach(const QString& Value, m_pBox->GetTextList("ForceProcessDisabled", m_Template))
		AddForcedEntry(Value, (int)eProcess, true);

	foreach(const QString& Value, m_pBox->GetTextList("ForceChildren", m_Template))
		AddForcedEntry(Value, (int)eParent);

	foreach(const QString& Value, m_pBox->GetTextList("ForceChildrenDisabled", m_Template))
		AddForcedEntry(Value, (int)eParent, true);

	foreach(const QString& Value, m_pBox->GetTextList("ForceFolder", m_Template))
		AddForcedEntry(Value, (int)ePath);

	foreach(const QString& Value, m_pBox->GetTextList("ForceFolderDisabled", m_Template))
		AddForcedEntry(Value, (int)ePath, true);

	ui.chkDisableForced->setChecked(m_pBox->GetBool("DisableForceRules", false));

	ui.treeBreakout->clear();

	foreach(const QString& Value, m_pBox->GetTextList("BreakoutProcess", m_Template))
		AddBreakoutEntry(Value, (int)eProcess);

	foreach(const QString& Value, m_pBox->GetTextList("BreakoutProcessDisabled", m_Template))
		AddBreakoutEntry(Value, (int)eProcess, true);

	foreach(const QString& Value, m_pBox->GetTextList("BreakoutFolder", m_Template))
		AddBreakoutEntry(Value, (int)ePath);

	foreach(const QString& Value, m_pBox->GetTextList("BreakoutFolderDisabled", m_Template))
		AddBreakoutEntry(Value, (int)ePath, true);

	foreach(const QString& Value, m_pBox->GetTextList("BreakoutDocument", m_Template))
		AddBreakoutEntry(Value, (int)eText);

	foreach(const QString& Value, m_pBox->GetTextList("BreakoutDocumentDisabled", m_Template))
		AddBreakoutEntry(Value, (int)eText, true);

	{
		QSignalBlocker blocker(ui.chkUseForceBreakoutRuleExtensions);
		ui.chkUseForceBreakoutRuleExtensions->setTristate(true);
		int iLocal = COptionsWindow__GetBoolConfig(m_pBox->GetText("UseForceBreakoutRuleExtensions"));
		const auto localCount = m_pBox->GetTextList("UseForceBreakoutRuleExtensions", false).size();
		int iTemplate = GetUnscopedBoolConfig(m_pBox->GetTextList("UseForceBreakoutRuleExtensions", true).mid(localCount));
		int iGlobal = GetUnscopedBoolConfig(m_pBox->GetTextListTmpl("UseForceBreakoutRuleExtensions", "GlobalSettings"));
		bool bDefault = false;
		Qt::CheckState effectiveState = GetInheritedRuleExtensionsCheckState(m_pBox, bDefault);

		if (iLocal == -1)
			ui.chkUseForceBreakoutRuleExtensions->setCheckState(Qt::PartiallyChecked);
		else
			ui.chkUseForceBreakoutRuleExtensions->setCheckState(iLocal == 1 ? Qt::Checked : Qt::Unchecked);

		QStringList info;
		info.append(tr("Box: %1").arg(iLocal == -1 ? tr("use inherited") : (iLocal == 1 ? "y" : "n")));
		if (iTemplate != -1)
			info.append(tr("Template: %1").arg(iTemplate == 1 ? "y" : "n"));
		if (iGlobal != -1)
			info.append(tr("Global (including templates): %1").arg(iGlobal == 1 ? "y" : "n"));
		info.append(tr("Default: %1").arg(bDefault ? "y" : "n"));
		info.append(tr("Partial state means: use inherited value (Template -> Global -> Default)."));
		info.append(tr("Effective inherited value: %1").arg(effectiveState == Qt::Checked ? "y" : "n"));
		ui.chkUseForceBreakoutRuleExtensions->setToolTip(info.join("\r\n"));
		ui.chkUseForceBreakoutRuleExtensions->setProperty(kRuleExtensionsPrevStateProperty, (int)ui.chkUseForceBreakoutRuleExtensions->checkState());
	}
	{
		QSignalBlocker blocker(ui.chkBreakoutUseTargetDir);
		ui.chkBreakoutUseTargetDir->setTristate(true);
		int iLocal = GetUnscopedBoolConfig(m_pBox->GetTextList("BreakoutUseTargetDir", false));
		int iTemplate = GetTemplateBoolConfig(m_pBox, "BreakoutUseTargetDir");
		int iGlobal = GetGlobalBoolConfig(m_pBox, "BreakoutUseTargetDir");
		bool bDefault = false;
		int iEffective = iLocal == -1
			? GetEffectiveBoolConfig(m_pBox, "BreakoutUseTargetDir")
			: (iTemplate != -1 ? iTemplate : iGlobal);
		Qt::CheckState effectiveState = EffectiveBoolToCheckState(iEffective, bDefault);

		if (iLocal == -1)
			ui.chkBreakoutUseTargetDir->setCheckState(Qt::PartiallyChecked);
		else
			ui.chkBreakoutUseTargetDir->setCheckState(iLocal == 1 ? Qt::Checked : Qt::Unchecked);

		QStringList info;
		info.append(tr("Box: %1").arg(iLocal == -1 ? tr("use inherited") : (iLocal == 1 ? "y" : "n")));
		if (iTemplate != -1)
			info.append(tr("Template: %1").arg(iTemplate == 1 ? "y" : "n"));
		if (iGlobal != -1)
			info.append(tr("Global: %1").arg(iGlobal == 1 ? "y" : "n"));
		info.append(tr("Default: %1").arg(bDefault ? "y" : "n"));
		info.append(tr("Partial state means: use inherited value (Template -> Global -> Default)."));
		if (iTemplate == -1 && iGlobal == -1 && iEffective != -1)
			info.append(tr("Effective value includes applicable global and default templates."));
		info.append(tr("Effective inherited value: %1").arg(effectiveState == Qt::Checked ? "y" : "n"));
		ui.chkBreakoutUseTargetDir->setToolTip(info.join("\r\n"));
		ui.chkBreakoutUseTargetDir->setProperty(kBreakoutUseTargetDirPrevStateProperty,
			(int)ui.chkBreakoutUseTargetDir->checkState());
		ui.chkBreakoutUseTargetDir->setProperty(kBreakoutUseTargetDirInheritedStateProperty,
			(int)effectiveState);
	}
	ui.chkDisableBreakout->setChecked(m_pBox->GetBool("DisableBreakoutRules", false));

	LoadForcedTmpl();
	LoadBreakoutTmpl();
	RefreshRuleExtensionsDisplayForTree(ui.treeForced, false, IsRuleExtensionsEnabled());
	RefreshRuleExtensionsDisplayForTree(ui.treeBreakout, true, IsRuleExtensionsEnabled());

	m_ForcedChanged = false;
}

void COptionsWindow::LoadForcedTmpl(bool bUpdate)
{
	if (ui.chkShowForceTmpl->isChecked())
	{
		foreach(const QString& Template, m_pBox->GetTemplates())
		{
			foreach(const QString& Value, m_pBox->GetTextListTmpl("ForceProcess", Template))
				AddForcedEntry(Value, (int)eProcess, false, Template);

			foreach(const QString& Value, m_pBox->GetTextListTmpl("ForceChildren", Template))
				AddForcedEntry(Value, (int)eParent, false, Template);

			foreach(const QString& Value, m_pBox->GetTextListTmpl("ForceFolder", Template))
				AddForcedEntry(Value, (int)ePath, false, Template);
		}
	}
	else if (bUpdate)
	{
		for (int i = 0; i < ui.treeForced->topLevelItemCount(); )
		{
			QTreeWidgetItem* pItem = ui.treeForced->topLevelItem(i);
			int Type = pItem->data(0, Qt::UserRole).toInt();
			if (Type == (int)eTemplate) {
				delete pItem;
				continue; // entry from template
			}
			i++;
		}
	}
}

void COptionsWindow::LoadBreakoutTmpl(bool bUpdate)
{
	if (ui.chkShowBreakoutTmpl->isChecked())
	{
		foreach(const QString& Template, m_pBox->GetTemplates())
		{
			foreach(const QString& Value, m_pBox->GetTextListTmpl("BreakoutProcess", Template))
				AddBreakoutEntry(Value, (int)eProcess, false, Template);

			foreach(const QString& Value, m_pBox->GetTextListTmpl("BreakoutFolder", Template))
				AddBreakoutEntry(Value, (int)ePath, false, Template);

			foreach(const QString& Value, m_pBox->GetTextListTmpl("BreakoutDocument", Template))
				AddBreakoutEntry(Value, (int)eText, false, Template);
		}
	}
	else if (bUpdate)
	{
		for (int i = 0; i < ui.treeBreakout->topLevelItemCount(); )
		{
			QTreeWidgetItem* pItem = ui.treeBreakout->topLevelItem(i);
			int Type = pItem->data(0, Qt::UserRole).toInt();
			if (Type == (int)eTemplate) {
				delete pItem;
				continue; // entry from template
			}
			i++;
		}
	}
}

void COptionsWindow::AddForcedEntry(const QString& Name, int type, bool disabled, const QString& Template)
{
	RuleExtensionsUi ext = ParseRuleExtensionsForUi(Name);
	QString baseRule = ext.baseRule;
	if (baseRule.isEmpty())
		baseRule = Name;

	QTreeWidgetItem* pItem = new CRuleTreeItem();
	if (!Template.isEmpty())
		pItem->setData(0, COptionsWindow::PendingItemTemplateRole, true);
	pItem->setCheckState(0, disabled ? Qt::Unchecked : Qt::Checked);
	QString Type;
	switch (type)
	{
	case eProcess: Type = tr("Process"); break;
	case ePath: Type = tr("Folder"); break;
	case eParent: Type = tr("Children"); break;
	}
	pItem->setText(0, Type + (Template.isEmpty() ? "" : (" (" + Template + ")")));
	pItem->setData(0, RuleHelpTypeRole, type);
	pItem->setData(0, Qt::UserRole, Template.isEmpty() ? type : (int)eTemplate);
	pItem->setData(0, kRuleActualTypeRole, type);
	SetProgramItem(baseRule, pItem, 1);
	pItem->setData(1, kRuleOriginalRuleRole, Name);
	ApplyRuleExtensionsToItem(pItem, false, type, ext, IsRuleExtensionsEnabled());
	pItem->setFlags(pItem->flags() | Qt::ItemIsEditable);
	ui.treeForced->addTopLevelItem(pItem);
}

void COptionsWindow::AddBreakoutEntry(const QString& Name, int type, bool disabled, const QString& Template)
{
	RuleExtensionsUi ext = ParseRuleExtensionsForUi(Name);
	QString baseRule = ext.baseRule;
	if (baseRule.isEmpty())
		baseRule = Name;

	QTreeWidgetItem* pItem = new CRuleTreeItem();
	if (!Template.isEmpty())
		pItem->setData(0, COptionsWindow::PendingItemTemplateRole, true);
	pItem->setCheckState(0, disabled ? Qt::Unchecked : Qt::Checked);
	QString Type;
	switch (type)
	{
	case eProcess: Type = tr("Process"); break;
	case ePath: Type = tr("Folder"); break;
	case eText: Type = tr("Document"); break;
	}
	pItem->setText(0, Type + (Template.isEmpty() ? "" : (" (" + Template + ")")));

	pItem->setData(0, RuleHelpTypeRole, type);
	pItem->setData(0, Qt::UserRole, Template.isEmpty() ? type : (int)eTemplate);
	pItem->setData(0, kRuleActualTypeRole, type);
	SetProgramItem(baseRule, pItem, 1, QString(), type == eProcess);
	pItem->setData(1, kRuleOriginalRuleRole, Name);
	ApplyRuleExtensionsToItem(pItem, true, type, ext, IsRuleExtensionsEnabled());
	pItem->setFlags(pItem->flags() | Qt::ItemIsEditable);
	ui.treeBreakout->addTopLevelItem(pItem);
}

void COptionsWindow::SaveForced()
{
	bool useRuleExtensions = IsRuleExtensionsEnabled();

	QStringList ForceProcess;
	QStringList ForceProcessDisabled;
	QStringList ForceChildren;
	QStringList ForceChildrenDisabled;
	QStringList ForceFolder;
	QStringList ForceFolderDisabled;

	for (int i = 0; i < ui.treeForced->topLevelItemCount(); i++)
	{
		QTreeWidgetItem* pItem = ui.treeForced->topLevelItem(i);
		int Type = pItem->data(0, Qt::UserRole).toInt();
		if (Type == (int)eTemplate)
			continue; // entry from template

		QString RuleValue = BuildRuleWithExtensionsFromItem(pItem, false, Type, useRuleExtensions);

		if (pItem->checkState(0) == Qt::Checked) {
			switch (Type) {
			case eProcess:	ForceProcess.append(RuleValue); break;
			case eParent:	ForceChildren.append(RuleValue); break;
			case ePath:		ForceFolder.append(RuleValue); break;
			}
		}
		else {
			switch (Type) {
			case eProcess:	ForceProcessDisabled.append(RuleValue); break;
			case eParent:	ForceChildrenDisabled.append(RuleValue); break;
			case ePath:		ForceFolderDisabled.append(RuleValue); break;
			}
		}
	}

	WriteTextList("ForceProcess", ForceProcess);
	WriteTextList("ForceProcessDisabled", ForceProcessDisabled);
	WriteTextList("ForceChildren", ForceChildren);
	WriteTextList("ForceChildrenDisabled", ForceChildrenDisabled);
	WriteTextList("ForceFolder", ForceFolder);
	WriteTextList("ForceFolderDisabled", ForceFolderDisabled);

	WriteAdvancedCheck(ui.chkDisableForced, "DisableForceRules", "y", "");


	QStringList BreakoutProcess;
	QStringList BreakoutProcessDisabled;
	QStringList BreakoutFolder;
	QStringList BreakoutFolderDisabled;
	QStringList BreakoutDocument;
	QStringList BreakoutDocumentDisabled;

	for (int i = 0; i < ui.treeBreakout->topLevelItemCount(); i++)
	{
		QTreeWidgetItem* pItem = ui.treeBreakout->topLevelItem(i);
		int Type = pItem->data(0, Qt::UserRole).toInt();
		if (Type == (int)eTemplate)
			continue; // entry from template

		QString RuleValue = BuildRuleWithExtensionsFromItem(pItem, true, Type, useRuleExtensions);

		if (pItem->checkState(0) == Qt::Checked) {
			switch (Type) {
			case eProcess:	BreakoutProcess.append(RuleValue); break;
			case ePath: BreakoutFolder.append(RuleValue); break;
			case eText: BreakoutDocument.append(RuleValue); break;
			}
		}
		else {
			switch (Type) {
			case eProcess:	BreakoutProcessDisabled.append(RuleValue); break;
			case ePath: BreakoutFolderDisabled.append(RuleValue); break;
			case eText: BreakoutDocumentDisabled.append(RuleValue); break;
			}
		}
	}

	WriteTextList("BreakoutProcess", BreakoutProcess);
	WriteTextList("BreakoutProcessDisabled", BreakoutProcessDisabled);
	WriteTextList("BreakoutFolder", BreakoutFolder);
	WriteTextList("BreakoutFolderDisabled", BreakoutFolderDisabled);
	WriteTextList("BreakoutDocument", BreakoutDocument);
	WriteTextList("BreakoutDocumentDisabled", BreakoutDocumentDisabled);
	WriteAdvancedCheck(ui.chkDisableBreakout, "DisableBreakoutRules", "y", "");
	if (ui.chkBreakoutUseTargetDir->isEnabled()) {
		SB_STATUS status;
		if (ui.chkBreakoutUseTargetDir->checkState() == Qt::PartiallyChecked)
			status = ClearUnscopedBoolConfig(m_pBox, "BreakoutUseTargetDir");
		else
			status = m_pBox->SetBoolSafe("BreakoutUseTargetDir", ui.chkBreakoutUseTargetDir->checkState() == Qt::Checked);
		if (!status)
			throw status;
	}
	{
		SB_STATUS status;
		if (ui.chkUseForceBreakoutRuleExtensions->checkState() == Qt::PartiallyChecked)
			status = m_pBox->DelValue("UseForceBreakoutRuleExtensions");
		else
			status = m_pBox->SetText("UseForceBreakoutRuleExtensions", ui.chkUseForceBreakoutRuleExtensions->checkState() == Qt::Checked ? "y" : "n");
		if (!status)
			throw status;
	}

	m_ForcedChanged = false;
}

bool COptionsWindow::IsRuleExtensionsEnabled() const
{
	Qt::CheckState state = ui.chkUseForceBreakoutRuleExtensions->checkState();
	if (state == Qt::Checked)
		return true;
	if (state == Qt::Unchecked)
		return false;
	return GetInheritedRuleExtensionsCheckState(m_pBox, false,
		m_TemplatesChanged && !m_Template ? &m_BoxTemplates : nullptr) == Qt::Checked;
}

void COptionsWindow::OnRuleExtensionsToggled(int state)
{
	Qt::CheckState checkState = static_cast<Qt::CheckState>(state);
	Qt::CheckState previousState = static_cast<Qt::CheckState>(ui.chkUseForceBreakoutRuleExtensions->property(kRuleExtensionsPrevStateProperty).toInt());
	if (!ui.chkUseForceBreakoutRuleExtensions->property(kRuleExtensionsPrevStateProperty).isValid())
		previousState = checkState;

	const QStringList* assignments = m_TemplatesChanged && !m_Template ? &m_BoxTemplates : nullptr;
	const bool inheritedEnabled = (previousState == Qt::PartiallyChecked || checkState == Qt::PartiallyChecked)
		&& GetInheritedRuleExtensionsCheckState(m_pBox, false, assignments) == Qt::Checked;
	if (previousState == Qt::PartiallyChecked && checkState == Qt::Checked && inheritedEnabled) {
		QSignalBlocker blocker(ui.chkUseForceBreakoutRuleExtensions);
		checkState = Qt::Unchecked;
		ui.chkUseForceBreakoutRuleExtensions->setCheckState(checkState);
	}

	// Use the same inherited value for the click and the warning. A template's
	// effective mode still depends on each sandbox that uses it.
	auto effectiveMode = [this, inheritedEnabled](Qt::CheckState value) {
		if (value == Qt::PartiallyChecked)
			return m_Template ? -1 : (inheritedEnabled ? 1 : 0);
		return value == Qt::Checked ? 1 : 0;
	};
	const int previousMode = effectiveMode(previousState);
	const int nextMode = effectiveMode(checkState);
	if (previousMode != 0 && nextMode != 1 && previousMode != nextMode) {
		bool hasTarget = false;
		for (int i = 0; i < ui.treeBreakout->topLevelItemCount(); ++i) {
			QTreeWidgetItem* item = ui.treeBreakout->topLevelItem(i);
			if (item->data(0, Qt::UserRole).toInt() != eTemplate && item->checkState(0) == Qt::Checked
				&& !item->data(1, Qt::UserRole).toString().trimmed().isEmpty()
				&& !item->data(kRuleTargetBoxColumn, Qt::UserRole).toString().trimmed().isEmpty()) {
				hasTarget = true;
				break;
			}
		}
		if (!m_Template && !assignments && !hasTarget)
			hasTarget = HasEnabledBreakoutTarget(*m_pBox, true);
		int disabled = ui.chkDisableBreakout->isChecked() ? 1 : 0;
		if (ui.chkDisableBreakout->isChecked() == m_pBox->GetBool("DisableBreakoutRules", false))
			disabled = -1;
		if (!ConfirmRuleExtensionsChange(this, m_pBox, previousMode, nextMode, {},
				{ { m_pBox->GetName().toLower(), hasTarget } }, disabled, assignments)) {
			QSignalBlocker blocker(ui.chkUseForceBreakoutRuleExtensions);
			ui.chkUseForceBreakoutRuleExtensions->setCheckState(previousState);
			ui.chkUseForceBreakoutRuleExtensions->setProperty(kRuleExtensionsPrevStateProperty, (int)previousState);
			return;
		}
	}

	if (checkState == Qt::Checked) {
		QMessageBox::StandardButton choice = QMessageBox::warning(
			this,
			"Sandboxie-Plus",
			tr("Enabling Force/Breakout rule extensions changes how Force* and Breakout* rules are parsed for sandboxed and unsandboxed launches.\n\n"
			   "Use this only if you understand Priority, Recursive, and TargetBox semantics.\n\n"
			   "Click Help to open the documentation page for this setting.\n\n"
			   "Do you want to enable rule extensions?"),
			QMessageBox::Yes | QMessageBox::No | QMessageBox::Help,
			QMessageBox::No);

		if (choice == QMessageBox::Help) {
			theGUI->OpenUrl("sbie://docs/UseForceBreakoutRuleExtensions");
			QSignalBlocker blocker(ui.chkUseForceBreakoutRuleExtensions);
			ui.chkUseForceBreakoutRuleExtensions->setCheckState(previousState);
			ui.chkUseForceBreakoutRuleExtensions->setProperty(kRuleExtensionsPrevStateProperty, (int)previousState);
			return;
		}

		if (choice != QMessageBox::Yes)
		{
			QSignalBlocker blocker(ui.chkUseForceBreakoutRuleExtensions);
			ui.chkUseForceBreakoutRuleExtensions->setCheckState(previousState);
			ui.chkUseForceBreakoutRuleExtensions->setProperty(kRuleExtensionsPrevStateProperty, (int)previousState);
			return;
		}
	}

	OnForcedChanged();
	{
		bool useRuleExtensions = IsRuleExtensionsEnabled();

		RefreshRuleExtensionsDisplayForTree(ui.treeForced, false, useRuleExtensions);
		RefreshRuleExtensionsDisplayForTree(ui.treeBreakout, true, useRuleExtensions);
	}

	ui.chkUseForceBreakoutRuleExtensions->setProperty(kRuleExtensionsPrevStateProperty, (int)ui.chkUseForceBreakoutRuleExtensions->checkState());
}

void COptionsWindow::OnBreakoutUseTargetDirToggled(int state)
{
	Qt::CheckState checkState = static_cast<Qt::CheckState>(state);
	QVariant previousValue = ui.chkBreakoutUseTargetDir->property(kBreakoutUseTargetDirPrevStateProperty);
	Qt::CheckState previousState = static_cast<Qt::CheckState>(previousValue.toInt());
	if (!previousValue.isValid())
		previousState = checkState;
	QVariant inheritedValue = ui.chkBreakoutUseTargetDir->property(kBreakoutUseTargetDirInheritedStateProperty);
	Qt::CheckState inheritedState = static_cast<Qt::CheckState>(inheritedValue.toInt());
	if (!inheritedValue.isValid())
		inheritedState = GetInheritedBreakoutUseTargetDirState(m_pBox, false);

	if (previousState == Qt::PartiallyChecked && checkState == Qt::Checked
		&& inheritedState == Qt::Checked) {
		QSignalBlocker blocker(ui.chkBreakoutUseTargetDir);
		ui.chkBreakoutUseTargetDir->setCheckState(Qt::Unchecked);
		ui.chkBreakoutUseTargetDir->setProperty(kBreakoutUseTargetDirPrevStateProperty, (int)Qt::Unchecked);
		OnForcedChanged();
		return;
	}

	OnForcedChanged();
	ui.chkBreakoutUseTargetDir->setProperty(kBreakoutUseTargetDirPrevStateProperty, (int)checkState);
}

void COptionsWindow::OnForceProg()
{
	QString Value = SelectProgram();
	if (Value.isEmpty())
		return;
	if (!CheckForcedItem(Value, (int)eProcess))
		return;
	AddForcedEntry(Value, (int)eProcess);
	OnForcedChanged();
}

// Returns true if the rule (before optional |TargetBox suffix) ends with only a
// wildcard or wildcard+extension, indicating a potentially broad match pattern.
static bool IsBreakoutRuleBroad(const QString& Value)
{
	QString RulePart = Value.split("|").first();
	QString BaseName = RulePart.contains("\\") ? RulePart.split("\\").last() : RulePart;
	return BaseName.startsWith("*");
}

static bool ConfirmForceBreakoutRuleEdit(QWidget* editor, const QString& previousValue,
	const QString& value, const QString& baseRule, const QString& recursive, int type,
	bool breakout, bool ruleEdit)
{
	if (editor->property("forceBreakoutCommitted").toBool())
		return false;
	editor->setProperty("forceBreakoutCommitted", true);
	if (previousValue == value)
		return true;

	QStringList warnings;
	if (type == COptionsWindow::ePath && IsRecursiveFolderRuleMissingTerminalWildcard(baseRule, recursive))
		warnings.append(COptionsWindow::tr("The recursive folder rule \"%1\" does not end with a wildcard. "
			"Review whether this pattern and its recursive setting are intended. This advisory does not mean the rule cannot match.")
			.arg(baseRule));
	if (ruleEdit && breakout && (type == COptionsWindow::eProcess || type == COptionsWindow::ePath)
		&& IsBreakoutRuleBroad(baseRule))
		warnings.append(COptionsWindow::tr("The breakout rule \"%1\" uses a broad wildcard pattern and may cause unintended processes to break out of the sandbox.")
			.arg(baseRule));
	return warnings.isEmpty() || QMessageBox::warning(editor->window(), COptionsWindow::tr("Sandboxie-Plus"),
		warnings.join("\n\n") + "\n\n" + COptionsWindow::tr("Keep this change? Cancel keeps the previous entry."),
		QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Ok;
}

static bool ConfirmOptionsForceRuleEdit(QWidget* editor, const QModelIndex& index,
	const QString& value, bool breakout)
{
	bool ruleEdit = index.column() == 1;
	QString baseRule = ruleEdit ? value : index.sibling(index.row(), 1).data(Qt::UserRole).toString();
	QString recursive = ruleEdit ? index.sibling(index.row(), kRuleRecursiveColumn).data(Qt::UserRole).toString() : value;
	int type = index.sibling(index.row(), 0).data(Qt::UserRole).toInt();
	return ConfirmForceBreakoutRuleEdit(editor, index.data(Qt::UserRole).toString(), value,
		baseRule, recursive, type, breakout, ruleEdit);
}

void COptionsWindow::OnBreakoutProg()
{
	QString Value = SelectProgram();
	if (Value.isEmpty())
		return;
	if (IsBreakoutRuleBroad(Value)) {
		if (QMessageBox::warning(this, "Sandboxie-Plus",
			tr("The specified BreakoutProcess rule \"%1\" uses a broad wildcard pattern and may cause unintended processes to break out of the sandbox.\nAre you sure you want to add this rule?").arg(Value),
			QDialogButtonBox::Yes, QDialogButtonBox::No) != QDialogButtonBox::Yes)
			return;
	}
	AddBreakoutEntry(Value, (int)eProcess);
	OnForcedChanged();
}

void COptionsWindow::OnForceBrowseProg()
{
	QString Value = QFileDialog::getOpenFileName(this, tr("Select Executable File"), "", tr("Executable Files (*.exe)"));
	if (Value.isEmpty())
		return;
	if (!CheckForcedItem(Value, (int)eProcess))
		return;
	AddForcedEntry(Split2(Value, "/", true).second, (int)eProcess);
	OnForcedChanged();
}

void COptionsWindow::OnBreakoutBrowse()
{
	QString Value = QFileDialog::getOpenFileName(this, tr("Select Executable File"), "", tr("Executable Files (*.exe)"));
	if (Value.isEmpty())
		return;
	AddBreakoutEntry(Split2(Value, "/", true).second, (int)eProcess);
	OnForcedChanged();
}

void COptionsWindow::OnForceChild()
{
	QString Value = SelectProgram();
	if (Value.isEmpty())
		return;
	if (!CheckForcedItem(Value, (int)eParent))
		return;
	AddForcedEntry(Value, (int)eParent);
	OnForcedChanged();
}

void COptionsWindow::OnForceBrowseChild()
{
	QString Value = QFileDialog::getOpenFileName(this, tr("Select Executable File"), "", tr("Executable Files (*.exe)"));
	if (Value.isEmpty())
		return;
	if (!CheckForcedItem(Value, (int)eParent))
		return;
	AddForcedEntry(Split2(Value, "/", true).second, (int)eParent);
	OnForcedChanged();
}

void COptionsWindow::OnForceDir()
{
	QString Value = QFileDialog::getExistingDirectory(this, tr("Select Directory")).replace("/", "\\");
	if (Value.isEmpty())
		return;
	if (!CheckForcedItem(Value, (int)ePath))
		return;
	AddForcedEntry(Value, (int)ePath);
	OnForcedChanged();
}

void COptionsWindow::OnBreakoutDir()
{
	QString Value = QFileDialog::getExistingDirectory(this, tr("Select Directory")).replace("/", "\\");
	if (Value.isEmpty())
		return;
	AddBreakoutEntry(Value, (int)ePath);
	OnForcedChanged();
}

void COptionsWindow::OnBreakoutDoc()
{
	QString Value = QFileDialog::getExistingDirectory(this, tr("Select Document Directory")).replace("/", "\\");
	if (Value.isEmpty())
		return;

	QString Ext = QInputDialog::getText(this, "Sandboxie-Plus", tr("Please enter Document File Extension."));
	if (Ext.isEmpty())
		return;
	
	if (Ext.left(1) == ".")
		Ext.prepend("*");
	else if (Ext.left(1) != "*")
		Ext.prepend("*.");

	if (Ext.right(1) == "*") {
		QMessageBox::warning(this, "Sandboxie-Plus", tr("For security reasons it is not permitted to create entirely wildcard BreakoutDocument presets."));
		return;
	}
	QStringList BannedExt = QString(// from: https://learn.microsoft.com/en-us/troubleshoot/developer/browsers/security-privacy/information-about-the-unsafe-file-list
		"*.ade;*.adp;*.app;*.asp;*.bas;*.bat;*.cer;*.chm;*.cmd;*.cnt;*.com;*.cpl;*.crt;*.csh;*.der;*.exe;*.fxp;*.gadget;*.grp;*.hlp;*.hpj;*.hta;"
		"*.img;*.inf;*.ins;*.iso;*.isp;*.its;*.js;*.jse;*.ksh;*.lnk;*.mad;*.maf;*.mag;*.mam;*.maq;*.mar;*.mas;*.mat;*.mau;*.mav;*.maw;*.mcf;*.mda;"
		"*.mdb;*.mde;*.mdt;*.mdw;*.mdz;*.msc;*.msh;*.msh1;*.msh1xml;*.msh2;*.msh2xml;*.mshxml;*.msi;*.msp;*.mst;*.msu;*.ops;*.pcd;*.pif;*.pl;*.plg;"
		"*.prf;*.prg;*.printerexport;*.ps1;*.ps1xml;*.ps2;*.ps2xml;*.psc1;*.psc2;*.psd1;*.psm1;*.pst;*.reg;*.scf;*.scr;*.sct;*.shb;*.shs;*.theme;"
		"*.tmp;*.url;*.vb;*.vbe;*.vbp;*.vbs;*.vhd;*.vhdx;*.vsmacros;*.vsw;*.webpnp;*.ws;*.wsc;*.wsf;*.wsh;*.xnk").split(";");
	if (BannedExt.contains(Ext.toLower())) {
		QMessageBox::warning(this, "Sansboxie-Plus", tr("For security reasons the specified extension %1 should not be broken out.").arg(Ext));
		// bypass security by holding down Ctr+Alt
		if ((QGuiApplication::queryKeyboardModifiers() & (Qt::AltModifier | Qt::ControlModifier)) != (Qt::AltModifier | Qt::ControlModifier))
			return;
	}

	Value += "\\" + Ext;

	AddBreakoutEntry(Value, (int)eText);
	OnForcedChanged();
}

void COptionsWindow::OnDelForce()
{
	DeleteAccessEntry(ui.treeForced->currentItem());
	OnForcedChanged();
}

void COptionsWindow::OnDelBreakout()
{
	DeleteAccessEntry(ui.treeBreakout->currentItem());
	OnForcedChanged();
}

void COptionsWindow::OnForcedChanged()
{
	m_ForcedChanged = true; 
	OnOptChanged();
}

bool COptionsWindow::CheckForcedItem(const QString& Value, int type)
{
	bool bDangerous = false;

	QString winPath = QString::fromUtf8(qgetenv("SystemRoot"));

	if (type == eProcess || type == eParent)
	{
		if (Value.compare("explorer.exe", Qt::CaseInsensitive) == 0 || Value.compare(winPath + "\\explorer.exe", Qt::CaseInsensitive) == 0)
			bDangerous = true;
		else if (Value.compare("taskmgr.exe", Qt::CaseInsensitive) == 0 || Value.compare(winPath + "\\system32\\taskmgr.exe", Qt::CaseInsensitive) == 0)
			bDangerous = true;
		else if (Value.contains("sbiesvc.exe", Qt::CaseInsensitive))
			bDangerous = true;
		else if (Value.contains("sandman.exe", Qt::CaseInsensitive))
			bDangerous = true;
	}
	else if (type == ePath)
	{
		if (Value.compare(winPath.left(3), Qt::CaseInsensitive) == 0)
			bDangerous = true; // SystemDrive (C:\)
		else if (Value.compare(winPath, Qt::CaseInsensitive) == 0)
			bDangerous = true; // SystemRoot (C:\Windows)
		else if (Value.left(winPath.length() + 1).compare(winPath + "\\", Qt::CaseInsensitive) == 0)
			bDangerous = true; // sub path of C:\Windows
	}

	if (bDangerous && QMessageBox::warning(this, "Sandboxie-Plus", tr("Forcing the specified entry will most likely break Windows, are you sure you want to proceed?")
		, QDialogButtonBox::Yes, QDialogButtonBox::No) != QDialogButtonBox::Yes)
		return false;
	return true;
}

void COptionsWindow::OnForcedChanged(QTreeWidgetItem *pItem, int Column)
{
	if (Column == 0) {
		QString Value = pItem->data(1, Qt::UserRole).toString();
		if (pItem->checkState(0) == Qt::Checked && !CheckForcedItem(Value, pItem->data(0, Qt::UserRole).toInt()))
			pItem->setCheckState(0, Qt::Unchecked);
	}

	if (Column == 1 || Column == kRulePriorityColumn || Column == kRuleRecursiveColumn || Column == kRuleTargetBoxColumn) {
		RefreshRuleExtensionTooltipsForItem(pItem, false, IsRuleExtensionsEnabled());
	}
	OnForcedChanged();
}

void COptionsWindow::OnBreakoutChanged(QTreeWidgetItem *pItem, int Column)
{
	if (Column == 1 || Column == kRulePriorityColumn || Column == kRuleRecursiveColumn || Column == kRuleTargetBoxColumn) {
		RefreshRuleExtensionTooltipsForItem(pItem, true, IsRuleExtensionsEnabled());
	}
	OnForcedChanged();
}
