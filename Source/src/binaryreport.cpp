#include "binaryreport.h"

#include "appversion.h"
#include "atomicdocumentwriter.h"

#include <QFileInfo>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringConverter>
#include <QTextStream>

#include <limits>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString number(quint64 value)
{
    return QString::number(value);
}

QString hexOffset(quint64 value)
{
    return text("0x") + QString::number(value, 16).toUpper().rightJustified(16, QLatin1Char('0'));
}

QString yesNo(bool value)
{
    return value ? text("是") : text("否");
}

QString csvField(const QString& value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('"'), text("\"\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QString differenceKind(const bincompare::DifferenceRange& difference)
{
    if (difference.lengthA == 0 && difference.lengthB > 0) {
        return text("仅右侧/插入");
    }
    if (difference.lengthB == 0 && difference.lengthA > 0) {
        return text("仅左侧/删除");
    }
    if (difference.lengthA == difference.lengthB) {
        return text("替换");
    }
    return text("长度变化");
}

QString differenceKindKey(const bincompare::DifferenceRange& difference)
{
    if (difference.lengthA == 0 && difference.lengthB > 0) return QStringLiteral("insertion");
    if (difference.lengthB == 0 && difference.lengthA > 0) return QStringLiteral("deletion");
    if (difference.lengthA == difference.lengthB) return QStringLiteral("replacement");
    return QStringLiteral("length-change");
}

QString sampleHex(const std::vector<unsigned char>& sample)
{
    QStringList values;
    values.reserve(static_cast<int>(sample.size()));
    for (std::size_t i = 0; i < sample.size(); ++i) {
        values.append(QString::number(sample.at(i), 16).toUpper().rightJustified(2, QLatin1Char('0')));
    }
    return values.join(QLatin1Char(' '));
}

quint64 saturatedAdd(quint64 left, quint64 right)
{
    return right > (std::numeric_limits<quint64>::max)() - left
        ? (std::numeric_limits<quint64>::max)()
        : left + right;
}

struct Summary {
    quint64 replacements = 0;
    quint64 insertions = 0;
    quint64 deletions = 0;
    quint64 lengthChanges = 0;
    quint64 bytesA = 0;
    quint64 bytesB = 0;
};

Summary summarize(const QVector<bincompare::DifferenceRange>& differences)
{
    Summary summary;
    for (int i = 0; i < differences.size(); ++i) {
        const bincompare::DifferenceRange& difference = differences.at(i);
        summary.bytesA = saturatedAdd(summary.bytesA, difference.lengthA);
        summary.bytesB = saturatedAdd(summary.bytesB, difference.lengthB);
        if (difference.lengthA == 0 && difference.lengthB > 0) {
            ++summary.insertions;
        } else if (difference.lengthB == 0 && difference.lengthA > 0) {
            ++summary.deletions;
        } else if (difference.lengthA == difference.lengthB) {
            ++summary.replacements;
        } else {
            ++summary.lengthChanges;
        }
    }
    return summary;
}

bool isComplete(const binaryreport::Data& data)
{
    return data.status == binaryreport::CompletedEqual
        || data.status == binaryreport::CompletedDifferent;
}

QString isoTime(const QDateTime& value)
{
    return value.toString(Qt::ISODateWithMs);
}

bool saveBytes(const QString& path, const QByteArray& bytes, const QString& kind, QString* error)
{
    QString writeErr;
    if (!atomicwriter::writeBytes(path, bytes, &writeErr)) {
        if (error) {
            *error = text("无法保存") + kind + text("报告：") + writeErr;
        }
        return false;
    }
    return true;
}

QJsonObject differenceJson(const bincompare::DifferenceRange& difference, int index)
{
    QJsonObject item;
    item.insert(QStringLiteral("index"), index + 1);
    item.insert(QStringLiteral("kind"), differenceKind(difference));
    item.insert(QStringLiteral("offsetA"), number(difference.offsetA));
    item.insert(QStringLiteral("offsetAHex"), hexOffset(difference.offsetA));
    item.insert(QStringLiteral("offsetB"), number(difference.offsetB));
    item.insert(QStringLiteral("offsetBHex"), hexOffset(difference.offsetB));
    item.insert(QStringLiteral("lengthA"), number(difference.lengthA));
    item.insert(QStringLiteral("lengthB"), number(difference.lengthB));
    item.insert(QStringLiteral("sampleAHex"), sampleHex(difference.sampleA));
    item.insert(QStringLiteral("sampleBHex"), sampleHex(difference.sampleB));
    return item;
}

} // namespace

namespace binaryreport {

Data::Data()
    : status(Running),
      sizeA(0),
      sizeB(0),
      totalBytes(0),
      bytesCompared(0),
      elapsedMs(0),
      sizeDifferent(false),
      maxDifferencesReached(false)
{
}

QString statusName(Status status)
{
    switch (status) {
    case CompletedEqual: return text("完全相同");
    case CompletedDifferent: return text("存在差异");
    case StoppedAtLimit: return text("达到差异上限后停止");
    case Canceled: return text("已取消");
    case Failed: return text("失败");
    case Running: return text("比较未完成");
    }
    return text("未知");
}

QString completenessWarning(const Data& data)
{
    if (data.status == StoppedAtLimit) {
        return text("比较在达到差异上限后提前停止；明细只是已找到的前 N 条，不能视为全部差异。");
    }
    if (data.status == Canceled) {
        return text("比较已由用户取消；明细只包含取消前保留的差异。");
    }
    if (data.status == Failed) {
        return text("比较失败；明细可能不完整。错误：") + data.error;
    }
    if (data.status == Running) {
        return text("比较尚未完成；当前报告只是中间结果。");
    }
    if (data.maxDifferencesReached) {
        return text("完整扫描已经结束，但差异明细受保留上限限制；实际差异段不少于已导出数量。");
    }
    return QString();
}

bool saveJson(const QString& path, const Data& data, QString* error)
{
    const Summary summary = summarize(data.differences);
    QJsonObject root;
    root.insert(QStringLiteral("schema"), QStringLiteral("compare.binary-report"));
    root.insert(QStringLiteral("formatVersion"), 1);
    root.insert(QStringLiteral("reportId"), data.reportId);
    root.insert(QStringLiteral("generatedAt"), isoTime(data.generatedAt));
    root.insert(QStringLiteral("softwareName"), QStringLiteral("Compare"));
    root.insert(QStringLiteral("softwareVersion"), QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    root.insert(QStringLiteral("build"), QString::fromLatin1(BINARY_FILE_COMPARER_BUILD));
    root.insert(QStringLiteral("status"), statusName(data.status));
    root.insert(QStringLiteral("complete"), isComplete(data));
    root.insert(QStringLiteral("warning"), completenessWarning(data));

    QJsonObject inputs;
    inputs.insert(QStringLiteral("leftPath"), data.leftPath);
    inputs.insert(QStringLiteral("rightPath"), data.rightPath);
    inputs.insert(QStringLiteral("sizeA"), number(data.sizeA));
    inputs.insert(QStringLiteral("sizeB"), number(data.sizeB));
    inputs.insert(QStringLiteral("modifiedA"), isoTime(data.modifiedA));
    inputs.insert(QStringLiteral("modifiedB"), isoTime(data.modifiedB));
    root.insert(QStringLiteral("inputs"), inputs);

    QJsonObject options;
    options.insert(QStringLiteral("startOffsetA"), number(data.options.startOffsetA));
    options.insert(QStringLiteral("startOffsetB"), number(data.options.startOffsetB));
    options.insert(QStringLiteral("compareLength"), number(data.options.compareLength));
    options.insert(QStringLiteral("bufferBytes"), number(data.options.bufferSize));
    options.insert(QStringLiteral("maxDifferences"), number(data.options.maxDifferences));
    options.insert(QStringLiteral("stopAfterMaxDifferences"), data.options.stopAfterMaxDifferences);
    options.insert(QStringLiteral("alignmentWindow"), number(data.options.alignmentWindow));
    options.insert(QStringLiteral("alignmentAnchorBytes"), number(data.options.alignmentAnchorBytes));
    root.insert(QStringLiteral("options"), options);

    QJsonObject execution;
    execution.insert(QStringLiteral("totalBytes"), number(data.totalBytes));
    execution.insert(QStringLiteral("bytesCompared"), number(data.bytesCompared));
    execution.insert(QStringLiteral("elapsedMs"), number(data.elapsedMs));
    execution.insert(QStringLiteral("sizeDifferent"), data.sizeDifferent);
    execution.insert(QStringLiteral("maxDifferencesReached"), data.maxDifferencesReached);
    root.insert(QStringLiteral("execution"), execution);

    QJsonObject summaryObject;
    summaryObject.insert(QStringLiteral("exportedRanges"), data.differences.size());
    summaryObject.insert(QStringLiteral("replacementRanges"), number(summary.replacements));
    summaryObject.insert(QStringLiteral("insertionRanges"), number(summary.insertions));
    summaryObject.insert(QStringLiteral("deletionRanges"), number(summary.deletions));
    summaryObject.insert(QStringLiteral("lengthChangeRanges"), number(summary.lengthChanges));
    summaryObject.insert(QStringLiteral("differenceBytesA"), number(summary.bytesA));
    summaryObject.insert(QStringLiteral("differenceBytesB"), number(summary.bytesB));
    root.insert(QStringLiteral("summary"), summaryObject);

    QJsonArray differences;
    for (int i = 0; i < data.differences.size(); ++i) {
        differences.append(differenceJson(data.differences.at(i), i));
    }
    root.insert(QStringLiteral("differences"), differences);
    return saveBytes(path, QJsonDocument(root).toJson(QJsonDocument::Indented), text(" JSON "), error);
}

QString buildHtml(const Data& data)
{
    const Summary summary = summarize(data.differences);
    const QString warning = completenessWarning(data);
    QString rows;
    for (int i = 0; i < data.differences.size(); ++i) {
        const bincompare::DifferenceRange& difference = data.differences.at(i);
        rows += text("<tr id='diff-%1' data-kind='%2'><td><a href='#diff-%1'>%1</a></td><td>%3</td><td><code>%4</code><small>%5</small></td><td><code>%6</code><small>%7</small></td><td>%8</td><td>%9</td><td><code>%10</code></td><td><code>%11</code></td></tr>")
                    .arg(i + 1)
                    .arg(differenceKindKey(difference))
                    .arg(differenceKind(difference).toHtmlEscaped())
                    .arg(hexOffset(difference.offsetA))
                    .arg(number(difference.offsetA))
                    .arg(hexOffset(difference.offsetB))
                    .arg(number(difference.offsetB))
                    .arg(number(difference.lengthA))
                    .arg(number(difference.lengthB))
                    .arg(sampleHex(difference.sampleA).toHtmlEscaped())
                    .arg(sampleHex(difference.sampleB).toHtmlEscaped());
    }
    if (rows.isEmpty()) {
        rows = text("<tr><td colspan='8' class='empty'>没有保留的差异明细</td></tr>");
    }

    const QString statusClass = data.status == CompletedEqual
        ? QStringLiteral("equal")
        : data.status == CompletedDifferent
            ? QStringLiteral("different")
            : QStringLiteral("incomplete");
    QString html = text("<!doctype html><html lang='zh-CN'><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Compare 差异报告</title><style>")
        + text(":root{--bg:#F5F5F7;--surface:#FFFFFF;--alt:#F5F5F7;--border:rgba(0,0,0,0.08);--border-strong:rgba(0,0,0,0.16);--text:#1D1D1F;--sub:#6E6E73;--accent:#007AFF;--accent-fill:#0066D6;--eq-bg:#EAF9EE;--eq-fg:#156B2F;--diff-bg:#FFF0EF;--diff-fg:#A80010;--warn-bg:#FFF5E6;--warn-fg:#9A5200;--warn-mark:#FF9500;--shadow:0 4px 16px rgba(0,0,0,0.06);}"
               "@media(prefers-color-scheme:dark){:root{--bg:#1C1C1E;--surface:#2C2C2E;--alt:#3A3A3C;--border:rgba(255,255,255,0.10);--border-strong:rgba(255,255,255,0.18);--text:#F5F5F7;--sub:#AEAEB2;--accent:#0A84FF;--accent-fill:#0A84FF;--eq-bg:#1D3523;--eq-fg:#4BD96E;--diff-bg:#3D201E;--diff-fg:#FF6961;--warn-bg:#3A2B18;--warn-fg:#FFB340;--warn-mark:#FF9F0A;--shadow:0 4px 18px rgba(0,0,0,0.35);}}"
               "@media print{:root{--bg:#FFFFFF;--surface:#FFFFFF;--alt:#F5F5F7;--border:rgba(0,0,0,0.16);--border-strong:rgba(0,0,0,0.24);--text:#1D1D1F;--sub:#6E6E73;--accent:#007AFF;--accent-fill:#0066D6;--eq-bg:#EAF9EE;--eq-fg:#156B2F;--diff-bg:#FFF0EF;--diff-fg:#A80010;--warn-bg:#FFF5E6;--warn-fg:#9A5200;--warn-mark:#FF9500;--shadow:none;}.hero,.card,.section{box-shadow:none;}.filters{display:none!important;}main{padding:0;}}"
               "body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI','Microsoft YaHei UI',sans-serif;margin:0;background:var(--bg);color:var(--text)}main{max-width:1400px;margin:auto;padding:24px}.hero{background:var(--surface);border:1px solid var(--border);border-radius:12px;padding:20px 24px;box-shadow:var(--shadow)}.badge{display:inline-block;padding:6px 12px;border-radius:999px;font-weight:600}.equal{background:var(--eq-bg);color:var(--eq-fg)}.different{background:var(--diff-bg);color:var(--diff-fg)}.incomplete{background:var(--warn-bg);color:var(--warn-fg)}.cards{display:grid;grid-template-columns:repeat(auto-fit,minmax(170px,1fr));gap:12px;margin:16px 0}.card{background:var(--surface);border:1px solid var(--border);border-radius:10px;padding:12px 14px}.card b{display:block;font-size:20px;margin-top:4px;font-variant-numeric:tabular-nums}.notice{padding:12px 14px;border-left:4px solid var(--warn-mark);background:var(--warn-bg);color:var(--warn-fg);border-radius:8px;margin:16px 0}.section{background:var(--surface);border:1px solid var(--border);border-radius:12px;padding:20px;margin-top:16px;overflow:auto}.filters{display:flex;flex-wrap:wrap;gap:8px;margin:8px 0 12px}.filters button{border:1px solid var(--border-strong);border-radius:6px;background:var(--alt);color:var(--text);padding:6px 12px;cursor:pointer}.filters button.active{background:var(--accent-fill);color:#FFFFFF;border-color:var(--accent-fill);font-weight:600}@media(prefers-color-scheme:dark){.filters button.active{color:#1C1C1E;font-weight:600}}table{border-collapse:collapse;width:100%;font-size:13px}th,td{padding:8px 10px;border-bottom:1px solid var(--border);text-align:left;vertical-align:top}th{position:sticky;top:0;background:var(--alt);font-weight:600}code{white-space:nowrap}small{display:block;color:var(--sub);margin-top:2px}.meta{display:grid;grid-template-columns:minmax(140px,220px) 1fr;gap:8px 14px;word-break:break-all}.empty{text-align:center;color:var(--sub)}footer{color:var(--sub);margin:20px 4px}</style></head><body><main>")
        + text("<section class='hero'><div class='badge %1'>%2</div><h1>Compare 差异报告</h1><p>报告编号：%3<br>生成时间：%4</p></section>")
              .arg(statusClass, statusName(data.status).toHtmlEscaped(), data.reportId.toHtmlEscaped(), isoTime(data.generatedAt).toHtmlEscaped())
        + text("<div class='cards'><div class='card'>已导出差异段<b>%1</b></div><div class='card'>替换<b>%2</b></div><div class='card'>插入/仅右<b>%3</b></div><div class='card'>删除/仅左<b>%4</b></div><div class='card'>A 差异字节<b>%5</b></div><div class='card'>B 差异字节<b>%6</b></div><div class='card'>已比较<b>%7 / %8</b></div></div>")
              .arg(data.differences.size()).arg(summary.replacements).arg(summary.insertions).arg(summary.deletions).arg(summary.bytesA).arg(summary.bytesB).arg(data.bytesCompared).arg(data.totalBytes);
    if (!warning.isEmpty()) {
        html += text("<div class='notice'><b>完整性提示</b><br>%1</div>").arg(warning.toHtmlEscaped());
    }
    const QString retainedRange = data.options.maxDifferences == 0
        ? text("全部差异")
        : text("前 %1 处").arg(number(data.options.maxDifferences));
    html += text("<section class='section'><h2>输入与参数</h2><div class='meta'><b>左侧文件 A</b><span>%1</span><b>右侧文件 B</b><span>%2</span><b>文件大小</b><span>A %3 字节；B %4 字节</span><b>文件修改时间</b><span>A %5；B %6</span><b>起始偏移</b><span>A %7；B %8</span><b>比较范围</b><span>%9 字节（0 表示到文件末尾）</span><b>缓冲区</b><span>%10 字节</span><b>差异保留</b><span>%11；达到保留上限后提前停止：%12</span><b>耗时</b><span>%13 ms</span></div></section>")
                .arg(data.leftPath.toHtmlEscaped(), data.rightPath.toHtmlEscaped(), number(data.sizeA), number(data.sizeB), isoTime(data.modifiedA).toHtmlEscaped(), isoTime(data.modifiedB).toHtmlEscaped(), hexOffset(data.options.startOffsetA), hexOffset(data.options.startOffsetB), number(data.options.compareLength), number(data.options.bufferSize), retainedRange, yesNo(data.options.stopAfterMaxDifferences), number(data.elapsedMs))
        + text("<section class='section'><h2>差异明细</h2><div class='filters' aria-label='差异类型筛选'><button class='active' data-filter='all'>全部</button><button data-filter='replacement'>替换</button><button data-filter='insertion'>插入/仅右</button><button data-filter='deletion'>删除/仅左</button><button data-filter='length-change'>长度变化</button></div><table><thead><tr><th>#</th><th>类型</th><th>A 偏移</th><th>B 偏移</th><th>A 长度</th><th>B 长度</th><th>A 样本</th><th>B 样本</th></tr></thead><tbody>%1</tbody></table></section>").arg(rows)
        + text("<footer>Compare %1 · 构建 %2 · 作者 李昊 · 报告格式 1<br>本报告为静态结果，不会连接网络；样本只包含比较时保留的有限字节。</footer></main>")
              .arg(QString::fromLatin1(BINARY_FILE_COMPARER_VERSION), QString::fromLatin1(BINARY_FILE_COMPARER_BUILD));
    html += text("<script>document.querySelectorAll('[data-filter]').forEach(function(button){button.addEventListener('click',function(){var filter=button.getAttribute('data-filter');document.querySelectorAll('[data-filter]').forEach(function(item){item.classList.remove('active')});button.classList.add('active');document.querySelectorAll('tbody tr[data-kind]').forEach(function(row){row.hidden=filter!=='all'&&row.getAttribute('data-kind')!==filter})})});</script></body></html>");
    return html;
}

bool saveHtml(const QString& path, const Data& data, QString* error)
{
    return saveBytes(path, buildHtml(data).toUtf8(), text(" HTML "), error);
}

bool saveCsv(const QString& path, const Data& data, QString* error)
{
    QString writeErr;
    const bool ok = atomicwriter::writeStream(
        path,
        [&data](QIODevice& output, QString* streamErr) {
            QTextStream stream(&output);
            stream.setEncoding(QStringConverter::Utf8);
            stream << QChar(0xFEFF);
            stream << csvField(text("项目")) << ',' << csvField(text("值")) << '\n';
            stream << csvField(text("报告编号")) << ',' << csvField(data.reportId) << '\n';
            stream << csvField(text("生成时间")) << ',' << csvField(isoTime(data.generatedAt)) << '\n';
            stream << csvField(text("结果状态")) << ',' << csvField(statusName(data.status)) << '\n';
            stream << csvField(text("完整性提示")) << ',' << csvField(completenessWarning(data)) << '\n';
            stream << csvField(text("左侧文件 A")) << ',' << csvField(data.leftPath) << '\n';
            stream << csvField(text("右侧文件 B")) << ',' << csvField(data.rightPath) << '\n';
            stream << csvField(text("左侧修改时间")) << ',' << csvField(isoTime(data.modifiedA)) << '\n';
            stream << csvField(text("右侧修改时间")) << ',' << csvField(isoTime(data.modifiedB)) << '\n';
            stream << csvField(text("总比较字节")) << ',' << data.totalBytes << '\n';
            stream << csvField(text("已比较字节")) << ',' << data.bytesCompared << '\n';
            stream << csvField(text("导出差异段")) << ',' << data.differences.size() << "\n\n";
            stream << csvField(text("序号")) << ',' << csvField(text("类型")) << ','
                   << csvField(text("A 偏移（十六进制）")) << ',' << csvField(text("A 偏移（十进制）")) << ','
                   << csvField(text("B 偏移（十六进制）")) << ',' << csvField(text("B 偏移（十进制）")) << ','
                   << csvField(text("A 长度")) << ',' << csvField(text("B 长度")) << ','
                   << csvField(text("A 样本")) << ',' << csvField(text("B 样本")) << '\n';
            for (int i = 0; i < data.differences.size(); ++i) {
                const bincompare::DifferenceRange& difference = data.differences.at(i);
                stream << i + 1 << ',' << csvField(differenceKind(difference)) << ','
                       << csvField(hexOffset(difference.offsetA)) << ',' << difference.offsetA << ','
                       << csvField(hexOffset(difference.offsetB)) << ',' << difference.offsetB << ','
                       << difference.lengthA << ',' << difference.lengthB << ','
                       << csvField(sampleHex(difference.sampleA)) << ',' << csvField(sampleHex(difference.sampleB)) << '\n';
            }
            stream.flush();
            if (stream.status() != QTextStream::Ok) {
                if (streamErr) *streamErr = text("写入流失败。");
                return false;
            }
            return true;
        },
        nullptr,
        &writeErr);
    if (!ok) {
        if (error) *error = text("无法保存 CSV 报告：") + writeErr;
        return false;
    }
    return true;
}

} // namespace binaryreport
