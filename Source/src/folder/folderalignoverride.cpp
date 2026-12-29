#include "folderalignoverride.h"
#include "i18n.h"

#include <QDir>
#include <QJsonObject>

namespace foldercompare {

namespace {

QString wildcardToRegex(const QString& pattern)
{
    QString rx;
    rx.reserve(pattern.size() * 2 + 8);
    rx.append(QLatin1Char('^'));
    for (int i = 0; i < pattern.size(); ++i) {
        const QChar ch = pattern.at(i);
        if (ch == QLatin1Char('*')) {
            rx.append(QStringLiteral("(.*)"));
        } else if (ch == QLatin1Char('?')) {
            rx.append(QStringLiteral("(.)"));
        } else {
            rx.append(QRegularExpression::escape(QString(ch)));
        }
    }
    rx.append(QLatin1Char('$'));
    return rx;
}

QString wildcardTemplateToCaptureTemplate(const QString& tpl)
{
    QString out;
    out.reserve(tpl.size() + 8);
    int groupIdx = 1;
    for (int i = 0; i < tpl.size(); ++i) {
        const QChar ch = tpl.at(i);
        if (ch == QLatin1Char('*') || ch == QLatin1Char('?')) {
            out.append(QLatin1Char('$'));
            out.append(QString::number(groupIdx++));
        } else if (ch == QLatin1Char('$')) {
            out.append(QStringLiteral("$$"));
        } else {
            out.append(ch);
        }
    }
    return out;
}

} // namespace

QString expandCaptureTemplate(const QString& tpl, const QRegularExpressionMatch& match)
{
    QString out;
    out.reserve(tpl.size() + 16);
    const int n = tpl.size();
    for (int i = 0; i < n; ++i) {
        const QChar ch = tpl.at(i);
        if (ch == QLatin1Char('$') && i + 1 < n) {
            const QChar next = tpl.at(i + 1);
            if (next == QLatin1Char('$')) {
                out.append(QLatin1Char('$'));
                ++i;
                continue;
            }
            if (next.isDigit()) {
                int idx = next.digitValue();
                int advance = 1;
                if (i + 2 < n && tpl.at(i + 2).isDigit()) {
                    const int two = idx * 10 + tpl.at(i + 2).digitValue();
                    if (two <= match.lastCapturedIndex()) {
                        idx = two;
                        advance = 2;
                    }
                }
                if (idx >= 0 && idx <= match.lastCapturedIndex()) {
                    out.append(match.captured(idx));
                }
                i += advance;
                continue;
            }
            if (next == QLatin1Char('{')) {
                const int close = tpl.indexOf(QLatin1Char('}'), i + 2);
                if (close > i + 2) {
                    const QString key = tpl.mid(i + 2, close - (i + 2));
                    bool ok = false;
                    const int idx = key.toInt(&ok);
                    if (ok && idx >= 0 && idx <= match.lastCapturedIndex()) {
                        out.append(match.captured(idx));
                    } else if (!ok) {
                        const QString named = match.captured(key);
                        if (!named.isNull()) out.append(named);
                    }
                    i = close;
                    continue;
                }
            }
        } else if (ch == QLatin1Char('\\') && i + 1 < n) {
            const QChar next = tpl.at(i + 1);
            if (next == QLatin1Char('\\')) {
                out.append(QLatin1Char('\\'));
                ++i;
                continue;
            }
            if (next.isDigit()) {
                const int idx = next.digitValue();
                if (idx >= 0 && idx <= match.lastCapturedIndex()) {
                    out.append(match.captured(idx));
                }
                ++i;
                continue;
            }
        }
        out.append(ch);
    }
    return out;
}

bool AlignmentOverrideMatcher::compile(const QVector<AlignmentOverrideRule>& rules, QString* error)
{
    compiled_.clear();
    for (int i = 0; i < rules.size(); ++i) {
        const AlignmentOverrideRule& rule = rules.at(i);
        if (!rule.enabled) continue;
        const QString left = rule.leftPattern.trimmed();
        const QString right = rule.rightTemplate.trimmed();
        if (left.isEmpty() || right.isEmpty()) continue;

        const QString normLeft = rule.useRegex ? left : QString(left).replace(QLatin1Char('\\'), QLatin1Char('/'));
        const QString normRight = rule.useRegex ? right : QString(right).replace(QLatin1Char('\\'), QLatin1Char('/'));
        CompiledAlignmentRule compiled;
        compiled.matchFullPath = normLeft.contains(QLatin1Char('/')) || normRight.contains(QLatin1Char('/'));
        const QString rxText = rule.useRegex ? normLeft : wildcardToRegex(normLeft);
        compiled.regex = QRegularExpression(rxText, QRegularExpression::CaseInsensitiveOption);
        if (!compiled.regex.isValid()) {
            if (error) {
                *error = i18n::tr("对齐覆盖规则 #%1 正则无效（%2）：%3")
                             .arg(i + 1)
                             .arg(left, compiled.regex.errorString());
            }
            compiled_.clear();
            return false;
        }
        compiled.rightTemplate = rule.useRegex ? normRight : wildcardTemplateToCaptureTemplate(normRight);
        compiled_.append(compiled);
    }
    return true;
}

QString AlignmentOverrideMatcher::mapLeftPath(const QString& leftRelPath) const
{
    if (compiled_.isEmpty() || leftRelPath.isEmpty()) return QString();
    const QString norm = QDir::fromNativeSeparators(leftRelPath);
    const int slash = norm.lastIndexOf(QLatin1Char('/'));
    const QString dirPrefix = slash >= 0 ? norm.left(slash + 1) : QString();
    const QString fileName = slash >= 0 ? norm.mid(slash + 1) : norm;

    for (const CompiledAlignmentRule& rule : compiled_) {
        const QString& subject = rule.matchFullPath ? norm : fileName;
        const QRegularExpressionMatch match = rule.regex.match(subject);
        if (!match.hasMatch()) continue;
        // Require full-subject match for predictable BC5-style alignment mapping.
        if (match.capturedStart() != 0 || match.capturedLength() != subject.size()) continue;

        const QString mapped = expandCaptureTemplate(rule.rightTemplate, match);
        if (mapped.isEmpty()) continue;
        QString result = rule.matchFullPath ? mapped : (dirPrefix + mapped);
        result = QDir::cleanPath(QDir::fromNativeSeparators(result));
        if (result.isEmpty() || result == QLatin1String(".") || result.startsWith(QStringLiteral("../"))) {
            continue;
        }
        if (result.compare(norm, Qt::CaseInsensitive) == 0) {
            continue;
        }
        return result;
    }
    return QString();
}

QJsonArray alignmentRulesToJson(const QVector<AlignmentOverrideRule>& rules)
{
    QJsonArray arr;
    for (const AlignmentOverrideRule& r : rules) {
        if (r.leftPattern.trimmed().isEmpty() && r.rightTemplate.trimmed().isEmpty()) continue;
        arr.append(QJsonObject{
            {QStringLiteral("left"), r.leftPattern},
            {QStringLiteral("right"), r.rightTemplate},
            {QStringLiteral("regex"), r.useRegex},
            {QStringLiteral("enabled"), r.enabled}
        });
    }
    return arr;
}

QVector<AlignmentOverrideRule> alignmentRulesFromJson(const QJsonArray& array)
{
    QVector<AlignmentOverrideRule> out;
    out.reserve(array.size());
    for (const QJsonValue& val : array) {
        const QJsonObject obj = val.toObject();
        AlignmentOverrideRule r;
        r.leftPattern = obj.value(QStringLiteral("left")).toString();
        r.rightTemplate = obj.value(QStringLiteral("right")).toString();
        r.useRegex = obj.value(QStringLiteral("regex")).toBool(true);
        r.enabled = obj.value(QStringLiteral("enabled")).toBool(true);
        if (!r.leftPattern.trimmed().isEmpty() && !r.rightTemplate.trimmed().isEmpty()) {
            out.append(r);
        }
    }
    return out;
}

QStringList serializeAlignmentRules(const QVector<AlignmentOverrideRule>& rules)
{
    QStringList out;
    for (const AlignmentOverrideRule& r : rules) {
        if (!r.enabled || r.leftPattern.trimmed().isEmpty() || r.rightTemplate.trimmed().isEmpty()) {
            continue;
        }
        const QString prefix = r.useRegex ? QStringLiteral("re:") : QStringLiteral("glob:");
        out.append(prefix + r.leftPattern.trimmed() + QStringLiteral("=>") + r.rightTemplate.trimmed());
    }
    return out;
}

QVector<AlignmentOverrideRule> parseAlignmentRules(const QStringList& serialized)
{
    QVector<AlignmentOverrideRule> out;
    for (const QString& raw : serialized) {
        QString s = raw.trimmed();
        if (s.isEmpty()) continue;
        AlignmentOverrideRule r;
        if (s.startsWith(QStringLiteral("re:"), Qt::CaseInsensitive)) {
            r.useRegex = true;
            s = s.mid(3);
        } else if (s.startsWith(QStringLiteral("glob:"), Qt::CaseInsensitive)) {
            r.useRegex = false;
            s = s.mid(5);
        } else {
            r.useRegex = true;
        }
        const int sep = s.indexOf(QStringLiteral("=>"));
        if (sep <= 0) continue;
        r.leftPattern = s.left(sep).trimmed();
        r.rightTemplate = s.mid(sep + 2).trimmed();
        if (!r.leftPattern.isEmpty() && !r.rightTemplate.isEmpty()) {
            out.append(r);
        }
    }
    return out;
}

QVector<AlignmentOverrideRule> builtinAlignmentPresets()
{
    return {
        {QStringLiteral("*_old.*"), QStringLiteral("*_new.*"), false, true},
        {QStringLiteral("^(.*)_v1(\\.[^.]+)$"), QStringLiteral("$1_v2$2"), true, true},
        {QStringLiteral("^(.*)\\.bak$"), QStringLiteral("$1"), true, true},
        {QStringLiteral("*.htm"), QStringLiteral("*.html"), false, true}
    };
}

} // namespace foldercompare
