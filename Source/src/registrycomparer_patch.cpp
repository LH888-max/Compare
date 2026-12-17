#include "registrycomparer.h"

#include "atomicdocumentwriter.h"
#include "tablecomparer.h"

#include <QMap>
#include <QStringConverter>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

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

namespace registrycompare {

bool exportRegistryPatch(const QVector<RegistryDifference>& differences,
                         bool applyRightToLeft,
                         const QString& outputPath,
                         QString* error)
{
    if (outputPath.isEmpty()) {
        if (error) *error = text("输出路径为空。");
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
                *error = text("注册表值超过单值导出上限（65536 字符），已取消补丁导出以防数据截断：%1")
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
        if (error) *error = text("写入注册表补丁文件失败：") + writeErr;
        return false;
    }
    return true;
}

} // namespace registrycompare
