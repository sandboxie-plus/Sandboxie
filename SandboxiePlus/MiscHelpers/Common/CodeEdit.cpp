#include "stdafx.h"
#include "CodeEdit.h"
#include <QStyledItemDelegate>
#include <QGuiApplication>
#include <QScreen>
#include <QTextDocument>
#include <QAbstractTextDocumentLayout>
#include <QTextBlock>
#include <QPainter>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QVariant>
#include <QtMath>


#define TAB_SPACES "   "

enum class PopupTooltipPlacement {
	Unset = -1,
	Right,
	Left,
	Below,
	Above
};

static constexpr const char* kPopupTooltipPlacementProperty = "_sbiePopupTooltipPlacement";
static constexpr int kTooltipPointOffset = 32;

CCodeEdit::AutoCompletionMode CCodeEdit::s_autoCompletionMode = AutoCompletionMode::Disabled;
QMutex CCodeEdit::s_autoCompletionModeMutex;
QList<CCodeEdit*> CCodeEdit::s_instances;
QMutex CCodeEdit::s_instancesMutex;

bool CCodeEdit::s_fuzzyCacheLoggingEnabled = false;
bool CCodeEdit::s_tokenCacheLoggingEnabled = false;

int CCodeEdit::s_popupTooltipsMode = Qt::Checked;
bool CCodeEdit::s_fuzzyMatchingEnabled = true;

int CCodeEdit::s_minFuzzyPrefixLength = 2;
int CCodeEdit::s_maxFuzzyPrefixLength = 32;

class CompletionItemDelegate : public QStyledItemDelegate {
public:
	CompletionItemDelegate(const std::function<QString(const QString&)>& tooltipCallback, QObject* parent = nullptr)
		: QStyledItemDelegate(parent), m_tooltipCallback(tooltipCallback) {
	}

	static void ResetPopupTooltipPlacement(QAbstractItemView* view)
	{
		if (view)
			view->setProperty(kPopupTooltipPlacementProperty, QVariant());
	}

	static QPoint ComputePopupTooltipPosition(QAbstractItemView* view, const QModelIndex& index,
		const QPoint& fallbackGlobalPos, const QString& tooltipText)
	{
		if (!view || !index.isValid())
			return fallbackGlobalPos;

		const QRect itemRect = view->visualRect(index);
		if (!itemRect.isValid())
			return fallbackGlobalPos;

		const QRect popupGlobalRect(view->mapToGlobal(QPoint(0, 0)), view->size());
		const QScreen* screen = QGuiApplication::screenAt(fallbackGlobalPos);
		if (!screen)
			screen = QGuiApplication::primaryScreen();
		const QRect available = screen ? screen->availableGeometry() : QRect();

		const int margin = 8;
		const int tooltipPadding = 16;
		QTextDocument document;
		document.setDefaultFont(QToolTip::font());
		document.setHtml(tooltipText);
		// Keep the intrinsic rich-text width so side-fit checks stay conservative.
		const QSize tooltipSize = QSize(
			qMax(240, qCeil(document.size().width()) + tooltipPadding),
			qMax(32, qCeil(document.size().height()) + tooltipPadding));
		auto clampCoordinate = [](int value, int minimum, int maximum) {
			return maximum >= minimum ? qBound(minimum, value, maximum) : minimum;
		};
		const int popupTop = popupGlobalRect.top();
		const int tooltipY = available.isValid()
			? clampCoordinate(popupTop, available.top(), available.bottom() - tooltipSize.height() + 1)
			: popupTop;

		const int rightX = popupGlobalRect.right() + 1 + margin;
		const int leftX = popupGlobalRect.left() - margin - kTooltipPointOffset - tooltipSize.width();
		const int belowY = popupGlobalRect.bottom() + 1 + margin;
		const int aboveY = popupGlobalRect.top() - margin - tooltipSize.height();
		const bool rightFits = !available.isValid()
			|| rightX + kTooltipPointOffset + tooltipSize.width() <= available.right() + 1;
		const bool leftFits = !available.isValid() || leftX >= available.left();
		const int belowRoom = available.isValid() ? available.bottom() - belowY + 1 : INT_MAX;
		const int aboveRoom = available.isValid() ? aboveY + tooltipSize.height() - available.top() : INT_MAX;

		PopupTooltipPlacement placement = PopupTooltipPlacement::Unset;
		bool hasStoredPlacement = false;
		const QVariant storedPlacement = view->property(kPopupTooltipPlacementProperty);
		if (storedPlacement.isValid()) {
			bool ok = false;
			const int value = storedPlacement.toInt(&ok);
			if (ok && value >= static_cast<int>(PopupTooltipPlacement::Right)
				&& value <= static_cast<int>(PopupTooltipPlacement::Above)) {
				placement = static_cast<PopupTooltipPlacement>(value);
				hasStoredPlacement = true;
			}
		}

		const bool belowFits = !available.isValid()
			|| belowY + kTooltipPointOffset + tooltipSize.height() <= available.bottom() + 1;
		const bool aboveFits = !available.isValid() || aboveY >= available.top();
		auto chooseVerticalPlacement = [&]() {
			if (belowFits)
				return PopupTooltipPlacement::Below;
			if (aboveFits)
				return PopupTooltipPlacement::Above;
			return belowRoom >= aboveRoom ? PopupTooltipPlacement::Below : PopupTooltipPlacement::Above;
		};
		auto storePlacement = [&]() {
			view->setProperty(kPopupTooltipPlacementProperty, static_cast<int>(placement));
		};

		if (!hasStoredPlacement) {
			// Select one placement for the completion popup and retain it across
			// refreshes so tooltip width or selection changes do not flip its side.
			if (rightFits)
				placement = PopupTooltipPlacement::Right;
			else if (leftFits)
				placement = PopupTooltipPlacement::Left;
			else
				placement = chooseVerticalPlacement();
			storePlacement();
		}
		else if (placement == PopupTooltipPlacement::Right && !rightFits) {
			if (belowFits || aboveFits) {
				placement = chooseVerticalPlacement();
				storePlacement();
			}
			else if (leftFits) {
				placement = PopupTooltipPlacement::Left;
				storePlacement();
			}
		}
		else if (placement == PopupTooltipPlacement::Left && !leftFits) {
			if (belowFits || aboveFits) {
				placement = chooseVerticalPlacement();
				storePlacement();
			}
			else if (rightFits) {
				placement = PopupTooltipPlacement::Right;
				storePlacement();
			}
		}
		else if (placement == PopupTooltipPlacement::Below && !belowFits) {
			if (aboveFits)
				placement = PopupTooltipPlacement::Above;
			else if (rightFits)
				placement = PopupTooltipPlacement::Right;
			else if (leftFits)
				placement = PopupTooltipPlacement::Left;
			if (placement != PopupTooltipPlacement::Below)
				storePlacement();
		}
		else if (placement == PopupTooltipPlacement::Above && !aboveFits) {
			if (belowFits)
				placement = PopupTooltipPlacement::Below;
			else if (rightFits)
				placement = PopupTooltipPlacement::Right;
			else if (leftFits)
				placement = PopupTooltipPlacement::Left;
			if (placement != PopupTooltipPlacement::Above)
				storePlacement();
		}

		switch (placement) {
		case PopupTooltipPlacement::Right:
			return QPoint(rightX, tooltipY);
		case PopupTooltipPlacement::Left:
			return QPoint(leftX, tooltipY);
		case PopupTooltipPlacement::Below:
			return QPoint(available.isValid()
				? clampCoordinate(popupGlobalRect.left(), available.left(),
					available.right() - tooltipSize.width() + 1)
				: popupGlobalRect.left(), belowY);
		case PopupTooltipPlacement::Above:
			return QPoint(available.isValid()
				? clampCoordinate(popupGlobalRect.left(), available.left(),
					available.right() - tooltipSize.width() + 1)
				: popupGlobalRect.left(), aboveY - kTooltipPointOffset);
		default:
			break;
		}

		return fallbackGlobalPos;
	}

	bool helpEvent(QHelpEvent* event, QAbstractItemView* view,
		const QStyleOptionViewItem& option, const QModelIndex& index) override {
		if (event->type() == QEvent::ToolTip) {
			// Check if popup tooltips are disabled (Qt::Unchecked)
			if (CCodeEdit::GetPopupTooltipsEnabled() == Qt::Unchecked)
				return false; // Skip tooltips if disabled globally

			if (index.isValid() && m_tooltipCallback) {
				QString completionText = index.data().toString();
				// Use the callback instead of direct CIniHighlighter call
				QString tooltipText = m_tooltipCallback(completionText);
				if (!tooltipText.isEmpty()) {
					const QPoint tooltipPos = ComputePopupTooltipPosition(view, index, event->globalPos(), tooltipText);
					QToolTip::showText(tooltipPos, tooltipText, view);
					return true;
				}
				else {
					QToolTip::hideText();
				}
			}
		}
		return QStyledItemDelegate::helpEvent(event, view, option, index);
	}

private:
	std::function<QString(const QString&)> m_tooltipCallback;
};

// Anonymous namespace helpers for fuzzy matching
namespace {
	constexpr int POS_UNKNOWN = std::numeric_limits<int>::max();
	static constexpr int kCompletionTypingDebounceMs = 150;
	static constexpr int kCompletionTypingDebounceStepMs = 50;
	static constexpr int kCompletionBurstDebounceMs = 300;
	static constexpr int kCompletionDeletionDebounceMs = 350;
	static constexpr int kCompletionTypingBurstIdleMs = 500;

	// Compute Damerau-Levenshtein distance for strings that are already normalized.
	static int DamerauLevenshteinNormalized(const QString& a, const QString& b)
	{
		int m = a.length();
		int n = b.length();
		if (m == 0) return n;
		if (n == 0) return m;

		const int INF = m + n;
		std::vector<std::vector<int>> H(m + 2, std::vector<int>(n + 2, 0));
		H[0][0] = INF;
		for (int i = 0; i <= m; ++i) {
			H[i + 1][1] = i;
			H[i + 1][0] = INF;
		}
		for (int j = 0; j <= n; ++j) {
			H[1][j + 1] = j;
			H[0][j + 1] = INF;
		}

		std::unordered_map<quint32, int> DA; // map from QChar.unicode() to last row seen
		DA.reserve(m + n);
		for (int i = 0; i < m; ++i) DA[static_cast<quint32>(a[i].unicode())] = 0;
		for (int j = 0; j < n; ++j) DA[static_cast<quint32>(b[j].unicode())] = 0;

		for (int i = 1; i <= m; ++i) {
			int db = 0;
			for (int j = 1; j <= n; ++j) {
				int i1 = DA[static_cast<quint32>(b[j - 1].unicode())];
				int j1 = db;
				int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
				if (cost == 0) db = j;
				int substitution = H[i][j] + cost;
				int insertion = H[i + 1][j] + 1;
				int deletion = H[i][j + 1] + 1;
				int transposition = H[i1][j1] + (i - i1 - 1) + 1 + (j - j1 - 1);
				H[i + 1][j + 1] = std::min({ substitution, insertion, deletion, transposition });
			}
			DA[static_cast<quint32>(a[i - 1].unicode())] = i;
		}

		return H[m + 1][n + 1];
	}

	// A safe lower bound for edit distance: substitutions can fix at most two
	// unmatched characters, while insertions/deletions fix one. Transpositions
	// do not change character counts.
	static int CharacterMultisetLowerBound(const QString& a, const QString& b)
	{
		std::unordered_map<quint32, int> counts;
		counts.reserve(a.length() + b.length());
		for (const QChar& character : a)
			++counts[static_cast<quint32>(character.unicode())];

		int commonCharacters = 0;
		for (const QChar& character : b) {
			auto it = counts.find(static_cast<quint32>(character.unicode()));
			if (it != counts.end() && it->second > 0) {
				--it->second;
				++commonCharacters;
			}
		}

		const int unmatchedCharacters = a.length() + b.length() - (2 * commonCharacters);
		return (unmatchedCharacters + 1) / 2;
	}

	// Check if 'small' is a subsequence of 'large' (case-insensitive)
	static bool IsSubsequenceCI(const QString& smallIn, const QString& largeIn)
	{
		QString small = smallIn.toLower();
		QString large = largeIn.toLower();
		int si = 0, li = 0;
		while (si < small.length() && li < large.length()) {
			if (small[si] == large[li]) {
				++si;
			}
			++li;
		}
		return si == small.length();
	}

	// Compare prefix to substrings of candidate and return minimal Damerau-Levenshtein distance.
	// This improves matching when candidate is longer than the short prefix.
	static int MinDistanceToCandidateSubstrings(const QString& pref, const QString& cand,
		int maxLenDelta = 2, int maxDistance = POS_UNKNOWN)
	{
		QString p = pref.toLower();
		QString c = cand.toLower();
		int pLen = p.length();
		int cLen = c.length();
		if (pLen == 0) return 0;
		int minD = POS_UNKNOWN;

		// A length difference greater than the cutoff cannot produce an accepted match.
		const int effectiveLenDelta = maxDistance == POS_UNKNOWN
			? maxLenDelta : std::min(maxLenDelta, maxDistance);
		int startLen = std::max(1, pLen - effectiveLenDelta);
		int endLen = std::min(cLen, pLen + effectiveLenDelta);

		for (int len = startLen; len <= endLen; ++len) {
			for (int i = 0; i + len <= cLen; ++i) {
				QString sub = c.mid(i, len);
				if (maxDistance != POS_UNKNOWN
					&& CharacterMultisetLowerBound(p, sub) > maxDistance)
					continue;

				int d = DamerauLevenshteinNormalized(p, sub);
				if (d < minD) minD = d;
				if (minD == 0)
					return 0;
			}
		}

		// fallback compare to whole candidate if nothing better found
		if (maxDistance == POS_UNKNOWN || std::abs(pLen - cLen) <= maxDistance) {
			if (maxDistance == POS_UNKNOWN || CharacterMultisetLowerBound(p, c) <= maxDistance) {
				int whole = DamerauLevenshteinNormalized(p, c);
				minD = std::min(minD, whole);
			}
		}

		if (minD == POS_UNKNOWN)
			return maxDistance == POS_UNKNOWN ? pLen : maxDistance + 1;
		return minD;
	}

	// Find earliest subsequence start index of `pref` inside `cand`.
	// Returns -1 if no subsequence exists.
	static int FindSubsequenceStart(const QString& pref, const QString& cand)
	{
		if (pref.isEmpty() || cand.isEmpty()) return -1;
		QString p = pref.toLower();
		QString c = cand.toLower();

		for (int start = 0; start < c.length(); ++start) {
			if (c[start] != p[0]) continue;
			int pi = 0;
			int ci = start;
			while (pi < p.length() && ci < c.length()) {
				if (p[pi] == c[ci]) {
					++pi;
				}
				++ci;
			}
			if (pi == p.length())
				return start; // subsequence starting at 'start' works
		}
		return -1;
	}

	// Small thread-safe LRU cache helper used by fuzzy/token caches.
	// Encapsulates QHash<QString,QStringList>, MRU order list and a mutex.
	class LRUCache {
	public:
		LRUCache(int maxEntries = 64, int logSample = 8, const QString& label = QString())
			: m_maxEntries(maxEntries), m_logSample(logSample), m_label(label) {
		}

		// Try to get value and move entry to MRU; returns true on hit and fills out.
		bool get(const QString& key, QStringList& out) {
			QMutexLocker lk(&m_mutex);
			auto it = m_map.find(key);
			if (it == m_map.end())
				return false;
			int idx = m_order.indexOf(key);
			if (idx >= 0) {
				m_order.removeAt(idx);
				m_order.append(key);
			}
			out = it.value();
			return true;
		}

		// Insert or update value; returns optional evicted pair if eviction occurred.
		std::optional<std::pair<QString, QStringList>> insert(const QString& key, const QStringList& value) {
			QMutexLocker lk(&m_mutex);
			bool existed = m_map.contains(key);
			if (existed) {
				m_map[key] = value;
				int idx = m_order.indexOf(key);
				if (idx >= 0) {
					m_order.removeAt(idx);
					m_order.append(key);
				}
				return std::nullopt;
			}
			else {
				m_map.insert(key, value);
				m_order.append(key);
				if (m_order.size() > m_maxEntries) {
					QString old = m_order.takeFirst();
					QStringList evicted = m_map.value(old);
					m_map.remove(old);
					return std::make_optional(std::make_pair(old, evicted));
				}
				return std::nullopt;
			}
		}

		void clear() {
			QMutexLocker lk(&m_mutex);
			m_map.clear();
			m_order.clear();
		}

		int size() const {
			QMutexLocker lk(&m_mutex);
			return static_cast<int>(m_map.size());
		}

		int orderSize() const {
			QMutexLocker lk(&m_mutex);
			return m_order.size();
		}

		QString summarizeOrder(int maxKeys = 8) const {
			QMutexLocker lk(&m_mutex);
			QStringList sample;
			int n = m_order.size();
			for (int i = 0; i < std::min(n, maxKeys); ++i)
				sample.append(m_order[i]);
			QString res = sample.join(", ");
			if (n > maxKeys)
				res += QString(" ...(%1 more)").arg(n - maxKeys);
			return res;
		}

		QStringList sampleValues(const QString& key, int limit) const {
			QMutexLocker lk(&m_mutex);
			auto it = m_map.find(key);
			if (it == m_map.end()) return QStringList();
			if (it->size() > limit) return it->mid(0, limit);
			return it.value();
		}

		QString firstKey() const {
			QMutexLocker lk(&m_mutex);
			return m_order.isEmpty() ? QString() : m_order.first();
		}

		int logSample() const { return m_logSample; }
		QString label() const { return m_label; }

	private:
		mutable QMutex m_mutex;
		QHash<QString, QStringList> m_map;
		QList<QString> m_order;
		int m_maxEntries;
		int m_logSample;
		QString m_label;
	};

	// Instantiate caches
	static const int FUZZY_CACHE_MAX_ENTRIES = 64;
	static const int FUZZY_CACHE_LOG_SAMPLE = 12;
	static LRUCache s_fuzzyCache(FUZZY_CACHE_MAX_ENTRIES, FUZZY_CACHE_LOG_SAMPLE, QStringLiteral("FuzzyCache"));

	static const int TOKEN_CACHE_MAX_ENTRIES = 1024;
	static const int TOKEN_CACHE_LOG_SAMPLE = 8;
	static LRUCache s_tokenCache(TOKEN_CACHE_MAX_ENTRIES, TOKEN_CACHE_LOG_SAMPLE, QStringLiteral("TokenCache"));

	// Unified cache logger used by both fuzzy and token caches.
	static void LogCacheLocked(const LRUCache& cache, const QString& action, const QString& key, const QStringList* valueSample = nullptr, int storedEntries = -1) {
		// Respect per-cache logging switches
		if (cache.label() == QStringLiteral("FuzzyCache") && !CCodeEdit::GetFuzzyCacheLoggingEnabled())
			return;
		if (cache.label() == QStringLiteral("TokenCache") && !CCodeEdit::GetTokenCacheLoggingEnabled())
			return;

		QString orderSummary = cache.summarizeOrder(8);
		QString sampleStr;
		if (valueSample) {
			int limit = cache.logSample();
			if (valueSample->size() > limit)
				sampleStr = valueSample->mid(0, limit).join(", ") + "...";
			else
				sampleStr = valueSample->join(", ");
		}

		int effectiveStored = storedEntries;
		if (effectiveStored < 0) {
			if (valueSample)
				effectiveStored = valueSample->size();
			else
				effectiveStored = cache.size();
		}

		qDebug() << "[" << cache.label() << "]" << action
			<< "key=" << key
			<< "cacheSize=" << cache.size()
			<< "orderSize=" << cache.orderSize()
			<< "orderSample=" << orderSummary
			<< "storedEntries=" << QString::number(effectiveStored)
			<< "valueSample=" << sampleStr;
	}

	// Backwards-compatible wrappers that mirror original API but delegate to LRUCache.
	static bool TokenCacheGet(const QString& key, QStringList& out)
	{
		QStringList tmp;
		if (!s_tokenCache.get(key, tmp)) {
			// Miss - log concise info
			LogCacheLocked(s_tokenCache, QStringLiteral("MISS"), key, nullptr, -1);
			return false;
		}
		out = tmp;
		LogCacheLocked(s_tokenCache, QStringLiteral("HIT"), key, &out, out.size());
		return true;
	}

	static void TokenCacheInsert(const QString& key, const QStringList& value)
	{
		// Determine whether this is an update or insert; LRUCache::insert returns evicted pair if any.
		bool existed = false;
		{
			// quick check
			QStringList tmp;
			if (s_tokenCache.get(key, tmp)) existed = true;
		}

		auto evictedOpt = s_tokenCache.insert(key, value);
		if (existed) {
			LogCacheLocked(s_tokenCache, QStringLiteral("UPDATE"), key, &value, value.size());
		}
		else {
			LogCacheLocked(s_tokenCache, QStringLiteral("INSERT"), key, &value, value.size());
		}
		if (evictedOpt) {
			const auto& p = *evictedOpt;
			LogCacheLocked(s_tokenCache, QStringLiteral("EVICT"), p.first, &p.second, p.second.size());
		}
	}

	static void ClearTokenCache()
	{
		s_tokenCache.clear();
		// Token cache logging intentionally quiet in original; keep minimal debug output if needed:
		//LogCacheLocked(s_tokenCache, QStringLiteral("CLEARED"), QString(), nullptr, 0);
	}

	// Split into tokens (uppercase transitions, '_' and '.') with token-cache
	static QStringList SplitIntoTokensCached(const QString& cand)
	{
		// Try token cache first
		QStringList cached;
		if (TokenCacheGet(cand, cached)) {
			return cached;
		}

		QStringList tokens;
		int n = cand.length();
		int start = 0;
		for (int i = 0; i < n; ++i) {
			QChar c = cand[i];
			bool boundary = false;

			// explicit separators
			if (c == '_' || c == '.') {
				boundary = true;
			}
			else if (i > 0) {
				QChar prev = cand[i - 1];
				QChar next = (i + 1 < n) ? cand[i + 1] : QChar();

				// Standard camel-case boundary: Upper after lower (e.g. "myVar" -> "my","Var")
				if (c.isUpper() && prev.isLower())
					boundary = true;

				// Acronym handling: split before the last upper in a run when it's followed by a lower.
				// Example: "IEEmbedding" -> boundary at the 'E' that precedes 'm' so we get "IE","Embedding".
				else if (c.isUpper() && prev.isUpper() && next.isLower())
					boundary = true;
			}

			if (boundary) {
				if (i - start > 0)
					tokens.push_back(cand.mid(start, i - start));
				start = i;
			}
		}
		if (start < n) tokens.push_back(cand.mid(start));

		// Insert into token cache
		TokenCacheInsert(cand, tokens);
		return tokens;
	}

	// Fuzzy cache wrappers
	static bool FuzzyCacheGet(const QString& key, QStringList& out)
	{
		QStringList tmp;
		if (!s_fuzzyCache.get(key, tmp)) {
			// Miss - log concise info
			LogCacheLocked(s_fuzzyCache, QStringLiteral("MISS"), key, nullptr, -1);
			return false;
		}
		out = tmp;
		LogCacheLocked(s_fuzzyCache, QStringLiteral("HIT"), key, &out, out.size());
		return true;
	}

	static void FuzzyCacheInsert(const QString& key, const QStringList& value)
	{
		bool existed = false;
		{
			QStringList tmp;
			if (s_fuzzyCache.get(key, tmp)) existed = true;
		}

		auto evictedOpt = s_fuzzyCache.insert(key, value);
		if (existed) {
			LogCacheLocked(s_fuzzyCache, QStringLiteral("UPDATE"), key, &value, value.size());
		}
		else {
			LogCacheLocked(s_fuzzyCache, QStringLiteral("INSERT"), key, &value, value.size());
		}
		if (evictedOpt) {
			const auto& p = *evictedOpt;
			LogCacheLocked(s_fuzzyCache, QStringLiteral("EVICT"), p.first, &p.second, p.second.size());
		}
	}

	static QString NormalizePrefixForFuzzy(const QString& raw)
	{
		QString p = raw.trimmed();
		// drop leading non-word characters (keep letters, digits, '_' and '.')
		int i = 0;
		while (i < p.length()) {
			QChar c = p[i];
			if (c.isLetterOrNumber() || c == '_' || c == '.')
				break;
			++i;
		}
		if (i > 0)
			p = p.mid(i);
		// return lowercase to be consistent with BuildFuzzyMatches' internal handling
		return p.toLower();
	}

	static QStringList BuildFuzzyMatches(const QStringList& candidates, const QString& prefix,
		const QHash<QString, int>& semanticScores = QHash<QString, int>())
	{
		QString pref = prefix.toLower();
		QHash<QString, int> normalizedSemanticScores;
		normalizedSemanticScores.reserve(semanticScores.size());
		for (auto it = semanticScores.constBegin(); it != semanticScores.constEnd(); ++it) {
			const QString normalizedKey = it.key().toCaseFolded();
			if (normalizedKey.isEmpty())
				continue;

			if (!normalizedSemanticScores.contains(normalizedKey)
				|| it.value() > normalizedSemanticScores.value(normalizedKey))
				normalizedSemanticScores.insert(normalizedKey, it.value());
		}

		// Tunable parameters (centralized, easy to adjust)
		static constexpr double kNonExactMinCoverage = 0.20;    // coverage ratio required to consider non-exact token heuristics
		static constexpr int    kTokenFuzzyMaxDist = 1;     // token-level edit-distance allowed for fuzzy-token match
		static constexpr int    kSingleTokenFuzzyBoost = 60;    // boost for single-token fuzzy matches (e.g. "trce" -> "trace")
		static constexpr int    kTotalExactBoost = 100;   // total distributed boost for exact-token matches
		static constexpr int    kTotalAcronymBoost = 30;    // total boost budget for initials/acronym matches
		static constexpr int    kInitialsExactBoost = 150;   // extra boost when prefix exactly equals initials
		static constexpr int    kLowCoveragePercent = 25;    // coverage <= this (%) considered "low"
		static constexpr int    kStrongTokenThreshold = 50;    // tokenScore >= this is considered "strong"
		static constexpr int    kStrongSemanticScoreThreshold = 50; // semantic-only scores at or above this are direct relations
		static constexpr int    kCoverageScale = 1000;  // integer scale for coverage computations
		static constexpr int    kCoverageThreshold = (kCoverageScale * 2) / 3; // coverage threshold (2/3)
		static constexpr int    kSubseqBoostPos1 = 80;    // subseq boost when match starts at pos <= 1
		static constexpr int    kSubseqBoostPos3 = 50;    // subseq boost when match starts at pos <= 3
		static constexpr int    kSubseqBoostPos6 = 30;    // subseq boost when match starts at pos <= 6
		static constexpr int    kDistanceStartLength = 4; // edit distance starts after the cheap prefix range
		static constexpr int    kDistanceOneEditMaxLength = 15;
		static constexpr int    kDistanceTwoEditMaxLength = 31;

		// Compute a cheap fingerprint for the candidates set (order-sensitive).
		auto CandidatesFingerprint = [](const QStringList& list) -> quint64 {
			const quint64 FNV_OFFSET = 14695981039346656037ULL;
			const quint64 FNV_PRIME = 1099511628211ULL;
			quint64 h = FNV_OFFSET;

			for (const QString& s : list) {
				quint64 v = static_cast<quint64>(qHash(s));
				h ^= v;
				h *= FNV_PRIME;
			}

			// Mix length in
			h ^= static_cast<quint64>(list.size());
			h *= FNV_PRIME;

			return h;
			};

		auto SemanticScoresFingerprint = [](const QStringList& list,
			const QHash<QString, int>& scores) -> quint64 {
			const quint64 FNV_OFFSET = 14695981039346656037ULL;
			const quint64 FNV_PRIME = 1099511628211ULL;
			quint64 h = FNV_OFFSET;

			for (const QString& s : list) {
				const QString normalized = s.toCaseFolded();
				if (!scores.contains(normalized))
					continue;
				h ^= static_cast<quint64>(qHash(normalized));
				h *= FNV_PRIME;
				h ^= static_cast<quint64>(scores.value(normalized) + 1024);
				h *= FNV_PRIME;
			}

			return h;
		};

		quint64 fingerprint = CandidatesFingerprint(candidates);
		const quint64 semanticFingerprint = SemanticScoresFingerprint(candidates, normalizedSemanticScores);
		const QString cacheKey = QString::number(fingerprint) + QLatin1Char('|') + pref
			+ QLatin1Char('|') + QString::number(CCodeEdit::GetMaxFuzzyPrefixLength())
			+ QLatin1Char('|') + QString::number(semanticFingerprint);
		QStringList cached;
		if (FuzzyCacheGet(cacheKey, cached)) {
			// FuzzyCacheGet already logs a concise HIT and a sample; return cached result.
			return cached;
		}

		// Entry: descriptor used by BuildFuzzyMatches to score and sort candidate strings.
		// Fields:
		//   text       - the original candidate string.
		//   lowerText  - cached lowercase candidate used by ranking and diagnostics.
		//   dist       - pseudo-distance (0 = exact startsWith or substring, >0 = edit/subsequence distance).
		//                Lower is better; used as the primary sort key in the default branch.
		//   pos        - earliest match start index inside the candidate (smaller = earlier = better).
		//   len        - length of the candidate string (used to prefer shorter candidates).
		//   hasSubstr  - true when the prefix is an exact substring of the candidate (preferred).
		//   matchedLen - how many characters of the prefix are effectively matched (used to compute coverage).
		//   tokenScore - heuristic boost for token/initial/acronym matches (higher = stronger token match).
		//   coverage   - matchedLen scaled against cand length (higher = more compact match).
		//   semanticScore - bounded metadata/relationship bias applied within a textual quality tier.
		//   semanticOnly - candidate was included by semantic scoring without textual evidence.
		//
		// Sorting note (canonical, lexicographic): The code builds a canonical sort-key (tuple) in MakeSortKey
		// and sorts entries by that tuple. There are multiple branches in MakeSortKey:
		//  - shortPrefix branch (when pLen <= minPrefix): prioritize the text score plus its semantic bias.
		//  - strongToken branch: if a candidate already has tokenScore >= kStrongTokenThreshold, the combined token score is primary.
		//  - lowCoverageToken branch: when coverage is low and tokenScore > 0, promote the combined token score first.
		//  - strongSemanticOnly branch: direct semantic relations without text evidence get a strong but secondary rank.
		//  - distanceFirst (default): order by dist, hasSubstr, combined token score, semanticScore, coverage,
		//    matchedLen, pos, len, text.
		//
		// The GetSortKeyDescription debug helper prints which branch was used and the numeric tuple.
		struct Entry {
			QString text;
			QString lowerText;
			int dist;
			int pos;
			int len;
			bool hasSubstr;
			int matchedLen;
			int tokenScore;
			int coverage;
			int semanticScore;
			bool semanticOnly;
		};
		std::vector<Entry> matches;
		matches.reserve(candidates.size());

		// Use bounded edit-distance tolerance only after the cheap prefix range.
		int pLen = pref.length();
		const int minPrefix = CCodeEdit::AUTO_COMPLETE_MIN_LENGTH;
		const int maxPrefix = CCodeEdit::GetMaxFuzzyPrefixLength();
		const int maxCap = 3; // maximum allowed distance for longest prefixes

		// helper: longest common substring length
		auto LongestCommonSubstring = [](const QString& a, const QString& b) -> int {
			int m = a.length();
			int n = b.length();
			if (m == 0 || n == 0) return 0;
			std::vector<int> prev(n + 1, 0), cur(n + 1, 0);
			int best = 0;
			for (int i = 1; i <= m; ++i) {
				for (int j = 1; j <= n; ++j) {
					if (a[i - 1] == b[j - 1]) {
						cur[j] = prev[j - 1] + 1;
						if (cur[j] > best) best = cur[j];
					}
					else {
						cur[j] = 0;
					}
				}
				std::fill(prev.begin(), prev.end(), 0);
				prev.swap(cur);
			}
			return best;
			};

		// helper: token match score (uses centralized tunables)
		// Notes:
		//  - This produces an integer tokenScore that captures:
		//     * exact-token distributed boosts (for multi-token candidates),
		//     * non-exact token heuristics (startsWith/endsWith/contains when coverage adequate),
		//     * fuzzy-token detection (token within small edit distance),
		//     * initials/acronym matching.
		//  - tokenScore is deliberately kept orthogonal to 'dist' so the canonical sort key can decide
		//    when token evidence should outrank raw edit-distance/substr matches.
		auto TokenMatchScore = [&](const QString& cand, const QString& prefLower) -> int {
			const QStringList tokens = SplitIntoTokensCached(cand);
			QStringList lowerTokens;
			lowerTokens.reserve(tokens.size());
			for (const QString& token : tokens)
				lowerTokens.append(token.toLower());

			int prefLen = prefLower.length();
			int candLenTotal = cand.length();
			double coverageRatio = 0.0;
			if (candLenTotal > 0 && prefLen > 0) {
				int matchedLenProxy = std::min(prefLen, candLenTotal); // conservative proxy
				coverageRatio = double(matchedLenProxy) / double(candLenTotal);
			}

			int nonExactBest = 0;
			if (coverageRatio >= kNonExactMinCoverage) {
				for (const QString& tl : lowerTokens) {
					if (tl.startsWith(prefLower)) nonExactBest = std::max(nonExactBest, 60);
					if (tl.endsWith(prefLower)) nonExactBest = std::max(nonExactBest, 50);
					if (tl.contains(prefLower)) nonExactBest = std::max(nonExactBest, 40);
				}

				// Fuzzy token distance is intentionally skipped for short prefixes.
				if (prefLen >= kDistanceStartLength && nonExactBest == 0) {
					for (const QString& tl : lowerTokens) {
						int d = MinDistanceToCandidateSubstrings(prefLower, tl, 1, kTokenFuzzyMaxDist);
						if (d <= kTokenFuzzyMaxDist) {
							nonExactBest = std::max(nonExactBest, 60);
							break;
						}
					}
				}
			}

			// single-token fuzzy boost
			int tokenCount = static_cast<int>(tokens.size());
			if (tokenCount == 1 && prefLen >= kDistanceStartLength) {
				const QString& single = lowerTokens[0];
				int d = MinDistanceToCandidateSubstrings(prefLower, single, 1, kTokenFuzzyMaxDist);
				if (d <= kTokenFuzzyMaxDist) {
					return std::max(nonExactBest, kSingleTokenFuzzyBoost);
				}
			}

			// exact-token distributed boost
			int exactScore = 0;
			if (tokenCount >= 2) {
				int per = std::max(1, kTotalExactBoost / tokenCount);
				for (const QString& tl : lowerTokens) {
					int tokenLen = tl.length();
					if (tl == prefLower) {
						exactScore += per;
						continue;
					}
					if (prefLen > 0 && prefLen >= tokenLen && prefLower.startsWith(tl)) {
						int scaled = (per * tokenLen) / std::max(1, prefLen);
						if (scaled < 1) scaled = 1;
						exactScore += scaled;
						continue;
					}
				}
				if (exactScore > kTotalExactBoost) exactScore = kTotalExactBoost;
			}

			// acronym/initials scoring
			int acronymScore = 0;
			QString initials;
			for (const QString& t : tokens) if (!t.isEmpty()) initials.append(t[0].toUpper());
			int initialsLen = initials.length();

			if (tokenCount >= 2 && initialsLen >= 2 && prefLen >= 2) {
				QString initialsLower = initials.toLower();
				int common = std::min(prefLen, initialsLen);
				auto scaledBoost = [&](int numeratorDivisor) -> int {
					int numer = std::max(1, common);
					int denom = std::max(1, initialsLen * numeratorDivisor);
					int v = (kTotalAcronymBoost * numer) / denom;
					return std::max(1, v);
					};

				// Allow exact-initial matches regardless of coverage
				if (prefLen == initialsLen && initialsLower == prefLower) {
					acronymScore = kTotalAcronymBoost + kInitialsExactBoost;
				}
				else {
					// Allow prefix-match of initials even when coverageRatio is low (users commonly type initial prefixes)
					if (initialsLower.startsWith(prefLower)) {
						acronymScore = scaledBoost(1);
					}
					else if (coverageRatio >= kNonExactMinCoverage) {
						// Otherwise require coverage guard for less-direct initials matches
						if (initialsLower.endsWith(prefLower)) acronymScore = scaledBoost(2);
						else if (initialsLower.contains(prefLower)) acronymScore = scaledBoost(3);
					}
				}

				const int acronymMaxClamp = kTotalAcronymBoost + 150;
				if (acronymScore > acronymMaxClamp) acronymScore = acronymMaxClamp;
			}

			int best = std::max({ exactScore, nonExactBest, acronymScore });
			return best;
			};

		// coverage helper (uses centralized kCoverageScale / kCoverageThreshold)
		auto computeCoverage = [](int matchedLen, int candLen) -> int {
			if (candLen <= 0) return 0;
			int base = (matchedLen * kCoverageScale) / candLen;
			if (base <= kCoverageThreshold) return base;
			const int maxBonus = kCoverageScale / 3;
			int surplus = base - kCoverageThreshold;
			int range = kCoverageScale - kCoverageThreshold;
			int bonus = (range > 0) ? (surplus * maxBonus) / range : 0;
			if (bonus > maxBonus) bonus = maxBonus;
			return base + bonus;
			};

		auto SemanticScoreFor = [&normalizedSemanticScores](const QString& candidate) -> int {
			return normalizedSemanticScores.value(candidate.toCaseFolded(), 0);
		};

		// Centralized sort key builder (lexicographic ordering).
		// IMPORTANT: MakeSortKey implements the canonical ordering logic used by std::sort.
		// The returned tuple values are compared lexicographically; smaller tuples come first.
		// Branches:
		//  - "shortPrefix": when the user typed very little, prioritize the text score plus its semantic bias.
		//  - "strongToken": when candidate already has a strong tokenScore, promote the combined token score.
		//  - "lowCoverageToken": when coverage is low but a tokenScore exists, promote the combined token score.
		//  - "strongSemanticOnly": a direct relation without textual evidence follows strong textual matches
		//    but precedes weak fuzzy matches.
		//  - "distanceFirst": default: prefer lower dist, then the combined token score.
		auto MakeSortKey = [pLen, minPrefix](const Entry& e) {
			int hasSubstrKey = e.hasSubstr ? 0 : 1;
			int combinedTokenScore = e.tokenScore + e.semanticScore;
			int lowCoverageThreshold = (kCoverageScale * kLowCoveragePercent) / 100;
			if (e.semanticOnly && e.semanticScore >= kStrongSemanticScoreThreshold) {
				return std::make_tuple(
					-(kStrongTokenThreshold + e.semanticScore),
					e.dist,
					hasSubstrKey,
					-e.semanticScore,
					-e.coverage,
					-e.matchedLen,
					e.pos,
					e.len,
					e.lowerText
				);
			}
			if (pLen <= minPrefix) {
				return std::make_tuple(
					-combinedTokenScore,
					e.dist,
					hasSubstrKey,
					-e.semanticScore,
					-e.coverage,
					-e.matchedLen,
					e.pos,
					e.len,
					e.lowerText
				);
			}
			if (e.tokenScore >= kStrongTokenThreshold) {
				return std::make_tuple(
					-combinedTokenScore,
					e.dist,
					hasSubstrKey,
					-e.semanticScore,
					-e.coverage,
					-e.matchedLen,
					e.pos,
					e.len,
					e.lowerText
				);
			}
			if (e.coverage <= lowCoverageThreshold && e.tokenScore > 0) {
				return std::make_tuple(
					-combinedTokenScore,
					e.dist,
					hasSubstrKey,
					-e.semanticScore,
					-e.coverage,
					-e.matchedLen,
					e.pos,
					e.len,
					e.lowerText
				);
			}
			return std::make_tuple(
				e.dist,
				hasSubstrKey,
				-combinedTokenScore,
				-e.semanticScore,
				-e.coverage,
				-e.matchedLen,
				e.pos,
				e.len,
				e.lowerText
			);
			};

		// Keep the short-prefix path cheap. Two and three character prefixes still
		// use exact, token and subsequence matching, but do not run edit distance.
		int maxDist;
		if (pLen < kDistanceStartLength)
			maxDist = 0;
		else if (pLen <= kDistanceOneEditMaxLength)
			maxDist = 1;
		else if (pLen <= kDistanceTwoEditMaxLength)
			maxDist = 2;
		else
			maxDist = maxCap;

		for (const QString& cand : candidates) {
			QString candLower = cand.toLower();
			int candLen = candLower.length();

			// Fast accept: startsWith (case-insensitive)
			if (!pref.isEmpty() && candLower.startsWith(pref)) {
				int matchedLen = pLen;
				int tokenScore = TokenMatchScore(cand, pref);
				int coverage = computeCoverage(matchedLen, candLen);
				matches.push_back(Entry{ cand, candLower, 0, 0, candLen, true, matchedLen, tokenScore, coverage, SemanticScoreFor(cand), false });
				continue;
			}

			// Exact substring match
			if (!pref.isEmpty()) {
				int subPos = candLower.indexOf(pref);
				if (subPos >= 0) {
					auto IsTokenBoundaryAt = [](const QString& s, int pos) -> bool {
						if (pos <= 0) return true;
						QChar prev = s[pos - 1];
						QChar cur = s[pos];
						if (prev == '_' || prev == '.') return true;
						if (cur.isUpper() && prev.isLower()) return true;
						return false;
						};

					bool atBoundary = IsTokenBoundaryAt(cand, subPos);
					int matchedLen = pLen;
					int tokenScore = TokenMatchScore(cand, pref);
					int coverage = computeCoverage(matchedLen, candLen);

					if (atBoundary) {
						matches.push_back(Entry{ cand, candLower, 0, subPos, candLen, true, matchedLen, tokenScore, coverage, SemanticScoreFor(cand), false });
					}
					else {
						matches.push_back(Entry{ cand, candLower, 1, subPos, candLen, false, matchedLen, tokenScore, coverage, SemanticScoreFor(cand), false });
					}
					continue;
				}
			}

			// Empty prefix -> include all
			if (pref.isEmpty()) {
				matches.push_back(Entry{ cand, candLower, 0, 0, candLen, false, 0, 0, 0, SemanticScoreFor(cand), false });
				continue;
			}

			// Subsequence path
			if (IsSubsequenceCI(pref, candLower)) {
				int score = 1 + std::max(0, int(candLower.length() - pref.length()) / 4);
				score = std::min(score, maxDist);
				int pos = FindSubsequenceStart(pref, candLower);
				if (pos < 0) pos = POS_UNKNOWN / 2;
				int lcs = LongestCommonSubstring(pref, candLower);
				int matchedLen = std::max(1, pLen - score);
				int tokenScore = TokenMatchScore(cand, pref);
				matchedLen = std::max(matchedLen, lcs);
				int coverage = computeCoverage(matchedLen, candLen);

				// Promote full subsequence matches that start early when tokenScore is zero.
				if (tokenScore == 0 && matchedLen >= pLen) {
					if (pos <= 1) tokenScore += kSubseqBoostPos1;
					else if (pos <= 3) tokenScore += kSubseqBoostPos3;
					else if (pos <= 6) tokenScore += kSubseqBoostPos6;
				}

				matches.push_back(Entry{ cand, candLower, score, pos, candLen, false, matchedLen, tokenScore, coverage, SemanticScoreFor(cand), false });
				continue;
			}

			// Damerau-Levenshtein distance against candidate substrings
			if (maxDist > 0 && candLen >= pLen - maxDist) {
				int d = MinDistanceToCandidateSubstrings(pref, candLower, 2, maxDist);
				if (d <= maxDist) {
					int pos = -1;
					int probeLen = std::min(3, pLen);
					if (probeLen > 0) {
						QString probe = pref.left(probeLen);
						pos = candLower.indexOf(probe);
					}
					if (pos < 0) pos = FindSubsequenceStart(pref, candLower);
					if (pos < 0) pos = POS_UNKNOWN / 2;
					int lcs = LongestCommonSubstring(pref, candLower);
					int matchedLen = std::max(0, pLen - d);
					matchedLen = std::max(matchedLen, lcs);
					int tokenScore = TokenMatchScore(cand, pref);
					int coverage = computeCoverage(matchedLen, candLen);
					matches.push_back(Entry{ cand, candLower, d, pos, candLen, false, matchedLen, tokenScore, coverage, SemanticScoreFor(cand), false });
					continue;
				}
			}

			// Relationship scores may intentionally keep a related setting visible
			// even when the related key is not itself a textual match.
			if (normalizedSemanticScores.contains(cand.toCaseFolded())) {
				const int semanticScore = SemanticScoreFor(cand);
				matches.push_back(Entry{ cand, candLower, maxDist + 1, POS_UNKNOWN / 2,
					candLen, false, 0, 0, 0, semanticScore,
					semanticScore >= kStrongSemanticScoreThreshold });
				continue;
			}
		}

		// sort using centralized lexicographic sort key
		std::sort(matches.begin(), matches.end(), [&](const Entry& a, const Entry& b) {
			return MakeSortKey(a) < MakeSortKey(b);
			});

		// Debug: show aggregate info + top matches (includes tunable values)
		if (CCodeEdit::GetFuzzyCacheLoggingEnabled()) {
			{
				int logCount = std::min<int>((int)matches.size(), 25);
				qDebug() << "[Fuzzy] prefix=" << pref << "pLen=" << pLen
					<< "minPrefix=" << minPrefix << "maxPrefix=" << maxPrefix
					<< "maxDist=" << maxDist << "matches=" << matches.size()
					<< "(tokenFuzzyMaxDist=" << kTokenFuzzyMaxDist
					<< " singleTokenBoost=" << kSingleTokenFuzzyBoost
					<< " lowCoverage%=" << kLowCoveragePercent
					<< " strongTokenThreshold=" << kStrongTokenThreshold << ")";

				if (logCount > 0) {
					auto ExtractTokensAndInitials = [&](const QString& cand) -> std::pair<QStringList, QString> {
						QStringList tokens = SplitIntoTokensCached(cand);
						QString initials;
						for (const QString& t : tokens) if (!t.isEmpty()) initials.append(t[0].toUpper());
						return { tokens, initials };
						};

					// Helper: produce a compact description of which sort-branch is used and the canonical sort key
					auto GetSortKeyDescription = [&](const Entry& e) -> QString {
						int hasSubstrKey = e.hasSubstr ? 0 : 1;
						int lowCoverageThreshold = (kCoverageScale * kLowCoveragePercent) / 100;

						QString mode;
						QString keyStr;

						// Build numeric representation depending on branch used in MakeSortKey
						if (e.semanticOnly && e.semanticScore >= kStrongSemanticScoreThreshold) {
							mode = "strongSemanticOnly";
							keyStr = QString("(%1,%2,%3,%4,%5,%6,%7,%8,%9)")
								.arg(-(kStrongTokenThreshold + e.semanticScore)).arg(e.dist).arg(hasSubstrKey).arg(-e.semanticScore)
								.arg(-e.coverage).arg(-e.matchedLen).arg(e.pos).arg(e.len).arg(e.lowerText);
						}
						else if (pLen <= minPrefix) {
							mode = "shortPrefix";
							keyStr = QString("(%1,%2,%3,%4,%5,%6,%7,%8,%9)")
								.arg(-(e.tokenScore + e.semanticScore)).arg(e.dist).arg(hasSubstrKey).arg(-e.semanticScore)
								.arg(-e.coverage).arg(-e.matchedLen).arg(e.pos).arg(e.len).arg(e.lowerText);
						}
						else if (e.tokenScore >= kStrongTokenThreshold) {
							mode = "strongToken";
							keyStr = QString("(%1,%2,%3,%4,%5,%6,%7,%8,%9)")
								.arg(-(e.tokenScore + e.semanticScore)).arg(e.dist).arg(hasSubstrKey).arg(-e.semanticScore)
								.arg(-e.coverage).arg(-e.matchedLen).arg(e.pos).arg(e.len).arg(e.lowerText);
						}
						else if (e.coverage <= lowCoverageThreshold && e.tokenScore > 0) {
							mode = "lowCoverageToken";
							keyStr = QString("(%1,%2,%3,%4,%5,%6,%7,%8,%9)")
								.arg(-(e.tokenScore + e.semanticScore)).arg(e.dist).arg(hasSubstrKey).arg(-e.semanticScore)
								.arg(-e.coverage).arg(-e.matchedLen).arg(e.pos).arg(e.len).arg(e.lowerText);
						}
						else {
							mode = "distanceFirst";
							keyStr = QString("(%1,%2,%3,%4,%5,%6,%7,%8,%9)")
								.arg(e.dist).arg(hasSubstrKey).arg(-(e.tokenScore + e.semanticScore)).arg(-e.semanticScore)
								.arg(-e.coverage).arg(-e.matchedLen).arg(e.pos).arg(e.len).arg(e.lowerText);
						}

						return QString("%1 %2").arg(mode, keyStr);
						};

					QStringList topSummaries;
					topSummaries.reserve(logCount);
					for (int i = 0; i < logCount; ++i) {
						const Entry& e = matches[i];
						auto pair = ExtractTokensAndInitials(e.text);
						const QStringList& toks = pair.first;
						const QString& initials = pair.second;
						QString tokenPreview = toks.isEmpty() ? QStringLiteral("<none>") : toks.join(",");
						QString sortDesc = GetSortKeyDescription(e);
						topSummaries.append(QString::fromLatin1("#%1:%2(dist=%3,pos=%4,len=%5,hasSubstr=%6,matchedLen=%7,tokenScore=%8,semanticScore=%9,coverage=%10,initials=%11,tokens=%12,sort=%13)")
							.arg(i)
							.arg(e.text)
							.arg(e.dist)
							.arg(e.pos)
							.arg(e.len)
							.arg(e.hasSubstr ? 1 : 0)
							.arg(e.matchedLen)
							.arg(e.tokenScore)
							.arg(e.semanticScore)
							.arg(e.coverage)
							.arg(initials)
							.arg(tokenPreview)
							.arg(sortDesc));
					}
					qDebug() << "[Fuzzy] top =" << topSummaries.join(" | ");
				}
			}
		}
		// Debug End

		QStringList out;
		out.reserve(matches.size());
		for (const auto& e : matches) out.append(e.text);

		// store in cache and return via helper
		// skip caching prefixes that contain no word characters (they are most likely punctuation-only)
		bool hasWordChar = std::any_of(pref.begin(), pref.end(), [](QChar c) {
			return c.isLetterOrNumber() || c == '_' || c == '.';
			});
		if (hasWordChar) {
			FuzzyCacheInsert(cacheKey, out);
		}
		else {
			// Use centralized logger (it will lock internally)
			LogCacheLocked(s_fuzzyCache, QStringLiteral("SKIP"), cacheKey, &out, out.size());
		}
		return out;
	};

} // namespace

namespace {

class CLineNumberTextEdit : public QTextEdit
{
public:
	CLineNumberTextEdit()
		: m_pLineNumbers(new QWidget(this))
	{
		m_pLineNumbers->hide();
		m_pLineNumbers->installEventFilter(this);
		connect(document(), &QTextDocument::blockCountChanged, this, [this](int) {
			UpdateLineNumberArea();
		});
		connect(document()->documentLayout(), &QAbstractTextDocumentLayout::update, this, [this](const QRectF&) {
			m_pLineNumbers->update();
		});
		connect(this, &QTextEdit::cursorPositionChanged, this, [this]() {
			if (m_HighlightedBlock.isValid() && textCursor().block() != m_HighlightedBlock) {
				m_HighlightedBlock = QTextBlock();
				m_pLineNumbers->update();
			}
		});
	}

	void SetLineNumbersVisible(bool bVisible)
	{
		m_LineNumbersVisible = bVisible;
		UpdateLineNumberArea();
	}

	void HighlightCurrentLineNumber()
	{
		m_HighlightedBlock = textCursor().block();
		m_pLineNumbers->update();
	}

protected:
	bool eventFilter(QObject* obj, QEvent* event) override
	{
		if (obj == m_pLineNumbers && event->type() == QEvent::Paint) {
			PaintLineNumbers(static_cast<QPaintEvent*>(event));
			return true;
		}
		return QTextEdit::eventFilter(obj, event);
	}

	void resizeEvent(QResizeEvent* event) override
	{
		QTextEdit::resizeEvent(event);
		UpdateLineNumberArea();
	}

	void changeEvent(QEvent* event) override
	{
		QTextEdit::changeEvent(event);
		UpdateLineNumberArea();
	}

	void scrollContentsBy(int dx, int dy) override
	{
		QTextEdit::scrollContentsBy(dx, dy);
		m_pLineNumbers->update();
	}

private:
	void UpdateLineNumberArea()
	{
		const int digits = QString::number(document()->blockCount()).size();
		const int width = m_LineNumbersVisible ? 10 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits : 0;
		if (viewportMargins().left() != width)
			setViewportMargins(width, 0, 0, 0);
		const QRect viewportRect = viewport()->geometry();
		m_pLineNumbers->setGeometry(viewportRect.left() - width, viewportRect.top(), width, viewportRect.height());
		m_pLineNumbers->setVisible(m_LineNumbersVisible);
		m_pLineNumbers->update();
	}

	void PaintLineNumbers(QPaintEvent* event)
	{
		// Keep numbers outside the document so copying and saving only use the INI text.
		QPainter painter(m_pLineNumbers);
		painter.fillRect(event->rect(), palette().color(QPalette::AlternateBase));
		painter.setFont(font());

		QTextBlock block = cursorForPosition(QPoint(0, 0)).block();
		// After a document reload, hit testing can start below the viewport.
		while (block.isValid()) {
			const QTextBlock previous = block.previous();
			if (!previous.isValid() || cursorRect(QTextCursor(previous)).bottom() < 0)
				break;
			block = previous;
		}
		while (block.isValid()) {
			const QRect lineRect = cursorRect(QTextCursor(block));
			if (lineRect.top() > event->rect().bottom())
				break;
			if (lineRect.bottom() >= event->rect().top()) {
				const bool highlighted = block == m_HighlightedBlock;
				if (highlighted)
					painter.fillRect(0, lineRect.top(), m_pLineNumbers->width(), lineRect.height(), palette().color(QPalette::Highlight));
				painter.setPen(palette().color(highlighted ? QPalette::HighlightedText : QPalette::Text));
				painter.drawText(0, lineRect.top(), m_pLineNumbers->width() - 5, lineRect.height(),
					Qt::AlignRight | Qt::AlignVCenter, QString::number(block.blockNumber() + 1));
			}
			block = block.next();
		}
	}

	QWidget* m_pLineNumbers;
	QTextBlock m_HighlightedBlock;
	bool m_LineNumbersVisible = false;
};

} // namespace

CCodeEdit::CCodeEdit(QSyntaxHighlighter* pHighlighter, QWidget* pParent)
	: QWidget(pParent), m_pCompleter(nullptr), m_lastWordStart(-1), m_lastWordEnd(-1),
	m_caseCorrectionInProgress(false), m_completionInsertInProgress(false),
	m_suppressNextAutoCompletion(false)
{
	m_pMainLayout = new QGridLayout(this);
	m_pMainLayout->setContentsMargins(0, 0, 0, 0);
	setLayout(m_pMainLayout);

	m_pSourceCode = new CLineNumberTextEdit();
	QFont Font = m_pSourceCode->font();
	Font.setFamily("Courier New");
	Font.setPointSize(10);
	m_pSourceCode->setFont(Font);
	m_pSourceCode->setAcceptRichText(false);
	m_pSourceCode->setLineWrapMode(QTextEdit::NoWrap);
	if (pHighlighter)
		pHighlighter->setDocument(m_pSourceCode->document());
	//m_pSourceCode->setTabStopWidth (QFontMetrics(Font).width(TAB_SPACES));
	m_pMainLayout->addWidget(m_pSourceCode, 0, 0);

	connect(m_pSourceCode, SIGNAL(textChanged()), this, SIGNAL(textChanged()));

	// Connect to textChanged for real-time completion updates
	connect(m_pSourceCode, SIGNAL(textChanged()), this, SLOT(OnTextChanged()));

	// Install event filter to handle autocompletion
	m_pSourceCode->installEventFilter(this);

	// Close popup when cursor moves right of '='
	connect(m_pSourceCode, &QTextEdit::cursorPositionChanged, this, &CCodeEdit::OnCursorPositionChanged);

	// hot keys
	m_pFind = new QAction(tr("Find"), this);
	m_pFind->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_F));
	connect(m_pFind, SIGNAL(triggered()), this, SLOT(OnFind()));
	m_pSourceCode->addAction(m_pFind);

	m_pFindNext = new QAction(tr("FindNext"), this);
	QList<QKeySequence> Finds;
	Finds << QKeySequence(Qt::Key_F3);
	Finds << QKeySequence(Qt::SHIFT | Qt::Key_F3) << QKeySequence(Qt::CTRL | Qt::Key_F3) << QKeySequence(Qt::ALT | Qt::Key_F3);
	Finds << QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_F3) << QKeySequence(Qt::SHIFT | Qt::ALT | Qt::Key_F3) << QKeySequence(Qt::SHIFT | Qt::CTRL | Qt::Key_F3);
	Finds << QKeySequence(Qt::SHIFT | Qt::CTRL | Qt::ALT | Qt::Key_F3);
	m_pFindNext->setShortcuts(Finds);
	connect(m_pFindNext, SIGNAL(triggered()), this, SLOT(OnFindNext()));
	m_pSourceCode->addAction(m_pFindNext);

	m_pGoTo = new QAction(tr("GoTo"), this);
	m_pGoTo->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_G));
	connect(m_pGoTo, SIGNAL(triggered()), this, SLOT(OnGoTo()));
	m_pSourceCode->addAction(m_pGoTo);

	// Case correction replacement
	m_pReplaceCorrection = new QAction("Replace with correction", this);
	m_pReplaceCorrection->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
	connect(m_pReplaceCorrection, SIGNAL(triggered()), this, SLOT(ReplaceLastCorrection()));
	m_pSourceCode->addAction(m_pReplaceCorrection);

	m_popupTooltipTimer = new QTimer(this);
	m_popupTooltipTimer->setSingleShot(true);
	connect(m_popupTooltipTimer, &QTimer::timeout, this, [this]() {
		ShowPopupTooltipForCurrentItem();
		});

	m_completionDebounceTimer = new QTimer(this);
	m_completionDebounceTimer->setSingleShot(true);
	connect(m_completionDebounceTimer, &QTimer::timeout, this, [this]() {
		if (!m_pCompleter || !ShouldTriggerAutoCompletion())
			return;
		RefreshCompletionPopup(m_pendingPrefix);
		});

	/*m_pComment = new QAction(tr("Comment"),this);
	m_pComment->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
	connect(m_pComment, SIGNAL(triggered()), this, SLOT(OnComment()));
	m_pSourceCode->addAction(m_pComment);

	m_pUnComment = new QAction(tr("UnComment"),this);
	m_pUnComment->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_T));
	connect(m_pUnComment, SIGNAL(triggered()), this, SLOT(OnUnComment()));
	m_pSourceCode->addAction(m_pUnComment);*/

	QMutexLocker locker(&s_instancesMutex);
	s_instances.append(this);
}

CCodeEdit::~CCodeEdit()
{
	QMutexLocker locker(&s_instancesMutex);
	s_instances.removeAll(this);
}

void CCodeEdit::SetCompleter(QCompleter* completer)
{
	if (m_pCompleter) {
		m_pCompleter->disconnect(this);
		// Remove event filter from old popup
		if (m_pCompleter->popup()) {
			m_pCompleter->popup()->removeEventFilter(this);
			// Disconnect any existing selection change signals
			if (m_pCompleter->popup()->selectionModel())
				m_pCompleter->popup()->selectionModel()->disconnect(this);
		}
	}

	m_pCompleter = completer;

	if (!m_pCompleter)
		return;

	m_pCompleter->setWidget(m_pSourceCode);
	m_pCompleter->setCompletionMode(QCompleter::PopupCompletion);
	m_pCompleter->setCaseSensitivity(Qt::CaseInsensitive);
	connect(m_pCompleter, QOverload<const QString&>::of(&QCompleter::activated),
		this, &CCodeEdit::OnInsertCompletion);

	// Install event filter on the popup widget itself
	// This ensures we capture key events BEFORE the popup processes them
	if (m_pCompleter->popup()) {
		CompletionItemDelegate::ResetPopupTooltipPlacement(m_pCompleter->popup());
		m_pCompleter->popup()->installEventFilter(this);

		// Connect to selection changes to show tooltips during keyboard navigation
		connect(m_pCompleter->popup()->selectionModel(),
			&QItemSelectionModel::currentChanged,
			this,
			&CCodeEdit::OnPopupSelectionChanged);

		// Install our custom delegate for tooltips using the tooltip callback
		if (m_tooltipCallback) {
			m_pCompleter->popup()->setItemDelegate(new CompletionItemDelegate(m_tooltipCallback, m_pCompleter->popup()));
		}
	}

	// remember base model if present
	m_baseModel = qobject_cast<QStringListModel*>(m_pCompleter->model());
	// clear any temp model reference
	if (m_tempFuzzyModel) {
		delete m_tempFuzzyModel;
		m_tempFuzzyModel = nullptr;
	}
}

void CCodeEdit::HideCompletionPopup()
{
	if (m_completionDebounceTimer)
		m_completionDebounceTimer->stop();
	HidePopupSafely();
}

bool CCodeEdit::ShouldHideKeyFromCompletion(const QString& keyName, const QString& activeInput) const
{
	if (m_completionFilterCallback) {
		return m_completionFilterCallback(keyName, activeInput);
	}
	return false;
}

void CCodeEdit::SetCaseCorrectionFilterCallback(std::function<bool(const QString&, const QString&)> callback)
{
	m_caseCorrectionFilterCallback = std::move(callback);
}

void CCodeEdit::UpdateCompletionModel(const QStringList& candidates)
{
	if (!m_pCompleter)
		return;

	QStringList filteredCandidates;
	QStringList popupSourceCandidates; // Non-underscore keys used as runtime popup source
	QStringList caseCorrectionCandidates; // Keys available for case correction (all non-underscore keys)
	bool correctionStillValid = false;
	int maxWidth = 0; // Track maximum width during filtering
	QFontMetrics metrics(m_pCompleter->popup()->font());

	// Single loop to filter candidates, check correction validity, and calculate width
	foreach(const QString & candidate, candidates) {
		bool startsWithUnderscore = candidate.startsWith('_');

		if (!startsWithUnderscore) {
			popupSourceCandidates.append(candidate);
			caseCorrectionCandidates.append(candidate);

			// Build initial global popup list from runtime source using empty input.
			bool shouldHideFromPopup = ShouldHideKeyFromCompletion(candidate, QString());
			if (!shouldHideFromPopup) {
				filteredCandidates.append(candidate);
				int width = metrics.horizontalAdvance(candidate);
				if (width > maxWidth)
					maxWidth = width;
			}
		}

		// Check if correction is still valid (regardless of visibility)
		if (!m_lastCorrectWord.isEmpty() && candidate.compare(m_lastCorrectWord, Qt::CaseInsensitive) == 0) {
			correctionStillValid = true;
		}
	}

	// Clear correction tracking if no longer valid
	if (!correctionStillValid) {
		ClearCaseCorrectionTracking();
	}

	// Store both lists for different purposes
	m_visibleCandidates = popupSourceCandidates;
	m_caseCorrectionCandidates = caseCorrectionCandidates;

	// Keep token cache consistent with new candidate set
	ClearTokenCache();

	QStringListModel* model = qobject_cast<QStringListModel*>(m_pCompleter->model());
	// Rebuild the base model if a temporary fuzzy model is active.
	if (model && model == m_tempFuzzyModel) {
		// Free the temporary model and force a full base model rebuild below.
		delete m_tempFuzzyModel;
		m_tempFuzzyModel = nullptr;
		model = nullptr;
	}
	if (model) {
		if (model->stringList() == filteredCandidates)
			return; // No change, skip update
		model->setStringList(filteredCandidates);
	}
	else {
		model = new QStringListModel(filteredCandidates, m_pCompleter);
		m_pCompleter->setModel(model);
	}
	// Keep the restorable base model in sync.
	m_baseModel = model;

	// Adjust popup width based on visible candidates only
	if (m_pCompleter && m_pCompleter->popup()) {
		QWidget* popup = m_pCompleter->popup();
		int padding = popup->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, popup) * 2;
		int scrollbar = popup->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, popup);
		qreal dpr = popup->devicePixelRatioF();
		maxWidth = int(maxWidth * dpr + padding + scrollbar + 16); // 16 for extra margin
		popup->setMinimumWidth(maxWidth);
	}
}

// Helper method: Check if autocompletion should be triggered based on mode
bool CCodeEdit::ShouldTriggerAutoCompletion() const
{
	return GetAutoCompletionMode() == AutoCompletionMode::FullAuto;
}

// Helper method: Check if case correction should be handled based on mode
bool CCodeEdit::ShouldHandleCaseCorrection() const
{
	return GetAutoCompletionMode() != AutoCompletionMode::Disabled;
}

// Helper method: Check if character is valid for word boundaries
bool CCodeEdit::IsWordCharacter(QChar c) const
{
	return c.isLetterOrNumber() || c == '_' || c == '.';
}

// Helper method: Get current cursor context (position, block, text, etc.)
CCodeEdit::CursorContext CCodeEdit::GetCursorContext() const
{
	CursorContext context;
	context.cursor = m_pSourceCode->textCursor();
	context.block = context.cursor.block();
	context.text = context.block.text();
	context.position = context.cursor.position() - context.block.position();
	return context;
}

// Helper method: Find word boundaries from a given position
CCodeEdit::WordBoundaries CCodeEdit::FindWordBoundaries(const QString& text, int position) const
{
	WordBoundaries boundaries;
	boundaries.start = position;
	boundaries.end = position;

	// Move to start of word
	while (boundaries.start > 0 && IsWordCharacter(text[boundaries.start - 1])) {
		boundaries.start--;
	}

	// Move to end of word
	while (boundaries.end < text.length() && IsWordCharacter(text[boundaries.end])) {
		boundaries.end++;
	}

	return boundaries;
}

// Helper method: Extract word at cursor using Qt's word detection with custom extension
QString CCodeEdit::ExtractWordAtCursor(const CursorContext& context) const
{
	QTextCursor cursor = context.cursor;
	int originalPos = cursor.position();

	// Move to start of word
	cursor.movePosition(QTextCursor::StartOfWord);
	int startPos = cursor.position();

	// Move to end of word  
	cursor.movePosition(QTextCursor::EndOfWord);
	int endPos = cursor.position();

	// If no word boundary found, try manual detection for INI keys
	if (startPos == endPos) {
		WordBoundaries boundaries = FindWordBoundaries(context.text, context.position);
		return context.text.mid(boundaries.start, boundaries.end - boundaries.start);
	}

	// Get the word from start to end position
	cursor.setPosition(startPos);
	cursor.setPosition(endPos, QTextCursor::KeepAnchor);
	QString word = cursor.selectedText();

	// Extend to full INI key token using the editor's word-character rules.
	int relativeStart = startPos - context.block.position();
	int relativeEnd = endPos - context.block.position();

	// Extend backward
	while (relativeStart > 0 && IsWordCharacter(context.text[relativeStart - 1])) {
		relativeStart--;
	}

	// Extend forward
	while (relativeEnd < context.text.length() && IsWordCharacter(context.text[relativeEnd])) {
		relativeEnd++;
	}

	return context.text.mid(relativeStart, relativeEnd - relativeStart);
}

QString CCodeEdit::GetWordUnderCursor() const
{
	CursorContext context = GetCursorContext();
	return ExtractWordAtCursor(context);
}

QString CCodeEdit::GetWordBeforeCursor() const
{
	CursorContext context = GetCursorContext();

	// Find word boundaries going backwards from cursor position
	WordBoundaries boundaries = FindWordBoundaries(context.text, context.position);

	// Adjust to get word before cursor
	boundaries.end = context.position;

	// If we're already at a word boundary, return empty
	if (boundaries.start == boundaries.end)
		return QString();

	return context.text.mid(boundaries.start, boundaries.end - boundaries.start);
}

// Helper method: Check if we're in a key position (before equals sign)
bool CCodeEdit::IsInKeyPosition(const CursorContext& context) const
{
	if (!context.text.isEmpty()) {
		const QChar firstChar = context.text.at(0);
		const QString trimmed = context.text.trimmed();
		if (firstChar.isSpace() || !IsWordCharacter(firstChar)
			|| trimmed.startsWith(QLatin1Char('#')) || trimmed.startsWith(QLatin1Char(';')))
			return false;
	}

	int equalsPos = context.text.indexOf('=');
	if (equalsPos == -1) {
		return true; // No equals sign, assume we're editing a key
	}

	// Only allow completion if cursor is strictly before the equals sign
	return context.position <= equalsPos;
}

// Helper method: Check if word starts from beginning of line (ignoring whitespace)
bool CCodeEdit::IsWordAtLineStart(const CursorContext& context) const
{
	// Find the start of the current word
	WordBoundaries boundaries = FindWordBoundaries(context.text, context.position);

	// Check if there are only whitespace characters before the word start
	QString beforeWord = context.text.left(boundaries.start);
	return beforeWord.trimmed().isEmpty();
}

// Helper method: Get completion word considering key/value context
QString CCodeEdit::GetCompletionWord() const
{
	CursorContext context = GetCursorContext();

	// Only allow completion if the first character is completable character
	if (!context.text.isEmpty()) {
		QChar firstChar = context.text.at(0);
		if (!IsWordCharacter(firstChar)) {
			return QString(); // Non-completable
		}
	}

	// Check if we're editing an existing key in a key=value line
	QString existingKey = GetKeyFromCurrentLine();
	if (!existingKey.isEmpty()) {
		return existingKey;
	}

	// Standard detection for new keys - only if we're in key position
	if (IsInKeyPosition(context)) {
		QString word = ExtractWordAtCursor(context);

		// Only allow completion if the word starts from the beginning of the line (ignoring whitespace)
		if (!word.isEmpty() && IsWordAtLineStart(context)) {
			return word;
		}

		// For manual completion (Ctrl+Space), allow even if not at line start
		// This will be handled separately in HandleManualCompletionTrigger
	}

	return QString(); // We're in value position or word doesn't start from line beginning
}

void CCodeEdit::ShowCaseCorrection(const QString& wrongWord, const QString& correctWord)
{
	if (wrongWord.isEmpty() || correctWord.isEmpty() || wrongWord == correctWord)
		return;

	CursorContext context = GetCursorContext();

	// Prevent tooltip if in value part (after first '=')
	int equalsPos = context.text.indexOf('=');
	if (equalsPos != -1 && context.position > equalsPos)
		return;

	// Only allow if line starts with a completable character
	if (!context.text.isEmpty()) {
		QChar firstChar = context.text.at(0);
		if (!IsWordCharacter(firstChar))
			return;
	}

	int searchPos = context.position - 1;
	while (searchPos >= 0 && (context.text[searchPos].isSpace() || context.text[searchPos] == '=')) {
		searchPos--;
	}

	if (searchPos < 0)
		return;

	int end = searchPos + 1;
	int start = searchPos;
	while (start > 0 && IsWordCharacter(context.text[start - 1])) {
		start--;
	}

	QString foundWord = context.text.mid(start, end - start);
	if (foundWord.compare(wrongWord, Qt::CaseInsensitive) != 0)
		return;

	// Update case correction tracking
	UpdateCaseCorrectionTracking(wrongWord, correctWord, context.block.position() + start, context.block.position() + end);

	QToolTip::hideText();
	ScheduleWithDelay(50, [this, correctWord, context]() {
		QPoint globalPos = m_pSourceCode->mapToGlobal(m_pSourceCode->cursorRect(context.cursor).bottomLeft());
		QString tooltipText = tr("Did you mean: %1? (Press Ctrl+R to replace)").arg(correctWord);
		tooltipText = "<span style='white-space:nowrap;'>" + tooltipText + "</span>";
		QToolTip::showText(globalPos, tooltipText, m_pSourceCode, QRect(), 5000);
		}, "ShowCaseCorrectionTooltip");
}

void CCodeEdit::SetCaseCorrectionCallback(std::function<QString(const QString&)> callback)
{
	m_caseCorrectionCallback = std::move(callback);
}

void CCodeEdit::SetCompletionFilterCallback(std::function<bool(const QString&, const QString&)> callback)
{
	m_completionFilterCallback = std::move(callback);
}

void CCodeEdit::SetCompletionInsertionCallback(std::function<QString(const QString&)> callback)
{
	m_completionInsertionCallback = std::move(callback);
}

void CCodeEdit::SetCompletionMatchTextCallback(std::function<QString(const QString&)> callback)
{
	m_completionMatchTextCallback = std::move(callback);
}

void CCodeEdit::SetCompletionScoringCallback(std::function<QHash<QString, int>(const QStringList&, const QString&)> callback)
{
	m_completionScoringCallback = std::move(callback);
}

void CCodeEdit::SetPopupTooltipCallback(std::function<QString(const QString&)> tooltipCallback)
{
	m_tooltipCallback = std::move(tooltipCallback);

	// If we already have a completer with a popup, update its delegate
	if (m_pCompleter && m_pCompleter->popup()) {
		// Replace the existing delegate with a new one that uses the tooltip callback
		m_pCompleter->popup()->setItemDelegate(new CompletionItemDelegate(m_tooltipCallback, m_pCompleter->popup()));
	}
}

// Helper method: Handle completion trigger logic with improved reliability
void CCodeEdit::TriggerCompletion(const QString& prefix, int minimumLength)
{
	if (m_completionTriggered || !m_pCompleter || !ShouldTriggerAutoCompletion()
		|| prefix.length() < minimumLength)
		return;

	m_completionTriggered = true; // Mark completion as triggered
	HandleCompletion(prefix, kCompletionDeletionDebounceMs, true);

	// Reset the flag after a short delay
	ResetFlagAfterDelay(m_completionTriggered, 50, "TriggerCompletion/m_completionTriggered");
}

// Helper method: Handle case correction for delimiter input
void CCodeEdit::HandleCaseCorrection(const QString& word, bool wasPopupVisible)
{
	if (m_caseCorrectionInProgress || wasPopupVisible || !m_caseCorrectionCallback) {
		return;
	}

	// Check if case correction is enabled
	if (!ShouldHandleCaseCorrection()) {
		return;
	}

	QString correctedWord = m_caseCorrectionCallback(word);

	// If the callback didn't find a correction and fuzzy matching is enabled,
	// try a fuzzy lookup among candidates (case-correction candidates + visible ones).
	if (correctedWord.isEmpty() && GetFuzzyMatchingEnabled()) {
		// Build unified candidate list (preserve case from original lists)
		QStringList all = m_caseCorrectionCandidates;
		for (const QString& v : m_visibleCandidates) {
			bool found = false;
			for (const QString& a : all) {
				if (a.compare(v, Qt::CaseInsensitive) == 0) { found = true; break; }
			}
			if (!found) all.append(v);
		}

		if (m_caseCorrectionFilterCallback) {
			QStringList filtered;
			filtered.reserve(all.size());
			for (const QString& candidate : all) {
				if (!m_caseCorrectionFilterCallback(candidate, word))
					filtered.append(candidate);
			}
			all.swap(filtered);
		}

		if (!all.isEmpty()) {
			// BuildFuzzyMatches returns sorted candidates by fuzzy distance.
			QStringList fuzzy = BuildFuzzyMatchesForCompletion(all, NormalizePrefixForFuzzy(word));

			if (!fuzzy.isEmpty()) {
				const QString candidate = fuzzy.first();
				const int MAX_ACCEPTABLE_FUZZY_DIST = 2; // tunable: allow up to 2 edits for case-correction suggestion
				if (IsSubsequenceCI(word, candidate)
					|| MinDistanceToCandidateSubstrings(word, candidate, 2) <= MAX_ACCEPTABLE_FUZZY_DIST) {
					correctedWord = candidate;
				}
			}
		}
	}

	if (!correctedWord.isEmpty() && IsKeyAvailableConsideringFuzzy(correctedWord, word)) {
		// Check if the corrected word should be hidden from case correction using callback
		if (m_caseCorrectionFilterCallback && m_caseCorrectionFilterCallback(correctedWord, word)) {
			return; // Don't show case correction for hidden keys
		}

		// Show case correction tooltip
		ShowCaseCorrection(word, correctedWord);
	}
}

void CCodeEdit::HandleCompletion(const QString& prefix, int debounceMs, bool hidePopup)
{
	if (!m_pCompleter || !ShouldTriggerAutoCompletion()
		|| prefix.length() < AUTO_COMPLETE_MIN_LENGTH)
	{
		if (prefix.length() < AUTO_COMPLETE_MIN_LENGTH)
			HidePopupSafely();
		return;
	}

	if (!hidePopup && m_pCompleter->popup() && m_pCompleter->popup()->isVisible() &&
		m_pCompleter->completionPrefix() == prefix)
		return;

	if (hidePopup)
		HidePopupSafely();

	m_pendingPrefix = prefix;
	m_completionDebounceTimer->stop();
	m_completionDebounceTimer->start(std::max(0, debounceMs));
}

bool CCodeEdit::RefreshCompletionPopup(const QString& prefix)
{
	if (m_pSourceCode->isReadOnly())
		return false;

	if (!m_pCompleter || !ShouldTriggerAutoCompletion()
		|| prefix.length() < AUTO_COMPLETE_MIN_LENGTH)
	{
		HidePopupSafely();
		return false;
	}

	m_pendingPrefix = prefix;

	// If fuzzy matching is enabled use our fuzzy model for this prefix,
	// otherwise rely on QCompleter's built-in filtering behavior.
	if (GetFuzzyMatchingEnabled()) {
		QStringList fuzzy = ApplyFuzzyModelForPrefix(prefix);

		// Check if only one completion and it matches the prefix exactly
		if (fuzzy.size() == 1 && fuzzy[0].compare(prefix, Qt::CaseSensitive) == 0) {
			HidePopupSafely();
			return false;
		}

		if (fuzzy.isEmpty()) {
			HidePopupSafely();
			return false;
		}

		ShowCompletionPopup(/*resetScroll=*/true);
	}
	else {
		QStringList popupCandidates = m_visibleCandidates;
		if (m_completionFilterCallback) {
			QStringList filtered;
			filtered.reserve(popupCandidates.size());
			for (const QString& candidate : popupCandidates) {
				if (!m_completionFilterCallback(candidate, prefix))
					filtered.append(candidate);
			}
			popupCandidates.swap(filtered);
		}

		if (popupCandidates == m_visibleCandidates) {
			RestoreBaseCompletionModel();
		}
		else {
			if (m_tempFuzzyModel) {
				delete m_tempFuzzyModel;
				m_tempFuzzyModel = nullptr;
			}
			// Replacing a completer-owned base model deletes it.
			// Clear the pointer so it can be recreated later.
			if (m_pCompleter->model() == m_baseModel)
				m_baseModel = nullptr;
			m_tempFuzzyModel = new QStringListModel(popupCandidates, this);
			m_pCompleter->setModel(m_tempFuzzyModel);
		}

		m_pCompleter->setCompletionPrefix(prefix);

		// Check if only one completion and it matches the prefix
		if (m_pCompleter->completionCount() == 1) {
			QString onlyCompletion = m_pCompleter->currentCompletion();
			if (onlyCompletion.compare(prefix, Qt::CaseSensitive) == 0) {
				HidePopupSafely();
				return false;
			}
		}

		if (m_pCompleter->completionCount() > 0)
			ShowCompletionPopup(/*resetScroll=*/true);
		else {
			HidePopupSafely();
			return false;
		}
	}

	return m_pCompleter->popup() && m_pCompleter->popup()->isVisible();
}

int CCodeEdit::GetTypingCompletionDebounceMs()
{
	if (!m_completionTypingBurstTimer.isValid()
		|| m_completionTypingBurstTimer.elapsed() > kCompletionTypingBurstIdleMs) {
		m_completionTypingBurstCount = 0;
		m_completionTypingBurstTimer.start();
	}
	else {
		m_completionTypingBurstTimer.restart();
	}

	const int debounceMs = qMin(kCompletionTypingDebounceMs
		+ m_completionTypingBurstCount * kCompletionTypingDebounceStepMs,
		kCompletionBurstDebounceMs);
	const int maxBurstCount = (kCompletionBurstDebounceMs - kCompletionTypingDebounceMs)
		/ kCompletionTypingDebounceStepMs;
	m_completionTypingBurstCount = qMin(m_completionTypingBurstCount + 1, maxBurstCount);
	return debounceMs;
}

void CCodeEdit::ResetTypingCompletionBurst()
{
	m_completionTypingBurstCount = 0;
	m_completionTypingBurstTimer.invalidate();
}

// Helper method: Handle case correction for delimiter input
void CCodeEdit::HandleCaseCorrectionForDelimiter(QChar delimiter, bool wasPopupVisible)
{
	QString wordForCaseCorrection = GetWordBeforeCursor();
	if (!wordForCaseCorrection.isEmpty()) {
		HandleCaseCorrection(wordForCaseCorrection, wasPopupVisible);
	}
}

bool CCodeEdit::eventFilter(QObject* obj, QEvent* event)
{
	if (event->type() == QEvent::KeyPress && m_pSourceCode->isReadOnly())
		return QWidget::eventFilter(obj, event);

	// Handle events from both the text edit and the popup
	if (obj != m_pSourceCode && (!m_pCompleter || obj != m_pCompleter->popup()))
		return QWidget::eventFilter(obj, event);

	if (event->type() == QEvent::KeyPress) {
		QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);

		// Record last key only for the source text edit (prevents popup keys from
		// affecting OnTextChanged suppression logic).
		if (obj == m_pSourceCode)
			m_lastKeyPressed = keyEvent->key();

		// Intercept Shift+Enter on the text edit to avoid Qt inserting U+2028
		if (obj == m_pSourceCode &&
			(keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) &&
			(keyEvent->modifiers() & Qt::ShiftModifier)) {

			// Hide popup if visible (so it doesn't stay open across blocks)
			HidePopupSafely();

			// Clear any pending case-correction tracking (positions would shift after block insertion)
			ClearCaseCorrectionTracking();

			// Insert a real paragraph/block (behaves like a hard Enter) and make it a single undo step
			QTextCursor cursor = m_pSourceCode->textCursor();
			cursor.beginEditBlock();
			cursor.insertBlock();
			cursor.endEditBlock();
			m_pSourceCode->setTextCursor(cursor);

			// Suppress any immediate auto-completion that could be triggered by the textChanged() fired by insertBlock()
			m_suppressNextAutoCompletion = true;
			ResetFlagAfterDelay(m_caseCorrectionInProgress, 100, "eventFilter/m_caseCorrectionInProgress");

			// Consume event so QTextEdit won't insert U+2028
			return true;
		}

		// Handle Backspace key
		if (keyEvent->key() == Qt::Key_Backspace) {
			if (m_pCompleter && m_pCompleter->popup() && m_pCompleter->popup()->isVisible()) {
				// Handle Backspace when popup is visible
				return HandleBackspaceKeyInPopup();
			}
			else {
				// Handle Backspace when popup is not visible
				return HandleBackspaceForCompletion(keyEvent);
			}
		}

		// Mark Delete from the popup as a completion edit before the key is forwarded.
		if (m_pCompleter && obj == m_pCompleter->popup() && keyEvent->key() == Qt::Key_Delete)
			return HandleDeleteForCompletion(keyEvent);

		// Handle = key from POPUP widget directly
		if (m_pCompleter && obj == m_pCompleter->popup() && keyEvent->key() == Qt::Key_Equal) {
			return HandleEqualsKeyInPopup(keyEvent);
		}

		// Handle Enter/Return in the popup
		if (m_pCompleter && obj == m_pCompleter->popup()) {
			if (!keyEvent->text().isEmpty() && IsWordCharacter(keyEvent->text().at(0)))
				return HandleDefaultKeyInPopup(keyEvent);
			return HandleEnterKeyInPopup(keyEvent);
		}

		// Continue with existing text edit event handling...
		if (obj == m_pSourceCode) {
			return HandleTextEditKeyPress(keyEvent);
		}
	}

	return QWidget::eventFilter(obj, event);
}

// Helper method: Handle equals key press in popup
bool CCodeEdit::HandleEqualsKeyInPopup(QKeyEvent* keyEvent)
{
	// Get the word BEFORE any UI changes occur for potential case correction
	QString wordForCaseCorrection = GetWordBeforeCursor();

	// Hide the popup
	HidePopupSafely();

	// Check if we need to insert an = character
	CursorContext context = GetCursorContext();

	// Check if there's already an = sign in the line
	int equalsPos = context.text.indexOf('=');
	bool needsEquals = (equalsPos == -1);

	// Also check if there's an = after the cursor position
	QString restOfLine = context.text.mid(context.position);
	if (restOfLine.contains('=')) {
		needsEquals = false;
	}

	if (needsEquals) {
		// Insert the = character into the text edit
		QKeyEvent insertEvent(QEvent::KeyPress, Qt::Key_Equal, Qt::NoModifier, "=");
		QApplication::sendEvent(m_pSourceCode, &insertEvent);
	}

	// Trigger case correction for delimiter after popup is hidden
	HandleCaseCorrectionForDelimiter('=', /*wasPopupVisible=*/false);

	// Consume the event - don't let popup process it
	return true;
}

// Helper method: Handle Enter/Return in popup
bool CCodeEdit::HandleEnterKeyInPopup(QKeyEvent* keyEvent)
{
	if (keyEvent->key() == Qt::Key_Enter || keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Tab) {
		// Only accept completion if there are no modifiers (no Ctrl, Alt, etc.)
		// Allow the keypad modifier alone (some keyboards/reporters set KeypadModifier for NumPad Enter).
		Qt::KeyboardModifiers mods = keyEvent->modifiers();
		if ((mods & ~Qt::KeypadModifier) == Qt::NoModifier) {
			QModelIndex currentIndex = m_pCompleter->popup()->currentIndex();
			// If nothing is selected, select the first item
			if (!currentIndex.isValid() && m_pCompleter->completionCount() > 0) {
				currentIndex = m_pCompleter->popup()->model()->index(0, 0);
			}
			if (currentIndex.isValid()) {
				QString completion = m_pCompleter->completionModel()->data(currentIndex, Qt::DisplayRole).toString();
				if (!completion.isEmpty()) {
					OnInsertCompletion(completion);
					return true; // Consume the event
				}
			}
			HidePopupSafely();
			return true; // Consume the event
		}
	}
	return false;
}

// Helper method: Handle key press in text edit
bool CCodeEdit::HandleTextEditKeyPress(QKeyEvent* keyEvent)
{
	if (m_pCompleter && m_pCompleter->popup()->isVisible()) {
		return HandleKeyPressWithPopupVisible(keyEvent);
	}

	if (HandleTabCompletionTrigger(keyEvent)) {
		return true;
	}

	// Delete key handling (suppress popup for leading non-completers)
	if (keyEvent->key() == Qt::Key_Delete) {
		return HandleDeleteForCompletion(keyEvent);
	}

	// Check for autocompletion trigger (always allow manual trigger if completer exists)
	if (HandleManualCompletionTrigger(keyEvent)) {
		return true;
	}

	// Handle text input for auto-completion and case correction
	if (keyEvent->text().length() == 1) {
		QChar ch = keyEvent->text().at(0);
		if (!ch.isNull() && ch.isPrint()) {
			return HandleSingleCharacterInput(keyEvent);
		}
	}

	// Handle backspace to update completion
	HandleBackspaceForCompletion(keyEvent);

	return false;
}

// Helper method: Handle key press when popup is visible
bool CCodeEdit::HandleKeyPressWithPopupVisible(QKeyEvent* keyEvent)
{
	switch (keyEvent->key()) {
	case Qt::Key_Enter:
	case Qt::Key_Return:
	case Qt::Key_Tab:
		return HandleEnterKeyInPopup(keyEvent);

	case Qt::Key_Backspace:
		return HandleBackspaceKeyInPopup();

	case Qt::Key_Delete:
		return HandleDeleteForCompletion(keyEvent);

	case Qt::Key_Equal:
		return HandleEqualsKeyInPopup(keyEvent);

	default:
		return HandleDefaultKeyInPopup(keyEvent);
	}
}

// Handles the Backspace key when the popup is visible
bool CCodeEdit::HandleBackspaceKeyInPopup()
{
	if (!m_pCompleter)
		return false;

	m_completionEditKind = CompletionEditKind::Delete;
	return false;
}

bool CCodeEdit::HandleDefaultKeyInPopup(QKeyEvent* keyEvent)
{
	if (!keyEvent->text().isEmpty()) {
		QChar ch = keyEvent->text().at(0);
		if (!ch.isNull() && IsWordCharacter(ch)) {
			if (ShouldTriggerAutoCompletion()) {
				// Close the popup before forwarding the key to avoid live filtering per character.
				m_completionEditKind = CompletionEditKind::PopupInsert;
				HidePopupSafely();
			}
			return false; // Let the keystroke process normally
		}
	}
	HidePopupSafely();
	return false;
}

bool CCodeEdit::HandleTabCompletionTrigger(QKeyEvent* keyEvent)
{
	if (!keyEvent || keyEvent->key() != Qt::Key_Tab
		|| keyEvent->modifiers() != Qt::NoModifier
		|| !m_pCompleter || !ShouldTriggerAutoCompletion()
		|| !CanTriggerCompletion())
		return false;

	if (m_pCompleter->popup() && m_pCompleter->popup()->isVisible())
		return false;

	// Only flush a completion that is actually pending. If there is no pending
	// refresh, keep Tab available for its normal editor behavior.
	if (!m_completionDebounceTimer || !m_completionDebounceTimer->isActive())
		return false;
	m_completionDebounceTimer->stop();

	const QString prefix = GetCompletionWord();
	if (prefix.length() < AUTO_COMPLETE_MIN_LENGTH) {
		ResetTypingCompletionBurst();
		return false;
	}

	m_completionEditKind = CompletionEditKind::None;

	const bool popupShown = RefreshCompletionPopup(prefix);
	ResetTypingCompletionBurst();
	if (popupShown) {
		m_lastKeyPressed = 0;
		return true;
	}

	return false;
}

// Helper method: Handle manual completion trigger (Ctrl+Space)
bool CCodeEdit::HandleManualCompletionTrigger(QKeyEvent* keyEvent)
{
	// Always allow manual completion trigger if completer exists and mode is not disabled
	if (m_pCompleter && GetAutoCompletionMode() != AutoCompletionMode::Disabled &&
		(keyEvent->key() == Qt::Key_Space && (keyEvent->modifiers() & Qt::ControlModifier))) {

		CursorContext context = GetCursorContext();
		// Only allow manual completion if cursor is in key position (not after '=')
		if (!IsInKeyPosition(context))
			return false;

		// For manual trigger, get word even if it doesn't start from line beginning
		QString wordUnderCursor = ExtractWordAtCursor(context);

		// Determine prefix to use for fuzzy ranking:
		// If there's an equals sign and the cursor is left of it, use the entire key (start..'='),
		// otherwise normalize the extracted word for fuzzy lookup.
		QString fuzzyPrefix;
		int equalsPos = context.text.indexOf('=');
		if (equalsPos != -1 && context.position <= equalsPos) {
			fuzzyPrefix = context.text.left(context.position).trimmed();
		}
		else {
			fuzzyPrefix = NormalizePrefixForFuzzy(wordUnderCursor);
		}

		// Even if word is empty, show all completions for manual trigger
		if (GetFuzzyMatchingEnabled()) {
			QStringList popupCandidates = m_visibleCandidates;
			if (m_completionFilterCallback) {
				QStringList filtered;
				filtered.reserve(popupCandidates.size());
				for (const QString& candidate : popupCandidates) {
					if (!m_completionFilterCallback(candidate, fuzzyPrefix))
						filtered.append(candidate);
				}
				popupCandidates.swap(filtered);
			}

			// Build fuzzy matches (fuzzy-ranked)
			QStringList fuzzy = BuildFuzzyMatchesForCompletion(popupCandidates, fuzzyPrefix);

			// Preserve fuzzy ranking when the user has typed a prefix.
			// Only present an alphabetical list for the "show all" case (empty fuzzyPrefix).
			if (fuzzyPrefix.isEmpty()) {
				std::sort(fuzzy.begin(), fuzzy.end(), [](const QString& a, const QString& b) {
					return a.compare(b, Qt::CaseInsensitive) < 0;
					});
			}

			if (!fuzzy.isEmpty()) {
				// Create a temporary model parented to this so we can control its lifetime
				if (m_tempFuzzyModel) {
					delete m_tempFuzzyModel;
					m_tempFuzzyModel = nullptr;
				}
				// Replacing a completer-owned base model deletes it.
				// Clear the pointer so it can be recreated later.
				if (m_pCompleter->model() == m_baseModel)
					m_baseModel = nullptr;
				m_tempFuzzyModel = new QStringListModel(fuzzy, this);
				m_pCompleter->setModel(m_tempFuzzyModel);
				m_pCompleter->setCompletionPrefix(QString());

				ShowCompletionPopup(/*resetScroll=*/true);
				return true;
			}
		}
		else {
			QStringList popupCandidates = m_visibleCandidates;
			if (m_completionFilterCallback) {
				QStringList filtered;
				filtered.reserve(popupCandidates.size());
				for (const QString& candidate : popupCandidates) {
					if (!m_completionFilterCallback(candidate, wordUnderCursor))
						filtered.append(candidate);
				}
				popupCandidates.swap(filtered);
			}

			if (popupCandidates == m_visibleCandidates) {
				RestoreBaseCompletionModel();
			}
			else {
				if (m_tempFuzzyModel) {
					delete m_tempFuzzyModel;
					m_tempFuzzyModel = nullptr;
				}
				if (m_pCompleter->model() == m_baseModel)
					m_baseModel = nullptr;
				m_tempFuzzyModel = new QStringListModel(popupCandidates, this);
				m_pCompleter->setModel(m_tempFuzzyModel);
			}

			m_pCompleter->setCompletionPrefix(wordUnderCursor);
			if (m_pCompleter->completionCount() > 0) {
				ShowCompletionPopup(/*resetScroll=*/true);
				return true;
			}
		}
	}
	return false;
}

// Helper method: Handle single character input
bool CCodeEdit::HandleSingleCharacterInput(QKeyEvent* keyEvent)
{
	if (m_inputProcessed)
		return false; // Skip processing if input has already been handled

	m_inputProcessed = true; // Mark input as processed

	QChar inputChar = keyEvent->text().isEmpty() ? QChar() : keyEvent->text().at(0);

	// Capture popup state BEFORE any popup manipulation happens
	bool popupWasVisible = (m_pCompleter && m_pCompleter->popup()->isVisible());

	// Only treat delimiters as "plain" delimiters if there are no modifiers
	// (allow NumPad/Keypad modifier as an exception).
	Qt::KeyboardModifiers mods = keyEvent->modifiers();
	Qt::KeyboardModifiers modsNoKeypad = mods & ~Qt::KeypadModifier;

	int key = keyEvent->key();
	bool isSpaceKey = (key == Qt::Key_Space);
	bool isEqualsKey = (key == Qt::Key_Equal);
	bool isEnterKey = (key == Qt::Key_Return || key == Qt::Key_Enter);
	bool isTabKey = (key == Qt::Key_Tab);

	// treat Enter/Tab via key instead of relying on text() == '\n' or '\t'
	bool isPlainDelimiter = ((modsNoKeypad == Qt::NoModifier) ||
		(isEqualsKey && modsNoKeypad == Qt::ShiftModifier)) &&
		(isSpaceKey || isEqualsKey || isEnterKey || isTabKey);

	// Handle case correction BEFORE any other processing for delimiters
	if (isPlainDelimiter) {
		QString wordForCaseCorrection = GetWordBeforeCursor();
		if (!wordForCaseCorrection.isEmpty()) {
			HandleCaseCorrection(wordForCaseCorrection, popupWasVisible);
		}
	}

	// Close popup when = is pressed (AFTER capturing word for case correction)
	// Only close for plain '=' (no Ctrl/Alt/etc, but allow Shift for typing equals).
	if (isEqualsKey && (modsNoKeypad == Qt::NoModifier || modsNoKeypad == Qt::ShiftModifier)) {
		HidePopupSafely();
	}

	// Mark the edit so OnTextChanged can schedule one completion refresh after the edit.
	if (m_pCompleter && !inputChar.isNull() && IsWordCharacter(inputChar) && ShouldTriggerAutoCompletion()) {
		m_completionEditKind = CompletionEditKind::Insert;
	}

	// Reset the flag after a short delay
	ResetFlagAfterDelay(m_inputProcessed, 50, "HandleSingleCharacterInput/inputProcessed");
	return false; // Let the character be processed normally
}

// Helper method: Handle backspace for completion updates
bool CCodeEdit::HandleBackspaceForCompletion(QKeyEvent* keyEvent)
{
	if (m_pCompleter && GetAutoCompletionMode() != AutoCompletionMode::Disabled
		&& keyEvent->key() == Qt::Key_Backspace) {
		m_completionEditKind = CompletionEditKind::Delete;
		QTextCursor cursor = m_pSourceCode->textCursor();
		QTextBlock block = cursor.block();
		QString lineText = block.text();
		int relPos = cursor.position() - block.position();

		// If cursor is just after first character and that first char is # or ; we are deleting it
		if (relPos == 1 && !lineText.isEmpty() && !IsWordCharacter(lineText.at(0))) {
			// Suppress any immediate autocompletion once the character is removed
			m_suppressNextAutoCompletion = true;
			// Also ensure any visible popup is hidden
			HidePopupSafely();
			return false;
		}

		// Suppress completion if backspace at start of line
		if (relPos == 0) {
			m_suppressNextAutoCompletion = true;
			HidePopupSafely();
			return false;
		}

		// Check if backspace would affect the tracked case correction
		if (!m_lastWrongWord.isEmpty() && m_lastWordStart >= 0 && m_lastWordEnd >= 0) {
			int currentPos = cursor.position();
			if (currentPos > m_lastWordStart && currentPos <= m_lastWordEnd) {
				ClearCaseCorrectionTracking();
			}
		}

		return false;
	}
	return false;
}

bool CCodeEdit::HandleDeleteForCompletion(QKeyEvent* keyEvent)
{
	if (m_pCompleter && GetAutoCompletionMode() != AutoCompletionMode::Disabled
		&& keyEvent->key() == Qt::Key_Delete) {
		m_completionEditKind = CompletionEditKind::Delete;
		QTextCursor cursor = m_pSourceCode->textCursor();
		QTextBlock block = cursor.block();
		QString lineText = block.text();
		int relPos = cursor.position() - block.position();

		// If current line is empty and cursor is at column 0,
		// the user pressed Delete to remove the empty line (merge next line up).
		// Suppress any immediate autocompletion and hide popup, do not trigger popup.
		if (relPos == 0 && lineText.isEmpty()) {
			m_suppressNextAutoCompletion = true;
			HidePopupSafely();
			return false; // allow deletion to proceed but prevent popup
		}

		// If cursor is at column 0 and first character is non-completer Delete will remove it
		if (relPos == 0 && !lineText.isEmpty()) {
			QChar c = lineText.at(0);
			if (!(IsWordCharacter(c) || c == '=')) {
				m_suppressNextAutoCompletion = true;
				HidePopupSafely();
				return false; // allow deletion to proceed
			}
		}

	}
	return false;
}

void CCodeEdit::OnInsertCompletion(const QString& completion)
{
	if (m_pSourceCode->isReadOnly())
		return;

	if (!m_pCompleter || GetAutoCompletionMode() == AutoCompletionMode::Disabled)
		return;

	const QString insertionText = m_completionInsertionCallback
		? m_completionInsertionCallback(completion)
		: completion;

	// Only allow completion if cursor is in key position (left of '=')
	CursorContext context = GetCursorContext();
	if (!IsInKeyPosition(context)) {
		HidePopupSafely();
		return;
	}

	// Clear case correction tracking since we're inserting a completion
	ClearCaseCorrectionTracking();

	// Set flag to prevent completion re-triggering during insertion
	m_completionInsertInProgress = true;

	// Hide the popup immediately to prevent it from staying open
	HidePopupSafely();

	QString prefix = m_pCompleter->completionPrefix();

	// Check if we're editing an existing key=value line
	QString existingKey = GetKeyFromCurrentLine();

	if (!existingKey.isEmpty()) {
		// We're editing an existing key, replace just the key part
		int equalsPos = context.text.indexOf('=');

		if (equalsPos != -1) {
			// Select from the start of the line to the equals sign
			QTextCursor cursor = context.cursor;
			cursor.movePosition(QTextCursor::StartOfLine);
			cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, equalsPos);

			// Replace with the completion (no extra = needed since it exists)
			cursor.insertText(insertionText);
			m_pSourceCode->setTextCursor(cursor);

			ConsolidateEqualsSignsAfterCursor(cursor, false);

			// Reset flag after a brief delay to allow text change events to settle
			ResetFlagAfterDelay(m_completionInsertInProgress, 50, "OnInsertCompletion1/m_completionInsertInProgress");
			return;
		}
	}

	// For all other cases, replace from start of line to end of current word
	WordBoundaries boundaries = FindWordBoundaries(context.text, context.position);

	// Check if there's already an = after the current word position
	QString restOfLine = context.text.mid(boundaries.end);
	bool hasEqualsAfter = restOfLine.contains('=');

	QTextCursor cursor = context.cursor;

	// Select from start of line to end of current word
	cursor.movePosition(QTextCursor::StartOfLine);
	cursor.setPosition(context.block.position() + boundaries.end, QTextCursor::KeepAnchor);

	if (hasEqualsAfter || insertionText.contains(QLatin1Char('='))) {
		// There's already an = sign after the word, so just replace with completion
		cursor.insertText(insertionText);
	}
	else {
		// No equals sign after, so add one
		cursor.insertText(insertionText + "=");
	}

	m_pSourceCode->setTextCursor(cursor);

	// Reset flag after a brief delay to allow text change events to settle
	ResetFlagAfterDelay(m_completionInsertInProgress, 50, "OnInsertCompletion2/m_completionInsertInProgress");
}

void CCodeEdit::SetFont(const QFont& Font)
{
	m_pSourceCode->setFont(Font);
}

void CCodeEdit::SetLineNumbersVisible(bool bVisible)
{
	static_cast<CLineNumberTextEdit*>(m_pSourceCode)->SetLineNumbersVisible(bVisible);
}

const QFont& CCodeEdit::GetFont() const
{
	return m_pSourceCode->font();
}

#define ADD_HISTORY(list,entry)	\
	list.removeAll(entry);		\
	list.prepend(entry);		\
	while(list.size() > 10)		\
		list.removeLast();

void CCodeEdit::OnFind()
{
	static QStringList Finds;
	bool bOK = false;
	m_CurFind = QInputDialog::getItem(this, tr("Find"), tr("F3: Find Next\n+ Shift: Backward\n+ Ctrl: Case Sensitively\n+ Alt: Whole Words\n\nFind String:") + QString(160, ' '), Finds, 0, true, &bOK);
	if (!bOK)
		return;
	ADD_HISTORY(Finds, m_CurFind);
	OnFindNext();
}

void CCodeEdit::OnFindNext()
{
	if (m_CurFind.isEmpty())
		return;

	QTextDocument::FindFlags Flags = QTextDocument::FindFlags();
	Qt::KeyboardModifiers Mods = QApplication::keyboardModifiers();
	if (Mods & Qt::ShiftModifier)
		Flags |= QTextDocument::FindBackward;
	if (Mods & Qt::ControlModifier)
		Flags |= QTextDocument::FindCaseSensitively;
	if (Mods & Qt::AltModifier)
		Flags |= QTextDocument::FindWholeWords;

	m_pSourceCode->find(m_CurFind, Flags);
}

void CCodeEdit::OnGoTo()
{
	int iLine = QInputDialog::getText(this, tr("Go to Line:"), tr(""), QLineEdit::Normal, "").toInt();
	if (!iLine)
		return;

	QTextCursor Cursor = m_pSourceCode->textCursor();
	Cursor.movePosition(QTextCursor::Start);
	while (iLine-- > 1)
		Cursor.movePosition(QTextCursor::Down, QTextCursor::MoveAnchor);
	//Cursor.select(QTextCursor::LineUnderCursor);
	m_pSourceCode->setTextCursor(Cursor);
	static_cast<CLineNumberTextEdit*>(m_pSourceCode)->HighlightCurrentLineNumber();
}

void CCodeEdit::ReplaceLastCorrection()
{
	if (m_pSourceCode->isReadOnly())
		return;

	// Ensure autocompletion is enabled
	if (GetAutoCompletionMode() == AutoCompletionMode::Disabled)
		return;

	// Validate that the correction is still available
	if (m_lastWrongWord.isEmpty() || m_lastCorrectWord.isEmpty() ||
		m_lastWordStart < 0 || m_lastWordEnd < 0)
		return;

	// Use fuzzy-aware availability check so Ctrl+R works when fuzzy is enabled
	if (!IsKeyAvailableConsideringFuzzy(m_lastCorrectWord, m_lastWrongWord)) {
		// Clear tracking if the correction is no longer valid
		ClearCaseCorrectionTracking();
		return;
	}

	// Get the line text at the correction position
	QTextBlock correctionBlock = m_pSourceCode->document()->findBlock(m_lastWordStart);
	QString lineText = correctionBlock.text();
	int equalsPos = lineText.indexOf('=');

	// Do not trigger case correction if the correction is in the value part (after first '=')
	int correctionRelativePos = m_lastWordStart - correctionBlock.position();
	if (equalsPos != -1 && correctionRelativePos > equalsPos) {
		// In value part, do not trigger correction
		ClearCaseCorrectionTracking();
		return;
	}

	// Only allow correction if the first character is completable character
	if (!lineText.isEmpty()) {
		QChar firstChar = lineText.at(0);
		if (!IsWordCharacter(firstChar)) {
			ClearCaseCorrectionTracking();
			return;
		}
	}

	// Hide completion popup if it's visible before making the replacement
	HidePopupSafely();

	// Set flag to prevent completion re-triggering during case correction
	m_caseCorrectionInProgress = true;

	// Perform the replacement
	QTextCursor cursor = m_pSourceCode->textCursor();
	cursor.setPosition(m_lastWordStart);
	cursor.setPosition(m_lastWordEnd, QTextCursor::KeepAnchor);

	// Verify the selected text matches what we expect (case insensitive)
	QString selectedText = cursor.selectedText();
	if (selectedText.compare(m_lastWrongWord, Qt::CaseInsensitive) == 0) {

		// Check if this is an existing key=value line and we're correcting the key part
		int equalsPos2;
		if (IsExistingKeyValueLine(lineText, correctionRelativePos, equalsPos2)) {
			// If the correction is before the equals sign, we're correcting a key in an existing key=value line
			if (correctionRelativePos < equalsPos2) {
				// This is an existing key=value line - just replace the key, don't add =
				cursor.insertText(m_lastCorrectWord);
			}
			else {
				// This is a value correction or something else - just replace
				cursor.insertText(m_lastCorrectWord);
			}
		}
		else {
			// No equals sign in the line - this might be a new key, check if we should add =
			int correctionLinePos = m_lastWordStart - correctionBlock.position();
			QString replacementText = GetTextReplacement(m_lastWrongWord, m_lastCorrectWord,
				lineText, correctionLinePos, true);
			cursor.insertText(replacementText);
		}

		ConsolidateEqualsSignsAfterCursor(cursor, true);

		// Clear tracking after replacement
		ClearCaseCorrectionTracking();

		// Ensure popup stays hidden after correction is applied
		HidePopupSafely();
	}

	// Reset flag after a brief delay to allow text change events to settle
	ResetFlagAfterDelay(m_caseCorrectionInProgress, 100, "ReplaceLastCorrection/m_caseCorrectionInProgress");
}

void CCodeEdit::OnTextChanged()
{
	if (m_suppressNextAutoCompletion) {
		// Consume one suppression cycle (prevents popup right after deleting # or ;)
		m_suppressNextAutoCompletion = false;
		m_completionEditKind = CompletionEditKind::None;
		ResetTypingCompletionBurst();
		if (m_completionDebounceTimer)
			m_completionDebounceTimer->stop();
		return;
	}

	// Suppress completion if last key was Enter/Return or a normal Tab fallback.
	if (m_lastKeyPressed == Qt::Key_Enter || m_lastKeyPressed == Qt::Key_Return
		|| m_lastKeyPressed == Qt::Key_Tab) {
		m_lastKeyPressed = 0; // reset
		m_completionEditKind = CompletionEditKind::None;
		ResetTypingCompletionBurst();
		if (m_completionDebounceTimer)
			m_completionDebounceTimer->stop();
		return;
	}

	if (!CanTriggerCompletion()) {
		m_completionEditKind = CompletionEditKind::None;
		ResetTypingCompletionBurst();
		if (m_completionDebounceTimer)
			m_completionDebounceTimer->stop();
		return;
	}

	// Validate case correction
	ValidateCaseCorrection();

	// Handle completion
	QString wordForCompletion = GetCompletionWord();
	if (wordForCompletion.isEmpty()) {
		m_completionEditKind = CompletionEditKind::None;
		ResetTypingCompletionBurst();
		HidePopupSafely();
		return;
	}
	if (wordForCompletion.length() < AUTO_COMPLETE_MIN_LENGTH) {
		m_completionEditKind = CompletionEditKind::None;
		ResetTypingCompletionBurst();
		HidePopupSafely();
		return;
	}

	if (ShouldTriggerAutoCompletion()) {
		const CompletionEditKind editKind = m_completionEditKind;
		m_completionEditKind = CompletionEditKind::None;
		const bool isDeletion = editKind == CompletionEditKind::Delete;
		const bool isPopupInsertion = editKind == CompletionEditKind::PopupInsert;
		const bool popupWasVisible = m_pCompleter && m_pCompleter->popup()
			&& m_pCompleter->popup()->isVisible();
		const bool isRapidInsertion = editKind == CompletionEditKind::Insert
			&& (popupWasVisible || (m_completionDebounceTimer && m_completionDebounceTimer->isActive()));
		const bool hidePopup = isDeletion || isPopupInsertion || popupWasVisible || isRapidInsertion;
		if (isDeletion || (editKind != CompletionEditKind::Insert && !isPopupInsertion))
			ResetTypingCompletionBurst();
		const int debounceMs = isDeletion
			? kCompletionDeletionDebounceMs
			: (editKind == CompletionEditKind::Insert || isPopupInsertion
				? GetTypingCompletionDebounceMs()
				: (hidePopup ? kCompletionBurstDebounceMs : kCompletionTypingDebounceMs));
		HandleCompletion(wordForCompletion, debounceMs, hidePopup);
	}
	else {
		m_completionEditKind = CompletionEditKind::None;
		ResetTypingCompletionBurst();
		HidePopupSafely();
	}
}

// Determines if autocompletion can be triggered based on the current state
bool CCodeEdit::CanTriggerCompletion() const
{
	if (m_pSourceCode->isReadOnly())
		return false;

	QTextCursor cursor = m_pSourceCode->textCursor();
	// Prevent popup if cursor is at position 0
	if (cursor.position() == 0)
		return false;

	if (m_suppressNextAutoCompletion)
		return false;

	return m_pCompleter && GetAutoCompletionMode() != AutoCompletionMode::Disabled
		&& m_pSourceCode->hasFocus() &&
		!m_completionInsertInProgress && !m_caseCorrectionInProgress;
}

// Validates if the last case correction is still valid and clears it if not
void CCodeEdit::ValidateCaseCorrection()
{
	if (m_lastWrongWord.isEmpty() || m_lastWordStart < 0 || m_lastWordEnd < 0)
		return;

	QTextCursor cursor = m_pSourceCode->textCursor();
	QTextBlock block = m_pSourceCode->document()->findBlock(m_lastWordStart);

	// Combine all checks into a single condition
	if (!block.isValid() || cursor.position() == 0 ||
		cursor.position() < m_lastWordStart - 10 || cursor.position() > m_lastWordEnd + 10 ||
		!IsKeyAvailableConsideringFuzzy(m_lastCorrectWord, m_lastWrongWord) ||
		block.text().mid(m_lastWordStart - block.position(), m_lastWordEnd - m_lastWordStart)
		.compare(m_lastWrongWord, Qt::CaseInsensitive) != 0) {
		ClearCaseCorrectionTracking();
	}
}

QString CCodeEdit::GetKeyFromCurrentLine() const
{
	CursorContext context = GetCursorContext();

	// Check if there's an equals sign on this line
	int equalsPos = context.text.indexOf('=');
	if (equalsPos == -1) {
		return QString(); // No equals sign, not a key=value line
	}

	// If cursor is after the equals sign, we're editing the value
	if (context.position > equalsPos) {
		return QString(); // We're in the value part
	}

	// Extract the key part (everything before the equals sign, but don't trim yet)
	QString keyPartRaw = context.text.left(equalsPos);

	// Check if cursor is within the raw key part
	if (context.position > keyPartRaw.length()) {
		return QString(); // Cursor is beyond the key part (shouldn't happen, but safety check)
	}

	// Find word boundaries within the raw key part at the cursor position
	WordBoundaries boundaries = FindWordBoundaries(keyPartRaw, context.position);

	if (boundaries.start == boundaries.end) {
		return QString(); // No word found
	}

	return keyPartRaw.mid(boundaries.start, boundaries.end - boundaries.start);
}

// Helper method: Reset flag after a specified delay
void CCodeEdit::ResetFlagAfterDelay(bool& flag, int delayMs, const QString& flagName)
{
	ScheduleWithDelay(delayMs, [&flag, flagName]() {
		//qDebug() << "Flag reset:" << flagName;
		flag = false;
		}, QString("ResetFlag_%1").arg(flagName));
}

// Helper method: Safely hide popup with null checks
void CCodeEdit::HidePopupSafely()
{
	if (m_completionDebounceTimer)
		m_completionDebounceTimer->stop();
	if (m_popupTooltipTimer)
		m_popupTooltipTimer->stop();
	QToolTip::hideText();

	if (m_pCompleter && m_pCompleter->popup() && m_pCompleter->popup()->isVisible()) {
		m_pCompleter->popup()->hide();
	}
	// If we used a temporary fuzzy model, restore the base model
	RestoreBaseCompletionModel();
}

// Helper method: Check if we're dealing with an existing key=value line
bool CCodeEdit::IsExistingKeyValueLine(const QString& lineText, int cursorPosition, int& equalsPosition) const
{
	equalsPosition = lineText.indexOf('=');
	return (equalsPosition != -1 && cursorPosition <= equalsPosition);
}

// Helper method: Generate appropriate text replacement based on context
QString CCodeEdit::GetTextReplacement(const QString& originalWord, const QString& replacement,
	const QString& lineText, int wordPosition, bool addEquals) const
{
	// Check if there's already an equals sign after the word position
	QString restOfLine = lineText.mid(wordPosition + replacement.length());
	bool hasEqualsAfter = restOfLine.contains('=');

	if (addEquals && !hasEqualsAfter) {
		return replacement + "=";
	}
	return replacement;
}

// Helper method: Clear case correction tracking information
void CCodeEdit::ClearCaseCorrectionTracking()
{
	UpdateCaseCorrectionTracking(QString(), QString(), -1, -1);

	// Only hide the tooltip if it is currently visible
	if (QToolTip::isVisible()) {
		QToolTip::hideText();
	}
}

void CCodeEdit::UpdateCaseCorrectionTracking(const QString& wrongWord, const QString& correctWord, int wordStart, int wordEnd)
{
	m_lastWrongWord = wrongWord;
	m_lastCorrectWord = correctWord;
	m_lastWordStart = wordStart;
	m_lastWordEnd = wordEnd;
}

// Helper method: Check if a key is available in the current completion candidates
bool CCodeEdit::IsKeyAvailableInCompletionModel(const QString& key) const
{
	if (!m_pCompleter)
		return false;

	// Check both visible candidates and case correction candidates
	foreach(const QString & candidate, m_visibleCandidates) {
		if (candidate.compare(key, Qt::CaseInsensitive) == 0) {
			return true;
		}
	}

	foreach(const QString & candidate, m_caseCorrectionCandidates) {
		if (candidate.compare(key, Qt::CaseInsensitive) == 0) {
			return true;
		}
	}

	return false;
}

// Helper method: Consolidate multiple consecutive equals signs into one
// and optionally move the cursor past the equals sign
void CCodeEdit::ConsolidateEqualsSignsAfterCursor(QTextCursor& cursor, bool moveCursorPastEquals)
{
	int pos = cursor.position();
	QTextBlock block = cursor.block();
	QString text = block.text();
	int relPos = pos - block.position();

	// Check for any equals signs after the current position
	int equalCount = 0;
	int i = relPos;
	while (i < text.length() && text[i] == '=') {
		equalCount++;
		i++;
	}

	// If we have more than one equals sign, remove all and add back just one
	if (equalCount > 1) {
		cursor.setPosition(block.position() + relPos);
		cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, equalCount);
		cursor.insertText("=");
		m_pSourceCode->setTextCursor(cursor);

		// Update text and position after modification
		text = block.text();
		relPos = cursor.position() - block.position();
	}

	// Move cursor past '=' if requested and if there is an equals sign after the cursor
	if (moveCursorPastEquals && relPos < text.length() && text[relPos] == '=') {
		cursor.movePosition(QTextCursor::Right);
		m_pSourceCode->setTextCursor(cursor);
	}
}

void CCodeEdit::SetAutoCompletionMode(int checkState)
{
	AutoCompletionMode newMode;
	bool changed = false;
	{
		QMutexLocker locker(&s_autoCompletionModeMutex);

		switch (checkState) {
		case Qt::Unchecked:
			newMode = AutoCompletionMode::Disabled;
			break;
		case Qt::PartiallyChecked:
			newMode = AutoCompletionMode::ManualOnly;
			break;
		case Qt::Checked:
		default:
			newMode = AutoCompletionMode::FullAuto;
			break;
		}

		changed = s_autoCompletionMode != newMode;
		s_autoCompletionMode = newMode;
	}

	if (!changed)
		return;

	QList<CCodeEdit*> editors;
	{
		QMutexLocker locker(&s_instancesMutex);
		editors = s_instances;
	}

	const int newCheckState = static_cast<int>(newMode);
	for (CCodeEdit* editor : editors) {
		if (editor)
			emit editor->autoCompletionModeChanged(newCheckState);
	}

}

CCodeEdit::AutoCompletionMode CCodeEdit::GetAutoCompletionMode()
{
	QMutexLocker locker(&s_autoCompletionModeMutex);
	return s_autoCompletionMode;
}

void CCodeEdit::ScheduleWithDelay(int delayMs, std::function<void()> task, const QString& taskName)
{
	// Check if the task is already scheduled
	if (m_scheduledTasks.contains(taskName)) {
		//qDebug() << "Task already scheduled, skipping:" << taskName;
		return; // Skip scheduling duplicate tasks
	}

	// Add the task to the set of scheduled tasks
	m_scheduledTasks.insert(taskName);

	// Schedule the task with a delay
	//qDebug() << "Task scheduled:" << taskName << "with delay:" << delayMs << "ms";
	QTimer::singleShot(delayMs, this, [this, task, taskName]() {
		// Execute the task
		task();

		// Remove the task from the set after execution
		m_scheduledTasks.remove(taskName);
		});
}

// Reset popup view/scroll state so the popup always opens at top with first item selected.
void CCodeEdit::ResetPopupScrollState()
{
	if (!m_pCompleter || !m_pCompleter->popup())
		return;

	QAbstractItemView* popup = m_pCompleter->popup();
	QAbstractItemModel* model = popup->model();
	if (!model || model->rowCount() == 0) {
		if (popup->verticalScrollBar())
			popup->verticalScrollBar()->setValue(popup->verticalScrollBar()->minimum());
		return;
	}

	QModelIndex first = model->index(0, 0);
	if (popup->selectionModel())
		popup->selectionModel()->setCurrentIndex(first, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
	popup->scrollTo(first, QAbstractItemView::PositionAtTop);
	if (popup->verticalScrollBar())
		popup->verticalScrollBar()->setValue(popup->verticalScrollBar()->minimum());
}

// Centralized helper to compute popup rect, optionally reset its scroll/selection and show it.
void CCodeEdit::ShowCompletionPopup(bool resetScroll)
{
	if (!m_pCompleter || !m_pCompleter->popup())
		return;

	QRect rect = m_pSourceCode->cursorRect();
	rect.setWidth(m_pCompleter->popup()->sizeHintForColumn(0)
		+ m_pCompleter->popup()->verticalScrollBar()->sizeHint().width());

	if (resetScroll)
		ResetPopupScrollState();

	m_pCompleter->complete(rect);
	if (m_popupTooltipTimer)
		m_popupTooltipTimer->start(150);
}

void CCodeEdit::OnCursorPositionChanged()
{
	CursorContext context = GetCursorContext();
	if (!IsInKeyPosition(context)) {
		HidePopupSafely();
	}
}

QStringList CCodeEdit::BuildFuzzyMatchesForCompletion(const QStringList& candidates, const QString& prefix) const
{
	QHash<QString, int> semanticScores;
	if (m_completionScoringCallback)
		semanticScores = m_completionScoringCallback(candidates, prefix);

	if (!m_completionMatchTextCallback)
		return BuildFuzzyMatches(candidates, prefix, semanticScores);

	QStringList matchCandidates;
	QHash<QString, QString> originalByMatch;
	QHash<QString, int> semanticScoresByMatch;
	QSet<QString> seenMatches;
	seenMatches.reserve(candidates.size());
	for (const QString& candidate : candidates) {
		const QString matchText = m_completionMatchTextCallback(candidate);
		if (matchText.isEmpty())
			continue;

		const QString normalizedMatch = matchText.toCaseFolded();
		const bool hasSemanticScore = semanticScores.contains(candidate);
		if (seenMatches.contains(normalizedMatch)) {
			if (hasSemanticScore) {
				const int score = semanticScores.value(candidate);
				if (!semanticScoresByMatch.contains(normalizedMatch)
					|| score > semanticScoresByMatch.value(normalizedMatch)) {
					originalByMatch[normalizedMatch] = candidate;
					semanticScoresByMatch[normalizedMatch] = score;
				}
			}
			continue;
		}

		seenMatches.insert(normalizedMatch);
		matchCandidates.append(matchText);
		originalByMatch.insert(normalizedMatch, candidate);
		if (hasSemanticScore)
			semanticScoresByMatch.insert(normalizedMatch, semanticScores.value(candidate));
	}

	const QString matchPrefix = m_completionMatchTextCallback(prefix);
	const QStringList fuzzyMatches = BuildFuzzyMatches(matchCandidates, matchPrefix, semanticScoresByMatch);
	QStringList result;
	result.reserve(fuzzyMatches.size());
	for (const QString& match : fuzzyMatches)
		result.append(originalByMatch.value(match.toCaseFolded(), match));

	return result;
}

// Helper: apply a fuzzy-model for the given prefix and return the fuzzy result list.
// This reuses a temporary QStringListModel (owned by 'this') for ranked results.
QStringList CCodeEdit::ApplyFuzzyModelForPrefix(const QString& prefix)
{
	if (!m_pCompleter)
		return QStringList();

	// Prefer using the full key segment when the cursor is in the key area
	CursorContext context = GetCursorContext();
	QString usePrefix;

	int equalsPos = context.text.indexOf('=');
	if (equalsPos != -1 && context.position <= equalsPos) {
		// Cursor is left of '=' -> use the whole text from line start up to '=' as the fuzzy prefix.
		// Trim whitespace but preserve tokens/characters (don't strip leading punctuation here).
		usePrefix = context.text.left(equalsPos).trimmed();
	}
	else {
		// Default: normalize the provided prefix (remove leading non-word chars)
		usePrefix = NormalizePrefixForFuzzy(prefix);
	}

	// Build fuzzy matches from visible candidates
	QStringList popupCandidates = m_visibleCandidates;
	if (m_completionFilterCallback) {
		QStringList filtered;
		filtered.reserve(popupCandidates.size());
		for (const QString& candidate : popupCandidates) {
			if (!m_completionFilterCallback(candidate, usePrefix))
				filtered.append(candidate);
		}
		popupCandidates.swap(filtered);
	}

	QStringList fuzzy = BuildFuzzyMatchesForCompletion(popupCandidates, usePrefix);

	if (fuzzy.isEmpty()) {
		HidePopupSafely();
		return fuzzy;
	}

	// Reuse the temporary model to avoid rebuilding the QObject/model hierarchy for every edit.
	if (!m_tempFuzzyModel)
		m_tempFuzzyModel = new QStringListModel(this);
	m_tempFuzzyModel->setStringList(fuzzy);

	// Replacing a completer-owned base model deletes it.
	// Clear the pointer so it can be recreated later.
	if (m_pCompleter->model() == m_baseModel && m_pCompleter->model() != m_tempFuzzyModel)
		m_baseModel = nullptr;
	if (m_pCompleter->model() != m_tempFuzzyModel)
		m_pCompleter->setModel(m_tempFuzzyModel);
	// Prevent a stale prefix from filtering the ranked fuzzy results again.
	m_pCompleter->setCompletionPrefix(QString());
	return fuzzy;
}

// Restore completer's model back to the base (visible) model and free any temporary model
void CCodeEdit::RestoreBaseCompletionModel()
{
	if (!m_pCompleter)
		return;

	// If a temp fuzzy model is active, restore the base model.
	if (m_tempFuzzyModel) {
		QStringListModel* stale = m_tempFuzzyModel;
		m_tempFuzzyModel = nullptr;
		// Recreate a base model deleted when the temporary model was installed.
		if (!m_baseModel) {
			m_baseModel = new QStringListModel(m_visibleCandidates, m_pCompleter);
		}
		m_pCompleter->setModel(m_baseModel);
		delete stale;
	}
}

bool CCodeEdit::IsKeyAvailableConsideringFuzzy(const QString& key, const QString& wordForFuzzy) const
{
	// First keep original fast path
	if (IsKeyAvailableInCompletionModel(key))
		return true;

	// If fuzzy matching not enabled, respect original behavior
	if (!GetFuzzyMatchingEnabled())
		return false;

	// Build candidate set: include both visible and case-correction candidates (unique)
	QStringList all = m_visibleCandidates;
	QSet<QString> seenCandidates;
	seenCandidates.reserve(all.size() + m_caseCorrectionCandidates.size());
	for (const QString& candidate : all)
		seenCandidates.insert(candidate.toCaseFolded());
	for (const QString& c : m_caseCorrectionCandidates) {
		const QString normalizedCandidate = c.toCaseFolded();
		if (seenCandidates.contains(normalizedCandidate))
			continue;
		seenCandidates.insert(normalizedCandidate);
		all.append(c);
	}

	if (all.isEmpty())
		return false;

	if (m_caseCorrectionFilterCallback) {
		QStringList filtered;
		filtered.reserve(all.size());
		for (const QString& candidate : all) {
			if (!m_caseCorrectionFilterCallback(candidate, wordForFuzzy))
				filtered.append(candidate);
		}
		all.swap(filtered);
	}

	if (all.isEmpty())
		return false;

	QStringList fuzzy = BuildFuzzyMatchesForCompletion(all, NormalizePrefixForFuzzy(wordForFuzzy));
	for (const QString& f : fuzzy) {
		if (f.compare(key, Qt::CaseInsensitive) == 0)
			return true;
	}
	return false;
}

void CCodeEdit::SetMaxFuzzyPrefixLength(int length)
{
	if (length < 4) length = 4; // minimum sensible bound
	s_maxFuzzyPrefixLength = length;
	//qDebug() << "[CodeEdit] s_maxFuzzyPrefixLength set to" << s_maxFuzzyPrefixLength;
}

int CCodeEdit::GetMaxFuzzyPrefixLength()
{
	return s_maxFuzzyPrefixLength;
}

void CCodeEdit::SetMinFuzzyPrefixLength(int length)
{
	if (length < AUTO_COMPLETE_MIN_LENGTH) length = AUTO_COMPLETE_MIN_LENGTH;
	s_minFuzzyPrefixLength = length;
	//qDebug() << "[CodeEdit] s_minFuzzyPrefixLength set to" << s_minFuzzyPrefixLength;
}

int CCodeEdit::GetMinFuzzyPrefixLength()
{
	return s_minFuzzyPrefixLength;
}

void CCodeEdit::SetFuzzyMatchingEnabled(bool bEnabled)
{
	if (s_fuzzyMatchingEnabled == bEnabled)
		return;
	s_fuzzyMatchingEnabled = bEnabled;
}

bool CCodeEdit::GetFuzzyMatchingEnabled()
{
	return s_fuzzyMatchingEnabled;
}

void CCodeEdit::ClearFuzzyCache()
{
	// Capture a representative key and a small sample of its values for logging
	QString keySample = s_fuzzyCache.firstKey();
	QStringList valueSample;
	if (!keySample.isEmpty()) {
		valueSample = s_fuzzyCache.sampleValues(keySample, s_fuzzyCache.logSample());
	}

	// Log before clearing using the captured sample (uses unified logger)
	LogCacheLocked(s_fuzzyCache, QStringLiteral("CLEAR_BEFORE"), keySample,
		valueSample.isEmpty() ? nullptr : &valueSample, s_fuzzyCache.size());

	// Clear fuzzy cache
	s_fuzzyCache.clear();

	// Log after clearing
	LogCacheLocked(s_fuzzyCache, QStringLiteral("CLEARED"), QString(), nullptr, 0);

	// Also clear token cache to avoid stale tokenizations
	ClearTokenCache();
}

// Helper method to show tooltip for the currently selected item in the completion popup
void CCodeEdit::ShowPopupTooltipForCurrentItem()
{
	if (!m_pCompleter || !m_pCompleter->popup() || !m_pCompleter->popup()->isVisible()
		|| !m_tooltipCallback || CCodeEdit::GetPopupTooltipsEnabled() == Qt::Unchecked)
		return;

	// Get the currently selected item in the popup
	QModelIndex currentIndex = m_pCompleter->popup()->currentIndex();
	if (!currentIndex.isValid())
		return;

	QString completionText = m_pCompleter->popup()->model()->data(currentIndex).toString();
	QString tooltipText = m_tooltipCallback(completionText);
	if (tooltipText.isEmpty())
		return;

	QPoint globalPos = CompletionItemDelegate::ComputePopupTooltipPosition(
		m_pCompleter->popup(),
		currentIndex,
		m_pCompleter->popup()->mapToGlobal(m_pCompleter->popup()->visualRect(currentIndex).bottomRight()),
		tooltipText);

	QToolTip::showText(globalPos, tooltipText, m_pCompleter->popup());
}

void CCodeEdit::SetPopupTooltipsEnabled(int checkState)
{
	// Accept Qt::CheckState values to allow Disabled/Basic/Full behavior
	s_popupTooltipsMode = checkState;
}

int CCodeEdit::GetPopupTooltipsEnabled()
{
	return s_popupTooltipsMode;
}

void CCodeEdit::OnPopupSelectionChanged(const QModelIndex& current, const QModelIndex& previous)
{
	if (CCodeEdit::GetPopupTooltipsEnabled() == Qt::Unchecked || !m_tooltipCallback || !current.isValid()
		|| !m_pCompleter || !m_pCompleter->popup() || !m_pCompleter->popup()->isVisible())
		return;

	// Only show tooltips when navigating with keyboard (not during mouse movements)
	// This prevents duplicate tooltips when moving the mouse over items
	if (QApplication::mouseButtons() != Qt::NoButton)
		return;

	// Add a short delay to avoid flickering tooltips during rapid navigation.
	if (m_popupTooltipTimer)
		m_popupTooltipTimer->start(150);
}

void CCodeEdit::SetFuzzyCacheLoggingEnabled(bool bEnabled)
{
	s_fuzzyCacheLoggingEnabled = bEnabled;
	//qDebug() << "[CodeEdit] s_fuzzyCacheLoggingEnabled =" << bEnabled;
}

bool CCodeEdit::GetFuzzyCacheLoggingEnabled()
{
	return s_fuzzyCacheLoggingEnabled;
}

void CCodeEdit::SetTokenCacheLoggingEnabled(bool bEnabled)
{
	s_tokenCacheLoggingEnabled = bEnabled;
	//qDebug() << "[CodeEdit] s_tokenCacheLoggingEnabled =" << bEnabled;
}

bool CCodeEdit::GetTokenCacheLoggingEnabled()
{
	return s_tokenCacheLoggingEnabled;
}
