#pragma once

#include <QSyntaxHighlighter>
#include <QVersionNumber>
#include <QCompleter>
#include <QHash>
#include <QStringListModel>

struct HighlightRule {
	QRegularExpression pattern;
	QTextCharFormat format;
};

struct SettingInfo {
	QString name;
	QString addedVersion;
	QString removedVersion;
	QString readdedVersion;
	QString renamedVersion;
	QString supersededBy;
	QString category;
	QString context;
	QString syntax;
	QMap<QString, QString> localizedSyntax;
	QString description;
	QMap<QString, QString> localizedDescriptions;
	QString requirements;
	QStringList completionItems;
	int completionScore = 0;
};

struct DisabledSettingRule {
	QString enabledKey;
	QString actions;
};

class QWidget;
class QTranslator;

class CIniHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT

public:
	explicit CIniHighlighter(bool bDarkMode, QTextDocument* parent = nullptr, bool enableValidation = true);
	virtual ~CIniHighlighter();

	// Settings validation, tooltip handling and auto completion
	enum class TooltipMode {
		Disabled = 0,        // Qt::Unchecked - no tooltips
		BasicInfo = 1,       // Qt::PartiallyChecked - setting name + description only
		FullTooltip = 2      // Qt::Checked - complete tooltip with all info
	};

	void loadSettingsIni(const QString& filePath);
	void applyUserIniOverrides(const QString& masterVersion, const QString& userIniPath);
	void setCurrentVersion(const QString& version);

	static QString BuildPopupTooltip(const QString& settingName, bool basic, const QString& settingValue = QString(), char currentContext = '\0');
	static QString BuildTooltipCore(const QString& settingName, bool includeMappings, bool includeContent, int reserveSize = 2048, bool preferDescriptionFirst = true, const QString& settingValue = QString(), char currentContext = '\0', bool softWrapDescription = false, const QString& language = QString(), const QTranslator* labels = nullptr);
	static QString GetBasicSettingTooltip(const QString& settingName, const QString& settingValue = QString(), char currentContext = '\0');
	static QString GetSettingTooltip(const QString& settingName, const QString& settingValue = QString(), char currentContext = '\0');
	static QString GetSettingTooltipForPopup(const QString& settingName, const QString& settingValue = QString(), char currentContext = '\0');
	static bool IsSettingsLoaded() { return settingsLoaded; }

	//
	// Read-only access to the settings schema for callers that are not an
	// editor - the MCP server needs to answer "is this a real setting" and
	// "what does Sandboxie say about it" without a text document in sight.
	//
	// The schema is already static and already parsed from SbieSettings.ini
	// here, including the .user.ini overrides, so these expose what exists
	// rather than introducing a second parser that could disagree with the
	// highlighter about what is valid.
	//
	static bool EnsureSettingsLoaded();
	static bool IsValidSetting(const QString& settingName);
	static QStringList GetSettingNames();
	static bool GetSettingInfo(const QString& settingName, SettingInfo* pInfo);
	static QString DocumentationKey(const QString& settingName, const QString& value = QString());
	static bool IsCommentLine(const QString& line);
	static bool ConfirmIniEditing(QWidget* parent = nullptr);
	static bool ValidateIniComments(const QString& section, QWidget* parent);

	static void ClearLanguageCache();
	static void ClearHideConfCache();
	static void ClearThemeCache();
	static void SetTooltipMode(int checkState);
	static TooltipMode GetTooltipMode();
	static QString getCurrentLanguage();
	static QString normalizeLanguage(const QString& language);
	static QString selectLocalizedContentOptimized(const QString& defaultContent,
		const QMap<QString, QString>& localizedMap,
		const QString& currentLang);

	// Autocompletion support
	static QStringList GetCompletionCandidates();
	static QString GetCompletionInsertionText(const QString& candidateKey);
	static QString GetCompletionMatchText(const QString& candidateKey);
	static QHash<QString, int> GetCompletionScores(const QStringList& candidates, const QString& inputKey);
	static QString FindCaseCorrectedKey(const QString& wrongKey);
	static bool IsValidKey(const QString& keyName);
	static bool IsKeyHiddenFromPopup(const QString& keyName);
	static bool ShouldHideCompletionCandidate(const QString& inputKey, const QString& candidateKey, char context);

	static QHash<QString, QString> hideConfRules; // setting -> action
	static QHash<QString, QString> hideConfExclusions; // setting -> action
	static QMutex hideConfMutex;
	static QHash<QString, DisabledSettingRule> disabledSettings;
	static QHash<int, QString> disabledActionDescriptions;
	static QHash<int, QMap<QString, QString>> localizedDisabledActionDescriptions;

	static bool IsKeyHiddenFromContext(const QString& keyName, char context);
	static bool IsValidTooltipContext(const QString& hoveredText);

	static int getMaxSettingNameLengthOrDefault();
	static int getMinSettingNameLengthOrDefault();

	static void MarkSettingsDirty();
	static void MarkUserSettingsDirty();

	static QString s_tooltipBgColorDark, s_tooltipBgColorLight;
	static QString s_tooltipTextColorDark, s_tooltipTextColorLight;

    // End Settings validation, tooltip handling and auto completion

protected:
    void highlightBlock(const QString &text) override;

private:
    QVector<HighlightRule> highlightRules;

    QTextCharFormat sectionFormat;
    QTextCharFormat keyFormat;
    QTextCharFormat valueFormat;
    QTextCharFormat commentFormat;
    QTextCharFormat equalsFormat; // New format for '=' character
    QTextCharFormat valuePrefixFormat; // Process selectors and numeric values
    QTextCharFormat separatorFormat;   // Value grammar delimiters
	QTextCharFormat futureKeyFormat;   // Format for future keys
	QTextCharFormat removedKeyFormat;  // Format for removed keys
	QTextCharFormat renamedKeyFormat;  // Format for renamed keys
	QTextCharFormat unknownKeyFormat;  // Format for unknown keys

    QTextCharFormat valueFieldFormat;
    QTextCharFormat valueActionFormat;
    QTextCharFormat valueLiteralFormat;
    QTextCharFormat valueBracketFormat;

	// Settings validation, tooltip handling and auto completion
	QVersionNumber m_currentVersion;
	bool m_enableValidation;

	static const QString DEFAULT_SETTINGS_FILE;
	static const QString DEFAULT_VERSION;

	static QVersionNumber s_currentVersion;
	static QString s_currentLanguage;
	static QMutex s_languageMutex;
	static QHash<QString, SettingInfo> validSettings;
	static QDateTime lastFileModified;
	static QDateTime lastUserFileModified;
	static bool settingsLoaded;
	static bool userIniLoaded;
	static QMutex settingsMutex;
	static QMutex userSettingsMutex;
	static QString s_masterVersion;
	static QHash<QString, QString> tooltipCache;
	static QMutex tooltipCacheMutex;
	static TooltipMode s_tooltipMode;
	static QMutex s_tooltipModeMutex;
	static QHash<QString, SettingInfo> templateMetadata;

	static QVersionNumber getCurrentVersion();
	static QString sanitizeHtmlInput(const QString& input);
	static bool isValidForTooltip(const QString& settingName);
	static QString makeTooltipCacheKey(const QString& prefix, const QString& settingName, const QString& settingValue, char currentContext);
	static QString buildPopupTooltipCore(const QString& settingName, bool basic, const QString& settingValue, char currentContext);
	static QString buildTooltipCore(const QString& settingName, bool includeMappings, bool includeContent, int reserveSize, bool preferDescriptionFirst, const QString& settingValue, char currentContext, bool softWrapDescription = false, const QString& language = QString(), const QTranslator* labels = nullptr);
	static bool findDisabledSettingRule(const QString& settingName, DisabledSettingRule& rule);
	static void ensureDisabledSettingAliases();
	static SettingInfo resolveSettingInfo(const QString& settingName, const QString& settingValue);
	static void mergeMissingSettingInfo(SettingInfo& target, const SettingInfo& fallback);
	static void prependDisabledActionDescription(SettingInfo& info, const DisabledSettingRule& rule);
	
	static QString sanitizeVersion(const QString& versionString, bool useDefaultOnInvalid = false);
	static QString mergeHtmlStyles(const QString& baseStyle, const QString& additionalStyle);
	static QTextCharFormat determineKeyFormat(const SettingInfo& info, const QVersionNumber& currentVersion,
		const QTextCharFormat& keyFormat, const QTextCharFormat& futureKeyFormat, 
		const QTextCharFormat& removedKeyFormat, const QTextCharFormat& renamedKeyFormat,
		const QTextCharFormat& unknownKeyFormat);
	
	// Generic iterator helper template
	template<typename ContainerType, typename FunctionType>
	static void processContainer(const ContainerType& container, FunctionType&& func);
	
	static void addVersionRows(QString& tooltip, const SettingInfo& info, const QString& labelStyle, const QTranslator* labels);
	static void processMappingsOptimized(QString& tooltip, const SettingInfo& info,
		const QString& currentLang, const QString& labelStyle, const QTranslator* labels);
	static void processContentOptimized(QString& tooltip, const SettingInfo& info,
		const QString& currentLang, const QString& settingName,
		const QString& labelStyle, bool softWrapDescription, const QTranslator* labels);
	static QString processTextLineOptimized(const QString& text, const QString& settingName);

	static QString extractLanguageCode(const QString& key, const QString& prefix);

	enum class KeywordType {
		Context,
		Category,
		Requirements
	};

	template<KeywordType Type>
	struct KeywordInfo {
		QString keyword;
		QString displayName;
		QString action;
	};

	struct TooltipStyle {
		QString color = "";           // red, green, blue, etc.
		bool bold = false;
		bool italic = false;
		bool underline = false;
		QString alignment;           // "left", "center", "right", or empty

		QString toHtmlStyle() const;
	};

    struct TooltipCellStyles {
        TooltipStyle left;
        TooltipStyle right;
    };

    static TooltipCellStyles parseStyleConfig(const QString& styleConfig);

    struct TooltipThemeCache {
        bool darkMode = false;
        QString bgColor;
        QString textColor;
        QString tableStyle;
        QString labelStyle;
        bool valid = false;
    };
    static const TooltipThemeCache& getTooltipThemeCache();

    template<KeywordType Type>
    using KeywordMappings = QList<KeywordInfo<Type>>;
    template<KeywordType Type>
    using LocalizedKeywordMappings = QMap<QString, KeywordMappings<Type>>;

    template<KeywordType Type>
    struct KeywordGroup {
        KeywordMappings<Type> mappings;
        LocalizedKeywordMappings<Type> localizedMappings;
        TooltipCellStyles tooltipStyle;
        
        void clear() {
            mappings.clear();
            localizedMappings.clear();
            tooltipStyle = TooltipCellStyles();
        }
    };
    
    static KeywordGroup<KeywordType::Context> contextData;
    static KeywordGroup<KeywordType::Category> categoryData;
    static KeywordGroup<KeywordType::Requirements> requirementsData;

    static QMap<QString, TooltipCellStyles> genericStyles;
    static TooltipCellStyles getGenericStyles(const QString& rowType);

	template<KeywordType Type>
	static KeywordMappings<Type> parseKeywordMappings(const QString& value);

	template<KeywordType Type>
	static KeywordMappings<Type> getEffectiveMappingsWithActionFallback(
		const KeywordGroup<Type>& data, const QString& currentLang);
	static QString buildContextWarning(const SettingInfo& info, char currentContext, const QString& currentLang);
	static QString getContextWarningTemplate(const QString& currentLang);
	static KeywordMappings<KeywordType::Context> getDisplayableContextMappings(const QString& currentLang);

	template<typename KeywordInfoType>
	static void processKeywordMappings(
		const QString& displayText,
		const QList<KeywordInfoType>& effectiveMappings,
		const QString& labelText,
		const QString& labelStyle,
		const QString& valuePrefix,
		const TooltipCellStyles& cellStyles,
		QString& tooltip);

    template<KeywordType Type>
    static bool processConfigKeyword(const QString& key, const QString& value, 
                                   const QString& baseKey, 
                                   KeywordGroup<Type>& keywordGroup);

	// No particular style. A function and not "TooltipCellStyles{}" in the
	// default arguments below, which GCC cannot build while the class that
	// holds the type is still being defined.
	static const TooltipCellStyles& noCellStyles();

	// Unified tooltip row generation
	static void appendGenericTooltipRow(QString& tooltip, const QString& label, const QString& value,
		const QString& labelStyle, const QString& valuePrefix = ": ",
		const TooltipCellStyles& cellStyles = noCellStyles());
	
	static void appendMultiLineTooltipRow(QString& tooltip, const QString& label, 
		const QStringList& lines, const QString& labelStyle, const QString& valuePrefix,
		const QString& settingName, bool applySpecialFormatting = false,
		const TooltipCellStyles& cellStyles = noCellStyles());

	static void appendTableRowForContent(QString& tooltip, const QString& label, const QString& content, const QString& labelStyle, const QString& valuePrefix, const QString& settingName, bool isSyntax, const QString& styleKey = QString());

    static QString getOrSetTooltipCache(const QString& cacheKey, const std::function<QString()>& generator);

	static void parseHideConfRules(const QString& value, QHash<QString, QString>& rules);
	static void parseDisabledSettingsRules(const QString& value);
	static void parseDisabledActionDescription(const QString& key, const QString& value);
	static bool matchesWildcard(const QString& pattern, const QString& text);
	static QString convertWildcardToRegex(const QString& wildcard);

	static int s_maxSettingNameLength;
	static bool s_maxSettingNameLengthValid;
	static int s_minSettingNameLength;
	static bool s_minSettingNameLengthValid;

	void reloadSettingsIniIfNeeded(const QString& userIniPath, const QFileInfo& userFileInfo);
	void reloadUserIniIfNeeded(const QString& userIniPath, const QFileInfo& userFileInfo);

	static bool settingsDirty;
	static bool userSettingsDirty;
	// End Settings validation, tooltip handling and auto completion
};
