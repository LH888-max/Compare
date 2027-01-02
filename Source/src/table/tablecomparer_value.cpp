#include "tablecomparer_internal.h"
#include "i18n.h"

#include <QDate>
#include <QDateTime>
#include <QTime>
#include <QTimeZone>

#include <cmath>
#include <cstring>
#include <limits>

namespace tablecompare {
namespace detail {

namespace {

const QStringList& currencyTokens()
{
    static const QStringList tokens = {
        QStringLiteral("$"), QStringLiteral("€"), QStringLiteral("£"),
        QStringLiteral("¥"), QStringLiteral("￥"), QStringLiteral("₹"),
        QStringLiteral("₩"), QStringLiteral("₽"), QStringLiteral("₫"),
        QStringLiteral("฿"), QStringLiteral("₴"), QStringLiteral("¢"),
        i18n::tr("元"), i18n::tr("圆"), i18n::tr("圓"),
        i18n::tr("人民币"), QStringLiteral("RMB"), QStringLiteral("CNY"),
        QStringLiteral("USD"), QStringLiteral("EUR"), QStringLiteral("GBP"),
        QStringLiteral("JPY"), QStringLiteral("HKD"), QStringLiteral("AUD"),
        QStringLiteral("CAD"), QStringLiteral("CHF"), QStringLiteral("SGD"),
        QStringLiteral("NZD"), QStringLiteral("KRW"), QStringLiteral("INR"),
        QStringLiteral("TWD")
    };
    return tokens;
}

bool stripCurrency(QString* value)
{
    bool changed = false;
    for (const QString& token : currencyTokens()) {
        if (value->startsWith(token, Qt::CaseInsensitive)) {
            value->remove(0, token.size());
            changed = true;
        }
        if (value->endsWith(token, Qt::CaseInsensitive)) {
            value->chop(token.size());
            changed = true;
        }
    }
    return changed;
}

bool groupedDigits(const QString& digits)
{
    const QStringList groups = digits.split(QLatin1Char(' '));
    if (groups.size() < 2 || groups.first().isEmpty() || groups.first().size() > 3
        || (groups.first().size() > 1 && groups.first().startsWith(QLatin1Char('0')))) {
        return false;
    }
    for (int i = 1; i < groups.size(); ++i) {
        if (groups.at(i).size() != 3) {
            return false;
        }
    }
    return true;
}

bool allDigits(const QString& value)
{
    if (value.isEmpty()) {
        return false;
    }
    for (const QChar ch : value) {
        if (!ch.isDigit() || ch.unicode() > 0x39) {
            return false;
        }
    }
    return true;
}

bool parseUnsigned(const QString& source, double* value)
{
    QString text = source;
    text.remove(QLatin1Char(' '));
    if (text.isEmpty()) {
        return false;
    }
    const int dot = text.indexOf(QLatin1Char('.'));
    const int comma = text.indexOf(QLatin1Char(','));
    QString digits;
    if (dot >= 0 && comma >= 0) {
        const QChar decimal = dot > comma ? QLatin1Char('.') : QLatin1Char(',');
        const QChar group = dot > comma ? QLatin1Char(',') : QLatin1Char('.');
        const int decimalPos = text.lastIndexOf(decimal);
        if (text.indexOf(decimal, decimalPos + 1) >= 0
            || text.indexOf(decimal) != decimalPos) {
            return false;
        }
        QString grouped = text.left(decimalPos);
        grouped.replace(group, QLatin1Char(' '));
        const QString fraction = text.mid(decimalPos + 1);
        if (!groupedDigits(grouped) || !allDigits(fraction)) {
            return false;
        }
        digits = grouped;
        digits.remove(QLatin1Char(' '));
        digits += QLatin1Char('.') + fraction;
    } else if (dot >= 0 || comma >= 0) {
        const QChar separator = dot >= 0 ? QLatin1Char('.') : QLatin1Char(',');
        const int first = text.indexOf(separator);
        if (text.indexOf(separator, first + 1) >= 0) {
            text.replace(separator, QLatin1Char(' '));
            if (!groupedDigits(text)) {
                return false;
            }
            digits = text;
            digits.remove(QLatin1Char(' '));
        } else {
            const QString before = text.left(first);
            const QString after = text.mid(first + 1);
            if (!allDigits(before) || !allDigits(after)) {
                return false;
            }
            bool grouping = false;
            if (after.size() == 3 && before.size() >= 1 && before.size() <= 3
                && !(before.startsWith(QLatin1Char('0')) && before.size() > 1)) {
                grouping = separator == QLatin1Char(',') && before != QStringLiteral("0");
            }
            digits = grouping ? before + after : before + QLatin1Char('.') + after;
        }
    } else {
        if (!allDigits(text)) {
            return false;
        }
        digits = text;
    }
    bool ok = false;
    const double result = digits.toDouble(&ok);
    if (!ok || !std::isfinite(result)) {
        return false;
    }
    *value = result;
    return true;
}

bool parseNumeric(const QByteArray& field, double* value)
{
    QString source = fieldText(field).trimmed();
    if (source.isEmpty()) {
        return false;
    }
    bool plainOk = false;
    const double plain = source.toDouble(&plainOk);
    if (plainOk && std::isfinite(plain)) {
        *value = plain;
        return true;
    }
    QString text;
    for (const QChar ch : source) {
        if (!ch.isSpace()) {
            text.append(ch);
        }
    }
    bool negative = false;
    if (text.startsWith(QLatin1Char('(')) && text.endsWith(QLatin1Char(')'))) {
        negative = true;
        text = text.mid(1, text.size() - 2);
    }
    bool percent = false;
    if (text.endsWith(QChar(0xFF05)) || text.endsWith(QLatin1Char('%'))) {
        percent = true;
        text.chop(1);
    }
    auto takeSign = [&]() {
        if (text.startsWith(QLatin1Char('-')) || text.startsWith(QChar(0x2212))) {
            negative = !negative;
            text.remove(0, 1);
            return true;
        }
        if (text.startsWith(QLatin1Char('+'))) {
            text.remove(0, 1);
            return true;
        }
        return false;
    };
    takeSign();
    for (int i = 0; i < 4 && stripCurrency(&text); ++i) {
        takeSign();
    }
    if (text.endsWith(QChar(0xFF05)) || text.endsWith(QLatin1Char('%'))) {
        percent = true;
        text.chop(1);
    }
    double result = 0.0;
    if (!parseUnsigned(text, &result)) {
        return false;
    }
    if (negative) {
        result = -result;
    }
    if (percent) {
        result *= 0.01;
    }
    *value = result;
    return true;
}

bool parseClock(const QString& input, QTime* time)
{
    QString value = input.trimmed();
    if (value.isEmpty()) {
        *time = QTime(0, 0);
        return true;
    }
    if (value.endsWith(QLatin1Char('Z')) || value.endsWith(QLatin1Char('z'))) {
        value.chop(1);
    }
    const QStringList parts = value.split(QLatin1Char(':'));
    if (parts.size() < 2 || parts.size() > 3) {
        return false;
    }
    bool hourOk = false;
    bool minuteOk = false;
    const int hour = parts.at(0).toInt(&hourOk);
    const int minute = parts.at(1).toInt(&minuteOk);
    int second = 0;
    int millisecond = 0;
    if (parts.size() == 3) {
        QString seconds = parts.at(2);
        const int dot = seconds.indexOf(QLatin1Char('.'));
        if (dot >= 0) {
            QString fraction = seconds.mid(dot + 1);
            seconds = seconds.left(dot);
            while (fraction.size() < 3) {
                fraction.append(QLatin1Char('0'));
            }
            if (fraction.size() > 3) {
                fraction = fraction.left(3);
            }
            bool msOk = false;
            millisecond = fraction.toInt(&msOk);
            if (!msOk) {
                return false;
            }
        }
        bool secondOk = false;
        second = seconds.toInt(&secondOk);
        if (!secondOk) {
            return false;
        }
    }
    if (!hourOk || !minuteOk || hour < 0 || hour > 23 || minute < 0 || minute > 59
        || second < 0 || second > 59) {
        return false;
    }
    *time = QTime(hour, minute, second, millisecond);
    return time->isValid();
}

bool parseDate(const QByteArray& field, QDateTime* result)
{
    QString value = fieldText(field).trimmed();
    if (value.isEmpty()) {
        return false;
    }
    QDateTime iso = QDateTime::fromString(value, Qt::ISODateWithMs);
    if (!iso.isValid()) {
        iso = QDateTime::fromString(value, Qt::ISODate);
    }
    if (iso.isValid()) {
        *result = iso;
        return true;
    }
    value.replace(QChar(0x5E74), QLatin1Char('-'));
    value.replace(QChar(0x6708), QLatin1Char('-'));
    value.replace(QChar(0x65E5), QLatin1Char(' '));
    value.replace(QChar(0x65F6), QLatin1Char(':'));
    value.replace(QChar(0x5206), QLatin1Char(':'));
    value.replace(QChar(0x79D2), QLatin1Char(' '));
    value.replace(QChar(0x3002), QLatin1Char('.'));
    value = value.simplified();
    QString datePart = value;
    QString timePart;
    int separator = -1;
    for (int i = 0; i < value.size(); ++i) {
        if (value.at(i) == QLatin1Char(' ') || value.at(i) == QLatin1Char('T')) {
            separator = i;
            break;
        }
    }
    if (separator >= 0) {
        datePart = value.left(separator);
        timePart = value.mid(separator + 1);
    }
    QDate date;
    if (datePart.size() == 8 && allDigits(datePart)) {
        date = QDate(datePart.left(4).toInt(), datePart.mid(4, 2).toInt(),
                     datePart.mid(6, 2).toInt());
    } else {
        QChar separatorChar;
        if (datePart.contains(QLatin1Char('-'))) {
            separatorChar = QLatin1Char('-');
        } else if (datePart.contains(QLatin1Char('/'))) {
            separatorChar = QLatin1Char('/');
        } else if (datePart.contains(QLatin1Char('.'))) {
            separatorChar = QLatin1Char('.');
        } else {
            return false;
        }
        const QStringList parts = datePart.split(separatorChar);
        if (parts.size() != 3 || !allDigits(parts.at(0)) || !allDigits(parts.at(1))
            || !allDigits(parts.at(2))
            || (parts.at(0).size() != 4 && parts.at(2).size() != 4)) {
            return false;
        }
        int year = 0;
        int month = 0;
        int day = 0;
        if (parts.at(0).size() == 4) {
            year = parts.at(0).toInt();
            month = parts.at(1).toInt();
            day = parts.at(2).toInt();
        } else {
            year = parts.at(2).toInt();
            int first = parts.at(0).toInt();
            int second = parts.at(1).toInt();
            if (first > 12 && second <= 12) {
                day = first;
                month = second;
            } else {
                month = first;
                day = second;
            }
        }
        date = QDate(year, month, day);
    }
    if (!date.isValid()) {
        return false;
    }
    QTime time;
    if (!parseClock(timePart, &time)) {
        return false;
    }
    const QDateTime parsed(date, time, QTimeZone::LocalTime);
    if (!parsed.isValid()) {
        return false;
    }
    *result = parsed;
    return true;
}

ColumnDataType columnType(const TableCompareOptions& options, int column)
{
    const auto it = options.columnRules.constFind(column);
    return it == options.columnRules.constEnd() ? ColumnDataType::Auto : it.value().type;
}

double numberTolerance(const TableCompareOptions& options, int column)
{
    const auto it = options.columnRules.constFind(column);
    return it != options.columnRules.constEnd() && it.value().numericTolerance >= 0.0
        ? it.value().numericTolerance : options.numericTolerance;
}

double numberRelativeTolerance(const TableCompareOptions& options, int column)
{
    const auto it = options.columnRules.constFind(column);
    return it != options.columnRules.constEnd() && it.value().numericRelativeTolerance >= 0.0
        ? it.value().numericRelativeTolerance : options.numericRelativeTolerance;
}

bool numbersWithinTolerance(double a, double b, double absTol, double relTol)
{
    const double diff = qAbs(a - b);
    if (diff <= absTol) {
        return true;
    }
    if (relTol > 0.0) {
        const double scale = qMax(qAbs(a), qAbs(b));
        return diff <= absTol + relTol * scale;
    }
    return false;
}

qint64 dateTolerance(const TableCompareOptions& options, int column)
{
    const auto it = options.columnRules.constFind(column);
    return it != options.columnRules.constEnd() && it.value().dateTimeToleranceSeconds >= 0
        ? it.value().dateTimeToleranceSeconds : options.dateTimeToleranceSeconds;
}

// Tolerance-enabled key columns sort by order-preserving binary keys so that
// values within a numeric/date tolerance stay contiguous in run order. Tags
// keep raw text, numbers and dates from colliding with each other.
const char rawSortTag = '\0';
const char numberSortTag = '\1';
const char dateSortTag = '\2';

QByteArray orderedSortKey(char tag, quint64 bits)
{
    QByteArray key;
    key.resize(9);
    key[0] = tag;
    for (int i = 0; i < 8; ++i) {
        key[1 + i] = char((bits >> (56 - i * 8)) & 0xffU);
    }
    return key;
}

QByteArray rawSortKey(const QByteArray& normalized)
{
    return QByteArray(1, rawSortTag) + normalized;
}

QByteArray numberSortKey(double value)
{
    if (value == 0.0) {
        value = 0.0;
    }
    quint64 bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    if ((bits & 0x8000000000000000ULL) != 0) {
        bits = ~bits;
    } else {
        bits ^= 0x8000000000000000ULL;
    }
    return orderedSortKey(numberSortTag, bits);
}

QByteArray dateSortKey(const QDateTime& value)
{
    const quint64 bits = static_cast<quint64>(value.toMSecsSinceEpoch())
        ^ 0x8000000000000000ULL;
    return orderedSortKey(dateSortTag, bits);
}

bool datesWithinTolerance(const QDateTime& left, const QDateTime& right, qint64 seconds)
{
    const qint64 leftMs = left.toMSecsSinceEpoch();
    const qint64 rightMs = right.toMSecsSinceEpoch();
    // Unsigned subtraction covers the full qint64 timeline without overflow.
    const quint64 difference = leftMs >= rightMs
        ? static_cast<quint64>(leftMs) - static_cast<quint64>(rightMs)
        : static_cast<quint64>(rightMs) - static_cast<quint64>(leftMs);
    const quint64 maxMs = (std::numeric_limits<quint64>::max)();
    const quint64 toleranceMs = static_cast<quint64>(seconds) > maxMs / 1000ULL
        ? maxMs : static_cast<quint64>(seconds) * 1000ULL;
    return difference <= toleranceMs;
}

} // namespace

bool fieldsEquivalent(const QByteArray& left,
                      const QByteArray& right,
                      int column,
                      const TableCompareOptions& options)
{
    if (isIgnoredColumn(column, options) || left == right) {
        return true;
    }
    const ColumnDataType type = columnType(options, column);
    if (type == ColumnDataType::Text) {
        return false;
    }
    const double numTolerance = qMax(0.0, numberTolerance(options, column));
    const double relTolerance = qMax(0.0, numberRelativeTolerance(options, column));
    const qint64 dtTolerance = qMax<qint64>(0, dateTolerance(options, column));
    if (type == ColumnDataType::Number
        || (type == ColumnDataType::Auto && (numTolerance > 0.0 || relTolerance > 0.0))) {
        double a = 0.0;
        double b = 0.0;
        if (parseNumeric(left, &a) && parseNumeric(right, &b)
            && numbersWithinTolerance(a, b, numTolerance, relTolerance)) {
            return true;
        }
        if (type == ColumnDataType::Number) {
            return false;
        }
    }
    if (type == ColumnDataType::DateTime || (type == ColumnDataType::Auto && dtTolerance > 0)) {
        QDateTime a;
        QDateTime b;
        if (parseDate(left, &a) && parseDate(right, &b)
            && datesWithinTolerance(a, b, dtTolerance)) {
            return true;
        }
    }
    return false;
}

bool keyToleranceActive(const QVector<int>& keyColumns,
                        const TableCompareOptions& options)
{
    for (int i = 0; i < keyColumns.size(); ++i) {
        const int column = keyColumns.at(i);
        const ColumnDataType type = columnType(options, column);
        if (type == ColumnDataType::Text) {
            continue;
        }
        const double numTolerance = qMax(0.0, numberTolerance(options, column));
        const double relTolerance = qMax(0.0, numberRelativeTolerance(options, column));
        const qint64 dtTolerance = qMax<qint64>(0, dateTolerance(options, column));
        if (type == ColumnDataType::Number && (numTolerance > 0.0 || relTolerance > 0.0)) {
            return true;
        }
        if (type == ColumnDataType::DateTime && dtTolerance > 0) {
            return true;
        }
        if (type == ColumnDataType::Auto && (numTolerance > 0.0 || relTolerance > 0.0 || dtTolerance > 0)) {
            return true;
        }
    }
    return false;
}

bool keysEquivalent(const TableRecord& left,
                    const TableRecord& right,
                    const QVector<int>& keyColumns,
                    const TableCompareOptions& options)
{
    for (int i = 0; i < keyColumns.size(); ++i) {
        const int column = keyColumns.at(i);
        if (column < 0 || column >= left.fields.size() || column >= right.fields.size()) {
            return false;
        }
        if (!fieldsEquivalent(left.fields.at(column), right.fields.at(column),
                              column, options)) {
            return false;
        }
    }
    return true;
}

QByteArray sortField(const QByteArray& field,
                     int column,
                     const TableCompareOptions& options)
{
    const QByteArray normalized = normalizedField(field, options);
    const ColumnDataType type = columnType(options, column);
    const double numTolerance = qMax(0.0, numberTolerance(options, column));
    const double relTolerance = qMax(0.0, numberRelativeTolerance(options, column));
    const qint64 dtTolerance = qMax<qint64>(0, dateTolerance(options, column));
    const bool tryNumber = type == ColumnDataType::Number
        || (type == ColumnDataType::Auto && (numTolerance > 0.0 || relTolerance > 0.0));
    const bool tryDate = type == ColumnDataType::DateTime
        || (type == ColumnDataType::Auto && dtTolerance > 0);
    const bool tolerantNumber = tryNumber && (numTolerance > 0.0 || relTolerance > 0.0);
    const bool tolerantDate = tryDate && dtTolerance > 0;
    if (tryNumber) {
        double value = 0.0;
        if (parseNumeric(normalized, &value)) {
            if (tolerantNumber || tolerantDate) {
                return numberSortKey(value);
            }
            if (value == 0.0) {
                value = 0.0;
            }
            return QByteArray("N:") + QByteArray::number(value, 'g', 17);
        }
        if (type == ColumnDataType::Number) {
            return tolerantNumber || tolerantDate
                ? rawSortKey(normalized) : QByteArray("R:") + normalized;
        }
    }
    if (tryDate) {
        QDateTime value;
        if (parseDate(normalized, &value)) {
            if (tolerantDate || tolerantNumber) {
                return dateSortKey(value);
            }
            return QByteArray("D:") + QByteArray::number(value.toMSecsSinceEpoch());
        }
        if (type == ColumnDataType::DateTime) {
            return tolerantDate || tolerantNumber
                ? rawSortKey(normalized) : QByteArray("R:") + normalized;
        }
    }
    if (tolerantNumber || tolerantDate) {
        return rawSortKey(normalized);
    }
    return normalized;
}

} // namespace detail
} // namespace tablecompare
