#include "xlsx_number_format.h"

#include <QDate>
#include <QLocale>
#include <QRegularExpression>
#include <QTime>
#include <QVector>

#include <cmath>
#include <numeric>

namespace xlsxnum {
namespace {

struct Token {
    QChar ch;
    bool literal = false;
    bool operator==(const Token& other) const { return ch == other.ch && literal == other.literal; }
};

bool placeholder(const QChar ch)
{
    return ch == QLatin1Char('0') || ch == QLatin1Char('#') || ch == QLatin1Char('?');
}

QVector<QVector<Token>> splitSections(const QString& source)
{
    QVector<QVector<Token>> parts(1);
    bool quoted = false;
    bool escaped = false;
    int brackets = 0;
    for (int i = 0; i < source.size(); ++i) {
        const QChar ch = source.at(i);
        if (escaped) {
            parts.last().append({ch, true});
            escaped = false;
            continue;
        }
        if (quoted) {
            if (ch == QLatin1Char('"')) quoted = false;
            else parts.last().append({ch, true});
            continue;
        }
        if (ch == QLatin1Char('"')) {
            quoted = true;
            continue;
        }
        if (ch == QLatin1Char('\\') && i + 1 < source.size()) {
            escaped = true;
            continue;
        }
        if ((ch == QLatin1Char('_') || ch == QLatin1Char('*')) && i + 1 < source.size()) {
            ++i;
            continue;
        }
        if (ch == QLatin1Char('[')) {
            const qsizetype end = source.indexOf(QLatin1Char(']'), i + 1);
            const QString inner = source.mid(i + 1, end > i ? end - i - 1 : source.size());
            if (inner.startsWith(QLatin1Char('$'))) {
                const QString symbol = inner.mid(1).section(QLatin1Char('-'), 0, 0);
                for (const QChar chSymbol : symbol) parts.last().append({chSymbol, true});
            }
            i = end > i ? static_cast<int>(end) : source.size();
            continue;
        }
        if (ch == QLatin1Char(';') && brackets == 0) {
            parts.append(QVector<Token>());
            continue;
        }
        if (ch == QLatin1Char('[')) ++brackets;
        if (ch == QLatin1Char(']') && brackets > 0) --brackets;
        parts.last().append({ch, false});
    }
    return parts;
}

QString plain(const QVector<Token>& tokens, int from, int until)
{
    QString out;
    for (int i = from; i < until && i < tokens.size(); ++i) out.append(tokens.at(i).ch);
    return out;
}

QString grouped(const QString& digits, bool grouping)
{
    QString out = digits;
    if (grouping) {
        for (qsizetype pos = out.size() - 3; pos > 0; pos -= 3) out.insert(pos, QLatin1Char(','));
    }
    return out;
}

QString fraction(const QVector<Token>& tokens, int first, int slash, int last,
                 double absolute, int maxDenominator, bool hasZero, bool& ok)
{
    int numeratorTokens = 0;
    for (int i = first; i < slash; ++i) {
        if (placeholder(tokens.at(i).ch)) {
            // The numerator placeholders are the final run before the slash.
            numeratorTokens = 1;
        } else if (tokens.at(i).ch != QLatin1Char(' ')) {
            numeratorTokens = 0;
        } else if (numeratorTokens > 0) {
            // A space between the whole part and numerator ends the run.
            numeratorTokens = 0;
        }
    }
    int numeratorStart = slash;
    while (numeratorStart > first && tokens.at(numeratorStart - 1).ch == QLatin1Char('?')) --numeratorStart;
    int denominatorCount = 0;
    for (int i = slash + 1; i <= last; ++i) {
        if (tokens.at(i).ch == QLatin1Char('?')) ++denominatorCount;
    }
    if (numeratorStart >= slash || denominatorCount == 0) return QString();
    const int denominatorLimit = maxDenominator > 0 ? maxDenominator : 1;
    double wholePart = std::floor(absolute);
    double rest = absolute - wholePart;
    int numerator = 0;
    int denominator = 1;
    double best = rest;
    for (int d = 1; d <= denominatorLimit; ++d) {
        const int n = qRound(rest * d);
        const double error = std::abs(rest - static_cast<double>(n) / d);
        if (error < best - 1e-12) {
            best = error;
            numerator = n;
            denominator = d;
        }
    }
    if (numerator == denominator) {
        wholePart += 1.0;
        numerator = 0;
    }
    if (numerator == 0) denominator = 1;
    const int divisor = std::gcd(numerator, denominator);
    if (divisor > 1) {
        numerator /= divisor;
        denominator /= divisor;
    }
    QString body = QString::number(static_cast<qint64>(wholePart));
    const bool showWhole = hasZero || wholePart > 0.0;
    if (showWhole) {
        if (numerator != 0) body += QLatin1Char(' ') + QString::number(numerator) + QLatin1Char('/') + QString::number(denominator);
    } else if (numerator != 0) {
        body = QString::number(numerator) + QLatin1Char('/') + QString::number(denominator);
    }
    Q_UNUSED(numeratorTokens);
    ok = true;
    return body;
}

} // namespace

QString builtinCode(int id)
{
    switch (id) {
    case 1: return QStringLiteral("0");
    case 2: return QStringLiteral("0.00");
    case 3: return QStringLiteral("#,##0");
    case 4: return QStringLiteral("#,##0.00");
    case 5: case 6: case 7: case 8: return QStringLiteral("$#,##0.00");
    case 9: return QStringLiteral("0%");
    case 10: return QStringLiteral("0.00%");
    case 11: return QStringLiteral("0.00E+00");
    case 12: return QStringLiteral("# ?/?");
    case 13: return QStringLiteral("# ??/??");
    case 37: case 38: return QStringLiteral("#,##0");
    case 39: case 40: return QStringLiteral("#,##0.00");
    case 41: case 42: return QStringLiteral("$#,##0");
    case 43: case 44: return QStringLiteral("$#,##0.00");
    case 48: return QStringLiteral("##0.0E+0");
    default: return QString();
    }
}

DateKind classifyDateFormat(int numFmtId, const QString& rawCode)
{
    if (rawCode.isEmpty()) {
        const bool builtinDate = (numFmtId >= 14 && numFmtId <= 22)
            || (numFmtId >= 27 && numFmtId <= 36)
            || (numFmtId >= 45 && numFmtId <= 47)
            || (numFmtId >= 50 && numFmtId <= 58)
            || (numFmtId >= 71 && numFmtId <= 81);
        if (!builtinDate) return DateKind::NotDate;
        if (numFmtId == 46) return DateKind::Elapsed;
        if ((numFmtId >= 18 && numFmtId <= 21)
            || numFmtId == 32 || numFmtId == 33 || numFmtId == 45 || numFmtId == 47) {
            return DateKind::Clock;
        }
        const QLocale locale;
        if (locale.language() == QLocale::Chinese
            && (numFmtId == 34 || numFmtId == 35 || numFmtId == 55 || numFmtId == 56
                || (locale.territory() == QLocale::Taiwan && (numFmtId == 52 || numFmtId == 53)))) {
            return DateKind::Clock;
        }
        return DateKind::Calendar;
    }
    QString code = rawCode.toLower();
    static const QRegularExpression literals(
        QStringLiteral(R"re("[^"]*"|\\.|[_*].|\[(?!h+\]|m+\]|s+\])[^\]]*\])re"));
    code.remove(literals);
    code = code.section(QLatin1Char(';'), 0, 0);
    if (code.contains(QLatin1String("[h")) || code.contains(QLatin1String("[m"))
        || code.contains(QLatin1String("[s"))) {
        return DateKind::Elapsed;
    }
    const bool hasDateToken = code.contains(QLatin1Char('y')) || code.contains(QLatin1Char('d'))
        || code.contains(QStringLiteral("年")) || code.contains(QStringLiteral("月"))
        || code.contains(QStringLiteral("日"));
    const bool hasTimeToken = code.contains(QLatin1Char('h')) || code.contains(QLatin1Char('s'))
        || code.contains(QStringLiteral("am/pm")) || code.contains(QStringLiteral("a/p"))
        || code.contains(QStringLiteral("时")) || code.contains(QStringLiteral("分"))
        || code.contains(QStringLiteral("秒"));
    if (!hasDateToken && !hasTimeToken) return DateKind::NotDate;
    if (!hasDateToken && hasTimeToken) return DateKind::Clock;
    return DateKind::Calendar;
}

QString formatDateSerial(double serial, DateKind kind, bool macEpoch)
{
    if (!std::isfinite(serial) || (kind != DateKind::Calendar && kind != DateKind::Clock)
        || !(serial >= 0.0 && serial < 2958466.0)) {
        return QLocale::c().toString(serial, 'g', 15);
    }
    constexpr int kDayMs = 86400000;
    const qint64 ms = qRound64(serial * kDayMs);
    const QTime time = QTime::fromMSecsSinceStartOfDay(static_cast<int>(ms % kDayMs));
    if (kind == DateKind::Clock) {
        return time.toString(Qt::ISODateWithMs);
    }
    const qint64 days = ms / kDayMs;
    const QString date = (!macEpoch && days == 60)
        ? QStringLiteral("1900-02-29")
        : (macEpoch ? QDate(1904, 1, 1).addDays(days)
                    : QDate(1899, 12, 31).addDays(days - (days > 60)))
              .toString(Qt::ISODate);
    if (date.isEmpty()) {
        return QLocale::c().toString(serial, 'g', 15);
    }
    return time == QTime(0, 0)
        ? date
        : date + QLatin1Char('T') + time.toString(Qt::ISODateWithMs);
}

QString formatNumber(const QString& raw, const QString& code)
{
    const QString trimmed = code.trimmed();
    if (trimmed.isEmpty() || trimmed.compare(QStringLiteral("General"), Qt::CaseInsensitive) == 0
        || trimmed == QLatin1String("@")) {
        return raw;
    }
    bool ok = false;
    const double original = QLocale::c().toDouble(raw, &ok);
    if (!ok || !std::isfinite(original)) return raw;

    const QVector<QVector<Token>> parts = splitSections(trimmed);
    if (parts.isEmpty()) return raw;
    int chosenIndex = 0;
    if (original < 0.0 && parts.size() > 1) chosenIndex = 1;
    else if (original == 0.0 && parts.size() > 2) chosenIndex = 2;
    const QVector<Token>& tokens = parts.at(chosenIndex);
    int first = -1;
    int last = -1;
    int percent = 0;
    for (int i = 0; i < tokens.size(); ++i) {
        const Token& token = tokens.at(i);
        if (placeholder(token.ch)) {
            if (first < 0) first = i;
            last = i;
        } else if (!token.literal && token.ch == QLatin1Char('%')) {
            ++percent;
        }
        if (!token.literal && (token.ch == QLatin1Char('E') || token.ch == QLatin1Char('e'))
            && i + 2 < tokens.size() && !tokens.at(i + 1).literal
            && (tokens.at(i + 1).ch == QLatin1Char('+') || tokens.at(i + 1).ch == QLatin1Char('-'))
            && placeholder(tokens.at(i + 2).ch)) {
            return raw;
        }
    }
    if (first < 0) return raw;

    const QString prefix = plain(tokens, 0, first);
    int suffixStart = last + 1;
    int scale = 0;
    while (suffixStart < tokens.size() && !tokens.at(suffixStart).literal
           && tokens.at(suffixStart).ch == QLatin1Char(',')) {
        ++scale;
        ++suffixStart;
    }
    const QString suffix = plain(tokens, suffixStart, tokens.size());
    const bool parens = tokens.contains(Token{QLatin1Char('('), false})
        && tokens.contains(Token{QLatin1Char(')'), false});
    double value = std::abs(original);
    for (int i = 0; i < percent; ++i) value *= 100.0;
    for (int i = 0; i < scale; ++i) value /= 1000.0;

    int slash = -1;
    for (int i = first; i <= last; ++i) {
        if (!tokens.at(i).literal && tokens.at(i).ch == QLatin1Char('/')) {
            slash = i;
            break;
        }
    }
    int dot = -1;
    for (int i = first; i <= last; ++i) {
        if (!tokens.at(i).literal && tokens.at(i).ch == QLatin1Char('.')) {
            dot = i;
            break;
        }
    }
    const int integerEnd = dot >= 0 ? dot : last + 1;
    bool hasZero = false;
    bool grouping = false;
    for (int i = first; i < integerEnd; ++i) {
        if (tokens.at(i).ch == QLatin1Char('0')) hasZero = true;
        if (!tokens.at(i).literal && tokens.at(i).ch == QLatin1Char(',')) grouping = true;
    }
    if (slash > first && slash < last) {
        int denominatorCount = 0;
        for (int i = slash + 1; i <= last; ++i) {
            if (tokens.at(i).ch == QLatin1Char('?')) ++denominatorCount;
        }
        int maxDenominator = 1;
        for (int i = 0; i < qMin(denominatorCount, 4); ++i) maxDenominator *= 10;
        --maxDenominator;
        bool fractionOk = false;
        const QString body = fraction(tokens, first, slash, last, value, maxDenominator, hasZero, fractionOk);
        if (fractionOk) {
            const bool neg = original < 0.0 && !parens && !prefix.contains(QLatin1Char('-'));
            return prefix + (neg ? QStringLiteral("-") : QString()) + body + suffix;
        }
    }

    int decimals = 0;
    if (dot >= 0) {
        for (int i = dot + 1; i <= last; ++i) {
            const QChar ch = tokens.at(i).ch;
            if (!placeholder(ch)) break;
            ++decimals;
        }
    }
    decimals = qMin(decimals, 10);
    QString fixed = QLocale::c().toString(value, 'f', decimals);
    QString intDigits = fixed;
    QString fractionDigits;
    const qsizetype point = fixed.indexOf(QLatin1Char('.'));
    if (point >= 0) {
        intDigits = fixed.left(point);
        fractionDigits = fixed.mid(point);
    }

    // Formats such as 000-000 carry literal separators between numeric runs.
    QVector<int> widths;
    QVector<QString> separators;
    int run = 0;
    QString between;
    bool afterRun = false;
    for (int i = first; i < integerEnd; ++i) {
        const Token& token = tokens.at(i);
        if (placeholder(token.ch)) {
            if (afterRun) {
                widths.append(run);
                separators.append(between);
                between.clear();
                run = 1;
                afterRun = false;
            } else {
                ++run;
            }
        } else if (!token.literal && token.ch == QLatin1Char(',')) {
            continue;
        } else {
            if (run > 0) {
                between.append(token.ch);
                afterRun = true;
            }
        }
    }
    if (run > 0) widths.append(run);
    bool embedded = !separators.isEmpty();
    if (embedded && widths.size() >= 2) {
        int totalWidth = 0;
        for (int width : widths) totalWidth += width;
        while (intDigits.size() < totalWidth) intDigits.prepend(QLatin1Char('0'));
        QStringList pieces;
        int position = 0;
        for (int i = 0; i < widths.size(); ++i) {
            const int width = widths.at(i);
            const int take = i + 1 < widths.size() ? width : width + intDigits.size() - totalWidth;
            pieces.append(intDigits.mid(position, take));
            position += take;
        }
        QString joined = pieces.isEmpty() ? QString() : pieces.at(0);
        for (int i = 1; i < pieces.size(); ++i) {
            joined += separators.at(i - 1) + pieces.at(i);
        }
        intDigits = joined;
    } else {
        int minDigits = 0;
        for (int i = first; i < integerEnd; ++i) {
            if (tokens.at(i).ch == QLatin1Char('0')) ++minDigits;
        }
        while (intDigits.size() < minDigits) intDigits.prepend(QLatin1Char('0'));
        if (grouping) intDigits = grouped(intDigits, true);
    }

    const bool neg = original < 0.0 && !parens && !prefix.contains(QLatin1Char('-'));
    const QString body = intDigits + fractionDigits;
    return prefix + (neg ? QStringLiteral("-") : QString()) + body + suffix;
}

} // namespace xlsxnum
