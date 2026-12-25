#include "executablecomparer.h"
#include "peauthenticode.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QTimeZone>
#include <QVector>

#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#include <winver.h>
#endif

namespace executablecompare {
namespace detail {

struct PeSectionRange {
    QString name;
    quint32 virtualAddress = 0;
    quint32 virtualSize = 0;
    quint32 rawOffset = 0;
    quint32 rawSize = 0;
};

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

inline quint16 little16(const QByteArray& data, int offset)
{
    return static_cast<quint16>(static_cast<unsigned char>(data.at(offset)))
        | (static_cast<quint16>(static_cast<unsigned char>(data.at(offset + 1))) << 8);
}

inline quint32 little32(const QByteArray& data, int offset)
{
    return static_cast<quint32>(little16(data, offset))
        | (static_cast<quint32>(little16(data, offset + 2)) << 16);
}

inline quint64 little64(const QByteArray& data, int offset)
{
    return static_cast<quint64>(little32(data, offset))
        | (static_cast<quint64>(little32(data, offset + 4)) << 32);
}

inline QString hexValue(quint32 value, int width)
{
    return text("0x") + QString::number(value, 16).toUpper().rightJustified(width, QLatin1Char('0'));
}

inline QString hexValue64(quint64 value, int width)
{
    return text("0x") + QString::number(value, 16).toUpper().rightJustified(width, QLatin1Char('0'));
}

namespace {

constexpr quint32 kMaxExportSymbols = 65536u;
constexpr quint32 kMaxImportDlls = 512u;
constexpr quint32 kMaxTotalImportFunctions = 65536u;

QString formatExportDetail(const ExportSymbol& sym)
{
    QString desc = QStringLiteral("#%1  %2").arg(sym.ordinal).arg(hexValue(sym.rva, 8));
    if (!sym.forwarder.isEmpty()) {
        desc += QStringLiteral(" -> ") + sym.forwarder;
    }
    return desc;
}

} // namespace

bool rvaToFileOffset(const QVector<PeSectionRange>& sections,
                     quint64 fileSize,
                     quint32 rva,
                     quint64* outOffset)
{
    for (const PeSectionRange& sec : sections) {
        const quint64 span = qMax(static_cast<quint64>(sec.virtualSize),
                                  static_cast<quint64>(sec.rawSize));
        if (rva >= sec.virtualAddress
            && static_cast<quint64>(rva) < static_cast<quint64>(sec.virtualAddress) + span) {
            const quint64 delta = static_cast<quint64>(rva) - static_cast<quint64>(sec.virtualAddress);
            if (delta >= sec.rawSize) {
                return false;
            }
            const quint64 candidate = static_cast<quint64>(sec.rawOffset) + delta;
            if (candidate >= fileSize) {
                return false;
            }
            *outOffset = candidate;
            return true;
        }
    }
    return false;
}

QString readAsciiAt(QFile& file, quint64 fileSize, quint64 offset, int maxLen)
{
    if (offset >= fileSize || !file.seek(static_cast<qint64>(offset))) {
        return QString();
    }
    const qint64 toRead = qMin(static_cast<qint64>(maxLen),
                               static_cast<qint64>(fileSize - offset));
    if (toRead <= 0) {
        return QString();
    }
    QByteArray raw = file.read(toRead);
    const int nul = raw.indexOf('\0');
    if (nul >= 0) {
        raw.truncate(nul);
    }
    return QString::fromLatin1(raw);
}

void parseExportTable(QFile& file,
                      quint64 fileSize,
                      const QVector<PeSectionRange>& sections,
                      quint32 exportRva,
                      quint32 exportSize,
                      ExecutableMetadata* metadata)
{
    if (exportRva == 0 || exportSize < 40) return;
    quint64 exportFileOff = 0;
    if (!rvaToFileOffset(sections, fileSize, exportRva, &exportFileOff)
        || exportFileOff + 40u > fileSize
        || !file.seek(static_cast<qint64>(exportFileOff))) {
        return;
    }
    const QByteArray expDir = file.read(40);
    if (expDir.size() != 40) return;

    const quint32 dllNameRva = little32(expDir, 12);
    const quint32 ordinalBase = little32(expDir, 16);
    const quint32 numFunctions = little32(expDir, 20);
    const quint32 numNames = little32(expDir, 24);
    const quint32 funcsRva = little32(expDir, 28);
    const quint32 namesRva = little32(expDir, 32);
    const quint32 ordinalsRva = little32(expDir, 36);

    quint64 dllNameOff = 0;
    if (dllNameRva != 0 && rvaToFileOffset(sections, fileSize, dllNameRva, &dllNameOff)) {
        const QString expDll = readAsciiAt(file, fileSize, dllNameOff, 256);
        if (!expDll.isEmpty()) {
            metadata->fields.insert(text("导出模块名"), expDll);
        }
    }
    metadata->fields.insert(text("导出序号基址"), QString::number(ordinalBase));
    metadata->fields.insert(text("导出数量"), QString::number(qMax(numFunctions, numNames)));
    metadata->fields.insert(text("按名导出数"), QString::number(numNames));

    const quint32 cappedNames = qMin(numNames, kMaxExportSymbols);
    const quint32 cappedFuncs = qMin(numFunctions, kMaxExportSymbols);

    QByteArray funcTable;
    quint64 funcsOff = 0;
    if (cappedFuncs > 0 && funcsRva != 0
        && rvaToFileOffset(sections, fileSize, funcsRva, &funcsOff)
        && funcsOff + static_cast<quint64>(cappedFuncs) * 4u <= fileSize
        && file.seek(static_cast<qint64>(funcsOff))) {
        funcTable = file.read(static_cast<qint64>(cappedFuncs) * 4);
    }

    QByteArray ordTable;
    quint64 ordOff = 0;
    if (cappedNames > 0 && ordinalsRva != 0
        && rvaToFileOffset(sections, fileSize, ordinalsRva, &ordOff)
        && ordOff + static_cast<quint64>(cappedNames) * 2u <= fileSize
        && file.seek(static_cast<qint64>(ordOff))) {
        ordTable = file.read(static_cast<qint64>(cappedNames) * 2);
    }

    QSet<quint32> namedFuncIndices;
    QStringList allEntriesForDigest;
    quint32 forwarderCount = 0;

    quint64 namesOff = 0;
    if (cappedNames > 0 && namesRva != 0
        && rvaToFileOffset(sections, fileSize, namesRva, &namesOff)
        && namesOff + static_cast<quint64>(cappedNames) * 4u <= fileSize
        && file.seek(static_cast<qint64>(namesOff))) {
        const QByteArray rvaTable = file.read(static_cast<qint64>(cappedNames) * 4);
        metadata->exports.reserve(static_cast<int>(qMax(cappedNames, cappedFuncs)));
        allEntriesForDigest.reserve(static_cast<int>(cappedNames));
        for (quint32 i = 0; i < cappedNames && static_cast<int>((i + 1) * 4) <= rvaTable.size(); ++i) {
            const quint32 nameRva = little32(rvaTable, static_cast<int>(i * 4));
            quint64 nameOff = 0;
            if (nameRva == 0 || !rvaToFileOffset(sections, fileSize, nameRva, &nameOff)) continue;
            const QString symName = readAsciiAt(file, fileSize, nameOff, 256);
            if (symName.isEmpty()) continue;

            ExportSymbol sym;
            sym.name = symName;
            QString digestLine = symName;
            if (static_cast<int>((i + 1) * 2) <= ordTable.size()) {
                const quint16 ordIdx = little16(ordTable, static_cast<int>(i * 2));
                namedFuncIndices.insert(ordIdx);
                sym.ordinal = ordinalBase + ordIdx;
                digestLine += QStringLiteral(" (#%1)").arg(sym.ordinal);
                if (static_cast<int>((static_cast<quint32>(ordIdx) + 1u) * 4u) <= funcTable.size()) {
                    const quint32 fnRva = little32(funcTable, static_cast<int>(ordIdx) * 4);
                    sym.rva = fnRva;
                    if (fnRva >= exportRva
                        && static_cast<quint64>(fnRva) < static_cast<quint64>(exportRva) + exportSize) {
                        quint64 fwdOff = 0;
                        if (rvaToFileOffset(sections, fileSize, fnRva, &fwdOff)) {
                            const QString fwd = readAsciiAt(file, fileSize, fwdOff, 256);
                            if (!fwd.isEmpty()) {
                                sym.forwarder = fwd;
                                ++forwarderCount;
                                digestLine += QStringLiteral(" -> ") + fwd;
                            }
                        }
                    }
                }
            }
            metadata->exports.append(sym);
            allEntriesForDigest.append(digestLine);
        }
    }

    // Also collect ordinal-only exports
    for (quint32 idx = 0; idx < cappedFuncs && static_cast<int>((idx + 1) * 4) <= funcTable.size(); ++idx) {
        if (namedFuncIndices.contains(idx)) continue;
        const quint32 fnRva = little32(funcTable, static_cast<int>(idx * 4));
        if (fnRva == 0) continue;
        ExportSymbol sym;
        sym.ordinal = ordinalBase + idx;
        sym.name = QStringLiteral("Ordinal #%1").arg(sym.ordinal);
        sym.rva = fnRva;
        sym.byOrdinalOnly = true;
        if (fnRva >= exportRva
            && static_cast<quint64>(fnRva) < static_cast<quint64>(exportRva) + exportSize) {
            quint64 fwdOff = 0;
            if (rvaToFileOffset(sections, fileSize, fnRva, &fwdOff)) {
                sym.forwarder = readAsciiAt(file, fileSize, fwdOff, 256);
                if (!sym.forwarder.isEmpty()) ++forwarderCount;
            }
        }
        metadata->exports.append(sym);
        allEntriesForDigest.append(sym.name);
    }

    std::sort(metadata->exports.begin(), metadata->exports.end(),
              [](const ExportSymbol& a, const ExportSymbol& b) {
        const int cmp = QString::compare(a.name, b.name, Qt::CaseInsensitive);
        return cmp != 0 ? cmp < 0 : a.ordinal < b.ordinal;
    });

    if (forwarderCount > 0) {
        metadata->fields.insert(text("转发导出数"), QString::number(forwarderCount));
    }
    if (!allEntriesForDigest.isEmpty()) {
        allEntriesForDigest.sort(Qt::CaseInsensitive);
        QCryptographicHash digest(QCryptographicHash::Sha256);
        for (const QString& e : allEntriesForDigest) {
            digest.addData(e.toUtf8());
            digest.addData(QByteArrayView("\n", 1));
        }
        metadata->fields.insert(text("导出符号摘要 SHA-256"),
                                QString::fromLatin1(digest.result().toHex().toUpper()));
    }
}

void parseImportTable(QFile& file,
                      quint64 fileSize,
                      const QVector<PeSectionRange>& sections,
                      quint32 importRva,
                      quint32 importSize,
                      bool isPe64,
                      ExecutableMetadata* metadata)
{
    if (importRva == 0 || importSize < 20) return;
    quint64 importFileOff = 0;
    if (!rvaToFileOffset(sections, fileSize, importRva, &importFileOff)) return;

    QStringList importedDlls;
    quint32 totalFuncs = 0;
    const quint64 thunkSize = isPe64 ? 8u : 4u;

    for (quint32 idx = 0; idx < kMaxImportDlls; ++idx) {
        const quint64 descOff = importFileOff + static_cast<quint64>(idx) * 20u;
        if (descOff + 20u > fileSize || !file.seek(static_cast<qint64>(descOff))) break;
        const QByteArray desc = file.read(20);
        if (desc.size() != 20) break;

        const quint32 origFirstThunk = little32(desc, 0);
        const quint32 nameRva = little32(desc, 12);
        const quint32 firstThunk = little32(desc, 16);
        if (origFirstThunk == 0 && nameRva == 0 && firstThunk == 0) break;

        quint64 nameOff = 0;
        QString dllName;
        if (nameRva != 0 && rvaToFileOffset(sections, fileSize, nameRva, &nameOff)) {
            dllName = readAsciiAt(file, fileSize, nameOff, 256);
        }
        if (dllName.isEmpty()) continue;

        ImportModule mod;
        mod.dllName = dllName;
        importedDlls.append(dllName);

        const quint32 thunkRva = origFirstThunk != 0 ? origFirstThunk : firstThunk;
        quint64 thunkOff = 0;
        if (thunkRva != 0 && rvaToFileOffset(sections, fileSize, thunkRva, &thunkOff)) {
            quint32 consecutiveInvalid = 0;
            for (quint32 f = 0; f < kMaxTotalImportFunctions && totalFuncs < kMaxTotalImportFunctions; ++f) {
                const quint64 entryOff = thunkOff + static_cast<quint64>(f) * thunkSize;
                if (entryOff + thunkSize > fileSize
                    || !file.seek(static_cast<qint64>(entryOff))) {
                    break;
                }
                const QByteArray entry = file.read(static_cast<qint64>(thunkSize));
                if (static_cast<quint64>(entry.size()) != thunkSize) break;
                const quint64 raw = isPe64 ? little64(entry, 0) : little32(entry, 0);
                if (raw == 0) break;

                const bool isOrdinal = isPe64
                    ? ((raw & 0x8000000000000000ull) != 0)
                    : ((raw & 0x80000000u) != 0);
                if (isOrdinal) {
                    mod.functions.append(QStringLiteral("Ordinal #%1").arg(raw & 0xffffu));
                    ++totalFuncs;
                    consecutiveInvalid = 0;
                } else {
                    const quint32 hintNameRva = static_cast<quint32>(raw & 0x7fffffffu);
                    quint64 hintOff = 0;
                    if (rvaToFileOffset(sections, fileSize, hintNameRva, &hintOff)
                        && hintOff + 2u < fileSize) {
                        const QString fnName = readAsciiAt(file, fileSize, hintOff + 2u, 256);
                        if (!fnName.isEmpty()) {
                            mod.functions.append(fnName);
                            ++totalFuncs;
                            consecutiveInvalid = 0;
                            continue;
                        }
                    }
                    if (++consecutiveInvalid >= 32u) break;
                }
            }
        }
        mod.functions.sort(Qt::CaseInsensitive);
        metadata->imports.append(std::move(mod));
    }

    std::sort(metadata->imports.begin(), metadata->imports.end(),
              [](const ImportModule& a, const ImportModule& b) {
        return QString::compare(a.dllName, b.dllName, Qt::CaseInsensitive) < 0;
    });

    if (!importedDlls.isEmpty()) {
        metadata->fields.insert(text("导入 DLL 数量"), QString::number(importedDlls.size()));
        metadata->fields.insert(text("导入函数总数"), QString::number(totalFuncs));
        metadata->fields.insert(text("导入 DLL 列表"), importedDlls.join(QStringLiteral(", ")));
    }
}

void diffExportTables(const ExecutableMetadata& left,
                      const ExecutableMetadata& right,
                      QVector<SymbolDifference>* out)
{
    QMap<QString, const ExportSymbol*> mapL;
    QMap<QString, const ExportSymbol*> mapR;
    QSet<QString> keys;
    for (const ExportSymbol& s : left.exports) {
        mapL.insert(s.name, &s);
        keys.insert(s.name);
    }
    for (const ExportSymbol& s : right.exports) {
        mapR.insert(s.name, &s);
        keys.insert(s.name);
    }
    QStringList sorted = keys.values();
    sorted.sort(Qt::CaseInsensitive);
    for (const QString& key : sorted) {
        const ExportSymbol* l = mapL.value(key, nullptr);
        const ExportSymbol* r = mapR.value(key, nullptr);
        const QString lv = l ? formatExportDetail(*l) : QString();
        const QString rv = r ? formatExportDetail(*r) : QString();
        const bool same = l && r && l->ordinal == r->ordinal && l->forwarder == r->forwarder;
        if (!same) {
            out->append({text("导出符号"), key, lv, rv});
        }
    }
}

void diffImportTables(const ExecutableMetadata& left,
                      const ExecutableMetadata& right,
                      QVector<SymbolDifference>* out)
{
    QMap<QString, QPair<QString, QSet<QString>>> mapL;
    QMap<QString, QPair<QString, QSet<QString>>> mapR;
    QMap<QString, QString> displayDll;
    for (const ImportModule& m : left.imports) {
        const QString k = m.dllName.toLower();
        displayDll.insert(k, m.dllName);
        auto& entry = mapL[k];
        entry.first = m.dllName;
        for (const QString& fn : m.functions) entry.second.insert(fn);
    }
    for (const ImportModule& m : right.imports) {
        const QString k = m.dllName.toLower();
        if (!displayDll.contains(k)) displayDll.insert(k, m.dllName);
        auto& entry = mapR[k];
        entry.first = m.dllName;
        for (const QString& fn : m.functions) entry.second.insert(fn);
    }
    QStringList dllKeys = displayDll.keys();
    dllKeys.sort(Qt::CaseInsensitive);
    for (const QString& dk : dllKeys) {
        const QString dll = displayDll.value(dk);
        const QSet<QString>& setL = mapL[dk].second;
        const QSet<QString>& setR = mapR[dk].second;
        QSet<QString> allFns = setL;
        allFns.unite(setR);
        QStringList fnList = allFns.values();
        fnList.sort(Qt::CaseInsensitive);
        for (const QString& fn : fnList) {
            const bool inL = setL.contains(fn);
            const bool inR = setR.contains(fn);
            if (inL != inR) {
                out->append({dll, fn,
                             inL ? text("已导入") : QString(),
                             inR ? text("已导入") : QString()});
            }
        }
    }
}

} // namespace detail
} // namespace executablecompare

using executablecompare::detail::PeSectionRange;
using executablecompare::detail::hexValue;
using executablecompare::detail::hexValue64;
using executablecompare::detail::little16;
using executablecompare::detail::little32;
using executablecompare::detail::little64;
using executablecompare::detail::text;

namespace {

QString dataDirectoryName(quint32 index)
{
    static const char* kNames[] = {
        "导出表", "导入表", "资源表", "异常表",
        "证书表", "重定位表", "调试信息", "架构",
        "全局指针", "TLS 表", "加载配置", "绑定导入",
        "IAT", "延迟导入", "CLR 运行时", "保留"
    };
    if (index < sizeof(kNames) / sizeof(kNames[0])) {
        return text(kNames[index]);
    }
    return text("目录 #%1").arg(index + 1);
}

QString machineName(quint16 machine)
{
    switch (machine) {
    case 0x014c:
        return text("x86 (0x014C)");
    case 0x8664:
        return text("x64 (0x8664)");
    case 0x01c0:
        return text("ARM (0x01C0)");
    case 0xaa64:
        return text("ARM64 (0xAA64)");
    default:
        return text("未知 (") + hexValue(machine, 4) + QLatin1Char(')');
    }
}

QString subsystemName(quint16 subsystem)
{
    switch (subsystem) {
    case 1:
        return text("Native (1)");
    case 2:
        return text("Windows GUI (2)");
    case 3:
        return text("Windows Console (3)");
    case 9:
        return text("Windows CE GUI (9)");
    case 10:
        return text("EFI Application (10)");
    default:
        return text("未知 (") + QString::number(subsystem) + QLatin1Char(')');
    }
}

bool readPeMetadata(const QString& path,
                    executablecompare::ExecutableMetadata* metadata,
                    QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = text("无法读取可执行文件：") + file.errorString();
        return false;
    }
    const qint64 fileSize = file.size();
    const QByteArray dosHeader = file.read(64);
    if (dosHeader.size() != 64 || dosHeader.at(0) != 'M' || dosHeader.at(1) != 'Z') {
        *error = text("文件不是有效的 Windows PE 可执行文件：") + path;
        return false;
    }
    const quint32 peOffset = little32(dosHeader, 60);
    if (peOffset > static_cast<quint64>(fileSize)
        || static_cast<quint64>(fileSize) - peOffset < 24
        || !file.seek(peOffset)) {
        *error = text("PE 头偏移无效：") + path;
        return false;
    }
    const QByteArray peHeader = file.read(24);
    if (peHeader.size() != 24 || peHeader.left(4) != QByteArray("PE\0\0", 4)) {
        *error = text("文件缺少有效的 PE 签名：") + path;
        return false;
    }
    const quint16 machine = little16(peHeader, 4);
    const quint16 sectionCount = little16(peHeader, 6);
    const quint32 timestamp = little32(peHeader, 8);
    const quint16 optionalSize = little16(peHeader, 20);
    const quint16 characteristics = little16(peHeader, 22);
    if (optionalSize < 70 || optionalSize > 4096) {
        *error = text("PE 可选头大小无效：") + path;
        return false;
    }
    const QByteArray optionalHeader = file.read(optionalSize);
    if (optionalHeader.size() != optionalSize) {
        *error = text("PE 可选头读取不完整：") + path;
        return false;
    }
    const quint16 magic = little16(optionalHeader, 0);
    if (magic != 0x010b && magic != 0x020b) {
        *error = text("不支持的 PE 可选头格式：") + path;
        return false;
    }
    const quint16 subsystem = little16(optionalHeader, 68);

    metadata->fields.insert(text("文件大小（字节）"), QString::number(fileSize));
    metadata->fields.insert(text("PE 架构"), machineName(machine));
    metadata->fields.insert(text("节数量"), QString::number(sectionCount));
    metadata->fields.insert(
        text("PE 链接时间（UTC）"),
        QDateTime::fromSecsSinceEpoch(timestamp, QTimeZone::UTC).toString(Qt::ISODate));
    const auto decodePeChars = [](quint16 ch) -> QString {
        QStringList flags;
        if (ch & 0x0002) flags << text("可执行");
        if (ch & 0x0020) flags << text("大地址感知");
        if (ch & 0x0100) flags << text("32位");
        if (ch & 0x0200) flags << text("已剥离调试");
        if (ch & 0x1000) flags << text("系统文件");
        if (ch & 0x2000) flags << text("DLL");
        return flags.isEmpty() ? hexValue(ch, 4) : (hexValue(ch, 4) + text(" (") + flags.join(QLatin1Char('|')) + QLatin1Char(')'));
    };
    const auto decodeDllChars = [](quint16 dc) -> QString {
        QStringList flags;
        if (dc & 0x0020) flags << text("高熵ASLR");
        if (dc & 0x0040) flags << text("动态基址");
        if (dc & 0x0080) flags << text("强制签名");
        if (dc & 0x0100) flags << text("NX兼容");
        if (dc & 0x0400) flags << text("无SEH");
        if (dc & 0x4000) flags << text("CFG保护");
        if (dc & 0x8000) flags << text("终端服务感知");
        return flags.isEmpty() ? hexValue(dc, 4) : (hexValue(dc, 4) + text(" (") + flags.join(QLatin1Char('|')) + QLatin1Char(')'));
    };
    metadata->fields.insert(text("PE 特征"), decodePeChars(characteristics));
    metadata->fields.insert(text("PE 格式"),
                            magic == 0x020b ? text("PE32+ (64位, 0x020B)")
                                            : text("PE32 (32位, 0x010B)"));
    metadata->fields.insert(text("PE 子系统"), subsystemName(subsystem));
    if (optionalSize >= 72) {
        metadata->fields.insert(text("PE DLL 特征"), decodeDllChars(little16(optionalHeader, 70)));
    }
    if (optionalSize >= 68) {
        metadata->fields.insert(text("入口点"), hexValue(little32(optionalHeader, 16), 8));
        metadata->fields.insert(text("镜像大小（字节）"),
                                QString::number(little32(optionalHeader, 56)));
        metadata->fields.insert(text("头部大小（字节）"),
                                QString::number(little32(optionalHeader, 60)));
        metadata->fields.insert(text("校验和"), hexValue(little32(optionalHeader, 64), 8));
    }
    if (optionalSize >= 40) {
        metadata->fields.insert(text("节对齐"),
                                QString::number(little32(optionalHeader, 32)));
        metadata->fields.insert(text("文件对齐"),
                                QString::number(little32(optionalHeader, 36)));
    }
    if (magic == 0x020b && optionalSize >= 32) {
        metadata->fields.insert(text("镜像基址"), hexValue64(little64(optionalHeader, 24), 16));
    } else if (magic == 0x010b && optionalSize >= 32) {
        metadata->fields.insert(text("镜像基址"), hexValue(little32(optionalHeader, 28), 8));
    }
    quint32 exportRva = 0;
    quint32 exportSize = 0;
    quint32 importRva = 0;
    quint32 importSize = 0;
    quint32 securityOffset = 0;
    quint32 securitySize = 0;
    const int dataDirectoryCountOffset = magic == 0x020b ? 108 : 92;
    if (optionalSize >= dataDirectoryCountOffset + 4) {
        const quint32 dataDirectoryCount = little32(optionalHeader, dataDirectoryCountOffset);
        const quint64 directoryBytesOffset = static_cast<quint64>(dataDirectoryCountOffset) + 4;
        const quint64 directoryBytesAvailable = optionalSize >= directoryBytesOffset
            ? (static_cast<quint64>(optionalSize) - directoryBytesOffset) : 0;
        if (dataDirectoryCount > directoryBytesAvailable / 8) {
            *error = text("PE 数据目录数量超出可选头范围：") + path;
            return false;
        }
        metadata->fields.insert(text("数据目录数量"),
                                QString::number(dataDirectoryCount));
        for (quint32 index = 0; index < dataDirectoryCount; ++index) {
            const int entryOffset = dataDirectoryCountOffset + 4 + static_cast<int>(index * 8);
            const quint32 dirRva = little32(optionalHeader, entryOffset);
            const quint32 dirSize = little32(optionalHeader, entryOffset + 4);
            if (index == 0) {
                exportRva = dirRva;
                exportSize = dirSize;
            } else if (index == 1) {
                importRva = dirRva;
                importSize = dirSize;
            } else if (index == 4) {
                securityOffset = dirRva;
                securitySize = dirSize;
            }
            if (dirRva != 0 || dirSize != 0) {
                const QString dirLabel = dataDirectoryName(index);
                metadata->fields.insert(
                    text("数据目录 [%1] RVA").arg(dirLabel),
                    hexValue(dirRva, 8));
                metadata->fields.insert(
                    text("数据目录 [%1] 大小").arg(dirLabel),
                    QString::number(dirSize));
            }
        }
    }

    QVector<PeSectionRange> sections;
    sections.reserve(sectionCount);
    QHash<QString, int> sectionNameCounts;

    const quint64 sectionTableOffset = static_cast<quint64>(peOffset) + 24u + optionalSize;
    const quint64 sectionTableBytes = static_cast<quint64>(sectionCount) * 40u;
    if (sectionTableOffset > static_cast<quint64>(fileSize)
        || sectionTableBytes > static_cast<quint64>(fileSize) - sectionTableOffset) {
        *error = text("PE 节表范围无效或文件被截断：") + path;
        return false;
    }
    for (quint16 index = 0; index < sectionCount; ++index) {
        const quint64 sectionOffset = sectionTableOffset + static_cast<quint64>(index) * 40u;
        if (!file.seek(static_cast<qint64>(sectionOffset))) {
            *error = text("无法定位 PE 节表：") + path;
            return false;
        }
        const QByteArray section = file.read(40);
        if (section.size() != 40) {
            *error = text("PE 节表读取不完整：") + path;
            return false;
        }
        QByteArray nameBytes = section.left(8);
        const int terminator = nameBytes.indexOf('\0');
        if (terminator >= 0) {
            nameBytes.truncate(terminator);
        }
        QString secName = QString::fromLatin1(nameBytes).trimmed();
        if (secName.isEmpty()) {
            secName = QStringLiteral("#%1").arg(index + 1);
        }
        const int seen = ++sectionNameCounts[secName];
        const QString uniqueSecName = seen > 1 ? QStringLiteral("%1#%2").arg(secName).arg(seen) : secName;

        PeSectionRange secRange;
        secRange.name = uniqueSecName;
        secRange.virtualSize = little32(section, 8);
        secRange.virtualAddress = little32(section, 12);
        secRange.rawSize = little32(section, 16);
        secRange.rawOffset = little32(section, 20);
        sections.append(secRange);
        const QString sectionPrefix = text("节 [%1] ").arg(uniqueSecName);
        metadata->fields.insert(sectionPrefix + text("虚拟大小"),
                                QString::number(secRange.virtualSize));
        metadata->fields.insert(sectionPrefix + text("RVA"), hexValue(secRange.virtualAddress, 8));
        metadata->fields.insert(sectionPrefix + text("原始大小"),
                                QString::number(secRange.rawSize));
        metadata->fields.insert(sectionPrefix + text("原始偏移"),
                                hexValue(secRange.rawOffset, 8));
        const quint32 secChars = little32(section, 36);
        QStringList secFlags;
        if (secChars & 0x00000020u) secFlags << text("代码");
        if (secChars & 0x00000040u) secFlags << text("已初始化数据");
        if (secChars & 0x00000080u) secFlags << text("未初始化数据");
        if (secChars & 0x02000000u) secFlags << text("可丢弃");
        if (secChars & 0x10000000u) secFlags << text("共享");
        if (secChars & 0x20000000u) secFlags << text("可执行");
        if (secChars & 0x40000000u) secFlags << text("可读");
        if (secChars & 0x80000000u) secFlags << text("可写");
        const QString secCharText = secFlags.isEmpty()
            ? hexValue(secChars, 8)
            : (hexValue(secChars, 8) + text(" (") + secFlags.join(QLatin1Char('|')) + QLatin1Char(')'));
        metadata->fields.insert(sectionPrefix + text("特征"), secCharText);
    }

    const quint64 uFileSize = static_cast<quint64>(fileSize);
    executablecompare::detail::parseExportTable(file, uFileSize, sections,
                                                exportRva, exportSize, metadata);
    executablecompare::detail::parseImportTable(file, uFileSize, sections,
                                                importRva, importSize, magic == 0x020b, metadata);

    // Security Directory (Data Directory 4 — VirtualAddress is a raw file offset)
    if (securityOffset != 0 && securitySize >= 8
        && static_cast<quint64>(securityOffset) + static_cast<quint64>(securitySize) <= uFileSize) {
        metadata->fields.insert(text("数字签名"),
                                text("已签名（Authenticode PKCS#7，%1 字节）").arg(securitySize));
        const executablecompare::AuthenticodeInfo sig =
            executablecompare::inspectAuthenticodeSignature(path);
        if (sig.parsed) {
            if (!sig.subjectName.isEmpty())
                metadata->fields.insert(text("签名者主题"), sig.subjectName);
            if (!sig.subjectFullDn.isEmpty())
                metadata->fields.insert(text("签名者完整主题"), sig.subjectFullDn);
            if (!sig.issuerName.isEmpty())
                metadata->fields.insert(text("颁发者"), sig.issuerName);
            if (!sig.serialNumberHex.isEmpty())
                metadata->fields.insert(text("证书序列号"), sig.serialNumberHex);
            if (!sig.thumbprintSha1.isEmpty())
                metadata->fields.insert(text("证书指纹 SHA-1"), sig.thumbprintSha1);
            if (!sig.notBeforeUtc.isEmpty())
                metadata->fields.insert(text("有效期起（UTC）"), sig.notBeforeUtc);
            if (!sig.notAfterUtc.isEmpty())
                metadata->fields.insert(text("有效期止（UTC）"), sig.notAfterUtc);
            if (!sig.digestAlgorithm.isEmpty())
                metadata->fields.insert(text("摘要算法"), sig.digestAlgorithm);
        } else if (!sig.diagnostic.isEmpty()) {
            metadata->fields.insert(text("证书解析"), sig.diagnostic);
        }
    } else {
        metadata->fields.insert(text("数字签名"), text("未签名"));
    }
    return true;
}

#ifdef Q_OS_WIN

struct Translation {
    WORD language;
    WORD codePage;
};

QString versionNumber(DWORD mostSignificant, DWORD leastSignificant)
{
    return text("%1.%2.%3.%4")
        .arg(HIWORD(mostSignificant))
        .arg(LOWORD(mostSignificant))
        .arg(HIWORD(leastSignificant))
        .arg(LOWORD(leastSignificant));
}

QString versionString(const QByteArray& buffer,
                      const QVector<Translation>& translations,
                      const QString& key)
{
    for (int i = 0; i < translations.size(); ++i) {
        const QString query = text("\\StringFileInfo\\%1%2\\%3")
            .arg(translations.at(i).language, 4, 16, QLatin1Char('0'))
            .arg(translations.at(i).codePage, 4, 16, QLatin1Char('0'))
            .arg(key);
        const std::wstring wideQuery = query.toStdWString();
        LPVOID value = 0;
        UINT length = 0;
        if (VerQueryValueW(const_cast<char*>(buffer.constData()),
                           wideQuery.c_str(),
                           &value,
                           &length)
            && value && length > 0) {
            QString result = QString::fromWCharArray(static_cast<const wchar_t*>(value),
                                                     static_cast<int>(length));
            while (!result.isEmpty() && result.endsWith(QChar(0))) {
                result.chop(1);
            }
            return result;
        }
    }
    return QString();
}

bool readVersionResource(const QString& path,
                         executablecompare::ExecutableMetadata* metadata,
                         QString* error)
{
    const std::wstring widePath = path.toStdWString();
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(widePath.c_str(), &ignored);
    if (size == 0) {
        metadata->fields.insert(text("版本资源"), text("无"));
        return true;
    }
    const DWORD maximumVersionBytes = 64u * 1024u * 1024u;
    if (size > maximumVersionBytes) {
        *error = text("可执行文件版本资源超过 64 MiB 安全上限：") + path;
        return false;
    }
    QByteArray buffer(static_cast<int>(size), 0);
    if (!GetFileVersionInfoW(widePath.c_str(), 0, size, buffer.data())) {
        *error = text("无法读取可执行文件版本资源：") + path;
        return false;
    }

    metadata->fields.insert(text("版本资源"), text("有"));
    LPVOID fixedValue = 0;
    UINT fixedLength = 0;
    if (VerQueryValueW(buffer.data(), L"\\", &fixedValue, &fixedLength)
        && fixedValue && fixedLength >= sizeof(VS_FIXEDFILEINFO)) {
        const VS_FIXEDFILEINFO* fixed = static_cast<const VS_FIXEDFILEINFO*>(fixedValue);
        if (fixed->dwSignature == 0xFEEF04BD) {
            metadata->fields.insert(
                text("文件版本（固定）"),
                versionNumber(fixed->dwFileVersionMS, fixed->dwFileVersionLS));
            metadata->fields.insert(
                text("产品版本（固定）"),
                versionNumber(fixed->dwProductVersionMS, fixed->dwProductVersionLS));
            metadata->fields.insert(text("版本标志"), hexValue(fixed->dwFileFlags, 8));
            metadata->fields.insert(text("目标操作系统"), hexValue(fixed->dwFileOS, 8));
            metadata->fields.insert(text("文件类型"), hexValue(fixed->dwFileType, 8));
        }
    }

    QVector<Translation> translations;
    LPVOID translationValue = 0;
    UINT translationLength = 0;
    if (VerQueryValueW(buffer.data(), L"\\VarFileInfo\\Translation",
                       &translationValue, &translationLength)
        && translationValue && translationLength >= sizeof(Translation)) {
        const Translation* values = static_cast<const Translation*>(translationValue);
        const int count = static_cast<int>(translationLength / sizeof(Translation));
        for (int i = 0; i < count; ++i) {
            translations.append(values[i]);
        }
    }
    if (translations.isEmpty()) {
        Translation fallback;
        fallback.language = 0x0409;
        fallback.codePage = 0x04b0;
        translations.append(fallback);
    }
    QStringList translationNames;
    for (int i = 0; i < translations.size(); ++i) {
        translationNames.append(text("%1-%2")
                                    .arg(translations.at(i).language, 4, 16, QLatin1Char('0'))
                                    .arg(translations.at(i).codePage, 4, 16, QLatin1Char('0'))
                                    .toUpper());
    }
    metadata->fields.insert(text("版本资源语言-代码页"), translationNames.join(text(", ")));

    const QMap<QString, QString> stringFields = {
        {QStringLiteral("Comments"), text("备注")},
        {QStringLiteral("CompanyName"), text("公司名称")},
        {QStringLiteral("FileDescription"), text("文件说明")},
        {QStringLiteral("FileVersion"), text("文件版本（文本）")},
        {QStringLiteral("InternalName"), text("内部名称")},
        {QStringLiteral("LegalCopyright"), text("版权")},
        {QStringLiteral("OriginalFilename"), text("原始文件名")},
        {QStringLiteral("PrivateBuild"), text("私有构建")},
        {QStringLiteral("ProductName"), text("产品名称")},
        {QStringLiteral("ProductVersion"), text("产品版本（文本）")},
        {QStringLiteral("SpecialBuild"), text("特殊构建")}
    };
    for (QMap<QString, QString>::const_iterator it = stringFields.constBegin();
         it != stringFields.constEnd(); ++it) {
        const QString value = versionString(buffer, translations, it.key());
        if (!value.isEmpty()) {
            metadata->fields.insert(it.value(), value);
        }
    }
    return true;
}

#endif

bool readExecutableMetadata(const QString& path,
                            executablecompare::ExecutableMetadata* metadata,
                            QString* error)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        *error = text("可执行文件不存在：") + path;
        return false;
    }
    metadata->path = info.absoluteFilePath();
    if (!readPeMetadata(path, metadata, error)) {
        return false;
    }
#ifdef Q_OS_WIN
    return readVersionResource(path, metadata, error);
#else
    *error = text("可执行文件版本资源比较当前仅支持 Windows。\n");
    return false;
#endif
}

} // namespace

namespace executablecompare {

ExecutableProgress::ExecutableProgress()
    : filesProcessed(0), filesTotal(2)
{
}

ExecutableCompareResult::ExecutableCompareResult()
    : ok(false), canceled(false), equal(false)
{
}

ExecutableCompareResult compareExecutables(const QString& leftPath,
                                            const QString& rightPath,
                                            CancelCallback shouldCancel,
                                            ProgressCallback onProgress)
{
    ExecutableCompareResult result;
    ExecutableProgress progress;
    if (onProgress) {
        onProgress(progress);
    }
    if (shouldCancel && shouldCancel()) {
        result.canceled = true;
        return result;
    }
    if (!readExecutableMetadata(leftPath, &result.left, &result.error)) {
        return result;
    }
    progress.filesProcessed = 1;
    if (onProgress) {
        onProgress(progress);
    }
    if (shouldCancel && shouldCancel()) {
        result.canceled = true;
        return result;
    }
    if (!readExecutableMetadata(rightPath, &result.right, &result.error)) {
        return result;
    }
    progress.filesProcessed = 2;
    if (onProgress) {
        onProgress(progress);
    }

    QSet<QString> fields;
    for (QMap<QString, QString>::const_iterator it = result.left.fields.constBegin();
         it != result.left.fields.constEnd(); ++it) {
        fields.insert(it.key());
    }
    for (QMap<QString, QString>::const_iterator it = result.right.fields.constBegin();
         it != result.right.fields.constEnd(); ++it) {
        fields.insert(it.key());
    }
    QStringList orderedFields = fields.values();
    orderedFields.sort(Qt::CaseInsensitive);
    for (int i = 0; i < orderedFields.size(); ++i) {
        const QString field = orderedFields.at(i);
        const bool hasLeft = result.left.fields.contains(field);
        const bool hasRight = result.right.fields.contains(field);
        const QString leftValue = result.left.fields.value(field);
        const QString rightValue = result.right.fields.value(field);
        if (hasLeft != hasRight || leftValue != rightValue) {
            ExecutableDifference difference;
            difference.field = field;
            difference.leftValue = leftValue;
            difference.rightValue = rightValue;
            result.differences.append(difference);
        }
    }
    detail::diffExportTables(result.left, result.right, &result.exportDifferences);
    detail::diffImportTables(result.left, result.right, &result.importDifferences);
    result.equal = result.differences.isEmpty()
        && result.exportDifferences.isEmpty()
        && result.importDifferences.isEmpty();
    result.ok = true;
    return result;
}

bool readPeFileVersionFast(const QString& path, QString* versionOut)
{
    if (versionOut) versionOut->clear();
    if (path.isEmpty() || !versionOut) return false;
    QFile probe(path);
    char mz[2] = {};
    if (!probe.open(QIODevice::ReadOnly) || probe.size() < 64
        || probe.read(mz, 2) != 2 || mz[0] != 'M' || mz[1] != 'Z') {
        return false;
    }
    probe.close();
#ifdef Q_OS_WIN
    QString np = path; np.replace(QLatin1Char('/'), QLatin1Char('\\'));
    if (np.size() >= 240 && !np.startsWith(QLatin1String("\\\\?\\")))
        np = np.startsWith(QLatin1String("\\\\")) ? (QStringLiteral("\\\\?\\UNC\\") + np.mid(2)) : (QStringLiteral("\\\\?\\") + np);
    const std::wstring widePath = np.toStdWString();
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeExW(FILE_VER_GET_NEUTRAL, widePath.c_str(), &ignored);
    if (size == 0 || size > 64u * 1024u * 1024u) return false;
    QByteArray buffer(static_cast<int>(size), 0);
    if (!GetFileVersionInfoExW(FILE_VER_GET_NEUTRAL, widePath.c_str(), 0, size, buffer.data())) return false;
    bool hasFixedZero = false;
    LPVOID fixedValue = nullptr;
    UINT fixedLength = 0;
    if (VerQueryValueW(buffer.data(), L"\\", &fixedValue, &fixedLength)
        && fixedValue && fixedLength >= sizeof(VS_FIXEDFILEINFO)) {
        const auto* fixed = static_cast<const VS_FIXEDFILEINFO*>(fixedValue);
        if (fixed->dwSignature == 0xFEEF04BDu) {
            if (fixed->dwFileVersionMS != 0 || fixed->dwFileVersionLS != 0) {
                *versionOut = versionNumber(fixed->dwFileVersionMS, fixed->dwFileVersionLS);
                return true;
            }
            hasFixedZero = true;
        }
    }
    QVector<Translation> translations;
    LPVOID transValue = nullptr;
    UINT transLength = 0;
    if (VerQueryValueW(buffer.data(), L"\\VarFileInfo\\Translation", &transValue, &transLength)
        && transValue && transLength >= sizeof(Translation)) {
        const auto* values = static_cast<const Translation*>(transValue);
        const int count = static_cast<int>(transLength / sizeof(Translation));
        for (int i = 0; i < count; ++i) translations.append(values[i]);
    }
    if (translations.isEmpty()) translations.append(Translation{0x0409, 0x04b0});
    const QString strVer = versionString(buffer, translations, QStringLiteral("FileVersion")).trimmed();
    if (!strVer.isEmpty()) {
        *versionOut = strVer;
        return true;
    }
    if (hasFixedZero) {
        *versionOut = QStringLiteral("0.0.0.0");
        return true;
    }
#endif
    return false;
}

} // namespace executablecompare
