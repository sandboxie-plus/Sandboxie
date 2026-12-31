/*
 * Copyright 2026 David Xanatos, xanasoft.com
 *
 * This program is free software: you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation, either version 3 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *   along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifdef KERNEL_MODE
#include "core/drv/my_winnt.h"
#else
#include <windows.h>
#include <string.h>
#include <wchar.h>
#endif

#include "list.h"

#ifndef PROGRAM_CONTROL_RULE_NO_CRT
#define PROGRAM_CONTROL_RUNTIME_TEMP_NO_CRT
#define PROGRAM_CONTROL_RULE_NO_CRT
#endif

#include "program_control_runtime.h"

#define PATTERN XPATTERN
#include "pattern.h"
#undef PATTERN

#ifdef PROGRAM_CONTROL_RUNTIME_TEMP_NO_CRT
#undef PROGRAM_CONTROL_RULE_NO_CRT
#undef PROGRAM_CONTROL_RUNTIME_TEMP_NO_CRT
#endif

static const WCHAR *ProgramControl_RuntimeCanonicalSettingName(const WCHAR *setting)
{
    if (!setting)
        return NULL;

    if (_wcsicmp(setting, L"ForceProcess") == 0)
        return L"ForceProcess";
    if (_wcsicmp(setting, L"ForceFolder") == 0)
        return L"ForceFolder";
    if (_wcsicmp(setting, L"ForceChildren") == 0)
        return L"ForceChildren";
    if (_wcsicmp(setting, L"BreakoutProcess") == 0)
        return L"BreakoutProcess";
    if (_wcsicmp(setting, L"BreakoutFolder") == 0)
        return L"BreakoutFolder";
    if (_wcsicmp(setting, L"BreakoutDocument") == 0)
        return L"BreakoutDocument";

    return setting;
}

static WCHAR *ProgramControl_RuntimeDupString(POOL *pool, const WCHAR *text)
{
    size_t len;
    size_t bytes;
    WCHAR *copy;

    if (!pool || !text)
        return NULL;

    len = wcslen(text);
    bytes = (len + 1) * sizeof(WCHAR);

    copy = (WCHAR *)Pool_Alloc(pool, (ULONG)bytes);
    if (!copy)
        return NULL;

    memcpy(copy, text, bytes);
    return copy;
}

static SBIE_RT_RULE_LIST *ProgramControl_RuntimeSelectRuleList(
    SBIE_RT_RULESET *ruleset,
    const WCHAR *setting)
{
    if (!ruleset || !setting)
        return NULL;

    if (_wcsicmp(setting, L"ForceProcess") == 0)
        return &ruleset->force_process;
    if (_wcsicmp(setting, L"ForceFolder") == 0)
        return &ruleset->force_folder;
    if (_wcsicmp(setting, L"ForceChildren") == 0)
        return &ruleset->force_children;
    if (_wcsicmp(setting, L"BreakoutProcess") == 0)
        return &ruleset->breakout_process;
    if (_wcsicmp(setting, L"BreakoutFolder") == 0)
        return &ruleset->breakout_folder;
    if (_wcsicmp(setting, L"BreakoutDocument") == 0)
        return &ruleset->breakout_document;

    return NULL;
}

static int ProgramControl_RuntimeAppendRule(
    SBIE_RT_RULESET *ruleset,
    SBIE_RT_RULE_LIST *list,
    const SBIE_RT_RULE *rule)
{
    SBIE_RT_RULE *newRules;
    ULONG newCapacity;
    size_t bytes;

    if (!ruleset || !ruleset->pool || !list || !rule)
        return 0;

    if (list->count == list->capacity) {
        newCapacity = list->capacity ? (list->capacity * 2) : 4;
        bytes = (size_t)newCapacity * sizeof(SBIE_RT_RULE);

        newRules = (SBIE_RT_RULE *)Pool_Alloc(ruleset->pool, (ULONG)bytes);
        if (!newRules)
            return 0;

        if (list->rules && list->count)
            memcpy(newRules, list->rules, (size_t)list->count * sizeof(SBIE_RT_RULE));

        list->rules = newRules;
        list->capacity = newCapacity;
    }

    list->rules[list->count] = *rule;
    ++list->count;
    return 1;
}

static int ProgramControl_RuntimeShouldIgnoreBroadBreakoutProcessRule(
    const WCHAR *setting,
    const SBIE_NORMALIZED_RULE *rule)
{
    if (!setting || !rule || !rule->base_rule)
        return 0;

    if (_wcsicmp(setting, L"BreakoutProcess") != 0)
        return 0;

    if (!(wcschr(rule->base_rule, L'*') || wcschr(rule->base_rule, L'?')))
        return 0;

    if (ProgramControl_RuleLooksLikePath(rule->base_rule))
        return 0;

    return ProgramControl_IsBroadWildcardImageRule(rule->base_rule) ? 1 : 0;
}

static int ProgramControl_RuntimeCompileBackend(
    POOL *pool,
    SBIE_RT_RULE *rule,
    int useRuleExtensions)
{
    const WCHAR *baseRule;
    const WCHAR *ptr;
    int hasWildcard;
    int hasHexPattern = 0;

    if (!pool || !rule || !rule->normalized.base_rule || !*rule->normalized.base_rule)
        return 0;

    baseRule = rule->normalized.base_rule;
    hasWildcard = (wcschr(baseRule, L'*') || wcschr(baseRule, L'?')) ? 1 : 0;

    // Native hexadecimal tokens also apply without ordinary wildcards.
    for (ptr = baseRule; *ptr; ++ptr) {
        if (_wcsnicmp(ptr, L"__hex", 5) == 0) {
            hasHexPattern = 1;
            break;
        }
    }

    rule->backend_kind = SBIE_RT_BACKEND_NONE;
    rule->backend_state = NULL;

    if (rule->rule_kind == SBIE_RULE_KIND_PROCESS) {
        if (!ProgramControl_RuleLooksLikePath(baseRule)) {
            if (baseRule[0] != L'<' && hasHexPattern) {
                rule->backend_kind = SBIE_RT_BACKEND_IMAGE_PATTERN;
                rule->backend_state = Pattern_Create(pool, baseRule, TRUE, 0);
                return (rule->backend_state != NULL) ? 1 : 0;
            }
            rule->backend_kind = hasWildcard ? SBIE_RT_BACKEND_IMAGE_WILDCARD : SBIE_RT_BACKEND_EXACT_STRING;
            return 1;
        }
    }

    if (hasWildcard || (hasHexPattern && rule->rule_kind != SBIE_RULE_KIND_PROCESS)) {
        rule->backend_kind = SBIE_RT_BACKEND_PATH_PATTERN;
        rule->backend_state = Pattern_Create(pool, baseRule, TRUE, 0);
        return (rule->backend_state != NULL) ? 1 : 0;
    }

    // Legacy BreakoutFolder literals match only the executable's directory.
    // Keep ForceFolder and extension-enabled recursive matching unchanged.
    rule->backend_kind = !useRuleExtensions && _wcsicmp(rule->setting_name, L"BreakoutFolder") == 0
        ? SBIE_RT_BACKEND_EXACT_FOLDER : SBIE_RT_BACKEND_EXACT_STRING;
    return 1;
}

typedef struct _PROGRAM_CONTROL_RUNTIME_LOWER_TEXT
{
    WCHAR text[512];
    const WCHAR *source;
    unsigned long length;
} PROGRAM_CONTROL_RUNTIME_LOWER_TEXT;

static int ProgramControl_RuntimeMatchPatternLowerEx(
    const SBIE_RT_RULESET *ruleset,
    XPATTERN *pattern,
    const WCHAR *text,
    unsigned long textLen,
    int *evaluationFailed,
    PROGRAM_CONTROL_RUNTIME_LOWER_TEXT *preparedText,
    int reuseShortText)
{
    size_t bytes;
    WCHAR *lowerText;
    unsigned long i;
    int matched;
    int usedPool = 0;

    if (!ruleset || !pattern || !text)
        return 0;

    if (!textLen)
        textLen = (unsigned long)wcslen(text);

    bytes = ((size_t)textLen + 1) * sizeof(WCHAR);
    if ((textLen + 1) <= (sizeof(preparedText->text) / sizeof(preparedText->text[0])))
        lowerText = preparedText->text;
    else {
        lowerText = (WCHAR *)Pool_Alloc(ruleset->pool, (ULONG)bytes);
        if (!lowerText) {
            if (evaluationFailed)
                *evaluationFailed = 1;
            return 0;
        }
        usedPool = 1;
    }

    // Long paths retain per-pattern allocations; only short candidates can be reused.
    if (usedPool || !reuseShortText ||
            preparedText->source != text || preparedText->length != textLen) {
        for (i = 0; i < textLen; ++i)
            lowerText[i] = text[i];
        lowerText[textLen] = L'\0';
        _wcslwr(lowerText);
        if (!usedPool) {
            preparedText->source = reuseShortText ? text : NULL;
            preparedText->length = textLen;
        }
    }

    matched = Pattern_Match(pattern, lowerText, (int)textLen) ? 1 : 0;

    if (usedPool)
        Pool_Free(lowerText, (ULONG)bytes);

    return matched;
}

static int ProgramControl_RuntimeMatchPatternLower(
    const SBIE_RT_RULESET *ruleset,
    XPATTERN *pattern,
    const WCHAR *text,
    unsigned long textLen,
    int *evaluationFailed)
{
    PROGRAM_CONTROL_RUNTIME_LOWER_TEXT lowerText;

    lowerText.source = NULL;
    return ProgramControl_RuntimeMatchPatternLowerEx(
        ruleset, pattern, text, textLen, evaluationFailed, &lowerText, 0);
}

static int ProgramControl_RuntimeMatchProcessRule(
    const SBIE_RT_RULESET *ruleset,
    const SBIE_RT_RULE *rule,
    const WCHAR *imageName,
    const WCHAR *imagePath,
    unsigned long imagePathLen,
    BreakoutMatchImageFn matchImage,
    void *matchContext,
    int *evaluationFailed)
{
    if (!rule || !rule->normalized.base_rule || !imageName || !*imageName || !imagePath || !*imagePath)
        return 0;

    if (matchImage && rule->normalized.base_rule[0] == L'<')
        return matchImage(rule->normalized.base_rule, imageName, matchContext) ? 1 : 0;

    if (!imagePathLen)
        imagePathLen = (unsigned long)wcslen(imagePath);

    switch (rule->backend_kind) {
    case SBIE_RT_BACKEND_EXACT_STRING:
    case SBIE_RT_BACKEND_IMAGE_WILDCARD:
        return ProgramControl_MatchProcessRule(rule->normalized.base_rule, imageName, imagePath, imagePathLen);
    case SBIE_RT_BACKEND_IMAGE_PATTERN:
        return ProgramControl_RuntimeMatchPatternLower(ruleset, (XPATTERN *)rule->backend_state, imageName, 0, evaluationFailed);
    case SBIE_RT_BACKEND_PATH_PATTERN:
        return ProgramControl_RuntimeMatchPatternLower(ruleset, (XPATTERN *)rule->backend_state, imagePath, imagePathLen, evaluationFailed);
    default:
        return 0;
    }
}

static int ProgramControl_RuntimeMatchFolderRule(
    const SBIE_RT_RULESET *ruleset,
    const SBIE_RT_RULE *rule,
    const WCHAR *path,
    unsigned long pathLen,
    PROGRAM_CONTROL_RUNTIME_LOWER_TEXT *lowerText,
    int *evaluationFailed)
{
    if (!rule || !rule->normalized.base_rule || !path || !*path)
        return 0;

    if (!pathLen)
        pathLen = (unsigned long)wcslen(path);

    switch (rule->backend_kind) {
    case SBIE_RT_BACKEND_EXACT_FOLDER:
        return wcslen(rule->normalized.base_rule) == pathLen &&
            _wcsnicmp(rule->normalized.base_rule, path, pathLen) == 0;
    case SBIE_RT_BACKEND_EXACT_STRING:
        return ProgramControl_MatchFolderRuleNormalized(&rule->normalized, path, pathLen);
    case SBIE_RT_BACKEND_PATH_PATTERN:
    {
        int fullPathMatched = 0;

        if (_wcsicmp(rule->setting_name, L"BreakoutFolder") == 0 && path[pathLen] == L'\\')
            fullPathMatched = ProgramControl_RuntimeMatchPatternLowerEx(
                ruleset, (XPATTERN *)rule->backend_state, path, (unsigned long)wcslen(path), evaluationFailed, lowerText, 0);

        // ForceFolder uses only the caller-supplied directory prefix.
        if (!fullPathMatched &&
            !ProgramControl_RuntimeMatchPatternLowerEx(ruleset, (XPATTERN *)rule->backend_state, path, pathLen,
                evaluationFailed, lowerText, _wcsicmp(rule->setting_name, L"ForceFolder") == 0))
            return 0;

        // Preserve the accepted native directory or filename match during depth checks.
        // A filename match must not count as directory depth.
        if (rule->normalized.has_recursive)
            return ProgramControl_MatchFolderRuleNormalizedEx(
                &rule->normalized, path, pathLen, fullPathMatched, !fullPathMatched);
        return 1;
    }
    default:
        return 0;
    }
}

static int ProgramControl_RuntimeMatchDocumentRule(
    const SBIE_RT_RULESET *ruleset,
    const SBIE_RT_RULE *rule,
    const WCHAR *path,
    unsigned long pathLen,
    int *evaluationFailed)
{
    if (!rule || !rule->normalized.base_rule || !path || !*path)
        return 0;

    if (!pathLen)
        pathLen = (unsigned long)wcslen(path);

    switch (rule->backend_kind) {
    case SBIE_RT_BACKEND_EXACT_STRING:
    case SBIE_RT_BACKEND_IMAGE_WILDCARD:
        return ProgramControl_MatchDocumentRule(rule->normalized.base_rule, path, pathLen);
    case SBIE_RT_BACKEND_PATH_PATTERN:
        return ProgramControl_RuntimeMatchPatternLower(ruleset, (XPATTERN *)rule->backend_state, path, pathLen, evaluationFailed);
    default:
        return 0;
    }
}

static int ProgramControl_RuntimeMatchScope(
    const SBIE_RT_RULE *rule,
    const WCHAR *imageName,
    BreakoutMatchImageFn matchImage,
    void *matchContext,
    unsigned long *outLevel)
{
    int matched;

    if (outLevel)
        *outLevel = 2;

    if (!rule)
        return 0;

    if (!rule->has_scope)
        return 1;

    if (!imageName || !*imageName || !matchImage || !rule->scope_rule || !*rule->scope_rule)
        return 0;

    matched = matchImage(rule->scope_rule, imageName, matchContext) ? 1 : 0;
    if (rule->scope_invert)
        matched = !matched;

    if (matched && outLevel)
        *outLevel = (unsigned long)rule->scope_level;

    return matched;
}

static void ProgramControl_RuntimeStoreMatch(
    SBIE_RT_MATCH *match,
    const SBIE_RT_RULE *rule,
    unsigned long level)
{
    if (!match || !rule)
        return;

    match->matched = 1;
    match->rule = rule;
    match->base_rule = rule->normalized.base_rule;
    match->target_box = rule->normalized.target_box;
    match->has_target_box = rule->normalized.has_target_box;
    match->has_priority = rule->normalized.has_priority;
    match->priority = rule->normalized.has_priority ? rule->normalized.priority : -1;
    match->level = (long)level;
}

static void ProgramControl_RuntimeStoreTargetMatch(
    SBIE_RT_MATCH *match,
    const SBIE_RT_RULE *rule,
    unsigned long level)
{
    if (!match || !rule || !rule->normalized.has_target_box)
        return;

    match->target_matched = 1;
    match->target_rule = rule;
    match->target_candidate_box = rule->normalized.target_box;
    match->target_has_priority = rule->normalized.has_priority;
    match->target_priority = rule->normalized.has_priority ? rule->normalized.priority : -1;
    match->target_level = (long)level;
}

typedef struct _PROGRAM_CONTROL_RUNTIME_MATCH_STATE
{
    int has_match;
    int has_priority;
    long priority;
    unsigned long level;
} PROGRAM_CONTROL_RUNTIME_MATCH_STATE;

static void ProgramControl_RuntimeUpdateBestMatch(
    const SBIE_RT_RULE *rule,
    unsigned long level,
    PROGRAM_CONTROL_RUNTIME_MATCH_STATE *overall,
    PROGRAM_CONTROL_RUNTIME_MATCH_STATE *targeted,
    SBIE_RT_MATCH *outMatch)
{
    if (outMatch && rule->disabled_target)
        outMatch->disabled_target_matched = 1;

    if (rule->normalized.has_target_box &&
        ProgramControl_ShouldReplaceTargetMatch(
            targeted->has_match,
            targeted->has_priority,
            targeted->priority,
            targeted->level,
            rule->normalized.has_priority,
            rule->normalized.priority,
            level)) {
        targeted->has_match = 1;
        targeted->has_priority = rule->normalized.has_priority;
        targeted->priority = rule->normalized.has_priority ? rule->normalized.priority : -1;
        targeted->level = level;
        if (outMatch)
            ProgramControl_RuntimeStoreTargetMatch(outMatch, rule, level);
    }

    if (!ProgramControl_ShouldReplaceTargetMatch(
            overall->has_match,
            overall->has_priority,
            overall->priority,
            overall->level,
            rule->normalized.has_priority,
            rule->normalized.priority,
            level))
        return;

    overall->has_match = 1;
    overall->has_priority = rule->normalized.has_priority;
    overall->priority = rule->normalized.has_priority ? rule->normalized.priority : -1;
    overall->level = level;
    if (outMatch)
        ProgramControl_RuntimeStoreMatch(outMatch, rule, level);
}

int ProgramControl_RuntimeMatchProcessList(
    const SBIE_RT_RULESET *ruleset,
    const SBIE_RT_RULE_LIST *list,
    const WCHAR *imageName,
    const WCHAR *imagePath,
    BreakoutMatchImageFn matchImage,
    void *matchContext,
    int firstMatchOnly,
    SBIE_RT_MATCH *outMatch)
{
    ULONG i;
    PROGRAM_CONTROL_RUNTIME_MATCH_STATE overall = {0, 0, -1, (unsigned long)-1};
    PROGRAM_CONTROL_RUNTIME_MATCH_STATE targeted = {0, 0, -1, (unsigned long)-1};

    if (outMatch)
        ProgramControl_RuntimeInitMatch(outMatch);

    if (!ruleset || !list || !imageName || !*imageName || !imagePath || !*imagePath)
        return 0;

    for (i = 0; i < list->count; ++i) {
        const SBIE_RT_RULE *rule = &list->rules[i];
        unsigned long level = 2;

        if (!ProgramControl_RuntimeMatchProcessRule(ruleset, rule, imageName, imagePath, 0, matchImage, matchContext,
                outMatch ? &outMatch->evaluation_failed : NULL))
            continue;

        if (!ProgramControl_RuntimeMatchScope(
                rule, imageName, matchImage, matchContext, &level))
            continue;

        ProgramControl_RuntimeUpdateBestMatch(rule, level, &overall, &targeted, outMatch);
        if (firstMatchOnly)
            return 1;
    }

    return overall.has_match;
}

int ProgramControl_RuntimeMatchFolderList(
    const SBIE_RT_RULESET *ruleset,
    const SBIE_RT_RULE_LIST *list,
    const WCHAR *imageName,
    BreakoutMatchImageFn matchImage,
    void *matchContext,
    const WCHAR *path,
    unsigned long pathLen,
    int skipWildcardPaths,
    int firstMatchOnly,
    SBIE_RT_MATCH *outMatch)
{
    ULONG i;
    PROGRAM_CONTROL_RUNTIME_LOWER_TEXT lowerText;
    PROGRAM_CONTROL_RUNTIME_MATCH_STATE overall = {0, 0, -1, (unsigned long)-1};
    PROGRAM_CONTROL_RUNTIME_MATCH_STATE targeted = {0, 0, -1, (unsigned long)-1};

    if (outMatch)
        ProgramControl_RuntimeInitMatch(outMatch);

    if (!ruleset || !list || !path || !*path)
        return 0;

    lowerText.source = NULL;

    for (i = 0; i < list->count; ++i) {
        const SBIE_RT_RULE *rule = &list->rules[i];
        unsigned long level = 2;

        if (skipWildcardPaths && rule->backend_kind == SBIE_RT_BACKEND_PATH_PATTERN)
            continue;

        if (!ProgramControl_RuntimeMatchScope(rule, imageName, matchImage, matchContext, &level))
            continue;

        if (!ProgramControl_RuntimeMatchFolderRule(ruleset, rule, path, pathLen, &lowerText,
                outMatch ? &outMatch->evaluation_failed : NULL))
            continue;

        ProgramControl_RuntimeUpdateBestMatch(rule, level, &overall, &targeted, outMatch);
        if (firstMatchOnly)
            return 1;
    }

    return overall.has_match;
}

static int ProgramControl_RuntimeFindBestDocumentMatch(
    const SBIE_RT_RULESET *ruleset,
    const SBIE_RT_RULE_LIST *list,
    const WCHAR *imageName,
    BreakoutMatchImageFn matchImage,
    void *matchContext,
    const WCHAR *path,
    unsigned long pathLen,
    SBIE_RT_MATCH *outMatch)
{
    ULONG i;
    PROGRAM_CONTROL_RUNTIME_MATCH_STATE overall = {0, 0, -1, (unsigned long)-1};
    PROGRAM_CONTROL_RUNTIME_MATCH_STATE targeted = {0, 0, -1, (unsigned long)-1};

    if (outMatch)
        ProgramControl_RuntimeInitMatch(outMatch);

    if (!ruleset || !list || !path || !*path)
        return 0;

    for (i = 0; i < list->count; ++i) {
        const SBIE_RT_RULE *rule = &list->rules[i];
        unsigned long level = 2;

        if (!ProgramControl_RuntimeMatchScope(rule, imageName, matchImage, matchContext, &level))
            continue;

        if (!ProgramControl_RuntimeMatchDocumentRule(ruleset, rule, path, pathLen,
                outMatch ? &outMatch->evaluation_failed : NULL))
            continue;

        ProgramControl_RuntimeUpdateBestMatch(rule, level, &overall, &targeted, outMatch);
    }

    return overall.has_match;
}

void ProgramControl_RuntimeInitMatch(SBIE_RT_MATCH *match)
{
    if (!match)
        return;

    memset(match, 0, sizeof(*match));
    match->priority = -1;
    match->level = -1;
    match->target_priority = -1;
    match->target_level = -1;
}

int ProgramControl_RuntimeGetApplicableTargetBox(
    const SBIE_RT_MATCH *match,
    const WCHAR **outTargetBox)
{
    if (outTargetBox)
        *outTargetBox = NULL;

    if (!match || !match->matched || !match->target_matched ||
        !match->target_candidate_box || !*match->target_candidate_box)
        return 0;

    if (!ProgramControl_ShouldAcceptTargetChoice(
            match->matched,
            match->has_priority,
            match->priority,
            (unsigned long)match->level,
            match->target_matched,
            match->target_has_priority,
            match->target_priority,
            (unsigned long)match->target_level))
        return 0;

    if (outTargetBox)
        *outTargetBox = match->target_candidate_box;
    return 1;
}

void ProgramControl_RuntimeInitRuleset(SBIE_RT_RULESET *ruleset, POOL *pool)
{
    if (!ruleset)
        return;

    memset(ruleset, 0, sizeof(*ruleset));
    ruleset->pool = pool;
}

void ProgramControl_RuntimeFreeRuleset(SBIE_RT_RULESET *ruleset)
{
    SBIE_RT_RULE_LIST *lists[6];
    int i;
    ULONG j;

    if (!ruleset)
        return;

    lists[0] = &ruleset->force_process;
    lists[1] = &ruleset->force_folder;
    lists[2] = &ruleset->force_children;
    lists[3] = &ruleset->breakout_process;
    lists[4] = &ruleset->breakout_folder;
    lists[5] = &ruleset->breakout_document;

    for (i = 0; i < 6; ++i) {
        SBIE_RT_RULE_LIST *list = lists[i];

        if (!list || !list->rules)
            continue;

        for (j = 0; j < list->count; ++j) {
            SBIE_RT_RULE *rule = &list->rules[j];
            if ((rule->backend_kind == SBIE_RT_BACKEND_PATH_PATTERN ||
                 rule->backend_kind == SBIE_RT_BACKEND_IMAGE_PATTERN) && rule->backend_state) {
                Pattern_Free((XPATTERN *)rule->backend_state);
                rule->backend_state = NULL;
            }
        }

        list->rules = NULL;
        list->count = 0;
        list->capacity = 0;
    }

    ruleset->pool = NULL;
}

int ProgramControl_RuntimeCompileSetting(
    SBIE_RT_RULESET *ruleset,
    const WCHAR *setting,
    const WCHAR *value,
    int useRuleExtensions)
{
    SBIE_PROGRAM_RULE_KIND ruleKind;
    SBIE_RT_RULE_LIST *list;
    SBIE_RT_RULE rule;
    WCHAR *storage;
    WCHAR *valuePart;
    unsigned long scopeLevel = 2;
    int alertSetting;

    if (!ruleset || !ruleset->pool || !setting || !value || !*value)
        return 0;

    // Alert rules retain their literal text, including commas and pipe suffixes.
    alertSetting = _wcsicmp(setting, L"AlertProcess") == 0 || _wcsicmp(setting, L"AlertFolder") == 0;
    if (_wcsicmp(setting, L"AlertProcess") == 0)
        setting = L"ForceProcess";
    else if (_wcsicmp(setting, L"AlertFolder") == 0)
        setting = L"ForceFolder";

    if (!ProgramControl_GetRuleKindForSetting(setting, &ruleKind))
        return 0;

    list = ProgramControl_RuntimeSelectRuleList(ruleset, setting);
    if (!list)
        return 0;

    memset(&rule, 0, sizeof(rule));
    rule.rule_kind = ruleKind;
    rule.setting_name = ProgramControl_RuntimeCanonicalSettingName(setting);
    rule.scope_level = 2;

    storage = ProgramControl_RuntimeDupString(ruleset->pool, value);
    if (!storage)
        return 0;

    rule.raw_rule = storage;
    valuePart = storage;
    if (!alertSetting && (ruleKind != SBIE_RULE_KIND_PROCESS || _wcsicmp(setting, L"BreakoutProcess") == 0)) {
        valuePart = ProgramControl_ParseImageScopeInPlace(
            storage,
            &rule.scope_rule,
            &rule.has_scope,
            &rule.scope_invert,
            &scopeLevel);
        rule.scope_level = (long)scopeLevel;
    }

    if (!valuePart || !*valuePart)
        return 0;

    if (alertSetting)
        ProgramControl_InitNormalizedRule(valuePart, &rule.normalized);
    else if (!useRuleExtensions && (list == &ruleset->breakout_process ||
            list == &ruleset->breakout_folder || list == &ruleset->breakout_document)) {
        // Parse the suffix once, retaining only the intent to stay sandboxed.
        // FindTargetSeparator strips the suffix from this private rule copy.
        rule.disabled_target = ProgramControl_FindTargetSeparator(valuePart) != NULL;
        ProgramControl_InitNormalizedRule(valuePart, &rule.normalized);
    }
    else if (!ProgramControl_ParseRuleExtensionsInPlace(valuePart, &rule.normalized, useRuleExtensions))
        return 0;

    if (ProgramControl_RuntimeShouldIgnoreBroadBreakoutProcessRule(setting, &rule.normalized))
        return 1;

    if (!ProgramControl_RuntimeCompileBackend(ruleset->pool, &rule, useRuleExtensions))
        return 0;

    return ProgramControl_RuntimeAppendRule(ruleset, list, &rule);
}

int ProgramControl_RuntimeMatchProcess(
    const SBIE_RT_RULESET *ruleset,
    const WCHAR *image_name,
    const WCHAR *image_path,
    BreakoutMatchImageFn match_image,
    void *match_context,
    SBIE_RT_MATCH *force_process_match,
    SBIE_RT_MATCH *force_children_match,
    SBIE_RT_MATCH *breakout_process_match)
{
    int anyMatch = 0;

    if (force_process_match)
        ProgramControl_RuntimeInitMatch(force_process_match);
    if (force_children_match)
        ProgramControl_RuntimeInitMatch(force_children_match);
    if (breakout_process_match)
        ProgramControl_RuntimeInitMatch(breakout_process_match);

    if (!ruleset || !image_name || !*image_name || !image_path || !*image_path)
        return 0;

    if (ProgramControl_RuntimeMatchProcessList(ruleset, &ruleset->force_process, image_name, image_path, match_image, match_context, 0, force_process_match))
        anyMatch = 1;
    if (ProgramControl_RuntimeMatchProcessList(ruleset, &ruleset->force_children, image_name, image_path, match_image, match_context, 0, force_children_match))
        anyMatch = 1;
    if (ProgramControl_RuntimeMatchProcessList(ruleset, &ruleset->breakout_process, image_name, image_path, match_image, match_context, 0, breakout_process_match))
        anyMatch = 1;

    return anyMatch;
}

int ProgramControl_RuntimeMatchFolder(
    const SBIE_RT_RULESET *ruleset,
    const WCHAR *image_name,
    BreakoutMatchImageFn match_image,
    void *match_context,
    const WCHAR *path,
    unsigned long path_len,
    SBIE_RT_MATCH *force_folder_match,
    SBIE_RT_MATCH *breakout_folder_match)
{
    return ProgramControl_RuntimeMatchFolderEx(
        ruleset, image_name, match_image, match_context, path, path_len,
        0, force_folder_match, breakout_folder_match);
}

int ProgramControl_RuntimeMatchFolderEx(
    const SBIE_RT_RULESET *ruleset,
    const WCHAR *image_name,
    BreakoutMatchImageFn match_image,
    void *match_context,
    const WCHAR *path,
    unsigned long path_len,
    int skip_wildcard_breakout_folder,
    SBIE_RT_MATCH *force_folder_match,
    SBIE_RT_MATCH *breakout_folder_match)
{
    int anyMatch = 0;

    if (force_folder_match)
        ProgramControl_RuntimeInitMatch(force_folder_match);
    if (breakout_folder_match)
        ProgramControl_RuntimeInitMatch(breakout_folder_match);

    if (!ruleset || !path || !*path)
        return 0;

    if (ProgramControl_RuntimeMatchFolderList(
            ruleset,
            &ruleset->force_folder,
            image_name,
            match_image,
            match_context,
            path,
            path_len,
            0,
            0,
            force_folder_match)) {
        anyMatch = 1;
    }

    if (ProgramControl_RuntimeMatchFolderList(
            ruleset,
            &ruleset->breakout_folder,
            image_name,
            match_image,
            match_context,
            path,
            path_len,
            skip_wildcard_breakout_folder,
            0,
            breakout_folder_match)) {
        anyMatch = 1;
    }

    return anyMatch;
}

int ProgramControl_RuntimeMatchDocument(
    const SBIE_RT_RULESET *ruleset,
    const WCHAR *image_name,
    BreakoutMatchImageFn match_image,
    void *match_context,
    const WCHAR *path,
    unsigned long path_len,
    SBIE_RT_MATCH *breakout_document_match)
{
    if (breakout_document_match)
        ProgramControl_RuntimeInitMatch(breakout_document_match);

    if (!ruleset || !path || !*path)
        return 0;

    return ProgramControl_RuntimeFindBestDocumentMatch(
        ruleset,
        &ruleset->breakout_document,
        image_name,
        match_image,
        match_context,
        path,
        path_len,
        breakout_document_match);
}
