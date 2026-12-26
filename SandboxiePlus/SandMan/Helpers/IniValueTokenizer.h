#pragma once

#include <QRegularExpression>
#include <QStringList>
#include <QVector>

// Display-only tokens, with offsets into the original INI line.
namespace IniValueTokenizer {

enum Kind { Selector, Field, Action, String, Number, Literal, Bracket, Separator };

struct Token {
    int start;
    int length;
    Kind kind;
};

inline QVector<Token> Tokenize(const QString& key, const QString& text, int valueStart, bool knownSetting = false)
{
    QVector<Token> tokens;
    const int end = text.length();
    if (valueStart < 0 || valueStart >= end)
        return tokens;

    auto append = [&](int start, int length, Kind kind) {
        while (kind != String && length > 0 && text[start].isSpace()) {
            ++start;
            --length;
        }
        while (kind != String && length > 0 && text[start + length - 1].isSpace())
            --length;
        if (length > 0)
            tokens.append(Token{start, length, kind});
    };

    const QString name = key.trimmed().toLower();
    const bool commandLine = name == QLatin1String("customprocesscommandline");
    const bool proxy = name == QLatin1String("networkuseproxy");
    const bool dns = name == QLatin1String("networkdnsfilter");
    const bool group = name == QLatin1String("processgroup");

    static const QStringList scopedSettings = {
        QStringLiteral("normalfilepath"), QStringLiteral("openfilepath"),
        QStringLiteral("openpipepath"), QStringLiteral("closedfilepath"),
        QStringLiteral("readfilepath"), QStringLiteral("writefilepath"),
        QStringLiteral("normalkeypath"), QStringLiteral("openkeypath"),
        QStringLiteral("openconfpath"), QStringLiteral("closedkeypath"),
        QStringLiteral("readkeypath"), QStringLiteral("writekeypath"),
        QStringLiteral("normalipcpath"), QStringLiteral("openipcpath"),
        QStringLiteral("closedipcpath"), QStringLiteral("readipcpath"),
        QStringLiteral("openwinclass"), QStringLiteral("norenamewinclass"),
        QStringLiteral("openclsid"), QStringLiteral("closedclsid"),
        QStringLiteral("closedrt")
    };

    int start = valueStart;
    if (commandLine || proxy || dns || group || scopedSettings.contains(name)) {
        int comma = text.indexOf(QLatin1Char(','), start);
        // A proxy's later Bypass list is not an image selector.
        if (proxy && comma >= 0) {
            const int equal = text.indexOf(QLatin1Char('='), start);
            const int semicolon = text.indexOf(QLatin1Char(';'), start);
            if ((equal >= 0 && equal < comma) || (semicolon >= 0 && semicolon < comma))
                comma = -1;
        }
        if (comma >= 0) {
            append(start, comma - start, group ? Field : Selector);
            append(comma, 1, Separator);
            start = comma + 1;
        }
        else if (commandLine)
            return tokens;

        if (group) {
            if (comma < 0)
                append(start, end - start, Field);
            else {
                while (start < end) {
                    int next = text.indexOf(QLatin1Char(','), start);
                    if (next < 0)
                        next = end;
                    append(start, next - start, Selector);
                    if (next < end)
                        append(next, 1, Separator);
                    start = next + 1;
                }
            }
            return tokens;
        }

        if (dns) {
            const int colon = text.indexOf(QLatin1Char(':'), start);
            append(start, (colon < 0 ? end : colon) - start, Field);
            if (colon >= 0) {
                append(colon, 1, Separator);
                for (int i = colon + 1; i < end; ++i) {
                    if (text[i] == QLatin1Char(';'))
                        append(i, 1, Separator);
                }
            }
            return tokens;
        }

        if (!commandLine && !proxy)
            return tokens;

        static const QStringList actions = {
            QStringLiteral("clear"), QStringLiteral("set"), QStringLiteral("add"),
            QStringLiteral("remove"), QStringLiteral("removesequence"),
            QStringLiteral("replace"), QStringLiteral("replacesequence")
        };
        static const QStringList commandFields = {
            QStringLiteral("with"), QStringLiteral("if"), QStringLiteral("skip"),
            QStringLiteral("ifarg"), QStringLiteral("skiparg"),
            QStringLiteral("ifsequence"), QStringLiteral("skipsequence"),
            QStringLiteral("ifparent"), QStringLiteral("skipparent"), QStringLiteral("parentsamename"),
            QStringLiteral("conditionsource"), QStringLiteral("updatepeb"),
            QStringLiteral("expand"), QStringLiteral("match"),
            QStringLiteral("casesensitive"), QStringLiteral("at"),
            QStringLiteral("before"), QStringLiteral("after"),
            QStringLiteral("occurrences"), QStringLiteral("duplicate"),
            QStringLiteral("stop"), QStringLiteral("order"),
            QStringLiteral("id"), QStringLiteral("disabled")
        };
        static const QStringList proxyFields = {
            QStringLiteral("address"), QStringLiteral("port"),
            QStringLiteral("auth"), QStringLiteral("bypass"),
            QStringLiteral("login"), QStringLiteral("password"), QStringLiteral("encryptedpw")
        };
        while (start < end) {
            int next = start;
            // CPCL quotes do not escape field separators; doubled semicolons do.
            while (next < end) {
                if (text[next] == QLatin1Char(';')) {
                    if (commandLine && next + 1 < end && text[next + 1] == QLatin1Char(';')) {
                        append(next, 2, Literal);
                        next += 2;
                        continue;
                    }
                    break;
                }
                ++next;
            }
            const int equal = text.indexOf(QLatin1Char('='), start);
            if (equal >= start && equal < next) {
                const QString field = text.mid(start, equal - start).trimmed().toLower();
                const bool action = commandLine && actions.contains(field);
                if (action || (commandLine ? commandFields : proxyFields).contains(field)) {
                    append(start, equal - start, action ? Action : Field);
                    append(equal, 1, Separator);
                }
            }
            if (next < end)
                append(next, 1, Separator);
            start = next + 1;
        }
        return tokens;
    }

    if (name != QLatin1String("runcommand")) {
        // Display fallback for catalog-known scalar/scoped booleans. Specific
        // grammars take precedence; a matching shape is not a capability check.
        if (knownSetting && !name.startsWith(QLatin1String("reg.")) && !name.startsWith(QLatin1String("ovr."))) {
            const int comma = text.indexOf(QLatin1Char(','), start);
            const int booleanStart = comma >= 0 ? comma + 1 : start;
            const QString value = text.mid(booleanStart).trimmed().toLower();
            if ((value == QLatin1String("y") || value == QLatin1String("n"))
                && (comma < 0 || !text.mid(start, comma - start).trimmed().isEmpty())) {
                if (comma >= 0) {
                    append(start, comma - start, Selector);
                    append(comma, 1, Separator);
                }
                append(booleanStart, end - booleanStart, Literal);
            }
        }
        return tokens;
    }

    // GetRunEntry consumes a standalone JSON object, not a process-prefixed value.
    // Match the INI loader's leading-whitespace normalization using original offsets.
    while (start < end && text[start].unicode() <= 32)
        ++start;
    if (start >= end || text[start] != QLatin1Char('{'))
        return tokens;

    static const QRegularExpression number(QStringLiteral("^-?(?:0|[1-9][0-9]*)(?:\\.[0-9]+)?(?:[eE][+-]?[0-9]+)?$"));
    int depth = 0;
    for (int i = start; i < end;) {
        const QChar ch = text[i];
        if (ch.isSpace()) {
            ++i;
            continue;
        }
        if (ch == QLatin1Char('"')) {
            const int begin = i++;
            bool closed = false;
            while (i < end) {
                if (text[i] == QLatin1Char('\\')) {
                    i += (i + 1 < end ? 2 : 1);
                    continue;
                }
                if (text[i++] == QLatin1Char('"')) {
                    closed = true;
                    break;
                }
            }
            int after = i;
            while (after < end && text[after].isSpace())
                ++after;
            append(begin, i - begin, closed && after < end && text[after] == QLatin1Char(':') ? Field : String);
        }
        else if (ch == QLatin1Char('{') || ch == QLatin1Char('[')) {
            append(i++, 1, Bracket);
            ++depth;
        }
        else if (ch == QLatin1Char('}') || ch == QLatin1Char(']')) {
            append(i++, 1, Bracket);
            if (--depth <= 0)
                break;
        }
        else if (ch == QLatin1Char(':') || ch == QLatin1Char(','))
            append(i++, 1, Separator);
        else {
            const int begin = i++;
            while (i < end && !text[i].isSpace() && !QStringLiteral(",:{}[]\"").contains(text[i]))
                ++i;
            const QString word = text.mid(begin, i - begin);
            if (word == QLatin1String("true") || word == QLatin1String("false") || word == QLatin1String("null"))
                append(begin, i - begin, Literal);
            else if (number.match(word).hasMatch())
                append(begin, i - begin, Number);
        }
    }
    return tokens;
}

} // namespace IniValueTokenizer
