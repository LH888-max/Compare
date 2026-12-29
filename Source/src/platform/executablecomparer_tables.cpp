#include "executablecomparer_internal.h"
#include "i18n.h"

#include <QCryptographicHash>
#include <QMap>
#include <QPair>
#include <QSet>

#include <algorithm>

namespace executablecompare {
namespace detail {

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

void insertField(ExecutableMetadata* metadata,
                 FieldGroup group,
                 const QString& key,
                 const QString& value)
{
    if (!metadata) return;
    metadata->fields.insert(key, value);
    metadata->fieldGroups.insert(key, group);
}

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
            insertField(metadata, FieldGroup::ExportsMeta, i18n::tr("导出模块名"), expDll);
        }
    }
    insertField(metadata, FieldGroup::ExportsMeta, i18n::tr("导出序号基址"), QString::number(ordinalBase));
    insertField(metadata, FieldGroup::ExportsMeta, i18n::tr("导出数量"), QString::number(qMax(numFunctions, numNames)));
    insertField(metadata, FieldGroup::ExportsMeta, i18n::tr("按名导出数"), QString::number(numNames));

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
        insertField(metadata, FieldGroup::ExportsMeta, i18n::tr("转发导出数"), QString::number(forwarderCount));
    }
    if (!allEntriesForDigest.isEmpty()) {
        allEntriesForDigest.sort(Qt::CaseInsensitive);
        QCryptographicHash digest(QCryptographicHash::Sha256);
        for (const QString& e : allEntriesForDigest) {
            digest.addData(e.toUtf8());
            digest.addData(QByteArrayView("\n", 1));
        }
        insertField(metadata, FieldGroup::ExportsMeta, i18n::tr("导出符号摘要 SHA-256"),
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
        insertField(metadata, FieldGroup::ImportsMeta, i18n::tr("导入 DLL 数量"), QString::number(importedDlls.size()));
        insertField(metadata, FieldGroup::ImportsMeta, i18n::tr("导入函数总数"), QString::number(totalFuncs));
        insertField(metadata, FieldGroup::ImportsMeta, i18n::tr("导入 DLL 列表"), importedDlls.join(QStringLiteral(", ")));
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
            out->append({i18n::tr("导出符号"), key, lv, rv});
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
                             inL ? i18n::tr("已导入") : QString(),
                             inR ? i18n::tr("已导入") : QString()});
            }
        }
    }
}

} // namespace detail
} // namespace executablecompare
