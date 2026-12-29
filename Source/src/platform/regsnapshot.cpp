#include "regsnapshot.h"

#include "atomicdocumentwriter.h"

#include <QByteArray>
#include <QStringList>
#include <QVector>

#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#include "winhandle.h"
#endif

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString canonicalHiveName(const QString& token)
{
    const QString up = token.trimmed().toUpper();
    if (up == QLatin1String("HKCU") || up == QLatin1String("HKEY_CURRENT_USER")) {
        return QStringLiteral("HKEY_CURRENT_USER");
    }
    if (up == QLatin1String("HKLM") || up == QLatin1String("HKEY_LOCAL_MACHINE")) {
        return QStringLiteral("HKEY_LOCAL_MACHINE");
    }
    if (up == QLatin1String("HKCR") || up == QLatin1String("HKEY_CLASSES_ROOT")) {
        return QStringLiteral("HKEY_CLASSES_ROOT");
    }
    if (up == QLatin1String("HKU") || up == QLatin1String("HKEY_USERS")) {
        return QStringLiteral("HKEY_USERS");
    }
    if (up == QLatin1String("HKCC") || up == QLatin1String("HKEY_CURRENT_CONFIG")) {
        return QStringLiteral("HKEY_CURRENT_CONFIG");
    }
    return QString();
}

QString escapeRegString(const QString& raw)
{
    QString out;
    out.reserve(raw.size() + 8);
    for (QChar ch : raw) {
        if (ch == QLatin1Char('\\')) out += QStringLiteral("\\\\");
        else if (ch == QLatin1Char('"')) out += QStringLiteral("\\\"");
        else if (ch == QLatin1Char('\r')) out += QStringLiteral("\\r");
        else if (ch == QLatin1Char('\n')) out += QStringLiteral("\\n");
        else if (ch == QLatin1Char('\0')) break;
        else out += ch;
    }
    return out;
}

QString formatHexBytes(const unsigned char* data, int len)
{
    QStringList bytes;
    bytes.reserve(len);
    for (int i = 0; i < len; ++i) {
        bytes.append(QString::number(data[i], 16).rightJustified(2, QLatin1Char('0')));
    }
    return bytes.join(QLatin1Char(','));
}

QByteArray encodeUtf16LeWithBom(const QString& content)
{
    QByteArray out;
    out.reserve(2 + content.size() * 2);
    out.append(static_cast<char>(0xFF));
    out.append(static_cast<char>(0xFE));
    for (QChar ch : content) {
        const ushort code = ch.unicode();
        out.append(static_cast<char>(code & 0xFF));
        out.append(static_cast<char>((code >> 8) & 0xFF));
    }
    return out;
}

#ifdef Q_OS_WIN

HKEY rootHandleForName(const QString& canonicalRoot)
{
    if (canonicalRoot == QLatin1String("HKEY_CURRENT_USER")) return HKEY_CURRENT_USER;
    if (canonicalRoot == QLatin1String("HKEY_LOCAL_MACHINE")) return HKEY_LOCAL_MACHINE;
    if (canonicalRoot == QLatin1String("HKEY_CLASSES_ROOT")) return HKEY_CLASSES_ROOT;
    if (canonicalRoot == QLatin1String("HKEY_USERS")) return HKEY_USERS;
    if (canonicalRoot == QLatin1String("HKEY_CURRENT_CONFIG")) return HKEY_CURRENT_CONFIG;
    return nullptr;
}

struct EnumValueItem {
    QString name;
    DWORD type = 0;
    QByteArray rawData;
};

QString formatValueLine(const EnumValueItem& val)
{
    const QString lhs = val.name.isEmpty()
        ? QStringLiteral("@")
        : (QLatin1Char('"') + escapeRegString(val.name) + QLatin1Char('"'));

    if (val.type == REG_SZ) {
        const int chars = val.rawData.size() / 2;
        QString s = QString::fromUtf16(
            reinterpret_cast<const char16_t*>(val.rawData.constData()), chars);
        while (!s.isEmpty() && s.endsWith(QChar(0))) s.chop(1);
        if (s.contains(QLatin1Char('\r')) || s.contains(QLatin1Char('\n'))) {
            QByteArray utf16Bytes;
            utf16Bytes.reserve((s.size() + 1) * 2);
            for (QChar ch : s) {
                const ushort code = ch.unicode();
                utf16Bytes.append(static_cast<char>(code & 0xFF));
                utf16Bytes.append(static_cast<char>((code >> 8) & 0xFF));
            }
            utf16Bytes.append('\0');
            utf16Bytes.append('\0');
            return lhs + QStringLiteral("=hex(1):")
                + formatHexBytes(reinterpret_cast<const unsigned char*>(utf16Bytes.constData()),
                                 utf16Bytes.size());
        }
        return lhs + QStringLiteral("=\"") + escapeRegString(s) + QLatin1Char('"');
    }
    if (val.type == REG_DWORD && val.rawData.size() >= 4) {
        const auto* b = reinterpret_cast<const unsigned char*>(val.rawData.constData());
        const quint32 v = static_cast<quint32>(b[0])
            | (static_cast<quint32>(b[1]) << 8)
            | (static_cast<quint32>(b[2]) << 16)
            | (static_cast<quint32>(b[3]) << 24);
        return lhs + QStringLiteral("=dword:")
            + QString::number(v, 16).rightJustified(8, QLatin1Char('0'));
    }
    const auto* b = reinterpret_cast<const unsigned char*>(val.rawData.constData());
    if (val.type == REG_BINARY) {
        return lhs + QStringLiteral("=hex:") + formatHexBytes(b, val.rawData.size());
    }
    return lhs + QStringLiteral("=hex(%1):").arg(val.type, 0, 16)
        + formatHexBytes(b, val.rawData.size());
}

#endif

} // namespace

namespace regsnapshot {

bool isLiveRegistryPath(const QString& input)
{
    QString root;
    QString sub;
    return parseLiveRegistryPath(input, &root, &sub, nullptr);
}

bool parseLiveRegistryPath(const QString& input,
                           QString* canonicalRoot,
                           QString* subKey,
                           QString* error)
{
    QString raw = input.trimmed();
    if (raw.startsWith(QStringLiteral("reg://"), Qt::CaseInsensitive)) {
        raw = raw.mid(6);
    }
    raw.replace(QLatin1Char('/'), QLatin1Char('\\'));
    while (raw.startsWith(QLatin1Char('\\'))) raw.remove(0, 1);
    while (raw.endsWith(QLatin1Char('\\'))) raw.chop(1);
    if (raw.isEmpty()) {
        if (error) *error = text("注册表键路径不能为空。");
        return false;
    }
    const int sep = raw.indexOf(QLatin1Char('\\'));
    const QString hiveToken = (sep < 0) ? raw : raw.left(sep);
    const QString sub = (sep < 0) ? QString() : raw.mid(sep + 1);
    const QString canon = canonicalHiveName(hiveToken);
    if (canon.isEmpty()) {
        if (error) *error = text("不支持的注册表根键：%1（支持 HKCU / HKLM / HKCR / HKU / HKCC）。").arg(hiveToken);
        return false;
    }
    if (canonicalRoot) *canonicalRoot = canon;
    if (subKey) *subKey = sub;
    return true;
}

LiveSnapshotResult exportLiveKeyToRegFile(const QString& liveKeyPath,
                                          const QString& outputRegPath,
                                          const LiveSnapshotOptions& options,
                                          CancelCallback shouldCancel,
                                          ProgressCallback onProgress)
{
    LiveSnapshotResult result;
    QString rootName;
    QString rootSubKey;
    if (!parseLiveRegistryPath(liveKeyPath, &rootName, &rootSubKey, &result.error)) {
        return result;
    }
    result.canonicalKeyPath = rootSubKey.isEmpty()
        ? rootName
        : (rootName + QLatin1Char('\\') + rootSubKey);

#ifdef Q_OS_WIN
    HKEY rootHive = rootHandleForName(rootName);
    if (!rootHive) {
        result.error = text("无法定位注册表根句柄：") + rootName;
        return result;
    }

    // Verify root target opens cleanly (strictly KEY_READ)
    winraii::ScopedRegKey probeKey;
    const std::wstring wideRootSub = rootSubKey.toStdWString();
    const LONG openStatus = winraii::ScopedRegKey::open(
        rootHive, rootSubKey.isEmpty() ? nullptr : wideRootSub.c_str(), KEY_READ, &probeKey);
    if (openStatus != ERROR_SUCCESS) {
        result.error = openStatus == ERROR_ACCESS_DENIED
            ? text("没有读取该注册表键的权限：") + result.canonicalKeyPath
            : text("无法打开本机注册表键（不存在或无法访问）：") + result.canonicalKeyPath;
        return result;
    }
    probeKey.reset();

    QString regContent;
    regContent.reserve(64 * 1024);
    regContent += QStringLiteral("Windows Registry Editor Version 5.00\r\n");

    struct StackItem {
        QString subKey;
        int depth = 0;
    };
    QVector<StackItem> stack;
    stack.append({rootSubKey, 0});

    while (!stack.isEmpty()) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        if (options.maxKeys > 0 && result.keysRead >= options.maxKeys) {
            result.truncated = true;
            break;
        }
        const StackItem cur = stack.takeLast();
        winraii::ScopedRegKey scopedKey;
        const std::wstring wideSub = cur.subKey.toStdWString();
        const LONG st = winraii::ScopedRegKey::open(
            rootHive, cur.subKey.isEmpty() ? nullptr : wideSub.c_str(), KEY_READ, &scopedKey);
        if (st == ERROR_ACCESS_DENIED) {
            ++result.accessDeniedSkipped;
            continue;
        }
        if (st != ERROR_SUCCESS) {
            continue;
        }

        const HKEY hKey = scopedKey.get();

        const QString fullPath = cur.subKey.isEmpty()
            ? rootName
            : (rootName + QLatin1Char('\\') + cur.subKey);
        ++result.keysRead;
        regContent += QStringLiteral("\r\n[") + fullPath + QStringLiteral("]\r\n");

        DWORD subKeyCount = 0;
        DWORD maxSubKeyLen = 0;
        DWORD valueCount = 0;
        DWORD maxValueNameLen = 0;
        DWORD maxValueDataLen = 0;
        RegQueryInfoKeyW(hKey, nullptr, nullptr, nullptr,
                         &subKeyCount, &maxSubKeyLen, nullptr,
                         &valueCount, &maxValueNameLen, &maxValueDataLen, nullptr, nullptr);

        // Enumerate values (bounded & sorted deterministically)
        QVector<EnumValueItem> values;
        const DWORD cappedNameBuf = qMin<DWORD>(maxValueNameLen + 2, 32768);
        std::wstring nameBuf(cappedNameBuf, L'\0');
        for (DWORD idx = 0; idx < valueCount; ++idx) {
            if (shouldCancel && shouldCancel()) {
                result.canceled = true;
                return result;
            }
            if (options.maxValues > 0 && result.valuesRead >= options.maxValues) {
                result.truncated = true;
                break;
            }
            DWORD nameLen = cappedNameBuf;
            DWORD type = 0;
            DWORD dataLen = 0;
            LONG vSt = RegEnumValueW(hKey, idx, nameBuf.data(), &nameLen, nullptr, &type, nullptr, &dataLen);
            if (vSt != ERROR_SUCCESS && vSt != ERROR_MORE_DATA) continue;
            if (options.maxValueBytes > 0 && dataLen > options.maxValueBytes) {
                continue;
            }
            QByteArray data(static_cast<int>(dataLen), '\0');
            nameLen = cappedNameBuf;
            vSt = RegEnumValueW(hKey, idx, nameBuf.data(), &nameLen, nullptr, &type,
                                dataLen > 0 ? reinterpret_cast<LPBYTE>(data.data()) : nullptr,
                                &dataLen);
            if (vSt != ERROR_SUCCESS) continue;
            data.truncate(static_cast<int>(dataLen));
            EnumValueItem item;
            item.name = QString::fromWCharArray(nameBuf.data(), static_cast<int>(nameLen));
            item.type = type;
            item.rawData = data;
            values.append(item);
            ++result.valuesRead;
        }
        std::sort(values.begin(), values.end(), [](const EnumValueItem& a, const EnumValueItem& b) {
            return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
        });
        for (const EnumValueItem& val : values) {
            regContent += formatValueLine(val) + QStringLiteral("\r\n");
        }

        if (onProgress && (result.keysRead == 1 || (result.keysRead % 64) == 0)) {
            onProgress({result.keysRead, result.valuesRead, fullPath});
        }

        if (cur.depth < options.maxDepth && subKeyCount > 0) {
            QStringList childNames;
            const DWORD cappedSubBuf = qMin<DWORD>(maxSubKeyLen + 2, 16384);
            std::wstring subBuf(cappedSubBuf, L'\0');
            for (DWORD sIdx = 0; sIdx < subKeyCount; ++sIdx) {
                DWORD sLen = cappedSubBuf;
                if (RegEnumKeyExW(hKey, sIdx, subBuf.data(), &sLen, nullptr, nullptr, nullptr, nullptr)
                    == ERROR_SUCCESS) {
                    childNames.append(QString::fromWCharArray(subBuf.data(), static_cast<int>(sLen)));
                }
            }
            std::sort(childNames.begin(), childNames.end(), [](const QString& a, const QString& b) {
                return QString::compare(a, b, Qt::CaseInsensitive) > 0;
            });
            for (const QString& child : childNames) {
                const QString childSub = cur.subKey.isEmpty()
                    ? child
                    : (cur.subKey + QLatin1Char('\\') + child);
                stack.append({childSub, cur.depth + 1});
            }
        } else if (subKeyCount > 0 && cur.depth >= options.maxDepth) {
            result.truncated = true;
        }
    }

    QString writeErr;
    if (!atomicwriter::writeBytes(outputRegPath, encodeUtf16LeWithBom(regContent), &writeErr)) {
        result.error = text("无法写入本机注册表只读快照文件：") + writeErr;
        return result;
    }
    result.ok = true;
    return result;
#else
    Q_UNUSED(outputRegPath);
    Q_UNUSED(options);
    Q_UNUSED(shouldCancel);
    Q_UNUSED(onProgress);
    result.error = text("读取本机注册表只读快照当前仅支持 Windows 平台。");
    return result;
#endif
}

} // namespace regsnapshot
