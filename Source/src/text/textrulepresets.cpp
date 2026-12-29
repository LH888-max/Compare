#include "textrulepresets.h"
#include "i18n.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace {


QVector<textcompare::InlineDifferenceRange> mergeRanges(
    QVector<textcompare::InlineDifferenceRange> ranges)
{
    if (ranges.size() <= 1) {
        return ranges;
    }
    std::sort(ranges.begin(), ranges.end(),
              [](const textcompare::InlineDifferenceRange& a,
                 const textcompare::InlineDifferenceRange& b) {
                  if (a.start != b.start) return a.start < b.start;
                  return a.length < b.length;
              });
    QVector<textcompare::InlineDifferenceRange> merged;
    merged.reserve(ranges.size());
    for (const auto& r : ranges) {
        if (r.length <= 0) continue;
        if (merged.isEmpty()) {
            merged.append(r);
            continue;
        }
        auto& back = merged.last();
        const int backEnd = back.start + back.length;
        const int rEnd = r.start + r.length;
        if (r.start <= backEnd) {
            back.length = qMax(backEnd, rEnd) - back.start;
        } else {
            merged.append(r);
        }
    }
    return merged;
}

QVector<textcompare::InlineDifferenceRange> subtractRanges(
    const QVector<textcompare::InlineDifferenceRange>& source,
    const QVector<textcompare::InlineDifferenceRange>& mask)
{
    if (source.isEmpty() || mask.isEmpty()) {
        return source;
    }
    QVector<textcompare::InlineDifferenceRange> out;
    out.reserve(source.size());
    for (const auto& s : source) {
        if (s.length <= 0) continue;
        int curStart = s.start;
        const int curEnd = s.start + s.length;
        for (const auto& m : mask) {
            const int mStart = m.start;
            const int mEnd = m.start + m.length;
            if (mEnd <= curStart) continue;
            if (mStart >= curEnd) break;
            if (mStart > curStart) {
                textcompare::InlineDifferenceRange leftPart;
                leftPart.start = curStart;
                leftPart.length = mStart - curStart;
                out.append(leftPart);
            }
            curStart = qMax(curStart, mEnd);
            if (curStart >= curEnd) break;
        }
        if (curStart < curEnd) {
            textcompare::InlineDifferenceRange tailPart;
            tailPart.start = curStart;
            tailPart.length = curEnd - curStart;
            out.append(tailPart);
        }
    }
    return out;
}

} // namespace

namespace textcompare {

QVector<UnimportantRulePreset> builtinUnimportantPresets()
{
    return {
        {
            QStringLiteral("iso_datetime"),
            i18n::tr("时间与日志"),
            i18n::tr("ISO 日期时间"),
            i18n::tr("忽略如 2026-12-13T14:30:05.123+08:00 或 2026-12-13 14:30:05 的时间戳差异"),
            QStringLiteral("\\b\\d{4}-\\d{2}-\\d{2}[T ]\\d{2}:\\d{2}:\\d{2}(?:\\.\\d+)?(?:Z|[+-]\\d{2}:?\\d{2})?\\b"),
            i18n::tr("[2026-12-13 14:30:05.120] INFO 启动完成")
        },
        {
            QStringLiteral("log_timestamp"),
            i18n::tr("时间与日志"),
            i18n::tr("时分秒时间戳"),
            i18n::tr("忽略 14:30:05、14:30:05.456 等短时间戳"),
            QStringLiteral("\\b\\d{2}:\\d{2}:\\d{2}(?:[.,]\\d{3,6})?\\b"),
            i18n::tr("14:30:05.456 任务耗时 12ms")
        },
        {
            QStringLiteral("line_number_prefix"),
            i18n::tr("时间与日志"),
            i18n::tr("行首行号前缀"),
            i18n::tr("忽略日志或导出文本每行开头的行号（如 0012: 或 42| ）"),
            QStringLiteral("^\\s*\\d+[:|]\\s*"),
            QStringLiteral("  0128: status = OK")
        },
        {
            QStringLiteral("uuid_guid"),
            i18n::tr("标识与地址"),
            i18n::tr("UUID / GUID"),
            i18n::tr("忽略标准 36 位 UUID/GUID 字符串差异"),
            QStringLiteral("\\b[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}\\b"),
            QStringLiteral("requestId=550e8400-e29b-41d4-a716-446655440000")
        },
        {
            QStringLiteral("ipv4_addr"),
            i18n::tr("标识与地址"),
            i18n::tr("IPv4 地址与端口"),
            i18n::tr("忽略 IPv4 地址及可选端口号（如 192.168.1.10:8080）"),
            QStringLiteral("\\b(?:\\d{1,3}\\.){3}\\d{1,3}(?::\\d{1,5})?\\b"),
            QStringLiteral("connected to 10.0.2.15:5432")
        },
        {
            QStringLiteral("hex_addr"),
            i18n::tr("标识与地址"),
            i18n::tr("十六进制指针/内存地址"),
            i18n::tr("忽略 0x00007FF6A1B2C3D4 等十六进制地址或句柄"),
            QStringLiteral("\\b0[xX][0-9a-fA-F]{4,16}\\b"),
            QStringLiteral("ptr=0x00007FF6A1B2C3D4 size=256")
        },
        {
            QStringLiteral("semver"),
            i18n::tr("版本与构建"),
            i18n::tr("语义化版本号"),
            i18n::tr("忽略 v6.2.0、1.2.3-rc.1 等版本号差异"),
            QStringLiteral("\\bv?\\d+\\.\\d+\\.\\d+(?:-[0-9A-Za-z.-]+)?(?:\\+[0-9A-Za-z.-]+)?\\b"),
            QStringLiteral("version = v6.3.0-beta.1")
        },
        {
            QStringLiteral("build_number"),
            i18n::tr("版本与构建"),
            i18n::tr("构建号 / 流水号"),
            i18n::tr("忽略 build=1042、rev:88、#20261213 等构建标识"),
            QStringLiteral("\\b(?:build|rev|r|#)\\s*[:=]?\\s*\\d+\\b"),
            QStringLiteral("artifact build=20261213 passed")
        },
        {
            QStringLiteral("email"),
            i18n::tr("环境与路径"),
            i18n::tr("电子邮箱地址"),
            i18n::tr("忽略注释或配置中的邮箱地址差异"),
            QStringLiteral("\\b[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\\.[A-Za-z]{2,}\\b"),
            QStringLiteral("maintainer = dev@example.com")
        },
        {
            QStringLiteral("win_path"),
            i18n::tr("环境与路径"),
            i18n::tr("Windows 盘符路径"),
            i18n::tr("忽略不同机器上的盘符绝对路径（如 C:\\Users\\...）"),
            QStringLiteral("[A-Za-z]:\\\\(?:[^\\\\/:*?\"<>|\\s]+\\\\)*[^\\\\/:*?\"<>|\\s]*"),
            QStringLiteral("root=D:\\DemoApp\\build")
        }
    };
}

QStringList splitIgnorePatternString(const QString& raw)
{
    QStringList out;
    const QStringList parts = raw.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) {
            out.append(trimmed);
        }
    }
    return out;
}

QString mergeIgnorePatterns(const QStringList& existing,
                            const QStringList& additions)
{
    QStringList merged;
    QSet<QString> seen;
    const auto addList = [&](const QStringList& items) {
        for (const QString& raw : items) {
            const QString trimmed = raw.trimmed();
            if (!trimmed.isEmpty() && !seen.contains(trimmed)) {
                seen.insert(trimmed);
                merged.append(trimmed);
            }
        }
    };
    addList(existing);
    addList(additions);
    return merged.join(QStringLiteral("; "));
}

QVector<InlineDifferenceRange> findUnimportantSpans(const QString& input,
                                                    const QStringList& ignorePatterns,
                                                    QString* error)
{
    QVector<InlineDifferenceRange> spans;
    if (input.isEmpty() || ignorePatterns.isEmpty()) {
        return spans;
    }
    for (const QString& raw : ignorePatterns) {
        const QString pat = raw.trimmed();
        if (pat.isEmpty()) continue;
        QRegularExpression rx(pat);
        if (!rx.isValid()) {
            if (error) {
                *error = i18n::tr("不重要文本正则表达式无效（%1）：%2")
                             .arg(pat, rx.errorString());
            }
            continue;
        }
        QRegularExpressionMatchIterator it = rx.globalMatch(input);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            if (m.capturedLength() > 0) {
                InlineDifferenceRange range;
                range.start = static_cast<int>(m.capturedStart());
                range.length = static_cast<int>(m.capturedLength());
                spans.append(range);
            }
        }
    }
    return mergeRanges(spans);
}

InlineDifference filterInlineByUnimportantRules(const QString& textA,
                                                const QString& textB,
                                                const InlineDifference& raw,
                                                const QStringList& ignorePatterns)
{
    if (ignorePatterns.isEmpty()) {
        return raw;
    }
    InlineDifference filtered = raw;
    const QVector<InlineDifferenceRange> maskA = findUnimportantSpans(textA, ignorePatterns);
    const QVector<InlineDifferenceRange> maskB = findUnimportantSpans(textB, ignorePatterns);
    filtered.rangesA = subtractRanges(raw.rangesA, maskA);
    filtered.rangesB = subtractRanges(raw.rangesB, maskB);
    return filtered;
}

} // namespace textcompare
