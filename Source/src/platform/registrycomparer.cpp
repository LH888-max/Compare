#include "registrycomparer.h"

#include "atomicdocumentwriter.h"
#include "tablecomparer.h"
#include "i18n.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QTemporaryDir>
#include <QStringConverter>
#include <QTextStream>

namespace {


QString tsvField(const QString& value)
{
    if (!value.contains(QLatin1Char('\t')) && !value.contains(QLatin1Char('"'))
        && !value.contains(QLatin1Char('\r')) && !value.contains(QLatin1Char('\n'))) {
        return value;
    }
    QString escaped = value;
    escaped.replace(QStringLiteral("\""), QStringLiteral("\"\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

bool decodeQuoted(const QString& source, QString* value)
{
    if (source.size() < 2 || source.at(0) != QLatin1Char('"')) {
        return false;
    }
    QString result;
    bool escaped = false;
    for (int i = 1; i < source.size(); ++i) {
        const QChar character = source.at(i);
        if (escaped) {
            if (character == QLatin1Char('"') || character == QLatin1Char('\\')) {
                result.append(character);
            } else {
                result.append(QLatin1Char('\\'));
                result.append(character);
            }
            escaped = false;
        } else if (character == QLatin1Char('\\')) {
            escaped = true;
        } else if (character == QLatin1Char('"')) {
            if (!source.mid(i + 1).trimmed().isEmpty()) {
                return false;
            }
            *value = result;
            return true;
        } else {
            result.append(character);
        }
    }
    return false;
}

int valueSeparator(const QString& line)
{
    bool quoted = false;
    bool escaped = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar character = line.at(i);
        if (escaped) {
            escaped = false;
        } else if (character == QLatin1Char('\\') && quoted) {
            escaped = true;
        } else if (character == QLatin1Char('"')) {
            quoted = !quoted;
        } else if (character == QLatin1Char('=') && !quoted) {
            return i;
        }
    }
    return -1;
}

bool normalizeHex(const QString& source, QString* value)
{
    QString result;
    for (int i = 0; i < source.size(); ++i) {
        const QChar character = source.at(i);
        if (character == QLatin1Char(',') || character == QLatin1Char('\\')
            || character.isSpace()) {
            continue;
        }
        const ushort code = character.unicode();
        if (!((code >= '0' && code <= '9') || (code >= 'a' && code <= 'f')
              || (code >= 'A' && code <= 'F'))) {
            return false;
        }
        result.append(character.toLower());
    }
    if ((result.size() & 1) != 0) {
        return false;
    }
    *value = result;
    return true;
}

QString expandHiveOriginal(QString path)
{
    const struct HiveAlias { const char* shortName; const char* longName; } aliases[] = {
        {"HKLM", "HKEY_LOCAL_MACHINE"}, {"HKCU", "HKEY_CURRENT_USER"},
        {"HKCR", "HKEY_CLASSES_ROOT"}, {"HKU", "HKEY_USERS"},
        {"HKCC", "HKEY_CURRENT_CONFIG"}
    };
    for (size_t i = 0; i < sizeof(aliases) / sizeof(aliases[0]); ++i) {
        const QString shortName = QString::fromLatin1(aliases[i].shortName);
        if (path.compare(shortName, Qt::CaseInsensitive) == 0
            || path.startsWith(shortName + QLatin1Char('\\'), Qt::CaseInsensitive)) {
            path.replace(0, shortName.size(), QString::fromLatin1(aliases[i].longName));
            return path;
        }
        const QString longName = QString::fromLatin1(aliases[i].longName);
        if (path.compare(longName, Qt::CaseInsensitive) == 0
            || path.startsWith(longName + QLatin1Char('\\'), Qt::CaseInsensitive)) {
            path.replace(0, longName.size(), longName);
            return path;
        }
    }
    return path;
}

bool decodeUtf16LeHexString(const QString& hex, QString* out, bool multiSz)
{
    if (hex.isEmpty()) {
        out->clear();
        return true;
    }
    if ((hex.size() % 4) != 0) {
        return false;
    }
    const QByteArray raw = QByteArray::fromHex(hex.toLatin1());
    const int units = raw.size() / 2;
    QVector<QChar> chars;
    chars.reserve(units);
    for (int i = 0; i < units; ++i) {
        const ushort code = static_cast<unsigned char>(raw.at(i * 2))
            | (static_cast<ushort>(static_cast<unsigned char>(raw.at(i * 2 + 1))) << 8);
        chars.append(QChar(code));
    }
    if (!multiSz) {
        while (!chars.isEmpty() && chars.last() == QChar(0)) {
            chars.removeLast();
        }
        *out = QString(chars.constData(), chars.size());
        return true;
    }
    QStringList parts;
    QString current;
    for (const QChar ch : chars) {
        if (ch == QChar(0)) {
            if (!current.isEmpty()) {
                parts.append(current);
                current.clear();
            }
        } else {
            current.append(ch);
        }
    }
    if (!current.isEmpty()) {
        parts.append(current);
    }
    *out = parts.join(QStringLiteral(" | "));
    return true;
}

bool parseValue(const QString& source,
                QString* type,
                QString* data,
                QString* rawHexOut)
{
    rawHexOut->clear();
    const QString value = source.trimmed();
    if (value == QStringLiteral("-")) {
        *type = QStringLiteral("DELETE_VALUE");
        data->clear();
        return true;
    }
    if (value.startsWith(QLatin1Char('"'))) {
        *type = QStringLiteral("REG_SZ");
        return decodeQuoted(value, data);
    }
    if (value.startsWith(QStringLiteral("dword:"), Qt::CaseInsensitive)) {
        bool ok = false;
        const QString digits = value.mid(6).trimmed();
        const quint32 number = digits.toUInt(&ok, 16);
        if (!ok || digits.isEmpty() || digits.size() > 8) {
            return false;
        }
        *type = QStringLiteral("REG_DWORD");
        *data = QStringLiteral("%1").arg(number, 8, 16, QLatin1Char('0'));
        return true;
    }
    if (value.startsWith(QStringLiteral("hex:"), Qt::CaseInsensitive)) {
        *type = QStringLiteral("REG_BINARY");
        return normalizeHex(value.mid(4), data);
    }
    if (value.startsWith(QStringLiteral("hex("), Qt::CaseInsensitive)) {
        const int close = value.indexOf(QStringLiteral("):"));
        if (close <= 4) {
            return false;
        }
        bool ok = false;
        const uint code = value.mid(4, close - 4).toUInt(&ok, 16);
        if (!ok) {
            return false;
        }
        QString hexData;
        if (!normalizeHex(value.mid(close + 2), &hexData)) {
            return false;
        }
        *rawHexOut = hexData;
        if (code == 0x0u) {
            *type = QStringLiteral("REG_NONE");
            *data = hexData;
            return true;
        }
        if (code == 0x1u) {
            *type = QStringLiteral("REG_SZ");
            QString decoded;
            *data = decodeUtf16LeHexString(hexData, &decoded, false) ? decoded : hexData;
            return true;
        }
        if (code == 0x2u) {
            *type = QStringLiteral("REG_EXPAND_SZ");
            QString decoded;
            *data = decodeUtf16LeHexString(hexData, &decoded, false) ? decoded : hexData;
            return true;
        }
        if (code == 0x7u) {
            *type = QStringLiteral("REG_MULTI_SZ");
            QString decoded;
            *data = decodeUtf16LeHexString(hexData, &decoded, true) ? decoded : hexData;
            return true;
        }
        if (code == 0xbu && hexData.size() == 16) {
            *type = QStringLiteral("REG_QWORD");
            const QByteArray raw = QByteArray::fromHex(hexData.toLatin1());
            quint64 val = 0;
            for (int i = 0; i < 8; ++i) {
                val |= static_cast<quint64>(static_cast<unsigned char>(raw.at(i))) << (i * 8);
            }
            *data = QStringLiteral("0x%1 (%2)")
                .arg(val, 16, 16, QLatin1Char('0'))
                .arg(val);
            return true;
        }
        *type = i18n::tr("REG_HEX_%1").arg(code, 0, 16);
        *data = hexData;
        return true;
    }
    return false;
}

bool writeRecord(QFile* output,
                 const QString& identity,
                 const QString& type,
                 const QString& data,
                 const QString& origKeyPath,
                 const QString& origValueName,
                 const QString& rawHex,
                 QString* error)
{
    const QByteArray record = (tsvField(identity) + QLatin1Char('\t')
        + tsvField(type) + QLatin1Char('\t') + tsvField(data) + QLatin1Char('\t')
        + tsvField(origKeyPath) + QLatin1Char('\t') + tsvField(origValueName) + QLatin1Char('\t')
        + tsvField(rawHex) + QLatin1Char('\n')).toUtf8();
    if (output->write(record) != record.size()) {
        *error = i18n::tr("写入注册表临时文件失败：") + output->errorString();
        return false;
    }
    return true;
}

bool canonicalizeRegistry(const QString& sourcePath,
                          const QString& outputPath,
                          qint64 maxLogicalLineBytes,
                          registrycompare::CancelCallback shouldCancel,
                          const std::function<void(quint64, quint64)>& updateProgress,
                          quint64* entries,
                          QString* error,
                          bool* canceled,
                          QHash<QString, QPair<QString, QString>>* slashValueSplits = nullptr)
{
    QFile source(sourcePath);
    if (!source.open(QIODevice::ReadOnly)) {
        *error = i18n::tr("无法打开注册表导出文件：") + source.errorString();
        return false;
    }
    QFile output(outputPath);
    if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        *error = i18n::tr("无法创建注册表临时文件：") + output.errorString();
        return false;
    }
    const QByteArray prefix = source.peek(16);
    QTextStream stream(&source);
    stream.setAutoDetectUnicode(true);
    const bool looksUtf16Le = prefix.size() >= 6
        && prefix.at(0) == 'W' && prefix.at(1) == '\0'
        && prefix.at(2) == 'i' && prefix.at(3) == '\0'
        && prefix.at(4) == 'n' && prefix.at(5) == '\0';
    if (looksUtf16Le) {
        stream.setEncoding(QStringConverter::Utf16LE);
    } else {
        stream.setEncoding(prefix.startsWith("REGEDIT4") ? QStringConverter::System
                                                         : QStringConverter::Utf8);
    }

    QString currentKey;
    QString currentKeyOrig;
    bool headerSeen = false;
    quint64 lineNumber = 0;
    *entries = 0;
    while (!stream.atEnd()) {
        if (shouldCancel && shouldCancel()) {
            *canceled = true;
            return false;
        }
        QString line = stream.readLine(maxLogicalLineBytes + 1);
        ++lineNumber;
        if (lineNumber == 1 && !line.isEmpty() && line.at(0) == QChar(0xfeff)) {
            line.remove(0, 1);
        }
        const QString initialTrimmed = line.trimmed();
        if (initialTrimmed.isEmpty() || initialTrimmed.startsWith(QLatin1Char(';'))) {
            if (line.toUtf8().size() > maxLogicalLineBytes) {
                *error = i18n::tr("注册表逻辑行超过安全上限（第 %1 行）。").arg(lineNumber);
                return false;
            }
            updateProgress(static_cast<quint64>(source.pos()), *entries);
            continue;
        }
        QString logical = initialTrimmed;
        while (logical.endsWith(QLatin1Char('\\'))) {
            logical.chop(1);
            if (stream.atEnd()) {
                *error = i18n::tr("注册表续行在文件末尾被截断（第 %1 行）。").arg(lineNumber);
                return false;
            }
            const QString cont = stream.readLine(maxLogicalLineBytes + 1).trimmed();
            ++lineNumber;
            logical.append(cont);
            if (logical.size() > maxLogicalLineBytes || logical.toUtf8().size() > maxLogicalLineBytes) {
                *error = i18n::tr("注册表逻辑行超过安全上限（第 %1 行）。").arg(lineNumber);
                return false;
            }
        }
        if (logical.size() > maxLogicalLineBytes || logical.toUtf8().size() > maxLogicalLineBytes) {
            *error = i18n::tr("注册表逻辑行超过安全上限（第 %1 行）。").arg(lineNumber);
            return false;
        }
        const QString trimmed = logical;
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char(';'))) {
            updateProgress(static_cast<quint64>(source.pos()), *entries);
            continue;
        }
        if (!headerSeen) {
            if (trimmed != QStringLiteral("Windows Registry Editor Version 5.00")
                && trimmed.compare(QStringLiteral("REGEDIT4"), Qt::CaseInsensitive) != 0) {
                *error = i18n::tr("注册表导出文件头无效。");
                return false;
            }
            headerSeen = true;
            updateProgress(static_cast<quint64>(source.pos()), *entries);
            continue;
        }
        if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']'))) {
            QString key = trimmed.mid(1, trimmed.size() - 2).trimmed();
            bool deleted = key.startsWith(QLatin1Char('-'));
            if (deleted) key.remove(0, 1);
            if (key.isEmpty()) {
                *error = i18n::tr("注册表键名为空（第 %1 行）。").arg(lineNumber);
                return false;
            }
            currentKeyOrig = expandHiveOriginal(key);
            currentKey = currentKeyOrig.toCaseFolded();
            if (!writeRecord(&output, QStringLiteral("K:") + currentKey,
                             deleted ? QStringLiteral("DELETE_KEY") : QStringLiteral("KEY"),
                             QString(), currentKeyOrig, QString(), QString(), error)) {
                return false;
            }
            ++*entries;
        } else {
            if (currentKey.isEmpty()) {
                *error = i18n::tr("注册表值位于任何键之前（第 %1 行）。").arg(lineNumber);
                return false;
            }
            const int separator = valueSeparator(trimmed);
            if (separator <= 0) {
                *error = i18n::tr("注册表值语法无效（第 %1 行）。").arg(lineNumber);
                return false;
            }
            const QString nameSource = trimmed.left(separator).trimmed();
            QString name;
            if (nameSource != QStringLiteral("@") && !decodeQuoted(nameSource, &name)) {
                *error = i18n::tr("注册表值名称无效（第 %1 行）。").arg(lineNumber);
                return false;
            }
            QString type;
            QString data;
            QString rawHex;
            if (!parseValue(trimmed.mid(separator + 1), &type, &data, &rawHex)) {
                *error = i18n::tr("注册表值数据无效（第 %1 行）。").arg(lineNumber);
                return false;
            }
            const QString identity = name.isEmpty() ? QStringLiteral("D:") + currentKey
                : QStringLiteral("V:") + currentKey + QLatin1Char('\\') + name.toCaseFolded();
            if (slashValueSplits && !name.isEmpty() && name.contains(QLatin1Char('\\'))
                && slashValueSplits->size() < 100000) {
                slashValueSplits->insert(identity, qMakePair(currentKeyOrig, name));
            }
            if (!writeRecord(&output, identity, type, data, currentKeyOrig, name, rawHex, error)) {
                return false;
            }
            ++*entries;
        }
        if ((lineNumber & 1023ull) == 0) {
            updateProgress(static_cast<quint64>(source.pos()), *entries);
        }
    }
    if (!headerSeen) {
        *error = i18n::tr("注册表导出文件为空或缺少文件头。");
        return false;
    }
    if (!output.flush() || output.error() != QFile::NoError) {
        *error = i18n::tr("刷新注册表临时文件失败：") + output.errorString();
        return false;
    }
    updateProgress(static_cast<quint64>(source.size()), *entries);
    return true;
}

QString capturedField(const tablecompare::TableCompareResult& tableResult,
                      const tablecompare::TableDifference& difference,
                      bool left,
                      int column)
{
    if (column >= 0 && column < difference.cellCount(!left)) {
        return tableResult.cellText(difference, column, !left);
    }
    return QString();
}

QString capturedIdentity(const tablecompare::TableCompareResult& tableResult,
                         const tablecompare::TableDifference& difference)
{
    if (difference.cellCount(false) > 0) {
        const QString firstA = tableResult.cellText(difference, 0, false);
        if (!firstA.isEmpty()) return firstA;
    }
    if (difference.cellCount(true) > 0) {
        const QString firstB = tableResult.cellText(difference, 0, true);
        if (!firstB.isEmpty()) return firstB;
    }
    return tableResult.keyText(difference);
}

} // namespace

namespace registrycompare {

RegistryDifference::RegistryDifference()
    : kind(Modified)
{
}

RegistryCompareOptions::RegistryCompareOptions()
    : sortMemoryBytes(64ll * 1024ll * 1024ll),
      maxLogicalLineBytes(64ll * 1024ll * 1024ll),
      maxDifferences(10000)
{
}

RegistryProgress::RegistryProgress()
    : phase(ReadingLeft),
      sizeA(0), sizeB(0), bytesReadA(0), bytesReadB(0),
      entriesA(0), entriesB(0), differencesFound(0)
{
}

RegistryCompareResult::RegistryCompareResult()
    : ok(false), canceled(false), equal(false), maxDifferencesReached(false)
{
}

RegistryCompareResult compareRegistryExports(const QString& pathA,
                                              const QString& pathB,
                                              const RegistryCompareOptions& options,
                                              CancelCallback shouldCancel,
                                              ProgressCallback onProgress)
{
    RegistryCompareResult result;
    result.pathA = pathA;
    result.pathB = pathB;
    const QFileInfo infoA(pathA);
    const QFileInfo infoB(pathB);
    if (!infoA.exists() || !infoA.isFile() || !infoB.exists() || !infoB.isFile()) {
        result.error = i18n::tr("注册表比较输入必须是两个现有 .reg 文件。");
        return result;
    }
    if (options.sortMemoryBytes < 1024ll * 1024ll
        || options.sortMemoryBytes > 512ll * 1024ll * 1024ll
        || options.maxLogicalLineBytes <= 0 || options.maxLogicalLineBytes > 64ll * 1024ll * 1024ll
        || options.maxDifferences == 0) {
        result.error = i18n::tr("注册表比较参数超出安全范围。");
        return result;
    }
    result.progress.sizeA = static_cast<quint64>(infoA.size());
    result.progress.sizeB = static_cast<quint64>(infoB.size());
    const QDateTime modifiedA = infoA.lastModified();
    const QDateTime modifiedB = infoB.lastModified();
    const QString temporaryRoot = options.sortTemporaryDirectory.trimmed().isEmpty()
        ? QDir::tempPath() : options.sortTemporaryDirectory.trimmed();
    QTemporaryDir temporaryDirectory(
        QDir(temporaryRoot).filePath(i18n::tr("Compare_registry_XXXXXX")));
    if (!temporaryDirectory.isValid()) {
        result.error = i18n::tr("无法创建注册表比较临时目录：") + temporaryRoot;
        return result;
    }
    const auto emitProgress = [&]() { if (onProgress) onProgress(result.progress); };
    bool canceled = false;
    const QString canonicalA = QDir(temporaryDirectory.path()).filePath(QStringLiteral("left.tsv"));
    const QString canonicalB = QDir(temporaryDirectory.path()).filePath(QStringLiteral("right.tsv"));
    QHash<QString, QPair<QString, QString>> slashValueSplits;
    result.progress.phase = ReadingLeft;
    if (!canonicalizeRegistry(pathA, canonicalA, options.maxLogicalLineBytes,
                              shouldCancel,
                              [&](quint64 bytes, quint64 entries) {
                                  result.progress.bytesReadA = bytes;
                                  result.progress.entriesA = entries;
                                  emitProgress();
                              },
                              &result.progress.entriesA, &result.error, &canceled,
                              &slashValueSplits)) {
        result.canceled = canceled;
        return result;
    }
    result.progress.phase = ReadingRight;
    if (!canonicalizeRegistry(pathB, canonicalB, options.maxLogicalLineBytes,
                              shouldCancel,
                              [&](quint64 bytes, quint64 entries) {
                                  result.progress.bytesReadB = bytes;
                                  result.progress.entriesB = entries;
                                  emitProgress();
                              },
                              &result.progress.entriesB, &result.error, &canceled,
                              &slashValueSplits)) {
        result.canceled = canceled;
        return result;
    }

    tablecompare::TableCompareOptions tableOptions;
    tableOptions.delimiter = '\t';
    tableOptions.hasHeader = false;
    tableOptions.keyColumns = QVector<int>() << 0;
    tableOptions.ignoredColumns = QSet<int>() << 3 << 4 << 5;
    tableOptions.sortByKeyColumns = true;
    tableOptions.ignoreCase = options.ignoreValueCase;
    tableOptions.ignoreWhitespace = options.ignoreValueWhitespace;
    tableOptions.sortMemoryBytes = options.sortMemoryBytes;
    tableOptions.sortTemporaryDirectory = temporaryDirectory.path();
    tableOptions.maxRecordBytes = options.maxLogicalLineBytes;
    tableOptions.maxDifferences = options.maxDifferences;
    tableOptions.maxEqualRows = options.maxDifferences;
    const tablecompare::TableCompareResult tableResult = tablecompare::compareTables(
        canonicalA, canonicalB, tableOptions, shouldCancel,
        [&](const tablecompare::TableProgress& progress) {
            result.progress.phase = progress.phase == tablecompare::ComparingSortedRecords
                ? Comparing : Sorting;
            result.progress.differencesFound = progress.differencesFound;
            emitProgress();
        });
    if (!tableResult.ok) {
        result.canceled = tableResult.canceled;
        result.error = tableResult.error;
        return result;
    }
    auto populateEntry = [&](const tablecompare::TableDifference& source, DifferenceKind kind) {
        RegistryDifference entry;
        entry.kind = kind;
        entry.identity = capturedIdentity(tableResult, source);
        const QString origKeyA = capturedField(tableResult, source, true, 3);
        const QString origKeyB = capturedField(tableResult, source, false, 3);
        const QString origValA = capturedField(tableResult, source, true, 4);
        const QString origValB = capturedField(tableResult, source, false, 4);
        entry.keyPath = !origKeyA.isEmpty() ? origKeyA : origKeyB;
        entry.valueName = !origValA.isEmpty() ? origValA : origValB;
        const auto splitIt = slashValueSplits.constFind(entry.identity);
        if (splitIt != slashValueSplits.constEnd()) {
            if (entry.keyPath.isEmpty()) entry.keyPath = splitIt.value().first;
            if (entry.valueName.isEmpty()) entry.valueName = splitIt.value().second;
        }
        entry.typeA = capturedField(tableResult, source, true, 1);
        entry.valueA = capturedField(tableResult, source, true, 2);
        entry.rawHexA = capturedField(tableResult, source, true, 5);
        entry.typeB = capturedField(tableResult, source, false, 1);
        entry.valueB = capturedField(tableResult, source, false, 2);
        entry.rawHexB = capturedField(tableResult, source, false, 5);
        entry.previewA = tableResult.previewText(source, false);
        entry.previewB = tableResult.previewText(source, true);
        return entry;
    };
    for (int i = 0; i < tableResult.differences.size(); ++i) {
        const tablecompare::TableDifference& source = tableResult.differences.at(i);
        const DifferenceKind kind = source.kind == tablecompare::LeftOnly ? LeftOnly
            : source.kind == tablecompare::RightOnly ? RightOnly : Modified;
        result.differences.append(populateEntry(source, kind));
    }
    for (int i = 0; i < tableResult.equalRows.size(); ++i) {
        result.equalEntries.append(populateEntry(tableResult.equalRows.at(i), Equal));
    }
    const QFileInfo currentA(pathA);
    const QFileInfo currentB(pathB);
    if (currentA.size() != infoA.size() || currentB.size() != infoB.size()
        || currentA.lastModified() != modifiedA || currentB.lastModified() != modifiedB) {
        result.error = i18n::tr("注册表导出文件在比较期间发生变化。");
        return result;
    }
    result.progress.phase = Comparing;
    result.progress.differencesFound = tableResult.progress.differencesFound;
    result.maxDifferencesReached = tableResult.maxDifferencesReached;
    result.equal = tableResult.equal;
    result.ok = true;
    emitProgress();
    return result;
}

QString differenceKindName(DifferenceKind kind)
{
    if (kind == LeftOnly) return i18n::tr("仅左侧");
    if (kind == RightOnly) return i18n::tr("仅右侧");
    if (kind == Equal) return i18n::tr("相同");
    return i18n::tr("不同");
}

namespace {

QString restoreHiveCasing(QString keyPath)
{
    static const char* kHives[] = {
        "HKEY_LOCAL_MACHINE",
        "HKEY_CURRENT_USER",
        "HKEY_CLASSES_ROOT",
        "HKEY_USERS",
        "HKEY_CURRENT_CONFIG"
    };
    for (const char* hive : kHives) {
        const QString h = QString::fromLatin1(hive);
        if (keyPath.compare(h, Qt::CaseInsensitive) == 0
            || keyPath.startsWith(h + QLatin1Char('\\'), Qt::CaseInsensitive)) {
            keyPath.replace(0, h.size(), h);
            break;
        }
    }
    return keyPath;
}

QString quoteRegString(const QString& value)
{
    QString escaped;
    escaped.reserve(value.size() + 8);
    escaped.append(QLatin1Char('"'));
    for (const QChar ch : value) {
        if (ch == QLatin1Char('\\') || ch == QLatin1Char('"')) {
            escaped.append(QLatin1Char('\\'));
        }
        escaped.append(ch);
    }
    escaped.append(QLatin1Char('"'));
    return escaped;
}

QString formatHexBytes(const QString& hexDigits)
{
    QStringList pairs;
    pairs.reserve(hexDigits.size() / 2);
    for (int i = 0; i + 1 < hexDigits.size(); i += 2) {
        pairs.append(hexDigits.mid(i, 2).toLower());
    }
    return pairs.join(QLatin1Char(','));
}

QString encodeUtf16LeHex(const QString& str, bool doubleNull)
{
    QStringList pairs;
    pairs.reserve((str.size() + (doubleNull ? 2 : 1)) * 2);
    for (const QChar ch : str) {
        const ushort u = ch.unicode();
        pairs.append(QStringLiteral("%1").arg(u & 0xffu, 2, 16, QLatin1Char('0')));
        pairs.append(QStringLiteral("%1").arg((u >> 8) & 0xffu, 2, 16, QLatin1Char('0')));
    }
    pairs.append(QStringLiteral("00"));
    pairs.append(QStringLiteral("00"));
    if (doubleNull) {
        pairs.append(QStringLiteral("00"));
        pairs.append(QStringLiteral("00"));
    }
    return pairs.join(QLatin1Char(','));
}

QString formatRegValue(const QString& type, const QString& data, const QString& rawHex)
{
    if (type == QStringLiteral("DELETE_VALUE")) {
        return QStringLiteral("-");
    }
    if (type == QStringLiteral("REG_SZ")) {
        return quoteRegString(data);
    }
    if (type == QStringLiteral("REG_DWORD")) {
        return QStringLiteral("dword:") + data.toLower().rightJustified(8, QLatin1Char('0'));
    }
    if (type == QStringLiteral("REG_BINARY")) {
        return QStringLiteral("hex:") + formatHexBytes(data);
    }
    if (type == QStringLiteral("REG_NONE")) {
        return QStringLiteral("hex(0):") + formatHexBytes(!rawHex.isEmpty() ? rawHex : data);
    }
    if (type == QStringLiteral("REG_EXPAND_SZ")) {
        if (!rawHex.isEmpty()) return QStringLiteral("hex(2):") + formatHexBytes(rawHex);
        return QStringLiteral("hex(2):") + encodeUtf16LeHex(data, false);
    }
    if (type == QStringLiteral("REG_MULTI_SZ")) {
        if (!rawHex.isEmpty()) return QStringLiteral("hex(7):") + formatHexBytes(rawHex);
        const QStringList parts = data.isEmpty() ? QStringList() : data.split(QStringLiteral(" | "));
        QStringList pairs;
        for (const QString& part : parts) {
            for (const QChar ch : part) {
                const ushort u = ch.unicode();
                pairs.append(QStringLiteral("%1").arg(u & 0xffu, 2, 16, QLatin1Char('0')));
                pairs.append(QStringLiteral("%1").arg((u >> 8) & 0xffu, 2, 16, QLatin1Char('0')));
            }
            pairs.append(QStringLiteral("00"));
            pairs.append(QStringLiteral("00"));
        }
        pairs.append(QStringLiteral("00"));
        pairs.append(QStringLiteral("00"));
        return QStringLiteral("hex(7):") + pairs.join(QLatin1Char(','));
    }
    if (type == QStringLiteral("REG_QWORD")) {
        if (!rawHex.isEmpty()) return QStringLiteral("hex(b):") + formatHexBytes(rawHex);
        QString hexStr = data.trimmed();
        const int sp = hexStr.indexOf(QLatin1Char(' '));
        if (sp > 0) hexStr = hexStr.left(sp);
        if (hexStr.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) {
            hexStr = hexStr.mid(2);
        }
        bool ok = false;
        const quint64 val = hexStr.toULongLong(&ok, 16);
        if (ok) {
            QStringList pairs;
            pairs.reserve(8);
            for (int i = 0; i < 8; ++i) {
                pairs.append(QStringLiteral("%1").arg((val >> (i * 8)) & 0xffu, 2, 16, QLatin1Char('0')));
            }
            return QStringLiteral("hex(b):") + pairs.join(QLatin1Char(','));
        }
        return QStringLiteral("hex(b):") + formatHexBytes(data);
    }
    if (type.startsWith(QStringLiteral("REG_HEX_"))) {
        const QString code = type.mid(8).toLower();
        return QStringLiteral("hex(") + code + QStringLiteral("):") + formatHexBytes(!rawHex.isEmpty() ? rawHex : data);
    }
    return quoteRegString(data);
}

} // namespace

bool exportRegistryPatch(const QVector<RegistryDifference>& differences,
                         bool applyRightToLeft,
                         const QString& outputPath,
                         QString* error)
{
    if (outputPath.isEmpty()) {
        if (error) *error = i18n::tr("输出路径为空。");
        return false;
    }
    QMap<QString, QStringList> keyLines;
    QStringList deletedKeys;
    for (const RegistryDifference& diff : differences) {
        if (diff.kind == Equal) {
            continue;
        }
        const bool targetExists = applyRightToLeft
            ? (diff.kind == Modified || diff.kind == RightOnly)
            : (diff.kind == Modified || diff.kind == LeftOnly);
        const QString targetType = applyRightToLeft ? diff.typeB : diff.typeA;
        const QString targetValue = applyRightToLeft ? diff.valueB : diff.valueA;
        const QString targetRawHex = applyRightToLeft ? diff.rawHexB : diff.rawHexA;
        if (targetExists
            && targetValue.size() >= tablecompare::kMaxGridCellChars
            && targetValue.endsWith(QChar(0x2026))) {
            if (error) {
                *error = i18n::tr("注册表值超过单值导出上限（65536 字符），已取消补丁导出以防数据截断：%1")
                             .arg(diff.identity);
            }
            return false;
        }

        if (diff.identity.startsWith(QStringLiteral("K:"))) {
            const QString key = restoreHiveCasing(!diff.keyPath.isEmpty() ? diff.keyPath : diff.identity.mid(2));
            if (!targetExists || targetType == QStringLiteral("DELETE_KEY")) {
                deletedKeys.append(key);
            } else {
                keyLines[key];
            }
        } else if (diff.identity.startsWith(QStringLiteral("D:"))) {
            const QString key = restoreHiveCasing(!diff.keyPath.isEmpty() ? diff.keyPath : diff.identity.mid(2));
            const QString rhs = targetExists ? formatRegValue(targetType, targetValue, targetRawHex)
                                             : QStringLiteral("-");
            keyLines[key].append(QStringLiteral("@=") + rhs);
        } else if (diff.identity.startsWith(QStringLiteral("V:"))) {
            QString key;
            QString valName;
            if (!diff.keyPath.isEmpty() && !diff.valueName.isEmpty()) {
                key = restoreHiveCasing(diff.keyPath);
                valName = diff.valueName;
            } else {
                const QString body = diff.identity.mid(2);
                const int slash = body.lastIndexOf(QLatin1Char('\\'));
                if (slash <= 0 || slash + 1 >= body.size()) {
                    continue;
                }
                key = restoreHiveCasing(body.left(slash));
                valName = body.mid(slash + 1);
            }
            const QString rhs = targetExists ? formatRegValue(targetType, targetValue, targetRawHex)
                                             : QStringLiteral("-");
            keyLines[key].append(quoteRegString(valName) + QLatin1Char('=') + rhs);
        }
    }

    QString content = QStringLiteral("Windows Registry Editor Version 5.00\r\n\r\n");
    for (const QString& key : deletedKeys) {
        content += QStringLiteral("[-") + key + QStringLiteral("]\r\n\r\n");
    }
    for (auto it = keyLines.constBegin(); it != keyLines.constEnd(); ++it) {
        content += QLatin1Char('[') + it.key() + QStringLiteral("]\r\n");
        for (const QString& line : it.value()) {
            content += line + QStringLiteral("\r\n");
        }
        content += QStringLiteral("\r\n");
    }

    QStringEncoder encoder(QStringConverter::Utf16LE);
    QByteArray payload;
    payload.append(static_cast<char>(0xFF));
    payload.append(static_cast<char>(0xFE));
    payload.append(encoder.encode(content));
    QString writeErr;
    if (!atomicwriter::writeBytes(outputPath, payload, &writeErr)) {
        if (error) *error = i18n::tr("写入注册表补丁文件失败：") + writeErr;
        return false;
    }
    return true;
}

} // namespace registrycompare
